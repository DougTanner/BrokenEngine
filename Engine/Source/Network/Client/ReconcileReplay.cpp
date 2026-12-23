#include "Pch.h"

#include "Network/Client/ReconcileReplay.h"

#if defined(BT_CLIENT)

#include "Audio/StaticVoices.h"

#include "Frame/Frame.h"
#include "Game.h"

namespace engine
{

void ReconcileInjectPendingFullState(CoordWork& rWork, engine::Cell::PendingFullState& rPending)
{
	engine::Cell& rCell = *rWork.pCell;
	CoordScratch& rScratch = rWork.scratch;

	ASSERT(rPending.pFrame->interpolate.iTick == rPending.iTick);
	int64_t iSlot = SnapshotIndex(rScratch.iReplayWriteHead, rScratch.iReplayStackCount - 1);
	rPending.pFrame->postRender.uiSharedCrc = rPending.pFrame->Crc();
	rCell.ppSnapshots[iSlot] = std::move(rPending.pFrame);
	rScratch.ResetReplayBase(rCell.ppSnapshots[iSlot].get(), iSlot);
	rScratch.iInjectedBaseSlot = iSlot;
	// Full state replaces the timeline; a prior higher high-water mark was against a discarded timeline.
	rCell.iHighWaterValidatedTick = rPending.iTick;
	rCell.iLastFullStateTick = rPending.iTick;
	rCell.optionalPendingFullState.reset();
}

// Writeback stays in the dispatch worker because reconciliation already mutates rCell.
// Success commits the confirmed tick and final ring layout.
static void ApplyCoordWriteback(CoordWork& rWork)
{
	engine::Cell& rCell = *rWork.pCell;
	CoordScratch& rScratch = rWork.scratch;

	if (rScratch.iNewConfirmedTick >= 0)
	{
		rCell.iConfirmedTick = rScratch.iNewConfirmedTick;
		rCell.iSnapshotHead = rScratch.outputLayout.iHead;
		rCell.iConfirmedOffset = rScratch.outputLayout.iConfirmedInner;
		rCell.iSnapshotCount = rScratch.outputLayout.iCount;
		ASSERT(rCell.iSnapshotCount >= 0 && rCell.iSnapshotCount <= engine::kiNetworkBufferSize);
	}
}

static void AdoptUnreachablePendingFullState(CoordWork& rWork, engine::Cell::PendingFullState& rPending)
{
	engine::Cell& rCell = *rWork.pCell;
	CoordScratch& rScratch = rWork.scratch;

	// Injection destroys rPending, so its tick is read first.
	int64_t iAdoptedTick = rPending.iTick;
	ReconcileInjectPendingFullState(rWork, rPending);
	rScratch.iNewConfirmedTick = iAdoptedTick;

	std::erase_if(rCell.serverUpdates, [iAdoptedTick](const auto& rEntry) { return rEntry.first <= iAdoptedTick; });
	rCell.iLastReplayConfirmedTick = -1;
	rCell.iLastReplayServerUpdateCount = -1;

	LOG(kNetwork, kWarning, "ReconcileCoord Adopted authoritative full state past update gap Coord: ({},{}) AdoptedTick: {}", rWork.coord.iQ, rWork.coord.iR, iAdoptedTick);
}

// CRC fast path: walks all server updates in range for the highest matching ring frame
// and advances iConfirmedTick/iConfirmedOffset to it. Returns true if the fast path
// fully resolved this coord (writeback + catch-up already done, caller should return);
// false if the caller should continue toward full replay using rOutputResult.
static bool ApplyCrcFastPath(CoordWork& rWork, const ReconcileInputs& rInputs, CrcFastPathCoordResult& rOutputResult)
{
	engine::Cell& rCell = *rWork.pCell;
	CoordScratch& rScratch = rWork.scratch;

	rOutputResult = CrcFastPathProcessCoord(rWork, rInputs.iTargetTick);
	if (rOutputResult.bHandled)
	{
		++rScratch.profiling.iCrcFastPathEvents;
		rCell.iLastReplayConfirmedTick = -1;
		rCell.iLastReplayServerUpdateCount = -1;
		ApplyCoordWriteback(rWork);
		ReconcileFastPathCatchUp(rWork, rInputs.iTargetTick);
		return true;
	}

	// The walk may have set the output layout via CrcApplyMatchResult —
	// preserve those as the floor result. If full replay validates further or injects a full state,
	// ComputeOutputLayout overwrites them. Count must be recomputed from scratch
	// because walk's count included old speculative frames that replay will overwrite.
	rScratch.flags.Set(ReconcileScratchFlags::kCrcFastPath, false);
	rScratch.outputLayout.iCount = 0;
	return false;
}

// No server data at the first tick past confirmed — replay cannot start. Keep existing
// speculative ring (populated by prior catch-up) and wait for resend. Returns true if
// this short-circuit applied (caller should return from ReconcileCoord).
static bool EarlyReturnIfNoServerData(CoordWork& rWork, const ReconcileInputs& rInputs, const CrcFastPathCoordResult& rFastPathResult)
{
	engine::Cell& rCell = *rWork.pCell;
	CoordScratch& rScratch = rWork.scratch;

	if (rCell.serverUpdates.contains(rCell.iConfirmedTick + 1) || FindDuePendingFullState(rCell, rInputs.iTargetTick) != nullptr)
	{
		return false;
	}

	if (rScratch.iNewConfirmedTick >= 0)
	{
		rScratch.outputLayout = ComputeRetention(rFastPathResult.preWritebackLayout.iHead, rFastPathResult.preWritebackLayout.iCount, rFastPathResult.preWritebackLayout.iConfirmedInner);
		ApplyCoordWriteback(rWork);
	}
	ReconcileFastPathCatchUp(rWork, rInputs.iTargetTick);
	return true;
}

// Roll back to the confirmed frame, then replay within the consecutive range of server updates.
// Adopting a due pending full state past that range returns without replaying.
static void RunReplay(CoordWork& rWork, const ReconcileInputs& rInputs, int64_t iRollbackOffset)
{
	engine::Cell& rCell = *rWork.pCell;

	ReconcileRollbackCoord(rWork, iRollbackOffset);

	// Inject a due pending full state at the confirmed frame. Future states remain queued.
	engine::Cell::PendingFullState* pDuePendingFullState = FindDuePendingFullState(rCell, rInputs.iTargetTick);
	if (pDuePendingFullState != nullptr && pDuePendingFullState->iTick == rCell.iConfirmedTick)
	{
		ReconcileInjectPendingFullState(rWork, *pDuePendingFullState);
		LOG(kNetwork, kVerbose, "ReconcileCoord Injected pending full state Coord: ({},{}) AtTick: {}", rWork.coord.iQ, rWork.coord.iR, rCell.iConfirmedTick);
	}
	else if (pDuePendingFullState != nullptr && pDuePendingFullState->iTick < rCell.iConfirmedTick)
	{
		LOG(kNetwork, kVerbose, "ReconcileCoord Discarded stale pending full state Coord: ({},{}) FullStateTick: {} ConfirmedTick: {}", rWork.coord.iQ, rWork.coord.iR, pDuePendingFullState->iTick, rCell.iConfirmedTick);
		rCell.optionalPendingFullState.reset();
	}

	int64_t iReplayStart = rCell.iConfirmedTick + 1;
	int64_t iUncappedMaximumConsecutive = ReconcileFindReplayRangeCoord(rWork, iReplayStart);
	pDuePendingFullState = FindDuePendingFullState(rCell, rInputs.iTargetTick);
	if (pDuePendingFullState != nullptr && pDuePendingFullState->iTick > iUncappedMaximumConsecutive)
	{
		AdoptUnreachablePendingFullState(rWork, *pDuePendingFullState);
		return;
	}
	int64_t iMaximumConsecutive = std::min(iUncappedMaximumConsecutive, rInputs.iTargetTick);

	ReconcileReplayCoord(rWork, iReplayStart, iMaximumConsecutive);
}

// Compute output layout: confirmed frame + remaining replay/catch-up frames, plus up to
// kiRenderBehindTicks frames below the confirmed frame after validation past the base. Three
// cases: validation past the base; a new confirmed tick with no validation past the base; and
// catch-up after a gap.
static void ComputeOutputLayout(CoordWork& rWork, int64_t iRollbackOffset)
{
	engine::Cell& rCell = *rWork.pCell;
	CoordScratch& rScratch = rWork.scratch;

	if (rScratch.iLastValidatedIndex > 0)
	{
		// Replay-stack frame k sits k slots past its base: the rollback base in the pre-replay ring,
		// whose older slots stay valid history, or an injected full state, which has none below it.
		int64_t iBaseHead = rCell.iSnapshotHead;
		int64_t iBaseOffset = iRollbackOffset;
		if (rScratch.iInjectedBaseSlot >= 0)
		{
			iBaseHead = rScratch.iInjectedBaseSlot;
			iBaseOffset = 0;
		}
		rScratch.outputLayout = ComputeRetention(iBaseHead, iBaseOffset + rScratch.iReplayStackCount, iBaseOffset + rScratch.iLastValidatedIndex);

		// Writes past the ring size overwrote the oldest pre-replay slots; drop them from the head.
		int64_t iExcess = rScratch.outputLayout.iCount - engine::kiNetworkBufferSize;
		if (iExcess > 0)
		{
			rScratch.outputLayout.iHead = SnapshotIndex(rScratch.outputLayout.iHead, iExcess);
			rScratch.outputLayout.iCount -= iExcess;
			rScratch.outputLayout.iConfirmedInner -= iExcess;
		}
	}
	else if (rScratch.iNewConfirmedTick >= 0)
	{
		// The confirmed frame is the replay base: the walk's confirmed frame, a frame validated at
		// the base, or an injected full state. Keep it as the base and include new catch-up frames.
		rScratch.outputLayout.iCount = rScratch.iReplayStackCount;
	}
	else
	{
		// Full replay ran catch-up without validating (gap in serverUpdates past confirmed).
		// Preserve existing confirmed tick/offset as the base so catch-up frames are committed.
		rScratch.iNewConfirmedTick = rCell.iConfirmedTick;
		rScratch.outputLayout =
		{
			.iHead = SnapshotIndex(rCell.iSnapshotHead, iRollbackOffset),
			.iCount = rScratch.iReplayStackCount,
			.iConfirmedInner = 0,
		};
	}

	// A validated index of zero is the injected frame itself and a negative index validated nothing
	// after it, so the injected full state stays the ring head at confirmed offset zero; from index
	// one the retention above places head and confirmed offset, never below the injection.
	if (rScratch.iInjectedBaseSlot >= 0 && rScratch.iLastValidatedIndex <= 0)
	{
		rScratch.outputLayout.iHead = rScratch.iInjectedBaseSlot;
		rScratch.outputLayout.iConfirmedInner = 0;
	}

	ASSERT(rScratch.outputLayout.iCount >= 0 && rScratch.outputLayout.iCount <= engine::kiNetworkBufferSize);
}

static void ReconcileCoord(CoordWork& rWork, const ReconcileInputs& rInputs)
{
	engine::Cell& rCell = *rWork.pCell;
	CoordScratch& rScratch = rWork.scratch;

	// Capture pre-reconcile ring tail tick so ReconcileReplayCoord can distinguish actual
	// re-simulation (replay of a tick that already existed) from first-time forward sim.
	if (const game::Frame* pTail = rCell.TailFrame(); pTail != nullptr)
	{
		rScratch.iPreReconcileTailTick = pTail->interpolate.iTick;
	}

	CrcFastPathCoordResult fastPathResult {};
	if (ApplyCrcFastPath(rWork, rInputs, fastPathResult))
	{
		return;
	}

	if (EarlyReturnIfNoServerData(rWork, rInputs, fastPathResult))
	{
		return;
	}

	rScratch.flags.Set(ReconcileScratchFlags::kReplayed);

	// Invariant: full replay must not repeat identical work. If iConfirmedTick and serverUpdates
	// are unchanged since the last full replay attempt, the result would be the same.
	int64_t iCurrentUpdateCount = static_cast<int64_t>(rCell.serverUpdates.size());
	if (rCell.iConfirmedTick == rCell.iLastReplayConfirmedTick && iCurrentUpdateCount == rCell.iLastReplayServerUpdateCount
	 && FindDuePendingFullState(rCell, rInputs.iTargetTick) == nullptr)
	{
		DEBUG_BREAK();
	}
	rCell.iLastReplayConfirmedTick = rCell.iConfirmedTick;
	rCell.iLastReplayServerUpdateCount = iCurrentUpdateCount;

	int64_t iRollbackOffset = fastPathResult.preWritebackLayout.iConfirmedInner;
	RunReplay(rWork, rInputs, iRollbackOffset);

	if (rScratch.iDesyncTick >= 0)
	{
		return;
	}

	ReconcileCatchUpCoord(rWork, rInputs.iTargetTick);

	ComputeOutputLayout(rWork, iRollbackOffset);

	ASSERT(rScratch.ppReplayStack[rScratch.iReplayStackCount - 1]->interpolate.iTick <= rInputs.iTargetTick);

	ApplyCoordWriteback(rWork);
}

ReconcileDispatchResult ReconcileDispatcher::Run(const ReconcileInputs& rInputs)
{
	std::chrono::steady_clock::time_point dispatchStartTime;
	if constexpr (kbProfilingFrameSpike)
	{
		dispatchStartTime = std::chrono::steady_clock::now();
	}
	// Heap: work list growth
	ScopedSuppressAllocationTracking suppress;

	mWorks.clear();
	mWorks.reserve(game::gpGame->mCells.size());
	for (auto& [rCoord, rCell] : game::gpGame->mCells)
	{
		if (rCell.iConfirmedTick < 0)
		{
			continue;
		}
		CoordWork& rWork = mWorks.emplace_back();
		rWork.coord = rCoord;
		rWork.pCell = &rCell;
	}

	ReconcileDispatchResult result;
	result.activeWorks = mWorks;
	auto PublishDiagnostics = [&]()
	{
		if constexpr (kbProfilingFrameSpike)
		{
			gpProfileManager->mReconciliationDiagnostics = ReconciliationDiagnostics
			{
				.iActiveCoords = std::ssize(result.activeWorks),
				.iExecutedCoordTicks = result.profiling.iExecutedCoordTicks,
				.iRecalculatedCoordTicks = result.profiling.iRecalculatedCoordTicks,
				.iTickExecutionNanoseconds = result.profiling.iTickExecutionNanoseconds,
				.iDispatcherNanoseconds = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - dispatchStartTime).count(),
				.phaseTimings = result.profiling.phaseTimings,
				.iStatusChangeReplayTicks = result.profiling.iStatusChangeReplayTicks,
				.iKnockOnReplayTicks = result.profiling.iKnockOnReplayTicks,
				.bDesync = result.desync.bDesync,
			};
		}
	};

