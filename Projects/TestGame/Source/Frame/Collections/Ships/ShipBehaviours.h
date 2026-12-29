#pragma once

#include "Frame/Collections/Pushers/Pushers.h"
#include "Frame/Collections/CollectionId.h"
#include "Frame/Alignments.h"
#include "Frame/FrameUtils.h"
#include "Frame/GridCoord.h"
#include "Frame/TimeStep.h"

#include "Frame/Collections/Ships/ShipTypes.h"
#include "Frame/HealthDamage.h"

namespace engine
{

struct CellStaticData;
struct NavData;
struct NavRectangle;

} // namespace engine

namespace game
{

struct Frame;
struct FrameInterpolate;

// The upright model's minimum origin or the base flight height, whichever is higher.
[[nodiscard]] float EffectiveShipFlightHeight(ShipType eType, ShipController eController);
// Tier iClearanceTier's navigation graph, or the empty graph in a client cell whose static data has not arrived.
[[nodiscard]] const engine::NavData& NavigationTierData(const engine::CellStaticData& rStaticData, int64_t iClearanceTier);
// Moves fHeight toward fTargetHeight by at most fStep, landing exactly on it within one step.
[[nodiscard]] float StepHeightTowards(float fHeight, float fTargetHeight, float fStep);

// Raises vecPosition to terrain plus the base flight clearance, without changing XY/W.
[[nodiscard]] XMVECTOR XM_CALLCONV RaiseAboveTerrain(const engine::CellStaticData& rStaticData, FXMVECTOR vecPosition);

// vecBase's XY plus vecOffset's XY rotated by the horizontal unit vecHeadingDirection, whose (x, y) is the yaw's
// (cos, sin); Z is zero and W is one.
[[nodiscard]] XMVECTOR XM_CALLCONV RotateByHeading(FXMVECTOR vecHeadingDirection, FXMVECTOR vecOffset, FXMVECTOR vecBase);

void CountdownPendingOrders(int64_t& riPendingFleetWantedCoordinateTicks);

// One rectangle per row of the cell's previous frame with a pusher and a navigation-obstacle model, in ForEachShipType
// order, sized for one asking ship type or clearance and held in the thread's workbuffer for one Update.
class NavRectangleBoard
{
public:

	struct BoardRectangle;

	NavRectangleBoard(const Frame& rPreviousFrame, ShipType eSelfType);
	NavRectangleBoard(const Frame& rPreviousFrame, float fClearance);

	// In board order, the rectangles within their reach of vecPosition and holding neither point, which also leaves out
	// the asker's own. The span is valid until the next Select.
	[[nodiscard]] std::span<const engine::NavRectangle> XM_CALLCONV Select(FXMVECTOR vecPosition, FXMVECTOR vecDestination);

	int64_t miRectangleCount = 0;
	common::ScopedWorkbufferAllocation<BoardRectangle*> mRectangles;
	common::ScopedWorkbufferAllocation<engine::NavRectangle*> mPicked;
};

// One inflated horizontal blocker box per previous-frame live navigation-obstacle ship, in ForEachShipType order,
// sized for Fighter vertical clearance and held in the thread's workbuffer for one Update.
class NavigationBlockerBoard
{
public:

	struct Blocker
	{
		ShipLocator locator {};
		XMFLOAT2 pf2Box[4] {};
		XMFLOAT2 f2Velocity {};
		float fTopZ = 0.0f;
	};

	NavigationBlockerBoard(const Frame& rPreviousFrame, const engine::CellStaticData& rStaticData, float fDeltaTime);

