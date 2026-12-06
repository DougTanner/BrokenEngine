#pragma once

#include "Frame/Collections/Ships/FleetCoordination.h"
#include "Frame/Collections/Ships/ShipHitboxes.h"

namespace engine
{

struct CellStaticData;

} // namespace engine

namespace game
{

// Steering and terrain avoidance are game-owned because they control turn rates and flight characteristics.
// Terrain queries and tracing are engine-owned.
struct AiSteeringResult
{
	XMVECTOR vecAiDirection {};
};

AiSteeringResult XM_CALLCONV ComputeAiSteering(const engine::CellStaticData& rStaticData, FXMVECTOR vecPosition, FXMVECTOR vecCurrentDirection, FXMVECTOR vecCellCenter, float fDeltaTime, bool bAlternateContour);

float XM_CALLCONV ComputeTerrainAvoidance(const engine::CellStaticData& rStaticData, FXMVECTOR vecPosition, FXMVECTOR vecDirection, float fCurrentDeltaRotation);

// Each ship type navigates the graphs of one clearance tier; a fleet Battleship escorted by Fighters routes on the
// escort tier.
inline constexpr int64_t kiNavigationClearanceTierCount = 3;
static_assert(kiNavigationClearanceTierCount >= 2);

// Indexed by ShipType. Fighters and Omnis share tier 0 because their hull reaches nearly match.
inline constexpr std::array<int64_t, kiShipTypeCount> kShipTypeClearanceTiers {0, 0, 1};
inline constexpr int64_t kiEscortClearanceTier = 2;

constexpr int64_t ShipTypeClearanceTier(ShipType eType)
{
	return kShipTypeClearanceTiers.at(std::to_underlying(eType));
}

// The tier navigation and spawning size a ship by: the escort tier for a Battleship escorted by Fighters, else its type's.
constexpr int64_t ShipNavigationTier(ShipType eType, bool bEscortingFighters)
{
	return bEscortingFighters ? kiEscortClearanceTier : ShipTypeClearanceTier(eType);
}

// The ship radius tier iTier covers: the largest hull reach of the types mapped to it, or for the escort tier the escort
// circle's outer edge, kfEscortDistance plus the Fighter hull reach.
constexpr float ClearanceTierRadius(int64_t iTier)
{
	if (iTier == kiEscortClearanceTier)
	{
		return kfEscortDistance + kShipHitboxTypes[std::to_underlying(ShipType::kFighter)].fHullReach;
	}
	float fRadius = 0.0f;
	for (int64_t i = 0; i < kiShipTypeCount; ++i)
	{
		if (kShipTypeClearanceTiers.at(static_cast<size_t>(i)) == iTier)
		{
			fRadius = std::max(fRadius, kShipHitboxTypes.at(static_cast<size_t>(i)).fHullReach);
		}
	}
	return fRadius;
}

// The deepest hull bottom of the ships tier iTier serves: the types mapped to it, or for the escort tier the Battleship
// it routes and the Fighters forming its radius.
constexpr float ClearanceTierHullBottom(int64_t iTier)
{
	if (iTier == kiEscortClearanceTier)
	{
		return std::min(kShipHitboxTypes[std::to_underlying(ShipType::kBattleship)].fHullBottom, kShipHitboxTypes[std::to_underlying(ShipType::kFighter)].fHullBottom);
	}
	float fHullBottom = 0.0f;
	for (int64_t i = 0; i < kiShipTypeCount; ++i)
	{
		if (kShipTypeClearanceTiers.at(static_cast<size_t>(i)) == iTier)
		{
			fHullBottom = std::min(fHullBottom, kShipHitboxTypes.at(static_cast<size_t>(i)).fHullBottom);
		}
	}
	return fHullBottom;
}

// Engine startup bakes each of the tier's graphs with this clearance. Tier 1 and escort clearances exceed
// engine::kfCellLandMarginMeters, an accepted limit: within that clearance of a cell edge, a neighbour-cell island lying
// more than the margin past the edge inflates no polygon into the cell and is absent from its elevation grid, so a
// Battleship hull there can overlap it.
constexpr float NavigationClearanceMeters(int64_t iTier)
{
	return ClearanceTierRadius(iTier) + kfPushMargin;
}

// One navigation graph per clearance tier; entry i describes CellStaticData::navigationData index i. Each tier traces
// its contour at the base flight height less its deepest hull, at or below the keel of every ship it serves. Debug
// colors blend yellow at tier 0 to cyan at the last tier so overlapping tiers stay distinguishable.
inline constexpr std::array<engine::NavigationGraphSpec, kiNavigationClearanceTierCount> kNavigationGraphSpecs = []
{
	std::array<engine::NavigationGraphSpec, kiNavigationClearanceTierCount> navigationGraphSpecs {};
	for (int64_t iTier = 0; iTier < kiNavigationClearanceTierCount; ++iTier)
	{
		float fTierBlend = static_cast<float>(iTier) / static_cast<float>(kiNavigationClearanceTierCount - 1);
		navigationGraphSpecs.at(static_cast<size_t>(iTier)) = engine::NavigationGraphSpec
		{
			.fThresholdElevation = kfBaseHeightMeters + ClearanceTierHullBottom(iTier),
			.fClearanceMeters = NavigationClearanceMeters(iTier),
			.fDebugDrawZ = kfBaseHeightMeters,
			.f4DebugColor = {1.0f - fTierBlend, 1.0f, fTierBlend, 1.0f},
		};
	}
	return navigationGraphSpecs;
}();

} // namespace game