	if (mWorks.empty())
	{
		PublishDiagnostics();
		return result;
	}

	// Each worker touches only its own Cell entry.
	auto ProcessRange = [&](int64_t iBegin, int64_t iEnd)
	{
		// Heap: ReconcileCoord allocates frames and replay inputs on dispatch
		ScopedSuppressAllocationTracking suppress;
		for (int64_t i = iBegin; i < iEnd; ++i)
		{
			ReconcileCoord(mWorks.at(static_cast<size_t>(i)), rInputs);
		}
	};
	common::gpMultithreading->Dispatch(std::ssize(mWorks), ProcessRange);

	// Post-dispatch merge: profiling, desync (first-wins), bAnyFullReplay, full-state injection
	CoordWork* pDesyncWork = nullptr;
	bool bAnyInjectedFullState = false;
	for (CoordWork& rWork : mWorks)
	{
		const CoordScratch& rScratch = rWork.scratch;
		if constexpr (kbProfilingFrameSpike)
		{
			result.profiling.iExecutedCoordTicks += rScratch.profiling.iExecutedCoordTicks;
			result.profiling.iRecalculatedCoordTicks += rScratch.profiling.iRecalculatedCoordTicks;
			result.profiling.iTickExecutionNanoseconds += rScratch.profiling.iTickExecutionNanoseconds;
			for (int64_t i = 0; i < std::ssize(result.profiling.phaseTimings.nanoseconds); ++i)
			{
				result.profiling.phaseTimings.nanoseconds[i] += rScratch.profiling.phaseTimings.nanoseconds[i];
			}
		}
		result.profiling.iCrcValidatedFrameTicks += rScratch.profiling.iCrcValidatedFrameTicks;
		result.profiling.iAssumedFrameTicks += rScratch.profiling.iAssumedFrameTicks;
		result.profiling.iCrcFastPathEvents += rScratch.profiling.iCrcFastPathEvents;
		result.profiling.iStatusChangeReplayTicks += rScratch.profiling.iStatusChangeReplayTicks;
		result.profiling.iKnockOnReplayTicks += rScratch.profiling.iKnockOnReplayTicks;

		if (rScratch.iDesyncTick >= 0 && pDesyncWork == nullptr)
		{
			pDesyncWork = &rWork;
		}

		using enum ReconcileScratchFlags;

		// Audio voice invalidation skip is gated on the client coord experiencing a full replay.
		if ((rScratch.flags & kReplayed) && rWork.coord == game::gpGame->mClientGridCoordinate)
		{
			result.bAnyFullReplay = true;
		}

		if (rScratch.iInjectedBaseSlot >= 0)
		{
			bAnyInjectedFullState = true;
		}

		if (rScratch.iDesyncTick >= 0 || ((rScratch.flags & kReplayed) && (rScratch.flags & kResimulationOccurred)))
		{
			bool bLogThis = !(rScratch.flags & kSuppressRepeatLogs) || (rWork.pCell->iStuckFrameCount % engine::Cell::kiStuckLogInterval == 0);
			if (bLogThis)
			{
				if (rScratch.iDesyncTick >= 0)
				{
					LOG(kNetwork, kDebug, "Reconcile post-replay Rollback/replay exhausted with unresolved CRC mismatch Coord: ({},{}) NewConfirmedTick: {} Validated: {}/{} CrcFastPath: {} Replayed: {} DesyncTick: {}", rWork.coord.iQ, rWork.coord.iR, rScratch.iNewConfirmedTick, rScratch.iLastValidatedIndex + 1, rScratch.iReplayStackCount, static_cast<bool>(rScratch.flags & kCrcFastPath), static_cast<bool>(rScratch.flags & kReplayed), rScratch.iDesyncTick);
				}
				else
				{
					LOG(kNetwork, kDebug, "Reconcile post-replay Reconciliation resimulation completed without an unresolved CRC mismatch Coord: ({},{}) NewConfirmedTick: {} Validated: {}/{} CrcFastPath: {} Replayed: {} DesyncTick: {}", rWork.coord.iQ, rWork.coord.iR, rScratch.iNewConfirmedTick, rScratch.iLastValidatedIndex + 1, rScratch.iReplayStackCount, static_cast<bool>(rScratch.flags & kCrcFastPath), static_cast<bool>(rScratch.flags & kReplayed), rScratch.iDesyncTick);
				}
			}
		}
	}

