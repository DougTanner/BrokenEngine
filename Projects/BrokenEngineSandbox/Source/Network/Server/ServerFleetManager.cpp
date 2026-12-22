#include "Pch.h"

#if defined(BT_SERVER)

#include "Network/Server/ServerFleetManager.h"

#include "Frame/IslandChainPlacement.h"
#include "Frame/NavQuery.h"

#include "Frame/Collections/Ships/ShipBehaviours.h"
#include "Frame/Collections/Ships/ShipHitboxes.h"
#include "Frame/Collections/Ships/ShipQueries.h"
#include "Frame/HealthDamage.h"
#include "Frame/TerrainUtils.h"
#include "Network/Server/FleetRows.h"
#include "Network/Server/ServerFleetSerialization.h"
#include "Game.h"

namespace game
{

// kiTickRate ticks; exact in float, so the countdown expires on a tick boundary.
constexpr std::chrono::duration<float> kRespawnDelay = 1s;

// The fleet spawn search walks square rings of this pitch around the origin cell's center.
constexpr float kfFleetSpawnSearchStepMeters = 10.0f;

// Every spawning Omni or Battleship is treated as the largest case, a Battleship escorted by Fighters, so one list serves
// both. A candidate lies inside the hexagon inset by the largest ship pusher radius (so a spawn there passes
// IsInsideCell) and more than that escort tier's radius outside every footprint rectangle of the origin's generated
// islands. Ring k holds the lattice points k steps out, walked south to north and each row west to east; the rings stop
// at the first one lying wholly past the circumradius.
static std::vector<XMFLOAT2> ComputeFleetSpawnCandidates()
{
	static constexpr float kfIslandClearance = ClearanceTierRadius(ShipNavigationTier(ShipType::kBattleship, true));

	std::vector<engine::IslandPlacement> placements;
	engine::GenerateIslandChain(engine::kOriginCoordinate, placements);

	std::vector<XMFLOAT2> candidates;
	for (int64_t k = 0; static_cast<float>(k) * kfFleetSpawnSearchStepMeters <= engine::kfCellHalfWidth; ++k)
	{
		for (int64_t j = -k; j <= k; ++j)
		{
			// The ring's south and north rows run whole; every row between holds only the ring's two end points.
			int64_t iStep = (std::abs(j) == k) ? 1 : 2 * k;
			for (int64_t i = -k; i <= k; i += iStep)
			{
				XMFLOAT2A f2Candidate(static_cast<float>(i) * kfFleetSpawnSearchStepMeters, static_cast<float>(j) * kfFleetSpawnSearchStepMeters);
				if (!common::IsInsideHex(XMLoadFloat2A(&f2Candidate), engine::kCellDirections, gfLargestShipPusherRadius))
				{
					continue;
				}
				bool bClearOfIslands = std::ranges::all_of(placements, [&](const engine::IslandPlacement& rPlacement)
				{
					// Negated rotation maps cell-local positions into the island's frame, as the elevation splat does.
					const engine::IslandTemplate& rTemplate = engine::gpIslandTerrain->mIslands.at(rPlacement.islandCrc);
					common::SinCos rotation = common::DeterministicSinCos(-rPlacement.fRotation);
					float fDeltaX = f2Candidate.x - rPlacement.f2WorldPosition.x;
					float fDeltaY = f2Candidate.y - rPlacement.f2WorldPosition.y;
					float fLocalX = fDeltaX * rotation.fCos - fDeltaY * rotation.fSin;
					float fLocalY = fDeltaX * rotation.fSin + fDeltaY * rotation.fCos;
					return std::abs(fLocalX) > 0.5f * rTemplate.fQuadFootprintX + kfIslandClearance || std::abs(fLocalY) > 0.5f * rTemplate.fQuadFootprintY + kfIslandClearance;
				});
				if (bClearOfIslands)
				{
					candidates.push_back(f2Candidate);
				}
			}
		}
	}
	return candidates;
}

// The first candidate whose horizontal distance from every ship row of the origin's committed frame and from every
// point an earlier spawn of this TickRespawnTimers pass took exceeds the largest ship pusher radius; none when every
// candidate is crowded. A pusher acts only on rows within its own radius, so that leaves the new ship outside every
// pusher, and every row outside the new ship's pusher, at its spawn. A pure function of its inputs, so replay playback,
// which reruns the fleet step, reaches the recording's spawn-or-wait decision.
static std::optional<XMFLOAT2> FindFleetSpawnPoint(const std::vector<XMFLOAT2>& rCandidates, const Frame& rOriginFrame, std::span<const XMFLOAT2> takenSpawnPoints)
{
	for (const XMFLOAT2& rCandidate : rCandidates)
	{
		XMVECTOR vecCandidate = XMLoadFloat2(&rCandidate);
		auto IsClear = [&](FXMVECTOR vecOther)
		{
			return XMVectorGetX(XMVector2LengthSq(XMVectorSubtract(vecCandidate, vecOther))) > gfLargestShipPusherRadius * gfLargestShipPusherRadius;
		};
		bool bClear = std::ranges::all_of(takenSpawnPoints, [&](const XMFLOAT2& rTakenSpawnPoint)
		{
			return IsClear(XMLoadFloat2(&rTakenSpawnPoint));
		});
		// Every row counts, whatever its controller, plane, or lifecycle: horizontal clearance from every row also clears
		// each pusher's 3D range.
		ForEachShipType(rOriginFrame, [&]([[maybe_unused]] ShipType eType, const auto& rInterpolate, [[maybe_unused]] const auto& rPostRender)
		{
			for (int64_t i = 0; i < rInterpolate.iCount && bClear; ++i)
			{
				bClear = IsClear(rInterpolate.pVecPositions[i]);
			}
		});
		if (bClear)
		{
			return rCandidate;
		}
	}
	return std::nullopt;
}

ServerFleetManager::ServerFleetManager()
: mFleetSpawnCandidates(ComputeFleetSpawnCandidates())
{
	mRandomEngine.TimeSeed();

	// The list depends only on the build's generator and island pack, so an empty one fails every server start.
	ASSERT(!mFleetSpawnCandidates.empty());
	LOG(kNetwork, kInfo, "ServerFleetManager fleet spawn candidates Count: {} First: ({},{})", std::ssize(mFleetSpawnCandidates), common::Wb(mFleetSpawnCandidates.front().x, 1), common::Wb(mFleetSpawnCandidates.front().y, 1));
}

FleetMemberLocation ServerFleetManager::FindFleetMember(const engine::ClientGuid& rClientGuid, engine::GlobalId globalId)
{
	auto it = mFleets.find(rClientGuid);
	if (it == mFleets.end())
	{
		return {};
	}
	for (Fleet& rFleet : it->second)
	{
		auto memberIt = std::ranges::find(rFleet.members, globalId, &FleetMember::globalId);
		if (memberIt != rFleet.members.end())
		{
			return {.pFleet = &rFleet, .pMember = &*memberIt};
		}
	}
	return {};
}

// Every member is born dead with an expired countdown, so TickRespawnTimers queues its first spawn. The first member of an
// empty squadron resets the squadron's settings to its type's default, so an emptied squadron's settings do not carry over.
FleetMember& ServerFleetManager::AddFleetMember(const engine::ClientGuid& rClientGuid, Fleet& rFleet, ShipType eType, uint8_t uiSquadron)
{
	if (CountFleetSquadronMembers(rFleet, eType, uiSquadron) == 0)
	{
		rFleet.pSquadronOrders[std::to_underlying(eType)][uiSquadron] = kpDefaultSquadronOrders[std::to_underlying(eType)];
	}
	engine::GlobalId memberGlobalId {.iValue = gpGame->miNextGlobalId++};
	FleetMember& rMember = rFleet.members.emplace_back(FleetMember {.globalId = memberGlobalId, .eType = eType, .flags = FleetMemberFlags_t {FleetMemberFlags::kIsDead}, .uiSquadron = uiSquadron, .coordinate = engine::kOriginCoordinate});
	LOG(kNetwork, kDebug, "ServerFleetManager::AddFleetMember Guid: ({},{}) FleetGuid: ({},{}) Type: {} Squadron: {} Member: {}", rClientGuid.uiHigh, rClientGuid.uiLow, rFleet.guid.uiHigh, rFleet.guid.uiLow, ShipTypeName(eType), uiSquadron, memberGlobalId.iValue);
	return rMember;
}

// The fleet's Battleship is its first member and its flagship.
void ServerFleetManager::CreateFleet(const engine::ClientGuid& rClientGuid)
{
	Fleet& rNewFleet = mFleets.try_emplace(rClientGuid).first->second.emplace_back();
	rNewFleet.guid.uiHigh = common::RandomNext(mRandomEngine);
	rNewFleet.guid.uiLow = common::RandomNext(mRandomEngine);
	engine::GlobalId battleshipGlobalId = AddFleetMember(rClientGuid, rNewFleet, ShipType::kBattleship, 0).globalId;
	rNewFleet.flagshipGlobalId = battleshipGlobalId;
	rNewFleet.wantedCoordinate = engine::kOriginCoordinate;
	rNewFleet.cellChangeTimerSeconds = std::chrono::duration<float>(common::Random(rNewFleet.navigationDelaySeconds.count(), mRandomEngine));
	LOG(kNetwork, kDebug, "ServerFleetManager::CreateFleet Guid: ({},{}) FleetCount: {} FleetGuid: ({},{}) Battleship: {}", rClientGuid.uiHigh, rClientGuid.uiLow, std::ssize(mFleets.at(rClientGuid)), rNewFleet.guid.uiHigh, rNewFleet.guid.uiLow, battleshipGlobalId.iValue);
}

void ServerFleetManager::ProcessCreateFleetRequests()
{
	// Heap: mFleets map and fleet-list grow on create
	ScopedSuppressAllocationTracking suppress;

	for (const PendingCreateFleetRequest& rRequest : mPendingCreateFleetRequests)
	{
		const engine::ClientConnection* pClient = engine::gpServer->FindClient(rRequest.iClientId);
		engine::ClientGuid guid = pClient->clientGuid;
		auto it = mFleets.find(guid);
		// The cap bounds per-client fleet storage against request spam.
		if (it != mFleets.end() && std::ssize(it->second) >= kiMaximumFleetsPerClient)
		{
			LOG(kNetwork, kWarning, "ServerFleetManager::ProcessCreateFleetRequests Client: {} at fleet cap {}, ignoring create", rRequest.iClientId, kiMaximumFleetsPerClient);
			continue;
		}
		CreateFleet(guid);
	}

	// Drain on process: AfterNetworkPoll runs twice per update, and a retained request would create a
	// second fleet on the tick-boundary poll.
	mPendingCreateFleetRequests.clear();
}

void ServerFleetManager::ProcessSpawnIntoFleetRequests()
{
	// Heap: fleet member list grows on spawn-into
	ScopedSuppressAllocationTracking suppress;

	for (const PendingSpawnIntoFleetRequest& rRequest : mPendingSpawnIntoFleetRequests)
	{
		const engine::ClientConnection* pClient = engine::gpServer->FindClient(rRequest.iClientId);
		engine::ClientGuid guid = pClient->clientGuid;
		auto it = mFleets.find(guid);
		if (it == mFleets.end())
		{
			continue;
		}

		auto fleetIt = std::ranges::find(it->second, rRequest.fleetGuid, &Fleet::guid);
		if (fleetIt == it->second.end())
		{
			continue;
		}

		Fleet& rFleet = *fleetIt;
		uint8_t uiSquadron = FindOpenFleetSquadron(rFleet, rRequest.eType);
		if (uiSquadron == kuiNoOpenFleetSquadron)
		{
			LOG(kNetwork, kWarning, "ServerFleetManager::ProcessSpawnIntoFleetRequests Client: {} FleetGuid: ({},{}) Type: {} no open squadron, ignoring spawn", rRequest.iClientId, rRequest.fleetGuid.uiHigh, rRequest.fleetGuid.uiLow, ShipTypeName(rRequest.eType));
			continue;
		}

		AddFleetMember(guid, rFleet, rRequest.eType, uiSquadron);
	}

	mPendingSpawnIntoFleetRequests.clear();
}

void ServerFleetManager::ProcessDestroyFleetMemberRequests()
{
	// Heap: cell FrameInput statusChanges grow for accepted requests.
	ScopedSuppressAllocationTracking suppress;

	for (const PendingDestroyFleetMemberRequest& rRequest : mPendingDestroyFleetMemberRequests)
	{
		const engine::ClientConnection* pClient = engine::gpServer->FindClient(rRequest.iClientId);
		FleetMemberLocation location = FindFleetMember(pClient->clientGuid, rRequest.globalId);
		if (location.pMember == nullptr)
		{
			continue;
		}

		if (location.pMember->eType == ShipType::kBattleship)
		{
			continue;
		}
		QueueDestroyShip(*location.pMember);
		location.pFleet->members.erase(location.pFleet->members.begin() + (location.pMember - location.pFleet->members.data()));
	}
	mPendingDestroyFleetMemberRequests.clear();
}

// The named Fighter or Omni member's squadron slot takes the request's settings, and each live member row of the squadron
// gets them through its cell's frame input.
void ServerFleetManager::ProcessSquadronOrdersRequests()
{
	// Heap: cell FrameInput statusChanges grow for accepted requests.
	ScopedSuppressAllocationTracking suppress;

	for (const PendingSquadronOrdersRequest& rRequest : mPendingSquadronOrdersRequests)
	{
		const engine::ClientConnection* pClient = engine::gpServer->FindClient(rRequest.iClientId);
		FleetMemberLocation location = FindFleetMember(pClient->clientGuid, rRequest.globalId);
		if (location.pMember == nullptr)
		{
			continue;
		}
		ShipType eType = location.pMember->eType;
		uint8_t uiSquadron = location.pMember->uiSquadron;
		ShipOrders_t& rSlot = location.pFleet->pSquadronOrders[std::to_underlying(eType)][uiSquadron];
		// A setting of another type, or no change, is ignored; a Battleship's allowed bits are empty.
		if (rRequest.orders.Mask(kpSquadronOrderBits[std::to_underlying(eType)]) != std::to_underlying(rRequest.orders.meFlags))
		{
			continue;
		}

		if (rRequest.orders == rSlot)
		{
			continue;
		}
		rSlot = rRequest.orders;
		QueueUpdateSquadronOrders(*location.pFleet, eType, uiSquadron);
	}
	mPendingSquadronOrdersRequests.clear();
}

// The fleet step runs ahead of this tick's dispatch, so a cell just loaded or activated has not built its navigation data.
// It builds here, on the main thread with no tick running: the answer reaches the fleet checksum, and playback can hold an
// unbuilt cell where the recording had a built one.
static bool FlagshipReachesEdge(const Frame& rFlagshipFrame, ShipLocator flagship, const engine::CellStaticData& rStaticData, int64_t iDirection)
{
	rStaticData.BuildNavigationDataIfUnbuilt();

	XMVECTOR vecPosition = ShipPosition(rFlagshipFrame.interpolate, flagship);
	return engine::NavQueryEdgeReachable(vecPosition, iDirection, NavigationTierData(rStaticData, ShipTypeClearanceTier(flagship.eType)));
}

// Directions are collected in index order so a draw index maps to one direction; the origin is never a candidate.
template <typename TKEEP>
static int64_t ReachableNeighbourDirections(const Frame& rFlagshipFrame, ShipLocator flagship, engine::GridCoord coordinate, int64_t (&rpiDirections)[common::kiHexDirectionCount], const TKEEP& rKeep)
{
	int64_t iCount = 0;
	for (int64_t i = 0; i < common::kiHexDirectionCount; ++i)
	{
		const common::HexDirection& rDirection = engine::kCellDirections.pEntries[i];
		engine::GridCoord neighbour {};
		if (engine::TryAddGridCoordinate(coordinate, rDirection.iDeltaQ, rDirection.iDeltaR, neighbour)
		 && !(neighbour == engine::kOriginCoordinate) && rKeep(neighbour)
		 && FlagshipReachesEdge(rFlagshipFrame, flagship, gpGame->mCells.at(coordinate).staticData, i))
		{
			rpiDirections[iCount++] = i;
		}
	}
	return iCount;
}

// Owners walk in GUID order because each fleet's direction draw consumes the one fleet RNG, and replay playback must
// draw in the recording's order.
void ServerFleetManager::TickFleetTimers()
{
	// Heap: FrameInput statusChanges vectors of the cells holding the fleet's live members grow when a flagship picks a new direction
	ScopedSuppressAllocationTracking suppress;

	common::ScopedWorkbufferArena ownersArena = common::gpThreadLocal->mWorkbuffer.Push();
	for (const engine::ClientGuid& rGuid : SortedGuidKeys(mFleets, ownersArena))
	{
		for (Fleet& rFleet : mFleets.at(rGuid))
		{
			const FleetMember& rFlagship = *std::ranges::find(rFleet.members, rFleet.flagshipGlobalId, &FleetMember::globalId);
			if (rFlagship.flags & FleetMemberFlags::kIsDead)
			{
				continue;
			}

			// Drain cellChangeTimerSeconds only while the flagship is at wantedCoordinate, so the cycle is transit plus
			// navigationDelaySeconds of idle time. Drain there even in cross-cell mode; an expired timer fires when that mode
			// ends instead of freezing. The fleet step runs once per tick, so each pass drains one tick.
			if (!(rFlagship.coordinate == rFleet.wantedCoordinate))
			{
				continue;
			}
			rFleet.cellChangeTimerSeconds -= std::chrono::duration<float>(engine::kfDeltaTime);

			if (rFleet.cellChangeTimerSeconds.count() > 0.0f)
			{
				continue;
			}
			const Frame& rFlagshipFrame = *gpGame->mCells.at(rFlagship.coordinate).pCurrent;
			std::optional<ShipLocator> optionalFlagship = FindShipByGlobalId(rFlagshipFrame, rFlagship.globalId);
			ASSERT(optionalFlagship.has_value());
			ShipLocator flagship = *optionalFlagship;
			int64_t iFlagshipNavigationDirection = VisitShip(rFlagshipFrame, flagship, []([[maybe_unused]] const auto& rInterpolate, const auto& rPostRender, int64_t iRow)
			{
				return GetNavigationDirection(rPostRender.pFlags[iRow]);
			});

			if (iFlagshipNavigationDirection >= 0 && iFlagshipNavigationDirection < common::kiHexDirectionCount)
			{
				continue;
			}

			// Every pick is an edge neighbour of the flagship's cell and no candidate is the origin, so no pick moves the
			// flagship into it.
			engine::GridCoord coordinate = rFlagship.coordinate;
			FleetBehaviour ePickBehaviour = rFleet.eBehaviour;
			int64_t piDirections[common::kiHexDirectionCount] {};
			int64_t iCount = 0;
			if (rFleet.eBehaviour == FleetBehaviour::kExplore)
			{
				int64_t iDistance = engine::GridDistance(engine::kOriginCoordinate, coordinate);
				iCount = ReachableNeighbourDirections(rFlagshipFrame, flagship, coordinate, piDirections, [iDistance](engine::GridCoord neighbour)
				{
					return engine::GridDistance(engine::kOriginCoordinate, neighbour) > iDistance;
				});
				if (iCount == 0)
				{
					ePickBehaviour = FleetBehaviour::kRandomWalk;
				}
			}
			else if (rFleet.eBehaviour == FleetBehaviour::kStayInCell)
			{
				if (coordinate == rFleet.holdCoordinate)
				{
					rFleet.cellChangeTimerSeconds = rFleet.navigationDelaySeconds;
					continue;
				}
				// Where the origin is the only strictly closer neighbour, each equal-distance neighbour has a strictly closer
				// one that is not the origin, so the equal-distance step carries the flagship around the origin.
				engine::GridCoord holdCoordinate = rFleet.holdCoordinate;
				int64_t iDistance = engine::GridDistance(holdCoordinate, coordinate);
				iCount = ReachableNeighbourDirections(rFlagshipFrame, flagship, coordinate, piDirections, [holdCoordinate, iDistance](engine::GridCoord neighbour)
				{
					return engine::GridDistance(holdCoordinate, neighbour) < iDistance;
				});
				if (iCount == 0)
				{
					iCount = ReachableNeighbourDirections(rFlagshipFrame, flagship, coordinate, piDirections, [holdCoordinate, iDistance](engine::GridCoord neighbour)
					{
						return engine::GridDistance(holdCoordinate, neighbour) == iDistance;
					});
				}
			}

			// The random walk draws over every direction but the origin's, so away from the origin it draws over all six in
			// order, and the refusal below tests the drawn direction. An Explore or Stay in Cell candidate already passed
			// both refusal tests.
			if (ePickBehaviour == FleetBehaviour::kRandomWalk)
			{
				for (int64_t i = 0; i < common::kiHexDirectionCount; ++i)
				{
					const common::HexDirection& rDirection = engine::kCellDirections.pEntries[i];
					engine::GridCoord neighbour {};
					if (engine::TryAddGridCoordinate(coordinate, rDirection.iDeltaQ, rDirection.iDeltaR, neighbour) && neighbour == engine::kOriginCoordinate)
					{
						continue;
					}
					piDirections[iCount++] = i;
				}
			}
			int64_t iDirection = iCount > 0 ? piDirections[common::Random(iCount - 1, mRandomEngine)] : -1;

			engine::GridCoord destination {};
			if (iDirection < 0
			 || !engine::TryAddGridCoordinate(coordinate, engine::kCellDirections.pEntries[iDirection].iDeltaQ, engine::kCellDirections.pEntries[iDirection].iDeltaR, destination)
			 || !FlagshipReachesEdge(rFlagshipFrame, flagship, gpGame->mCells.at(coordinate).staticData, iDirection)) [[unlikely]]
			{
				// A flagship at a numeric coordinate edge has no neighbour that way, rather than wrapping to the far side of
				// the grid, and one with no reachable open stretch of that edge is sealed from it, so this move never happens;
				// a Stay in Cell flagship with no candidate has no move at all. wantedCoordinate already equals the flagship
				// coord, so resetting the timer alone spends a full navigationDelaySeconds before the next draw instead of
				// redrawing a direction every tick.
				rFleet.cellChangeTimerSeconds = rFleet.navigationDelaySeconds;
				LOG(kNetwork, kDebug, "ServerFleetManager::TickFleetTimers refused move FleetGuid: ({},{}) Coord: ({},{}) Direction: {}", rFleet.guid.uiHigh, rFleet.guid.uiLow, rFlagship.coordinate.iQ, rFlagship.coordinate.iR, iDirection);
				continue;
			}
			rFleet.wantedCoordinate = destination;
			rFleet.uiPendingFleetWantedCoordinateTicks = static_cast<uint8_t>(kiTickRate);
			rFleet.cellChangeTimerSeconds = rFleet.navigationDelaySeconds;
			QueueUpdateFleet(rFleet);
			LOG(kNetwork, kDebug, "ServerFleetManager::TickFleetTimers Guid: ({},{}) FleetGuid: ({},{}) Behaviour: {} Direction: {} WantedCoord: ({},{})", rGuid.uiHigh, rGuid.uiLow, rFleet.guid.uiHigh, rFleet.guid.uiLow, kpcFleetBehaviourNames[std::to_underlying(ePickBehaviour)], iDirection, destination.iQ, destination.iR);
		}
	}
}

std::optional<engine::GridCoord> ServerFleetManager::SpawnFleetMember(const engine::ClientGuid& rClientGuid, const Fleet& rFleet, const FleetMember& rMember, int64_t& riNextFighterLaunchBay, common::ScopedWorkbufferArena& rTakenSpawnPoints)
{
	auto QueueSpawnPointSpawn = [&](auto spawnInfo) -> std::optional<engine::GridCoord>
	{
		std::optional<XMFLOAT2> optionalSpawnPoint = FindFleetSpawnPoint(mFleetSpawnCandidates, *gpGame->mCells.at(engine::kOriginCoordinate).pCurrent, rTakenSpawnPoints.mBuffer.Span<XMFLOAT2>());
		if (!optionalSpawnPoint)
		{
			// The member stays dead, so the next tick's respawn pass searches again.
			if (!mbFleetSpawnBlocked)
			{
				LOG(kNetwork, kWarning, "ServerFleetManager::SpawnFleetMember no clear fleet spawn point in the origin cell, retrying each tick Type: {} Guid: ({},{}) GlobalId: {}", ShipTypeName(rMember.eType), rClientGuid.uiHigh, rClientGuid.uiLow, rMember.globalId.iValue);
				mbFleetSpawnBlocked = true;
			}
			return std::nullopt;
		}
		mbFleetSpawnBlocked = false;
		rTakenSpawnPoints.mBuffer.PushBack(*optionalSpawnPoint);
		spawnInfo.vecPosition = XMVectorSet(optionalSpawnPoint->x, optionalSpawnPoint->y, kfBaseHeightMeters, 1.0f);
		spawnInfo.vecDirection = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
		spawnInfo.arrivalGracePeriod = kArrivalGracePeriod;
		QueueFleetSpawn(rClientGuid, rFleet, rMember, engine::kOriginCoordinate, spawnInfo);
		return engine::kOriginCoordinate;
	};
	switch (rMember.eType)
	{
		case ShipType::kFighter:
		{
			engine::GridCoord flagshipCoordinate = std::ranges::find(rFleet.members, rFleet.flagshipGlobalId, &FleetMember::globalId)->coordinate;
			if (!gpGame->mCells.contains(flagshipCoordinate))
			{
				return std::nullopt;
			}
			// A cell just loaded or transferred into has no elevation grid until it ticks, so build its terrain here: the bay
			// terrain admission reaches the fleet checksum, and playback can hold an unbuilt cell where the recording had a
			// built one. No tick runs during the fleet step, so this build cannot race RunFrameTick.
			gpGame->mCells.at(flagshipCoordinate).staticData.BuildNavigationDataIfUnbuilt();
			const Frame& rBattleshipFrame = *gpGame->mCells.at(flagshipCoordinate).pCurrent;
			std::optional<ShipLocator> optionalBattleship = FindShipByGlobalId(rBattleshipFrame, rFleet.flagshipGlobalId);
			if (!optionalBattleship)
			{
				return std::nullopt;
			}

			const BattleshipsInterpolate& rBattleshipsInterpolate = *rBattleshipFrame.interpolate.pBattleships;
			int64_t iBattleshipRow = optionalBattleship->iRow;
			std::span<const common::PackedModelHardpoint> bays = gShipHitboxShapes[std::to_underlying(ShipType::kBattleship)][std::to_underlying(rBattleshipFrame.postRender.pBattleships->pController[iBattleshipRow])].fighterLaunchBays;

			XMVECTOR vecBattleshipDirection = rBattleshipsInterpolate.pVecDirections[iBattleshipRow];
			XMVECTOR vecBattleshipPosition = rBattleshipsInterpolate.pVecPositions[iBattleshipRow];
			float fCos = XMVectorGetX(vecBattleshipDirection);
			float fSin = XMVectorGetY(vecBattleshipDirection);
			while (riNextFighterLaunchBay < std::ssize(bays))
			{
				const common::PackedModelHardpoint& rBay = bays[static_cast<size_t>(riNextFighterLaunchBay++)];
				XMVECTOR vecLaunchPosition = XMVectorSetZ(RotateByHeading(vecBattleshipDirection, XMLoadFloat3(&rBay.f3Position), vecBattleshipPosition), XMVectorGetZ(vecBattleshipPosition));
				// QueueSpawn asserts the spawn position is inside the cell.
				if (!engine::IsInsideCell(vecLaunchPosition))
				{
					continue;
				}
				XMVECTOR vecAlignedDirection = XMVector2Normalize(XMVectorSetZ(XMLoadFloat3(&rBay.f3Direction), 0.0f));
				XMVECTOR vecLaunchDirection = common::TransformDirection(vecAlignedDirection, XMMATRIX(fCos, fSin, 0.0f, 0.0f, -fSin, fCos, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f));
				// Terrain admission uses the Fighter's own avoidance at its authored launch heading.
				if (ComputeTerrainAvoidance(gpGame->mCells.at(flagshipCoordinate).staticData, vecLaunchPosition, vecLaunchDirection, 0.0f) != 0.0f)
				{
					continue;
				}
				FightersPostRender::SpawnInfo spawnInfo
				{
					.vecPosition = vecLaunchPosition,
					.vecDirection = vecLaunchDirection,
					.vecVelocity = rBattleshipFrame.postRender.pBattleships->pVecVelocities[iBattleshipRow],
				};
				QueueFleetSpawn(rClientGuid, rFleet, rMember, flagshipCoordinate, spawnInfo);
				return flagshipCoordinate;
			}
			return std::nullopt;
		}
		case ShipType::kOmni:       return QueueSpawnPointSpawn(OmnisPostRender::SpawnInfo {});
		case ShipType::kBattleship: return QueueSpawnPointSpawn(BattleshipsPostRender::SpawnInfo {});
		case ShipType::kCount:      break;
	}
	ASSERT(false);
	std::unreachable();
}

// The queue order — owners in GUID order, fleets and members in list order — is the order this tick's spawns join its
// post-tick batch, which the simulation and the CRC depend on. Playback queues none, but its rerun must walk the same
// order: the spawn search is greedy over the points this pass took, so the order decides which members stay dead.
void ServerFleetManager::TickRespawnTimers()
{
	// Heap: transfer-manager spawn-queue push_back
	ScopedSuppressAllocationTracking suppress;

	common::ScopedWorkbufferArena ownersArena = common::gpThreadLocal->mWorkbuffer.Push();
	std::span<const engine::ClientGuid> owners = SortedGuidKeys(mFleets, ownersArena);
	// The spawns queued earlier in this pass are not yet rows of the origin's frame, so each fleet spawn search also
	// keeps clear of the points they took. Opened after the owner keys, so it is the top frame for every PushBack.
	common::ScopedWorkbufferArena takenSpawnPoints = common::gpThreadLocal->mWorkbuffer.Push();
	for (const engine::ClientGuid& rGuid : owners)
	{
		for (Fleet& rFleet : mFleets.at(rGuid))
		{
			int64_t iNextFighterLaunchBay = 0;
			bool bFighterLaunchReady = rFleet.iNextFighterLaunchTick <= gpGame->miTickCounter;
			bool bAnyFighterLaunched = false;
			for (FleetMember& rMember : rFleet.members)
			{
				if (!(rMember.flags & FleetMemberFlags::kIsDead))
				{
					continue;
				}

				rMember.respawnTimerSeconds -= std::chrono::duration<float>(engine::kfDeltaTime);
				if (rMember.respawnTimerSeconds.count() > 0.0f)
				{
					continue;
				}

				if (rMember.eType == ShipType::kFighter && !bFighterLaunchReady)
				{
					continue;
				}

				std::optional<engine::GridCoord> optionalSpawnCoordinate = SpawnFleetMember(rGuid, rFleet, rMember, iNextFighterLaunchBay, takenSpawnPoints);
				if (optionalSpawnCoordinate)
				{
					rMember.flags.Set(FleetMemberFlags::kIsDead, false);
					rMember.coordinate = *optionalSpawnCoordinate;
					if (rMember.eType == ShipType::kFighter)
					{
						bAnyFighterLaunched = true;
					}
				}
				LOG(kNetwork, kVerbose, "ServerFleetManager::TickRespawnTimers Guid: ({},{}) FleetGuid: ({},{}) Member: {}", rGuid.uiHigh, rGuid.uiLow, rFleet.guid.uiHigh, rFleet.guid.uiLow, rMember.globalId.iValue);
			}
			if (bAnyFighterLaunched)
			{
				rFleet.iNextFighterLaunchTick = gpGame->miTickCounter + static_cast<int64_t>(kfShipSpawnInterval * kiTickRate);
			}
		}
	}
}

// A connected owner with no fleet still gets its empty fleet sync.
void ServerFleetManager::SendChangedFleetSyncs()
{
	for (auto& [rClientGuid, rOwner] : mGuidToClientId)
	{
		if (rOwner.iClientId == 0)
		{
			continue;
		}

		auto it = mFleets.find(rClientGuid);
		if (it != mFleets.end())
		{
			::game::SendFleetSync(rOwner.iClientId, it->second, rOwner.uiLastFleetSyncCrc);
		}
		else
		{
			::game::SendFleetSync(rOwner.iClientId, {}, rOwner.uiLastFleetSyncCrc);
		}
	}
}

void ServerFleetManager::ClearPendingRequests()
{
	mPendingCreateFleetRequests.clear();
	mPendingSpawnIntoFleetRequests.clear();
	mPendingDestroyFleetMemberRequests.clear();
	mPendingSquadronOrdersRequests.clear();
}

void ServerFleetManager::OnOwnedEntityTransferred(const engine::ClientGuid& rGuid, engine::GlobalId globalId, engine::GridCoord destination)
{
	FleetMemberLocation location = FindFleetMember(rGuid, globalId);
	if (location.pMember != nullptr)
	{
		location.pMember->coordinate = destination;
	}
}

void ServerFleetManager::OnClientConnected(int64_t iClientId, const engine::ClientGuid& rClientGuid)
{
	// Heap: insert_or_assign connected-client mapping; the first fleet's creation
	ScopedSuppressAllocationTracking suppress;

	// A fresh entry clears the stored CRC, so the next SendChangedFleetSyncs sends this client its fleet sync.
	mGuidToClientId.insert_or_assign(rClientGuid, ConnectedOwner {.iClientId = iClientId});
	auto fleetIt = mFleets.find(rClientGuid);
	// Playback takes every fleet from the recording. Once playback ends, the load reset's ServerClientManager::ResetState
	// hands a client still without a fleet back to NewClients, which then makes its first fleet.
	if (!gpGame->mbReplaying && (fleetIt == mFleets.end() || fleetIt->second.empty()))
	{
		CreateFleet(rClientGuid);
	}
}

void ServerFleetManager::OnClientDisconnected(int64_t iClientId, const engine::ClientGuid& rClientGuid)
{
	// Mark as disconnected — fleet data stays in mFleets
	auto it = mGuidToClientId.find(rClientGuid);
	if (it != mGuidToClientId.end())
	{
		it->second.iClientId = 0;
	}

	// The Process*FleetRequests loops rely on this purge: every request they see names a live client.
	auto IsFromClient = [iClientId](const auto& rRequest)
	{
		return rRequest.iClientId == iClientId;
	};
	std::erase_if(mPendingCreateFleetRequests, IsFromClient);
	std::erase_if(mPendingSpawnIntoFleetRequests, IsFromClient);
	std::erase_if(mPendingDestroyFleetMemberRequests, IsFromClient);
	std::erase_if(mPendingSquadronOrdersRequests, IsFromClient);
}

void ServerFleetManager::OnResetForLoad(int64_t iClientId, const engine::ClientGuid& rClientGuid)
{
	// Heap: insert_or_assign connected-client mapping
	ScopedSuppressAllocationTracking suppress;

	// A fresh entry clears the stored CRC: the client cleared its fleets at the load notification, so the next
	// SendChangedFleetSyncs must send.
	mGuidToClientId.insert_or_assign(rClientGuid, ConnectedOwner {.iClientId = iClientId});
}

// Connected and offline owners take the same rule, and the result does not depend on the mCells walk order. Dead
// members queue at the next tick's fleet step. The load may move the tick counter backward, so each fleet's next Fighter
// launch may come at once. After a playback adoption, the start replay fleet record replaces this result on the first
// dispatched tick.
void ServerFleetManager::RebuildFleetMembersForLoad()
{
	for ([[maybe_unused]] auto& [rGuid, rFleets] : mFleets)
	{
		for (Fleet& rFleet : rFleets)
		{
			rFleet.iNextFighterLaunchTick = 0;
			for (FleetMember& rMember : rFleet.members)
			{
				rMember.flags.Set(FleetMemberFlags::kIsDead);
				rMember.respawnTimerSeconds = std::chrono::duration<float>::zero();
			}
		}
	}

	for (const auto& [rCoordinate, rCell] : gpGame->mCells)
	{
		for (const engine::RegistryOwnershipLayer& rLayer : Frame::OwnershipLayers(*rCell.pCurrent))
		{
			for (int64_t i = 0; i < rLayer.iCount; ++i)
			{
				FleetMemberLocation location = FindFleetMember(rLayer.pClientGuids[i], rLayer.pGlobalIds[i]);
				if (location.pMember != nullptr)
				{
					location.pMember->flags.Set(FleetMemberFlags::kIsDead, false);
					location.pMember->coordinate = rCoordinate;
				}
			}
		}
	}
}

// A live member's cell stays active while it holds the member's row, so a missing cell means the row is gone.
void ServerFleetManager::DetectFleetMemberDeaths()
{
	for ([[maybe_unused]] auto& [rGuid, rFleets] : mFleets)
	{
		for (Fleet& rFleet : rFleets)
		{
			for (FleetMember& rMember : rFleet.members)
			{
				if (rMember.flags & FleetMemberFlags::kIsDead)
				{
					continue;
				}

				if (gpGame->mCells.contains(rMember.coordinate) && FindShipByGlobalId(*gpGame->mCells.at(rMember.coordinate).pCurrent, rMember.globalId))
				{
					continue;
				}

				rMember.flags.Set(FleetMemberFlags::kIsDead);
				// A Fighter's countdown is zero, so it queues for relaunch from its Battleship at the next tick's fleet step.
				rMember.respawnTimerSeconds = rMember.eType == ShipType::kFighter ? std::chrono::duration<float>::zero() : kRespawnDelay;
			}
		}
	}
}

// Runs between ticks on the main thread, like CreateFleet's fleet RNG draws: the next tick's fleet checksum differs, so
// replay recording captures this change, the fleet RNG state included, and playback, which refuses the request, adopts it.
void ServerFleetManager::UpdateFleetNavigation(const engine::ClientGuid& rGuid, const FleetGuid& rFleetGuid, std::chrono::duration<float> navigationDelaySeconds, FleetBehaviour eBehaviour, engine::GridCoord holdCoordinate)
{
	auto fleetIt = mFleets.find(rGuid);
	if (fleetIt == mFleets.end())
	{
		return;
	}

	auto it = std::ranges::find(fleetIt->second, rFleetGuid, &Fleet::guid);
	if (it == fleetIt->second.end())
	{
		return;
	}

	Fleet& rFleet = *it;
	rFleet.navigationDelaySeconds = navigationDelaySeconds;

	// Entering Stay in Cell holds the flagship's own cell, so the request's hold is ignored there. Fleet navigation
	// never moves a flagship into the origin, so one at the origin holds a random neighbour of it instead.
	if (eBehaviour == FleetBehaviour::kStayInCell && rFleet.eBehaviour != FleetBehaviour::kStayInCell)
	{
		holdCoordinate = std::ranges::find(rFleet.members, rFleet.flagshipGlobalId, &FleetMember::globalId)->coordinate;
		if (holdCoordinate == engine::kOriginCoordinate)
		{
			const common::HexDirection& rDirection = engine::kCellDirections.pEntries[common::Random(common::kiHexDirectionCount - 1, mRandomEngine)];
			holdCoordinate = engine::GridCoord {.iQ = rDirection.iDeltaQ, .iR = rDirection.iDeltaR};
		}
	}

	// A behaviour or hold change makes the fleet pick at once instead of after its delay.
	if (eBehaviour != rFleet.eBehaviour || !(holdCoordinate == rFleet.holdCoordinate))
	{
		rFleet.cellChangeTimerSeconds = std::chrono::duration<float>::zero();
	}
	rFleet.eBehaviour = eBehaviour;
	rFleet.holdCoordinate = holdCoordinate;
	LOG(kNetwork, kDebug, "ServerFleetManager::UpdateFleetNavigation Guid: ({},{}) FleetGuid: ({},{}) Delay: {} Behaviour: {} Hold: ({},{})", rGuid.uiHigh, rGuid.uiLow, rFleetGuid.uiHigh, rFleetGuid.uiLow, common::Wb(navigationDelaySeconds.count(), 3), kpcFleetBehaviourNames[std::to_underlying(eBehaviour)], holdCoordinate.iQ, holdCoordinate.iR);
}

void ServerFleetManager::ResetState()
{
	// mRandomEngine intentionally not re-seeded: constructor TimeSeeds once; ReadFleetData restores from save for replay determinism.
	mFleets.clear();
	mGuidToClientId.clear();
}

} // namespace game

#endif // BT_SERVER
