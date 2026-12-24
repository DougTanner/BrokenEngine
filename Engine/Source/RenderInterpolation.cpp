#include "RenderInterpolation.h"

#include "GameBase.h"

#if defined(BT_CLIENT)

#include "Graphics/Camera.h"
#include "Profile/ProfileRows.h"
#include "Game.h"

namespace engine
{

void RenderInterpolation::ResetRenderClock()
{
	mfRenderTime = 0.0;
	mbRenderClockSeeded = false;
	mRenderTimer.Reset();
}

// Render-side sim clock advance. Returns fDeltaTime in [0, kfDt], the sub-tick interpolation offset from the window
// start fWindowStartTime, the source frame's tick instant. bPaused freezes the clock; bHaveInterpolationWindow gates
// the seeded steady-state path. Preserve exact float ops — client-render-clock invariants.
float RenderInterpolation::AdvanceRenderClock(double fWindowStartTime, bool bPaused, bool bHaveInterpolationWindow, double fSimulationDeltaSeconds)
{
	float fDeltaTime = 0.0f;
	if (bPaused)
	{
		// Freeze. Don't advance mfRenderTime; rendered scene stays static until unpause.
		fDeltaTime = static_cast<float>(std::clamp(mfRenderTime - fWindowStartTime, 0.0, static_cast<double>(kfDeltaTime)));
	}
	else if (!bHaveInterpolationWindow)
	{
		// Reset the seed flag so the next steady-state entry re-seeds at midpoint.
		mfRenderTime = fWindowStartTime;
		mbRenderClockSeeded = false;
		fDeltaTime = 0.0f;
	}
	else
	{
		// Seed at window midpoint so jitter has symmetric headroom before hitting either clamp.
		if (!mbRenderClockSeeded)
		{
			mbRenderClockSeeded = true;
			mfRenderTime = fWindowStartTime + 0.5 * kfDeltaTime;
		}

		if (mfRenderTime < fWindowStartTime - kfDeltaTime || mfRenderTime > fWindowStartTime + 2.0 * kfDeltaTime)
		{
			// A rebase is a discontinuous visual time jump — should be rare outside loss bursts
			LOG(kNetwork, kVerbose, "Render clock rebase JumpTicks: {} RenderTime: {} WindowStart: {}", common::Wb(static_cast<float>((fWindowStartTime - mfRenderTime) / kfDeltaTime), 2), common::Wb(static_cast<float>(mfRenderTime), 4), common::Wb(static_cast<float>(fWindowStartTime), 4));
			mfRenderTime = fWindowStartTime + 0.5 * kfDeltaTime;
		}

		mfRenderTime += fSimulationDeltaSeconds;
		double fUnclampedRenderTime = mfRenderTime;
		mfRenderTime = std::clamp(mfRenderTime, fWindowStartTime, fWindowStartTime + static_cast<double>(kfDeltaTime));
		fDeltaTime = static_cast<float>(mfRenderTime - fWindowStartTime);

		// Top-clamp = renderer starved of committed ticks (scene freezes); bottom-clamp = commits
		// outpaced the render clock (scene skips ahead). Both should be brief and rare outside
		// loss bursts. Streaks are logged at the transition; streaks losing < 1/4 tick are
		// dropped as noise.
		{
			static int64_t siStarvedFrames = 0;
			static double sfStarvedSeconds = 0.0;
			static int64_t siSkippedFrames = 0;
			static double sfSkippedSeconds = 0.0;
			if (fUnclampedRenderTime > mfRenderTime)
			{
				++siStarvedFrames;
				sfStarvedSeconds += fUnclampedRenderTime - mfRenderTime;
			}
			else if (siStarvedFrames > 0)
			{
				if (sfStarvedSeconds > 0.25 * kfDeltaTime)
				{
					LOG(kNetwork, kVerbose, "Render clock starved Frames: {} LostTicks: {}", siStarvedFrames, common::Wb(static_cast<float>(sfStarvedSeconds / kfDeltaTime), 2));
				}
				siStarvedFrames = 0;
				sfStarvedSeconds = 0.0;
			}
			if (fUnclampedRenderTime < mfRenderTime)
			{
				++siSkippedFrames;
				sfSkippedSeconds += mfRenderTime - fUnclampedRenderTime;
			}
			else if (siSkippedFrames > 0)
			{
				if (sfSkippedSeconds > 0.25 * kfDeltaTime)
				{
					LOG(kNetwork, kVerbose, "Render clock skipped Frames: {} SkippedTicks: {}", siSkippedFrames, common::Wb(static_cast<float>(sfSkippedSeconds / kfDeltaTime), 2));
				}
				siSkippedFrames = 0;
				sfSkippedSeconds = 0.0;
			}
		}
	}
	return fDeltaTime;
}

bool RenderInterpolation::UpdateRenderInterpolation(const std::vector<GridCoord>& rActiveCoordinates, GridCoord cameraCoordinate, bool bHaveRenderableCamera)
{
	// Per-frame render interpolates and camera update before RenderGlobal so that
	// mf4RenderVisibleArea and lighting area are computed from the current camera position.
	bool bObserverActive = gpCamera->meObserverState == CameraBase::ObserverState::kObserving && !(game::gpGame->mGameFlags & GameFlags::kMainMenu);
	if (rActiveCoordinates.empty())
	{
		{
			// Heap: clearing FrameInterpolate entries frees owned collection buffers.
			ScopedSuppressAllocationTracking suppress;
			mRenderInterpolates.clear();
		}
		std::ignore = mRenderTimer.GetDeltaNs(true);
		mfLastRenderFrameSeconds = 0.0;
		return !bObserverActive;
	}

	gpProfileManager->CpuStart(game::kCpuTimerFrameUpdate);
	gpProfileManager->CpuStart(game::kCpuTimerFrameInterpolate);

	double fSimulationDeltaSeconds = common::NanosecondsToFloatSeconds<double>(game::gpGame->mTimeStep.WallToSimulation(mRenderTimer.GetDeltaNs(true)));
	mfLastRenderFrameSeconds = fSimulationDeltaSeconds;
	if (bObserverActive)
	{
		common::ScopedWorkbufferArena allowedCoordinatesArena = common::gpThreadLocal->mWorkbuffer.Push();
		if (gpClient != nullptr)
		{
			for (const GridCoord& rCoordinate : rActiveCoordinates)
			{
				auto cellIt = game::gpGame->mCells.find(rCoordinate);
				if (cellIt == game::gpGame->mCells.end())
				{
					continue;
				}

				if (cellIt->second.iSnapshotCount == 0)
				{
					continue;
				}

				if (cellIt->second.iConfirmedTick < 0)
				{
					continue;
				}
				bool bSubscribed = std::ranges::any_of(gpClient->mSubscriptions.mCoordinateSlots, [&](const ClientCoordSlot& rSlot)
				{
					return rSlot.eState == CoordSubscriptionState::kActive && rSlot.coordinate == rCoordinate;
				});
				if (bSubscribed)
				{
					allowedCoordinatesArena.mBuffer.PushBack<GridCoord>(rCoordinate);
				}
			}
		}
		std::span<const GridCoord> allowedCoordinates = allowedCoordinatesArena.mBuffer.Span<const GridCoord>();
		if (allowedCoordinates.empty())
		{
			{
				// Heap: erasing stale FrameInterpolate entries frees owned collection buffers and may shift remaining slots.
				ScopedSuppressAllocationTracking suppress;
				std::erase_if(mRenderInterpolates, [&](const game::FrameInterpolate& rInterpolate)
				{
					return !std::ranges::contains(rActiveCoordinates, rInterpolate.renderBasis.coordinate) || !game::gpGame->IsCoordinateRenderable(rInterpolate.renderBasis.coordinate);
				});
			}
			gpProfileManager->CpuStop(game::kCpuTimerFrameInterpolate);
			gpProfileManager->CpuStop(game::kCpuTimerFrameUpdate);
			return false;
		}
		gpCamera->StepObserverPan(static_cast<float>(mfLastRenderFrameSeconds), allowedCoordinates);
	}
	GridCoord basisCoordinate = bObserverActive ? gpCamera->mBasisCoordinate : cameraCoordinate;
	// Without a renderable camera coord fDeltaTime stays 0; the per-coord interpolate below still runs.
	float fDeltaTime = 0.0f;
	float fSunDeltaTime = 0.0f;
	if (bHaveRenderableCamera)
	{
		const Cell& rCameraCell = game::gpGame->mCells.at(cameraCoordinate);
		bool bHaveInterpolationWindow = (rCameraCell.iSnapshotCount >= kiRenderBehindTicks + 1);
		// The source frame's tick instant is the START of the current render window. Promoted to double so
		// mfRenderTime - fWindowStartTime keeps nanosecond precision even after hours of accumulated game time (float ULP
		// at ~16384s is 2ms, which would otherwise quantize the alpha and visibly stutter at high zoom).
		const game::Frame& rSourceFrame = game::gpGame->RenderFrame(cameraCoordinate);
		double fWindowStartTime = common::NanosecondsToFloatSeconds<double>(TickToSimulationTime(rSourceFrame.interpolate.iTick).time_since_epoch());

		bool bPaused = game::gpGame->mGameFlags & GameFlags::kPaused;

		double fRenderTimeBefore = mfRenderTime;
		fDeltaTime = AdvanceRenderClock(fWindowStartTime, bPaused, bHaveInterpolationWindow, fSimulationDeltaSeconds);
		// The sun follows on-screen game time. The clamp keeps a seed, rebase, or restart jump from turning it backward
		// or moving it more than this frame's sim delta.
		fSunDeltaTime = static_cast<float>(std::clamp(mfRenderTime - fRenderTimeBefore, 0.0, fSimulationDeltaSeconds));
		if (gbGraphicsPinned)
		{
			fDeltaTime = 0.0f;
			fSunDeltaTime = 0.0f;
			gpCamera->mfSunAngle = CameraBase::kfDefaultSunAngle;
		}
	}
	int64_t iCameraInterpolateIndex = 0;
	{
		// Heap: adding or trimming FrameInterpolate slots and AllocateAndCopy can allocate or free collection storage.
		ScopedSuppressAllocationTracking suppress;

		// Maintain mRenderInterpolates in-place in deduplicated, basis-coordinate-first order so equal-capacity SOA
		// buffers are reused across frames. fCoordinateDeltaTime is 0 for a coord left transiently under-populated
		// by a post-fast-path shrink.
		auto SwapSlots = [&](game::FrameInterpolate& rFirst, game::FrameInterpolate& rSecond)
		{
			mSwapInterpolate = std::move(rFirst);
			rFirst = std::move(rSecond);
			rSecond = std::move(mSwapInterpolate);
		};
		int64_t iWriteIndex = 0;
		auto InterpolateFrame = [&](const GridCoord& rCoordinate, int64_t iRemainingCandidates)
		{
			int64_t iMatchIndex = std::ssize(mRenderInterpolates);
			for (int64_t i = iWriteIndex; i < std::ssize(mRenderInterpolates); ++i)
			{
				if (mRenderInterpolates.at(i).renderBasis.coordinate == rCoordinate)
				{
					iMatchIndex = i;
					break;
				}
			}
			if (iMatchIndex < std::ssize(mRenderInterpolates))
			{
				if (iMatchIndex != iWriteIndex)
				{
					SwapSlots(mRenderInterpolates.at(iWriteIndex), mRenderInterpolates.at(iMatchIndex));
				}
			}
			else
			{
				if (std::cmp_equal(std::ssize(mRenderInterpolates), mRenderInterpolates.capacity()))
				{
					mRenderInterpolates.reserve(static_cast<size_t>(std::ssize(mRenderInterpolates) + iRemainingCandidates));
				}
				game::FrameInterpolate& rNewInterpolate = mRenderInterpolates.emplace_back();
				if (std::ssize(mRenderInterpolates) - 1 != iWriteIndex)
				{
					SwapSlots(mRenderInterpolates.at(iWriteIndex), rNewInterpolate);
				}
			}

			game::FrameInterpolate& rTarget = mRenderInterpolates.at(iWriteIndex++);
			const game::Frame& rFrame = game::gpGame->RenderFrame(rCoordinate);
			Cell& rCell = game::gpGame->mCells.at(rCoordinate);
			if (rCell.iConfirmedTick >= 0)
			{
				if (rFrame.interpolate.iTick < rCell.iLastRenderedTick)
				{
					LOG(kNetwork, kError, "Render regressed to older frame Coord: ({},{}) Tick: {} LastTick: {}", rCoordinate.iQ, rCoordinate.iR, rFrame.interpolate.iTick, rCell.iLastRenderedTick);
					DEBUG_BREAK();
				}
				rCell.iLastRenderedTick = rFrame.interpolate.iTick;
			}
			float fCoordinateDeltaTime = (rCell.iSnapshotCount >= kiRenderBehindTicks + 1) ? fDeltaTime : 0.0f;
			game::FrameInterpolate::AllocateAndCopy(rTarget, rFrame.interpolate);
			game::FrameInterpolate::Update(rTarget, rFrame, fCoordinateDeltaTime, rCell.staticData);
			// Label the copy with the cell its positions are local to and that cell's offset from the render basis
			// this same render entry point just resolved. Every renderer converts with this value at its one
			// position-to-GPU point; the position columns are never rewritten.
			rTarget.renderBasis = MakeRenderBasis(rCoordinate, basisCoordinate);
		};
		int64_t iActiveCount = std::ssize(rActiveCoordinates);
		bool bEmitCamera = bHaveRenderableCamera && cameraCoordinate != basisCoordinate;
		if (bObserverActive || bHaveRenderableCamera)
		{
			InterpolateFrame(basisCoordinate, 1 + (bEmitCamera ? 1 : 0) + iActiveCount);
		}
		if (bEmitCamera)
		{
			iCameraInterpolateIndex = iWriteIndex;
			InterpolateFrame(cameraCoordinate, 1 + iActiveCount);
		}
		for (const auto& [i, rCoordinate] : std::views::enumerate(rActiveCoordinates))
		{
			if (rCoordinate == basisCoordinate || (bHaveRenderableCamera && rCoordinate == cameraCoordinate))
			{
				continue;
			}
			// Skip empty-ring coords: RenderFrame(rCoordinate) inside InterpolateFrame asserts iSnapshotCount > 0
			// (mirrors the island-cell empty-ring skip in GameBase::Render).
			if (!game::gpGame->IsCoordinateRenderable(rCoordinate))
			{
				continue;
			}
			InterpolateFrame(rCoordinate, iActiveCount - i);
		}
		mRenderInterpolates.resize(static_cast<size_t>(iWriteIndex));
	}
	gpProfileManager->CpuStop(game::kCpuTimerFrameInterpolate);
	gpProfileManager->CpuStop(game::kCpuTimerFrameUpdate);

	if constexpr (kbProfiling)
	{
		gpProfileManager->mInterpolateUpdatesInTheLastSecond.Set();
	}

	// Without a renderable camera the camera holds its last state, and
	// cameraCoordinate is absent from mRenderInterpolates.
	if (bHaveRenderableCamera)
	{
		UpdateCamera(mRenderInterpolates.at(iCameraInterpolateIndex), fSunDeltaTime);
	}
	return true;
}

void RenderInterpolation::UpdateCamera(const game::FrameInterpolate& rFrameInterpolate, float fSunDeltaTime)
{
	bool bMainMenuFrame = game::gpGame->mGameFlags & GameFlags::kMainMenu;
	game::Camera& rCamera = static_cast<game::Camera&>(*gpCamera);
	CameraTarget pulledTarget = rCamera.PullTarget(rFrameInterpolate, mRenderInterpolates);
	GridCoord basisCoordinate = (rCamera.meObserverState == CameraBase::ObserverState::kObserving && !bMainMenuFrame) ? rCamera.mBasisCoordinate : rFrameInterpolate.renderBasis.coordinate;
	std::optional<XMVECTOR> optionalSubscriptionCenter = bMainMenuFrame ? std::nullopt : rCamera.PullSubscriptionCenter(mRenderInterpolates, basisCoordinate);
	gpCamera->Update(rFrameInterpolate, static_cast<float>(mfLastRenderFrameSeconds), fSunDeltaTime, bMainMenuFrame, pulledTarget, optionalSubscriptionCenter);

	// Vibration follows the shake Update just decayed.
	float fVibration = std::pow(gpCamera->mfShake, 0.5f);
	gpRawInputManager->SetVibration(fVibration, fVibration);
}

} // namespace engine

#endif // BT_CLIENT