	// An injected full state reissues its trails' visual ids, so cached previous positions would pair
	// trails with other trails' positions. Cleared here, after the join, because workers must not touch it.
	if (bAnyInjectedFullState)
	{
		WindTrailsInterpolate::sPreviousPositions.clear();
	}

	if (pDesyncWork != nullptr)
	{
		CoordScratch& rScratch = pDesyncWork->scratch;
		char pcExpected[20] {}, pcActual[20] {};
		common::ToHex(std::span<char, 20>(pcExpected), rScratch.desyncExpectedCrc);
		common::ToHex(std::span<char, 20>(pcActual), rScratch.desyncActualCrc);
		LOG(kNetwork, kError, "CONFIRMED DESYNC after full rollback/replay Coord: ({},{}) DesyncTick: {} ExpectedCrc: {} ActualCrc: {} ReplayTicks: {} NewConfirmed: {}", pDesyncWork->coord.iQ, pDesyncWork->coord.iR, rScratch.iDesyncTick, pcExpected, pcActual, rScratch.iReplayStackCount, rScratch.iNewConfirmedTick);

		result.desync.bDesync = true;
		result.desync.iDesyncTick = rScratch.iDesyncTick;
		result.desync.desyncCoord = pDesyncWork->coord;
		result.desync.desyncExpectedCrc = rScratch.desyncExpectedCrc;
		result.desync.desyncActualCrc = rScratch.desyncActualCrc;
		result.desync.pDesyncClientFrame = std::move(rScratch.pDesyncClientFrame);
		PublishDiagnostics();
		return result;
	}