	int64_t miBlockerCount = 0;
	common::ScopedWorkbufferAllocation<Blocker*> mBlockers;
};

// The next waypoint toward vecDestination uses tier iClearanceTier's navigation graph and applies crossing penalties for
// the rectangles rNavRectangleBoard selects.
[[nodiscard]] XMVECTOR XM_CALLCONV NextRouteWaypoint(const engine::CellStaticData& rStaticData, int64_t iClearanceTier, FXMVECTOR vecPosition, FXMVECTOR vecDestination, NavRectangleBoard& rNavRectangleBoard);

// The next route waypoint, as NextRouteWaypoint gives it, toward the neighbouring cell center most nearly away from
// vecThreat as seen from vecPosition. Recomputed from the current positions on every call; nothing is stored.
[[nodiscard]] XMVECTOR XM_CALLCONV FleeRouteWaypoint(const engine::CellStaticData& rStaticData, int64_t iClearanceTier, FXMVECTOR vecPosition, FXMVECTOR vecThreat, NavRectangleBoard& rNavRectangleBoard);

// Random-spawn steering destination: the next route waypoint toward the nearest island center when returning or with
// no enemy, else the nearest enemy. Updates the kReturnToIslandCenter hysteresis from the raw distance to that island
// center; rbHasDestination is false in an island-free cell with no enemy.
[[nodiscard]] XMVECTOR XM_CALLCONV ComputeReturnDestination(const engine::CellStaticData& rStaticData, int64_t iClearanceTier, FXMVECTOR vecPosition, bool bEnemyFound, FXMVECTOR vecNearestEnemy, NavRectangleBoard& rNavRectangleBoard, ShipFlags_t& rFlags, bool& rbHasDestination);

// The horizontal AI bearing is inside the inclusive +/-45-degree forward cone.
[[nodiscard]] bool XM_CALLCONV IsWithinHeadingCone(FXMVECTOR vecDirection, FXMVECTOR vecAiDirection);

// Aims rVecAiDirection along vecOffset flattened to x/y. An offset with zero x/y length keeps the previous bearing, so
// the AI direction stays a unit vector.
void XM_CALLCONV AimAiDirection(FXMVECTOR vecOffset, XMVECTOR& rVecAiDirection);

// Steps the turn rate from fPreviousDeltaRotation toward fWantedDeltaRotation by at most the turn acceleration, within the max turn rate.
[[nodiscard]] float RampHeadingTurnRate(float fPreviousDeltaRotation, float fWantedDeltaRotation, std::chrono::duration<float> deltaTime, const HeadingMovementConstants& rConstants);
// The Fighter or Battleship terrain avoidance pass over every row, run once after the type's PostRender Update row loop:
// a row that is not dying, past arrival grace, inside the heading cone when fleet-controlled, and not facing a near enemy
// in line of sight ramps its turn rate toward ComputeTerrainAvoidance's.
template <ShipType TYPE>
void AvoidTerrain(Frame& rFrame, const Frame& rPreviousFrame, const engine::CellStaticData& rStaticData);
template <>
void AvoidTerrain<ShipType::kFighter>(Frame& rFrame, const Frame& rPreviousFrame, const engine::CellStaticData& rStaticData);
template <>
void AvoidTerrain<ShipType::kBattleship>(Frame& rFrame, const Frame& rPreviousFrame, const engine::CellStaticData& rStaticData);
[[nodiscard]] float XM_CALLCONV SteerHeading(FXMVECTOR vecDirection, FXMVECTOR vecWantedNormal, const HeadingMovementConstants& rConstants);
[[nodiscard]] XMVECTOR XM_CALLCONV CaptureHeading(FXMVECTOR vecDirection, FXMVECTOR vecWantedNormal, std::chrono::duration<float> deltaTime, const HeadingMovementConstants& rConstants);

void XM_CALLCONV ApplyAcceleratedMovement(int64_t iNavigationDirection, FXMVECTOR vecAiDirection, std::chrono::duration<float> deltaTime, float fAccelerationMultiplier, float fDecayMultiplier, const AcceleratedMovementConstants& rConstants, XMVECTOR& rVecVelocity);
void XM_CALLCONV ApplyHeadingMovement(FXMVECTOR vecDirection, ShipFlags_t flags, bool bAllowAcceleration, std::chrono::duration<float> deltaTime, const HeadingMovementConstants& rConstants, XMVECTOR& rVecVelocity);

// Soft push away from terrain above the band start fPushMargin below fHeight; vecPosition supplies only the XY of the
// terrain sample.
void XM_CALLCONV ApplyTerrainPush(const engine::CellStaticData& rStaticData, FXMVECTOR vecPosition, float fHeight, float fPushMargin, XMVECTOR& rVecVelocity);
// Hard contact of the ship type's hull reach disc against terrain above the keel of rVecPosition, its height plus the
// type's hull bottom: rVecPosition slides along the terrain once. An overlapped start snaps on the ship type's
// clearance-tier graph.
void XM_CALLCONV ResolveTerrainContact(const engine::CellStaticData& rStaticData, ShipLocator self, FXMVECTOR vecPreviousPosition, XMVECTOR& rVecPosition, XMVECTOR& rVecVelocity);
// Hard contact of the ship type's hull reach disc against terrain above the keel of rVecPosition, its height plus the
// type's hull bottom: rVecPosition stops at the terrain and the heading bounces off it. An overlapped start snaps on the
// ship type's clearance-tier graph.
void XM_CALLCONV ApplyTerrainBounce(const engine::CellStaticData& rStaticData, ShipLocator self, FXMVECTOR vecPreviousPosition, XMVECTOR& rVecPosition, FXMVECTOR vecDirection, std::chrono::duration<float> deltaTime, float& rfDeltaRotation, XMVECTOR& rVecVelocity);
// Pusher flags for a ship row: always kTypeDefault, plus kTypeObstacle when its controller model is a navigation obstacle.
[[nodiscard]] engine::PusherFlags_t ShipPusherFlags(ShipType eType, ShipController eController);
// Pass the row's own pusher and current Interpolate height; adds to the caller-initialized rfPositionCorrectionX, applied after terrain resolution.
void XM_CALLCONV ApplyPusherPush(const Frame& rFrame, engine::pusher_t pusher, float fHeight, float fMaximumPushVelocity, XMVECTOR& rVecVelocity, float& rfPositionCorrectionX, engine::PusherFlags_t excludeFlags = engine::PusherFlags::kTypeNone, float fAboveBaseHeightScale = engine::kfPusherAboveBaseHeightScale, float fAboveBaseHeightRampMeters = engine::kfPusherAboveBaseHeightRampMeters);

// No navigation polygon edge on clearance tier iClearanceTier's graph crosses the segment between the two positions,
// each first replaced by the point engine::NavQuerySnapToNavigable returns for it.
[[nodiscard]] bool XM_CALLCONV HasLineOfSight(const engine::CellStaticData& rStaticData, int64_t iClearanceTier, FXMVECTOR vecShooterPosition, FXMVECTOR vecTargetPosition);
// HasLineOfSight, and no model box of a live rFrame Battleship crosses the unsnapped segment. A box holding either
// position does not block, which spares the shooter's and the target's own.
[[nodiscard]] bool XM_CALLCONV HasShipLineOfSight(const Frame& rFrame, const engine::CellStaticData& rStaticData, int64_t iClearanceTier, FXMVECTOR vecShooterPosition, FXMVECTOR vecTargetPosition);

void RegenerateShield(std::chrono::duration<float> deltaTime, std::chrono::duration<float> shieldCooldown, float fMaximumShield, float fRegeneration, float& rfShield);

// Covers the float rounding of a unit vector's components and of its length squared.
inline constexpr float kfShipHeadingUnitTolerance = 4.0f * kfEpsilon;

// A horizontal unit heading, as a harness ship spawn must supply: Z and W exactly 0 and an x/y length squared within
// kfShipHeadingUnitTolerance of 1. NaN and both infinities in any lane fail it.
[[nodiscard]] inline bool XM_CALLCONV IsShipHeadingUnit(FXMVECTOR vecDirection)
{
	float fLengthSquared = XMVectorGetX(XMVector2LengthSq(vecDirection));
	return XMVectorGetZ(vecDirection) == 0.0f && XMVectorGetW(vecDirection) == 0.0f && std::abs(fLengthSquared - 1.0f) <= kfShipHeadingUnitTolerance;
}

// Bounds single-tick live horizontal velocity displacement to half a cell apothem so a transfer stays within the
// 7-cell cluster (self plus six edge neighbors).
inline constexpr float kfMaximumLiveShipHorizontalSpeed = 0.5f * kfCellApothem * static_cast<float>(kiTickRate);
inline constexpr float kfMaximumLiveShipHorizontalSpeedSquared = kfMaximumLiveShipHorizontalSpeed * kfMaximumLiveShipHorizontalSpeed;

// Simulation keeps the arrival grace countdown in [0, kArrivalGracePeriod]. Written as one range test so NaN and both
// infinities fail it too.
[[nodiscard]] constexpr bool IsArrivalGracePeriodInRange(float fTime)
{
	return fTime >= 0.0f && fTime <= kArrivalGracePeriod.count();
}

// Reject a heading or position that no simulation write or ship spawn produces as a corrupt stream.
template <typename INTERPOLATE>
inline void ValidateShipInterpolatePostRead(const INTERPOLATE& rCurrent, int64_t i)
{
	if (!IsShipHeadingValid(rCurrent.pVecDirections[i]))
	{
		throw std::ios_base::failure("ShipInterpolate pVecDirections");
	}
	if (!common::IsValidVector<true>(rCurrent.pVecPositions[i]))
	{
		throw std::ios_base::failure("ShipInterpolate pVecPositions");
	}
}

// Reject shared ship PostRender state that no simulation write produces as a corrupt stream: an unknown controller, a
// client GUID or global ID on a non-fleet row, a fleet row with no global ID, an invalid AI direction, a non-canonical
// or unbounded velocity (keeping squared-speed, terrain-bounce reflection, and single-tick live transfer math valid),
// an island destination that is neither the zero sentinel nor an in-cell position, or an out-of-range arrival grace (a
// huge or +inf value never counts down, so enemies never target the ship).
template <typename POST_RENDER>
inline void ValidateShipPostRenderPostRead(const POST_RENDER& rCurrent, int64_t i)
{
	if (rCurrent.pController[i] >= ShipController::kCount)
	{
		throw std::ios_base::failure("ShipPostRender pController");
	}
	if (rCurrent.pClientGuids[i] != engine::ClientGuid {} && rCurrent.pController[i] != ShipController::kFleet)
	{
		throw std::ios_base::failure("ShipPostRender pClientGuids");
	}
	if ((rCurrent.pGlobalIds[i] != engine::GlobalId {}) != (rCurrent.pController[i] == ShipController::kFleet))
	{
		throw std::ios_base::failure("ShipPostRender pGlobalIds");
	}
	if (!IsShipHeadingValid(rCurrent.pVecAiDirections[i]))
	{
		throw std::ios_base::failure("ShipPostRender pVecAiDirections");
	}
	XMVECTOR vecVelocity = rCurrent.pVecVelocities[i];
	if (!common::IsValidVector<false>(vecVelocity) || !std::isfinite(4.0f * XMVectorGetX(XMVector3LengthSq(vecVelocity))))
	{
		throw std::ios_base::failure("ShipPostRender pVecVelocities");
	}
	if (!(rCurrent.pLifecycleFlags[i] & engine::LifecycleFlags::kDying) && !(XMVectorGetX(XMVector2LengthSq(vecVelocity)) <= kfMaximumLiveShipHorizontalSpeedSquared))
	{
		throw std::ios_base::failure("ShipPostRender pVecVelocities");
	}
	XMVECTOR vecIslandDestination = rCurrent.pVecIslandDestinations[i];
	if (!XMVector4Equal(vecIslandDestination, XMVectorZero()) && (!common::IsValidVector<true>(vecIslandDestination) || !engine::IsInsideCell(vecIslandDestination)))
	{
		throw std::ios_base::failure("ShipPostRender pVecIslandDestinations");
	}
	if (!IsArrivalGracePeriodInRange(rCurrent.pArrivalGracePeriods[i].count()))
	{
		throw std::ios_base::failure("ShipPostRender pArrivalGracePeriods");
	}
}

#if defined(BT_CLIENT)
// One fleet row's navigation waypoint and destination. Positions come from the interpolated frame; rRenderFrame is the
// snapshot it was interpolated from, which supplies the flagship lookup.
void XM_CALLCONV DebugRenderNavigation(const FrameInterpolate& rFrameInterpolate, const Frame& rRenderFrame, FXMVECTOR vecPosition, FXMVECTOR vecDebugWaypoint, FXMVECTOR vecIslandDestination, ShipFlags_t flags, engine::GlobalId flagshipGlobalId, float fRadius);
#endif // BT_CLIENT

} // namespace game
