#include "Pch.h"

#if defined(BT_SERVER)

#include "File/GridSave.h"

#include "GameBase.h"

#include "Frame/FrameCollections.h"
#include "Game.h"

namespace engine
{

// Requires fileStream >> *pFrame to have rebuilt every HasIdToIndex collection's idToIndexMap as a sorted bijection
// onto pIds. For uiNextUuid in [1, kuiUuidCounterLimit], signed int64_t ordering matches counter order within any
// uiFrameIdentifier prefix (negative high-bit prefixes included), so the map's endpoints bound every row.
static void ValidateSavedFrameUuids(const game::Frame& rFrame)
{
	uint64_t uiNextUuid = rFrame.postRender.uiNextUuid;
	if (uiNextUuid == 0 || uiNextUuid > kuiUuidCounterLimit)
	{
		throw std::ios_base::failure("Frame uiNextUuid");
	}

	uint64_t uiFramePrefix = static_cast<uint64_t>(rFrame.postRender.uiFrameIdentifier) << 48;
	int64_t iMinimumUuid = static_cast<int64_t>(uiFramePrefix | 1ui64);
	int64_t iEndUuid = static_cast<int64_t>(uiFramePrefix | uiNextUuid);

	auto ValidateCollection = [iMinimumUuid, iEndUuid](const auto& rCollection)
	{
		if constexpr (HasIdToIndex<std::remove_cvref_t<decltype(rCollection)>>)
		{
			if (rCollection.idToIndexMap.empty())
			{
				return;
			}
			if (rCollection.idToIndexMap.begin()->first.uuid.iValue < iMinimumUuid || rCollection.idToIndexMap.rbegin()->first.uuid.iValue >= iEndUuid)
			{
				throw std::ios_base::failure("Frame row uuid");
			}
		}
	};

	std::apply([&](const auto&... rCollections)
	{
		(ValidateCollection(rCollections), ...);
	}, std::tuple_cat(rFrame.interpolate.ServerCollections(), game::GameServerInterpolateCollections(rFrame.interpolate)));
}

bool WriteGridSave(const FileFlags_t& rFlags, const std::filesystem::path& rFilename)
{
	int64_t iFrameCount = static_cast<int64_t>(game::gpGame->mCells.size());
	int64_t iVersion = game::Frame::kiVersion;

	bool bWritten = engine::gpFileManager->WriteFileAtomically(rFlags, rFilename, [&](std::fstream& fileStream)
	{
		engine::WriteVersionHeader<game::Frame>(fileStream);

		common::Write(fileStream, iFrameCount);
		common::Write(fileStream, game::gpGame->miNextGlobalId);

		game::WriteSaveState(fileStream);

		// Sort by coord key for deterministic output
		std::vector<uint64_t> keys;
		keys.reserve(game::gpGame->mCells.size());
		for (const auto& [rCoordinate, rCell] : game::gpGame->mCells)
		{
			keys.push_back(rCoordinate.ToKey());
		}
		std::sort(keys.begin(), keys.end());

		for (uint64_t uiKey : keys)
		{
			engine::GridCoord coordinate = engine::GridCoord::FromKey(uiKey);
			coordinate.Write(fileStream);
			fileStream << *game::gpGame->mCells.at(coordinate).pCurrent;
		}
	});

	LOG(kDefault, kDebug, "WriteGrid {} iVersion: {} iFrameCount: {} Committed: {}", rFilename, iVersion, iFrameCount, bWritten);
	return bWritten;
}

bool ReadGridSave(const std::filesystem::path& rFilename, StagedGridSave& rStagedGrid)
{
	std::fstream fileStream = engine::gpFileManager->OpenFile({FileFlags::kRead}, rFilename);

	int64_t iVersion = 0;
	int64_t iSize = 0;
	if (!engine::ReadAndValidateVersionHeader<game::Frame>(fileStream, iVersion, iSize))
	{
		LOG(kDefault, kError, "ReadGrid {} failed: version {} != {}", rFilename, iVersion, game::Frame::kiVersion);
		return false;
	}

	int64_t iFrameCount = 0;
	common::Read(fileStream, iFrameCount);
	// Trust boundary (save file): a corrupt count/capacity anywhere in the grid / game save state / frame
	// deserialization throws std::ios_base::failure (or .at()/bad_alloc) — abort the load gracefully
	// (return false) so a hand-crafted or truncated save file can't overrun a buffer or crash the server.
	bool bHasLoadedClock = false;
	try
	{
		// Bound the frame count against the stream (each coord frame serializes at least its GridCoord).
		common::ValidateDeserializedCount(iFrameCount, sizeof(engine::GridCoord), fileStream, "ReadGrid frames");
		common::Read(fileStream, rStagedGrid.iNextGlobalId);
		// Trust boundary (save file): miNextGlobalId starts at 1 in a fresh game, and kiMaximumSavedGlobalId leaves
		// half the positive int64_t range free so post-load miNextGlobalId++ spawn allocations cannot overflow signed
		// int64_t.
		static constexpr int64_t kiMaximumSavedGlobalId = std::numeric_limits<int64_t>::max() / 2;
		if (rStagedGrid.iNextGlobalId <= 0 || rStagedGrid.iNextGlobalId > kiMaximumSavedGlobalId)
		{
			throw std::ios_base::failure("iNextGlobalId");
		}

		game::ReadSaveState(fileStream, rStagedGrid.iNextGlobalId, rStagedGrid.saveState);

		for (int64_t i = 0; i < iFrameCount; ++i)
		{
			engine::GridCoord coordinate;
			coordinate.Read(fileStream);
			auto [itCell, bInserted] = rStagedGrid.cells.try_emplace(coordinate);
			if (!bInserted)
			{
				throw std::ios_base::failure("duplicate grid coord");
			}

			engine::Cell& rCell = itCell->second;
			rCell.staticData.coordinate = coordinate;
			GenerateIslandChain(coordinate, rCell.staticData.islands);
			auto pFrame = std::make_unique<game::Frame>();
			fileStream >> *pFrame;
			ValidateSavedFrameUuids(*pFrame);
			rCell.pCurrent = std::move(pFrame);

			int64_t iTick = rCell.pCurrent->interpolate.iTick;
			if (!bHasLoadedClock)
			{
				if (iTick < 0 || iTick > engine::TimeStep::kiMaximumSavedTick)
				{
					throw std::ios_base::failure("invalid frame clock");
				}

				rStagedGrid.iTick = iTick;
				bHasLoadedClock = true;
			}
			else if (iTick != rStagedGrid.iTick)
			{
				throw std::ios_base::failure("inconsistent frame clocks");
			}
		}

		// The origin cell is always active, so a save without it is damaged.
		if (!rStagedGrid.cells.contains(kOriginCoordinate))
		{
			throw std::ios_base::failure("origin grid coord absent from cells");
		}

		game::ValidateSaveState(rStagedGrid.saveState, rStagedGrid.cells, rStagedGrid.iNextGlobalId);
	}
	catch (const std::exception& rException)
	{
		LOG(kDefault, kError, "ReadGrid {} aborted: corrupt data: {}", rFilename, rException.what());
		return false;
	}

	if (!fileStream.good())
	{
		LOG(kDefault, kError, "ReadGrid {} aborted: stream failure after read", rFilename);
		return false;
	}

	LOG(kDefault, kDebug, "ReadGrid {} iVersion: {} iFrameCount: {}", rFilename, iVersion, iFrameCount);
	return true;
}

void AdoptGridSave(StagedGridSave&& rStagedGrid)
{
	game::gpGame->mCells = std::move(rStagedGrid.cells);
	game::AdoptSaveState(std::move(rStagedGrid.saveState));
	game::gpGame->miNextGlobalId = rStagedGrid.iNextGlobalId;
	int64_t iTickCounter = rStagedGrid.iTick;
	ASSERT(iTickCounter >= 0);
	game::gpGame->miTickCounter = iTickCounter;
}

} // namespace engine

#endif // BT_SERVER