	gpProfileManager->mCrcValidatedTicksPerSecond.Set(result.profiling.iCrcValidatedFrameTicks);
	gpProfileManager->mAssumedTicksPerSecond.Set(result.profiling.iAssumedFrameTicks);
	gpProfileManager->mCrcFastPathEventsPerSecond.Set(result.profiling.iCrcFastPathEvents);
	gpProfileManager->mStatusChangeReplayTicksPerSecond.Set(result.profiling.iStatusChangeReplayTicks);
	gpProfileManager->mKnockOnReplayTicksPerSecond.Set(result.profiling.iKnockOnReplayTicks);

	// Large single-frame re-sim bursts are frame-time spike candidates
	int64_t iResimulationTicks = result.profiling.iStatusChangeReplayTicks + result.profiling.iKnockOnReplayTicks;
	if (iResimulationTicks >= 8)
	{
		LOG(kNetwork, kVerbose, "Replay burst ReSimTicks: {} StatusChange: {} KnockOn: {} Assumed: {} CrcValidated: {} Coords: {}", iResimulationTicks, result.profiling.iStatusChangeReplayTicks, result.profiling.iKnockOnReplayTicks, result.profiling.iAssumedFrameTicks, result.profiling.iCrcValidatedFrameTicks, std::ssize(result.activeWorks));
	}

	if (result.bAnyFullReplay)
	{
		gpAudioManager->mpStaticVoices->mbSkipNextInvalidation = true;
	}

	PublishDiagnostics();
	return result;
}

void ReconcileDispatcher::Reset()
{
	mWorks.clear();
}

} // namespace engine

#endif // BT_CLIENT
