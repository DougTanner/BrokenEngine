#include "Pch.h"

#include "Network/Server/ServerBroadcaster.h"

#if defined(BT_SERVER)

#include "Network/Server/ServerTransferManager.h"

#include "Agent/Commands/ServerSimulationHarnessRigs.h"
#include "Network/Server/ServerSession.h"
#include "Game.h"

namespace engine
{

void ServerBroadcaster::BuildFrameInputs()
{
	// Heap: unordered_map clear/insert, vector resize for statusChanges
	ScopedSuppressAllocationTracking suppress;

	game::gpGame->mFrameInputs.clear();

	for (const engine::GridCoord& rCoord : game::gpGame->mActiveCoordinates)
	{
		game::gpGame->mFrameInputs.try_emplace(rCoord);
	}

	bool bAdvancing = game::gpGame->mfLastDeltaTime > 0.0f;
	if (bAdvancing)
	{
		game::gpServerSession->BuildAdvancingFrameInputs();
	}
}

void ServerBroadcaster::PrepareTickStatusChanges()
{
	// Heap: unordered_map insert, vector growth for statusChanges
	ScopedSuppressAllocationTracking suppress;

	// Runs once per normal-play tick, so an agent-injected StatusChange can enter any tick of a multi-tick update and
	// rides the same broadcast / CRC / replay channel as natural status changes. An entry stays queued until its
	// scheduled tick and until its coord is one the tick will simulate (active, with a committed pCurrent frame).
	game::DrainPendingAgentStatusChanges();

	// Stable in-place insertion sort by type: the server applies, records, and publishes this list, and clients apply
	// the codec's type-grouped wire order, so both sides apply one order.
	for ([[maybe_unused]] auto& [rCoord, rFrameInput] : game::gpGame->mFrameInputs)
	{
		std::vector<game::StatusChange>& rStatusChanges = rFrameInput.statusChanges;
		for (auto itStatusChange = rStatusChanges.begin(); itStatusChange != rStatusChanges.end(); ++itStatusChange)
		{
			auto itInsertion = std::upper_bound(rStatusChanges.begin(), itStatusChange, *itStatusChange, [](const game::StatusChange& rLeft, const game::StatusChange& rRight)
			{
				return rLeft.eType < rRight.eType;
			});
			std::rotate(itInsertion, itStatusChange, std::next(itStatusChange));
		}
	}
}

void ServerBroadcaster::BuildTickPublication(int64_t iTick, engine::ServerSessionRuntime& rRuntime)
{
	const std::unordered_map<engine::GridCoord, std::vector<game::StatusChange>>& rTransfers = game::gpServerSession->mpTransferManager->mTransfers;
	const std::unordered_map<engine::GridCoord, game::FrameInput>& rFrameInputs = game::gpGame->mFrameInputs;

	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	bool bReplaying = game::gpGame->mbReplaying;
	auto ForEachPublicationCoord = [&](const auto& rCallback)
	{
		for (const engine::GridCoord& rCoord : game::gpGame->mActiveCoordinates)
		{
			rCallback(rCoord);
		}
		if (!bReplaying)
		{
			return;
		}

		for (const auto& [rCoord, rFrameInput] : rFrameInputs)
		{
			if (!rFrameInput.statusChanges.empty() && !std::ranges::contains(game::gpGame->mActiveCoordinates, rCoord))
			{
				rCallback(rCoord);
			}
		}
		for ([[maybe_unused]] const auto& [rCoord, rStatusChanges] : rTransfers)
		{
			auto itFrameInput = rFrameInputs.find(rCoord);
			bool bHasStatusChanges = itFrameInput != rFrameInputs.end() && !itFrameInput->second.statusChanges.empty();
			if (!std::ranges::contains(game::gpGame->mActiveCoordinates, rCoord) && !bHasStatusChanges)
			{
				rCallback(rCoord);
			}
		}
	};

	int64_t iPublicationCoordCount = 0;
	int64_t iStatusChangeCount = 0;
	ForEachPublicationCoord([&](const engine::GridCoord& rCoord)
	{
		++iPublicationCoordCount;
		if (auto it = rFrameInputs.find(rCoord); it != rFrameInputs.end())
		{
			iStatusChangeCount += std::ssize(it->second.statusChanges);
		}
		if (auto it = rTransfers.find(rCoord); it != rTransfers.end())
		{
			iStatusChangeCount += std::ssize(it->second);
		}
	});

	auto gridUpdatesAllocation = rWorkbuffer.PushBuffer<std::pair<engine::GridCoord, engine::GridUpdateData>*>(iPublicationCoordCount * static_cast<int64_t>(sizeof(std::pair<engine::GridCoord, engine::GridUpdateData>)));
	auto statusChangesAllocation = rWorkbuffer.PushBuffer<game::StatusChange*>(iStatusChangeCount * static_cast<int64_t>(sizeof(game::StatusChange)));
	std::pair<engine::GridCoord, engine::GridUpdateData>* pGridUpdates = gridUpdatesAllocation.mpData;
	game::StatusChange* pStatusChanges = statusChangesAllocation.mpData;

	int64_t iStatusChangeIndex = 0;
	int64_t iGridUpdateIndex = 0;
	ForEachPublicationCoord([&](const engine::GridCoord& rCoord)
	{
		engine::GridUpdateData updateData {};
		updateData.uiSharedCrc = (*game::gpGame->mCells.at(rCoord).pCurrent).postRender.uiSharedCrc;
		int64_t iRunStart = iStatusChangeIndex;
		if (auto it = rFrameInputs.find(rCoord); it != rFrameInputs.end())
		{
			for (const game::StatusChange& rChange : it->second.statusChanges)
			{
				std::memcpy(pStatusChanges + iStatusChangeIndex++, &rChange, sizeof(game::StatusChange));
			}
		}
		if (auto it = rTransfers.find(rCoord); it != rTransfers.end())
		{
			for (const game::StatusChange& rChange : it->second)
			{
				std::memcpy(pStatusChanges + iStatusChangeIndex++, &rChange, sizeof(game::StatusChange));
			}
		}
		int64_t iRunCount = iStatusChangeIndex - iRunStart;
		if (iRunCount > 0)
		{
			updateData.statusChanges = std::span<const game::StatusChange>(pStatusChanges + iRunStart, static_cast<size_t>(iRunCount));
			LOG(kNetwork, kVerbose, "ServerBroadcaster::BuildTickPublication Coord: ({},{}) Tick: {} StatusChanges: {}", rCoord.iQ, rCoord.iR, iTick, iRunCount);
		}
		pGridUpdates[iGridUpdateIndex++] = {rCoord, updateData};
	});

	rRuntime.PublishTick(iTick, std::span<const std::pair<engine::GridCoord, engine::GridUpdateData>>(pGridUpdates, static_cast<size_t>(iGridUpdateIndex)));

	// Retire this tick's transfer batch after publication, before the next replay playback or transfer harvest builds a new one.
	game::gpServerSession->mpTransferManager->mTransfers.clear();
}

void ServerBroadcaster::ResetState()
{
	game::ResetPendingAgentStatusChanges();
}

} // namespace engine

#endif // BT_SERVER
