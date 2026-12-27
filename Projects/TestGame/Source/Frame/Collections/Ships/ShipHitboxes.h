#pragma once

#include "Data/Model.h"

#include "Frame/Collections/Battleships/Battleships.h"
#include "Frame/Collections/Fighters/Fighters.h"
#include "Frame/Collections/Omnis/Omnis.h"
#include "Frame/Collections/Ships/ShipTypes.h"
#include "Frame/HealthDamage.h"

namespace game
{

inline constexpr int64_t kiShipTypeCount = std::to_underlying(ShipType::kCount);
inline constexpr int64_t kiShipControllerCount = std::to_underlying(ShipController::kCount);

struct ShipHitboxType
{
	// The model chunk each controller's hitbox is built from; each ship Render asserts its scene names the same model.
	std::array<common::crc_t, kiShipControllerCount> models {};
	// Each model's packed hull reach, and the reach at which the meter lengths of the effects it spawns are authored.
	std::array<float, kiShipControllerCount> hullReaches {};
	std::array<float, kiShipControllerCount> effectHullReaches {};
	// The larger packed hull reach and the lower packed hull bottom of the two models: the navigation, terrain contact,
	// and spawn size, and the keel's depth below the origin.
	float fHullReach = 0.0f;
	float fHullBottom = 0.0f;
	float fPusherRadiusScale = 0.0f;
	// How many of each model's baked target points the type aims at: a prefix, itself an area-weighted sample.
	int64_t iTargetPointCount = 0;
};

// Indexed by ShipType; each per-model array by ShipController, matching kuiModels in each type's Render file.
inline constexpr std::array<ShipHitboxType, kiShipTypeCount> kShipHitboxTypes
{
	ShipHitboxType {.models = {data::kModelsRavenStarConflictV2scenegltfMODELCrc, data::kModelsSpaceshipscenegltfMODELCrc}, .hullReaches = {data::kfModelsRavenStarConflictV2scenegltfMODELHullReach, data::kfModelsSpaceshipscenegltfMODELHullReach}, .effectHullReaches = {3.0543177f, 2.2770033f}, .fHullReach = std::max(data::kfModelsRavenStarConflictV2scenegltfMODELHullReach, data::kfModelsSpaceshipscenegltfMODELHullReach), .fHullBottom = std::min(data::kfModelsRavenStarConflictV2scenegltfMODELHullBottom, data::kfModelsSpaceshipscenegltfMODELHullBottom), .fPusherRadiusScale = 1.5f, .iTargetPointCount = 8},
	ShipHitboxType {.models = {data::kModelsSpaceGliderGltfscenegltfMODELCrc, data::kModelsSpaceFighterscenegltfMODELCrc}, .hullReaches = {data::kfModelsSpaceGliderGltfscenegltfMODELHullReach, data::kfModelsSpaceFighterscenegltfMODELHullReach}, .effectHullReaches = {3.005075f, 3.100899f}, .fHullReach = std::max(data::kfModelsSpaceGliderGltfscenegltfMODELHullReach, data::kfModelsSpaceFighterscenegltfMODELHullReach), .fHullBottom = std::min(data::kfModelsSpaceGliderGltfscenegltfMODELHullBottom, data::kfModelsSpaceFighterscenegltfMODELHullBottom), .fPusherRadiusScale = 1.5f, .iTargetPointCount = 16},
	ShipHitboxType {.models = {data::kModelsBattleshipJesterz86scenegltfMODELCrc, data::kModelsSpaceBattleshipAquamarinescenegltfMODELCrc}, .hullReaches = {data::kfModelsBattleshipJesterz86scenegltfMODELHullReach, data::kfModelsSpaceBattleshipAquamarinescenegltfMODELHullReach}, .effectHullReaches = {17.246458f, 16.02687f}, .fHullReach = std::max(data::kfModelsBattleshipJesterz86scenegltfMODELHullReach, data::kfModelsSpaceBattleshipAquamarinescenegltfMODELHullReach), .fHullBottom = std::min(data::kfModelsBattleshipJesterz86scenegltfMODELHullBottom, data::kfModelsSpaceBattleshipAquamarinescenegltfMODELHullBottom), .fPusherRadiusScale = 1.5f, .iTargetPointCount = 32},
};
static_assert(std::ranges::all_of(kShipHitboxTypes, [](const ShipHitboxType& rType)
{
	return rType.iTargetPointCount >= 1 && rType.iTargetPointCount <= common::kiModelTargetPointMaximum;
}));

// Multiplies every authored length of an effect the (type, controller) model spawns.
constexpr float ShipEffectScale(ShipType eType, ShipController eController)
{
	const ShipHitboxType& rType = kShipHitboxTypes[std::to_underlying(eType)];
	return rType.hullReaches[std::to_underlying(eController)] / rType.effectHullReaches[std::to_underlying(eController)];
}

// One controller's shape at gameplay size, facing +X, centered on the ship, with z relative to its height.
struct ShipHitboxShape
{
	engine::CollisionHitbox hitbox {};
	// The row radius: it encloses the hull and the outline.
	float fRadius = 0.0f;
	float fPusherRadius = 0.0f;
	// Cached upright water clearance floor for spawn and per-tick height targets.
	float fMinimumOriginZ = 0.0f;
	bool bNavigationObstacle = false;
	// The model's packed hardpoints, borrowed from its eager chunk; only Battleship models hold any.
	std::span<const common::PackedModelHardpoint> missileTubes;
	std::span<const common::PackedModelHardpoint> fighterLaunchBays;
	// The type's prefix of the model's baked target points, borrowed from its eager HitShape chunk.
	std::span<const XMFLOAT2> targetPoints;
};

// Indexed by ShipType, then ShipController. Written once by InitializeShipHitboxes before the first frame; read-only
// afterwards.
inline std::array<std::array<ShipHitboxShape, kiShipControllerCount>, kiShipTypeCount> gShipHitboxShapes {};
inline float gfLargestShipPusherRadius = 0.0f;

// Builds each ship controller's hitbox shape at gameplay size from its model's baked hull and hit shape. Runs once at
// boot, after the eager packs load and before the first frame.
void InitializeShipHitboxes();

// Poses the (type, controller) shape at vecPosition, yawed by the horizontal unit vecDirection, writing the setting and,
// as far as it reaches, the box and outline.
void XM_CALLCONV BuildShipHitbox(ShipType eType, ShipController eController, FXMVECTOR vecPosition, FXMVECTOR vecDirection, engine::CollisionHitbox& rHitbox);

// One of the (type, controller) target points, drawn with one rRandomEngine draw, as a model-local horizontal offset
// (z = 0, w = 0).
[[nodiscard]] XMVECTOR SampleShipHitboxOffset(ShipType eType, ShipController eController, common::RandomEngine& rRandomEngine);

// The target point shooterId aims at on targetId's (type, controller) model, a model-local horizontal offset (z = 0,
// w = 0): a pure function of its inputs, so a pair's point holds while both rows keep their registry ids.
[[nodiscard]] XMVECTOR ShipTargetPoint(ShipType eType, ShipController eController, engine::registry_id_t shooterId, engine::registry_id_t targetId);

// The ship PreCollision body: adds the type's hitbox collision layer, marks dying rows already collided, and writes every
// row's radius and posed hitbox. Returns the layer index.
template <typename INTERPOLATE, typename POST_RENDER>
int64_t AddShipCollisionLayer(const INTERPOLATE& rCurrentInterpolate, const POST_RENDER& rCurrentPostRender, const INTERPOLATE& rPreviousInterpolate, ShipType eType)
{
	int64_t iLayerIndex = engine::Collision::AddLayer(
	{
		.pVecStartPositions = rPreviousInterpolate.pVecPositions,
		.pVecEndPositions = rCurrentInterpolate.pVecPositions,
		.pVecVelocities = rCurrentPostRender.pVecVelocities,
		.iCount = rCurrentInterpolate.iCount,
		.layerFlags = engine::CollisionLayerFlags::kHitboxes,
		.uiCategory = CollisionCategory::kuiShip,
		.uiCollidesWith = CollisionCategory::kuiProjectiles,
		.pAlignments = rCurrentPostRender.pAlignments,
	});

	std::span<engine::CollisionFlags_t> flags = engine::Collision::GetLayerFlags(iLayerIndex);
	for (int64_t i = 0; i < rCurrentInterpolate.iCount; ++i)
	{
		flags[static_cast<size_t>(i)] = (rCurrentPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kDying) ? engine::CollisionFlags_t {engine::CollisionFlags::kAlreadyCollided} : engine::CollisionFlags_t {};
	}

	std::span<float> radii = engine::Collision::GetLayerRadii(iLayerIndex);
	std::span<engine::CollisionHitbox> hitboxes = engine::Collision::GetLayerHitboxes(iLayerIndex);
	for (int64_t i = 0; i < rCurrentInterpolate.iCount; ++i)
	{
		radii[static_cast<size_t>(i)] = gShipHitboxShapes[std::to_underlying(eType)][std::to_underlying(rCurrentPostRender.pController[i])].fRadius;
		BuildShipHitbox(eType, rCurrentPostRender.pController[i], rCurrentInterpolate.pVecPositions[i], rCurrentInterpolate.pVecDirections[i], hitboxes[static_cast<size_t>(i)]);
	}
	return iLayerIndex;
}

// The ship AreaDamage body: delivers each row's opposing blast damage as one hit from the closest blast, skipping dying
// and transferring rows. The layer lookup stays inside the row loop because a type without rows adds no layer, which
// leaves its iLayerIndex stale.
template <typename INTERPOLATE, typename POST_RENDER>
void ApplyShipBlastDamage(Frame& rFrame, engine::GridCoord emitterCoordinate, const INTERPOLATE& rCurrentInterpolate, const POST_RENDER& rCurrentPostRender, int64_t iLayerIndex)
{
	for (int64_t i = 0; i < rCurrentInterpolate.iCount; ++i)
	{
		if (rCurrentPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kDying)
		{
			continue;
		}

		if (rCurrentPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kTransfer)
		{
			continue;
		}

		XMVECTOR vecClosestSource {};
		float fDamage = engine::AreaDamage::Get(rCurrentInterpolate.pVecPositions[i], engine::Collision::GetLayerHitboxes(iLayerIndex)[static_cast<size_t>(i)], OpposingBlastCategory(rCurrentPostRender.pAlignments[i], rFrame.postRender.fleetAlignment), vecClosestSource);

		if (fDamage <= 0.0f)
		{
			continue;
		}

		POST_RENDER::ApplyHitDamage(rFrame, emitterCoordinate, i, vecClosestSource, fDamage);
	}
}

#if defined(BT_CLIENT)
// Returns, in the cell-local frame, the outline contact of the ray from vecStart, which lies outside the prism, toward
// the model-local point vecPoint, yawed by vecDirection at vecPosition's height.
XMVECTOR XM_CALLCONV ShipHullContact(ShipType eType, ShipController eController, FXMVECTOR vecPosition, FXMVECTOR vecDirection, FXMVECTOR vecStart, GXMVECTOR vecPoint);

// Draws the row's sphere and, as far as its setting reaches, the box and outline prisms; vecPosition and vecDirection are
// the interpolated pose, local to rBasis's cell.
void XM_CALLCONV DebugRenderShipHitbox(const engine::RenderBasis& rBasis, ShipType eType, ShipController eController, FXMVECTOR vecPosition, FXMVECTOR vecDirection);
#endif

} // namespace game
