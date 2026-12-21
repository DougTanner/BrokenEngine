#pragma once

#include "Frame/Collections/CollectionId.h"
#include "Frame/Alignments.h"
#include "Frame/FrameRegistry.h"

#include "Frame/Collections/Ships/ShipTypes.h"

namespace engine
{

struct CellStaticData;

} // namespace engine

namespace game
{

struct Frame;
class NavRectangleBoard;

// Recomputed every tick from the previous frame, never stored.
enum class FleetStance : uint8_t
{
	kEscort,
	kWeaponsFree,
};

// One flagship as its fleet's ships in the same cell see it this tick.
struct FleetView
{
	XMVECTOR vecFlagshipPosition = DirectX::XMVectorZero();
	engine::GlobalId flagshipGlobalId {};
	FleetStance eStance = FleetStance::kEscort;
};

// One view per flagship Battleship row of the cell's previous frame, held in the thread's workbuffer for one Update.
class FleetBoard
{
public:

	explicit FleetBoard(const Frame& rPreviousFrame);

	// A flagship not in the cell yields a default view with a zero flagshipGlobalId.
	[[nodiscard]] FleetView Find(engine::GlobalId flagshipGlobalId) const;

	common::ScopedWorkbufferAllocation<FleetView*> mViews;
	int64_t miViewCount = 0;
};

struct ShipTactic
{
	XMVECTOR vecDestination = DirectX::XMVectorZero();
	// 0: the ship type's own maximum speed; only the Fighter escort tactic sets one.
	float fMaximumSpeed = 0.0f;
	// False: no destination; a fleet ship then runs the shared fleet navigation instead.
	bool bHasDestination = false;
	// True only for an Attack tactic, whose destination is the attacked enemy's position, or its aim point for a Fighter.
	bool bAttacking = false;
	// ChooseFleetTactic's Attack pick, read only by ChooseFighterFleetTactic.
	ShipLocator attackTarget {};
};

// For fleet Fighters and Omnis (eType). Escort flies a Fighter to its own slot around its flagship and gives an Omni no
// destination, so ComputeNavigation patrols it; weapons free, Attack takes over. Attack targets rRegistryTarget
// (FindAttackTarget, picked from the flagship in x/y), routing to its next waypoint on the type's clearance tier's
// graph while hidden from the pick or on that tier. Escort leaves rRegistryTarget untouched; only the outside-the-cell
// branch clears it.
[[nodiscard]] ShipTactic XM_CALLCONV ChooseFleetTactic(ShipType eType, const Frame& rPreviousFrame, const engine::CellStaticData& rStaticData, const FleetView& rView, engine::GlobalId globalId, FXMVECTOR vecPosition, NavRectangleBoard& rNavRectangleBoard, engine::AlignmentIdentifier alignment, engine::registry_id_t& rRegistryTarget);

// ChooseFleetTactic for a fleet Fighter, plus veer-off: with its flagship in the cell and weapons free, a row whose
// orders carry ShipOrders::kSharedTarget first takes ChooseAttackTactic's tactic when it finds one, and otherwise a
// veer-off in progress continues before any target pick; an Attack result heads for the target's ShipAimPoint for
// registryId and starts a veer-off within kfVeerOffStartDistanceSquared of that point in x/y, from a veer-off point
// moved off it toward a side blocked on one side only; every other result clears ShipFlags::kVeerOff.
[[nodiscard]] ShipTactic XM_CALLCONV ChooseFighterFleetTactic(const Frame& rPreviousFrame, const engine::CellStaticData& rStaticData, const FleetView& rView, engine::GlobalId globalId, engine::registry_id_t registryId, FXMVECTOR vecPosition, NavRectangleBoard& rNavRectangleBoard, engine::AlignmentIdentifier alignment, ShipOrders_t orders, ShipFlags_t& rFlags, XMVECTOR& rVecVeerOffPoint, engine::registry_id_t& rRegistryTarget);

// For a Fighter: veer-off until kfVeerOffEndDistanceSquared from the veer-off point, else Attack the kept attack target
// rRegistryTarget (FindAttackTarget from itself in x/y) at its ShipAimPoint for registryId, starting a veer-off as
// ChooseFighterFleetTactic does, or route to its next waypoint on the Fighter clearance tier's graph while hidden on
// that tier or from the pick. kTargetFlagship (the nearest enemy flagship, when the previous frame holds one),
// kSharedTarget (FindSquadronTarget), else kSeekAndDestroy (FindAttackTarget's no-sight pick from itself) impose the
// target even while hidden; the last two store rRegistryTarget even on a veer-off tick. Returns false, leaving rTactic
// unchanged, when not veering off and the previous frame holds no such enemy.
[[nodiscard]] bool XM_CALLCONV ChooseAttackTactic(const Frame& rPreviousFrame, const engine::CellStaticData& rStaticData, FXMVECTOR vecPosition, engine::registry_id_t registryId, NavRectangleBoard& rNavRectangleBoard, engine::AlignmentIdentifier alignment, ShipOrders_t orders, engine::GlobalId flagshipGlobalId, ShipFlags_t& rFlags, XMVECTOR& rVecVeerOffPoint, engine::registry_id_t& rRegistryTarget, ShipTactic& rTactic);

// True when a non-dying Fighter row of rPreviousFrame names flagshipGlobalId as its flagship and its orders lack
// ShipOrders::kSeekAndDestroy: a Patrol Fighter, counted in either stance.
[[nodiscard]] bool HasEscortingFighters(const Frame& rPreviousFrame, engine::GlobalId flagshipGlobalId);

} // namespace game
