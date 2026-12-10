#pragma once

#include "Data/Model.h"

#include "Frame/Collections/Battleships/Battleships.h"
#include "Frame/Collections/Fighters/Fighters.h"
#include "Frame/Collections/Omnis/Omnis.h"
#include "Frame/Collections/Ships/ShipTypes.h"

namespace game
{

inline constexpr int64_t kiShipTypeCount = std::to_underlying(ShipType::kCount);
inline constexpr int64_t kiShipControllerCount = std::to_underlying(ShipController::kCount);

struct ShipHitboxType
{
	// The model chunk each controller's hitbox is built from; each ship Render asserts its scene names the same model.
	std::array<common::crc_t, kiShipControllerCount> models {};
	// The larger packed hull reach and the lower packed hull bottom of the two models: the navigation, terrain contact,
	// and spawn size, and the keel's depth below the origin.
	float fHullReach = 0.0f;
	float fHullBottom = 0.0f;
	float fPusherRadiusScale = 0.0f;
};

// Indexed by ShipType; models by ShipController, matching each type's Render model table.
inline constexpr std::array<ShipHitboxType, kiShipTypeCount> kShipHitboxTypes
{
	ShipHitboxType {.models = {data::kModelsRavenStarConflictV2scenegltfMODELCrc, data::kModelsSpaceshipscenegltfMODELCrc}, .fHullReach = std::max(data::kfModelsRavenStarConflictV2scenegltfMODELHullReach, data::kfModelsSpaceshipscenegltfMODELHullReach), .fHullBottom = std::min(data::kfModelsRavenStarConflictV2scenegltfMODELHullBottom, data::kfModelsSpaceshipscenegltfMODELHullBottom), .fPusherRadiusScale = 1.5f},
	ShipHitboxType {.models = {data::kModelsSpaceGliderGltfscenegltfMODELCrc, data::kModelsSpaceFighterscenegltfMODELCrc}, .fHullReach = std::max(data::kfModelsSpaceGliderGltfscenegltfMODELHullReach, data::kfModelsSpaceFighterscenegltfMODELHullReach), .fHullBottom = std::min(data::kfModelsSpaceGliderGltfscenegltfMODELHullBottom, data::kfModelsSpaceFighterscenegltfMODELHullBottom), .fPusherRadiusScale = 1.5f},
	ShipHitboxType {.models = {data::kModelsBattleshipJesterz86scenegltfMODELCrc, data::kModelsSpaceBattleshipAquamarinescenegltfMODELCrc}, .fHullReach = std::max(data::kfModelsBattleshipJesterz86scenegltfMODELHullReach, data::kfModelsSpaceBattleshipAquamarinescenegltfMODELHullReach), .fHullBottom = std::min(data::kfModelsBattleshipJesterz86scenegltfMODELHullBottom, data::kfModelsSpaceBattleshipAquamarinescenegltfMODELHullBottom), .fPusherRadiusScale = 1.5f},
};

// One controller's shape at gameplay size, facing +X, centered on the ship, with z relative to its height.
struct ShipHitboxShape
{
	engine::CollisionHitbox hitbox {};
	// The row radius: it encloses the hull for a kSphere or kOutline model and the box for a kBox model.
	float fRadius = 0.0f;
	float fPusherRadius = 0.0f;
	// Cached upright water clearance floor for spawn and per-tick height targets.
	float fMinimumOriginZ = 0.0f;
	bool bNavigationObstacle = false;
	// The model's packed hardpoints, borrowed from its eager chunk; only Battleship models hold any.
	std::span<const common::PackedModelHardpoint> missileTubes;
	std::span<const common::PackedModelHardpoint> fighterLaunchBays;
};

// Indexed by ShipType, then ShipController. Written once by InitializeShipHitboxes before the first frame; read-only
// afterwards.
inline std::array<std::array<ShipHitboxShape, kiShipControllerCount>, kiShipTypeCount> gShipHitboxShapes {};
inline float gfLargestShipPusherRadius = 0.0f;

// Builds each ship controller's hitbox shape at gameplay size from its model's baked outline. Runs once at boot, after the
// eager packs load and before the first frame.
void InitializeShipHitboxes();

// Poses the (type, controller) shape at vecPosition, yawed by the horizontal unit vecDirection, writing the setting and,
// as far as it reaches, the box and outline.
void XM_CALLCONV BuildShipHitbox(ShipType eType, ShipController eController, FXMVECTOR vecPosition, FXMVECTOR vecDirection, engine::CollisionHitbox& rHitbox);

// Deterministically samples a model-local horizontal offset (z = 0, w = 0) inside the (type, controller) hitbox.
[[nodiscard]] XMVECTOR SampleShipHitboxOffset(ShipType eType, ShipController eController, common::RandomEngine& rRandomEngine);

// The ship PreCollision body: adds the type's hitbox collision layer, marks dying rows already collided, and writes every
// row's radius and posed hitbox. Returns the layer index.
template <typename INTERPOLATE, typename POST_RENDER>
int64_t AddShipCollisionLayer(const INTERPOLATE& rCurrentInterpolate, const POST_RENDER& rCurrentPostRender, const INTERPOLATE& rPreviousInterpolate, ShipType eType, uint16_t uiCategory, uint16_t uiCollidesWith)
{
	int64_t iLayerIndex = engine::Collision::AddLayer(
	{
		.pVecStartPositions = rPreviousInterpolate.pVecPositions,
		.pVecEndPositions = rCurrentInterpolate.pVecPositions,
		.pVecVelocities = rCurrentPostRender.pVecVelocities,
		.iCount = rCurrentInterpolate.iCount,
		.layerFlags = engine::CollisionLayerFlags::kHitboxes,
		.uiCategory = uiCategory,
		.uiCollidesWith = uiCollidesWith,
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

#if defined(BT_CLIENT)
// Returns the center-directed ray's outline contact in the cell-local frame; an inside start uses the exit surface.
XMVECTOR XM_CALLCONV ShipHullContact(ShipType eType, ShipController eController, FXMVECTOR vecPosition, FXMVECTOR vecDirection, FXMVECTOR vecShooterPosition);

// Draws the row's sphere and, as far as its setting reaches, the box and outline prisms; vecPosition and vecDirection are
// the interpolated pose, local to rBasis's cell.
void XM_CALLCONV DebugRenderShipHitbox(const engine::RenderBasis& rBasis, ShipType eType, ShipController eController, FXMVECTOR vecPosition, FXMVECTOR vecDirection);
#endif

} // namespace game
