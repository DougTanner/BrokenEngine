#pragma once

#include "Frame/Collections/Battleships/Battleships.h"
#include "Frame/Collections/Fighters/Fighters.h"
#include "Frame/Collections/Omnis/Omnis.h"

namespace game
{

template <typename FRAME_PART, typename COLLECTION>
using ShipCollectionReference = std::conditional_t<std::is_const_v<FRAME_PART>, const COLLECTION&, COLLECTION&>;

// Visits (ShipType, Interpolate, PostRender) in the fixed order Fighters, Omnis, Battleships.
template <typename INTERPOLATE_FRAME, typename POST_RENDER_FRAME, typename VISITOR>
void ForEachShipType(INTERPOLATE_FRAME& rInterpolate, POST_RENDER_FRAME& rPostRender, VISITOR&& rVisitor)
{
	rVisitor(ShipType::kFighter, static_cast<ShipCollectionReference<INTERPOLATE_FRAME, FightersInterpolate>>(*rInterpolate.pFighters), static_cast<ShipCollectionReference<POST_RENDER_FRAME, FightersPostRender>>(*rPostRender.pFighters));
	rVisitor(ShipType::kOmni, static_cast<ShipCollectionReference<INTERPOLATE_FRAME, OmnisInterpolate>>(*rInterpolate.pOmnis), static_cast<ShipCollectionReference<POST_RENDER_FRAME, OmnisPostRender>>(*rPostRender.pOmnis));
	rVisitor(ShipType::kBattleship, static_cast<ShipCollectionReference<INTERPOLATE_FRAME, BattleshipsInterpolate>>(*rInterpolate.pBattleships), static_cast<ShipCollectionReference<POST_RENDER_FRAME, BattleshipsPostRender>>(*rPostRender.pBattleships));
}

template <typename FRAME, typename VISITOR>
void ForEachShipType(FRAME& rFrame, VISITOR&& rVisitor)
{
	ForEachShipType(rFrame.interpolate, rFrame.postRender, rVisitor);
}

// Calls rVisitor(Interpolate, PostRender, iRow) for the located row.
template <typename FRAME, typename VISITOR>
decltype(auto) VisitShip(FRAME& rFrame, ShipLocator locator, VISITOR&& rVisitor)
{
	switch (locator.eType)
	{
		case ShipType::kFighter:
			return rVisitor(static_cast<ShipCollectionReference<FRAME, FightersInterpolate>>(*rFrame.interpolate.pFighters), static_cast<ShipCollectionReference<FRAME, FightersPostRender>>(*rFrame.postRender.pFighters), locator.iRow);
		case ShipType::kOmni:
			return rVisitor(static_cast<ShipCollectionReference<FRAME, OmnisInterpolate>>(*rFrame.interpolate.pOmnis), static_cast<ShipCollectionReference<FRAME, OmnisPostRender>>(*rFrame.postRender.pOmnis), locator.iRow);
		case ShipType::kBattleship:
			return rVisitor(static_cast<ShipCollectionReference<FRAME, BattleshipsInterpolate>>(*rFrame.interpolate.pBattleships), static_cast<ShipCollectionReference<FRAME, BattleshipsPostRender>>(*rFrame.postRender.pBattleships), locator.iRow);
		case ShipType::kCount:
			break;
	}
	ASSERT(false);
	std::unreachable();
}

// Calls rVisitor(ShipLocator, registry id, position, velocity) for every row past arrival grace that is not kDying,
// which MarkDestroy also sets, and whose alignment is an enemy of alignment, in ForEachShipType order.
template <typename VISITOR>
void ForEachEnemyShip(const FrameInterpolate& rInterpolate, const FramePostRender& rPostRender, engine::AlignmentIdentifier alignment, VISITOR&& rVisitor)
{
	ForEachShipType(rInterpolate, rPostRender, [&](ShipType eType, const auto& rShipInterpolate, const auto& rShipPostRender)
	{
		for (int64_t i = 0; i < rShipPostRender.iCount; ++i)
		{
			if (rShipPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kDying)
			{
				continue;
			}
			if (rShipPostRender.pArrivalGracePeriods[i] > std::chrono::duration<float>::zero())
			{
				continue;
			}
			if (!rPostRender.alignments.CanCollide(alignment, rShipPostRender.pAlignments[i]))
			{
				continue;
			}
			rVisitor(ShipLocator {.eType = eType, .iRow = i}, rShipInterpolate.pRegistryIds[i], rShipInterpolate.pVecPositions[i], rShipPostRender.pVecVelocities[i]);
		}
	});
}

// Global ID 0 names no ship: every random-spawn row carries it.
[[nodiscard]] std::optional<ShipLocator> FindShipByGlobalId(const Frame& rFrame, engine::GlobalId globalId);

// Returns false when no enemy row qualifies; ties keep the first row in ForEachShipType order.
[[nodiscard]] bool XM_CALLCONV FindNearestEnemyShip(const Frame& rFrame, FXMVECTOR vecFrom, engine::AlignmentIdentifier alignment, XMVECTOR& rVecResult);

enum class AttackTargetFlags : uint8_t
{
	kHorizontal        = 0x01,
	kIgnoreLineOfSight = 0x02,
};
using AttackTargetFlags_t = common::Flags<AttackTargetFlags>;

// The kept attack target rRegistryTarget in line of sight from vecPosition, else the enemy nearest vecPickFrom in line
// of sight, else the kept target hidden, else the nearest enemy hidden, with its position and row. Nearest is x/y with
// kHorizontal, else 3D, ties keeping the first row in ForEachShipType order. Returns false when the previous frame holds
// no enemy, leaving every output unchanged. With kIgnoreLineOfSight it tests no sight: the kept target, else the nearest
// enemy, with rbInLineOfSight false.
[[nodiscard]] bool XM_CALLCONV FindAttackTarget(const Frame& rPreviousFrame, const engine::CellStaticData& rStaticData, FXMVECTOR vecPosition, FXMVECTOR vecPickFrom, AttackTargetFlags_t flags, engine::AlignmentIdentifier alignment, engine::registry_id_t& rRegistryTarget, XMVECTOR& rVecResult, ShipLocator& rLocator, bool& rbInLineOfSight);

// Firing and look targets from previous-frame data, testing only visible enemies (FrameInterpolate::IsVisible) at their
// origins: sets kFireBlaster for an enemy within fBlasterTargetRange with clear line of sight. The look position leads
// the nearest such target, preferring the kept attack target registryTarget when it qualifies, else is the nearest
// visible enemy in line of sight; either way it aims at the target's ShipAimPoint for the Omni's registryId.
void XM_CALLCONV AcquireTarget(const Frame& rPreviousFrame, const engine::CellStaticData& rStaticData, FXMVECTOR vecPosition, engine::AlignmentIdentifier alignment, engine::registry_id_t registryId, engine::registry_id_t registryTarget, float fBlasterSpeed, float fBlasterTargetRange, ShipFlags_t& rFlags, bool& rbLookTargetFound, XMVECTOR& rVecLookPosition);

// The enemy kIsFlagship Battleship row nearest vecFrom, with its registry id, position, and row; returns false, leaving
// every output unchanged, when none qualifies; ties keep the first row.
[[nodiscard]] bool XM_CALLCONV FindNearestEnemyFlagship(const Frame& rFrame, FXMVECTOR vecFrom, engine::AlignmentIdentifier alignment, engine::registry_id_t& rRegistryId, XMVECTOR& rVecResult, ShipLocator& rLocator);

struct ShipUuid
{
	ShipType eType {};
	// 0 when no row carries the global ID.
	int64_t iUuid = 0;
};
[[nodiscard]] ShipUuid ShipUuidByGlobalId(const Frame& rFrame, engine::GlobalId globalId);

[[nodiscard]] XMVECTOR ShipPosition(const FrameInterpolate& rInterpolate, ShipLocator locator);
// The point shooterId aims at on the located row: the row's ShipTargetPoint yawed by its heading at its position and
// height.
[[nodiscard]] XMVECTOR ShipAimPoint(const Frame& rFrame, ShipLocator target, engine::registry_id_t shooterId);
// Armor for Omnis, health otherwise.
[[nodiscard]] float ShipHull(const Frame& rFrame, ShipLocator locator);

// The previous-frame position and heading of the first row, in ForEachShipType order, whose registry id is the nonzero
// registryId and whose arrival grace has run out; returns false, leaving both outputs unchanged, when none matches.
[[nodiscard]] bool FindShipByRegistryId(const Frame& rPreviousFrame, engine::registry_id_t registryId, XMVECTOR& rVecPreviousPosition, XMVECTOR& rVecPreviousDirection);

} // namespace game
