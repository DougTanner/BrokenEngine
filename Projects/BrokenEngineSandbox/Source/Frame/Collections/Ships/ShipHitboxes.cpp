#include "ShipHitboxes.h"

#include "File/PackChunks.h"
#if defined(BT_CLIENT)
#include "Graphics/Debug/DebugRender.h"
#endif

#include "Frame/Collections/Ships/ShipBehaviours.h"

namespace game
{

// Building an engine::CollisionHitbox from a model's baked common::ModelOutline and common::ModelHitShape here, and
// posing it in BuildShipHitbox, is game-agnostic apart from the kShipHitboxTypes table and the missile tube and Fighter
// launch bay spans. The hitboxes and radii feed collision and pushers, so they are CRC-visible.
void InitializeShipHitboxes()
{
	const std::unordered_map<common::crc_t, engine::EagerChunk>& rChunkMap = engine::gpFileManager->mpPackChunks->GetEagerChunkMap();
	for (int64_t i = 0; i < kiShipTypeCount; ++i)
	{
		const ShipHitboxType& rType = kShipHitboxTypes[i];
		for (int64_t j = 0; j < kiShipControllerCount; ++j)
		{
			const engine::EagerChunk& rChunk = rChunkMap.at(rType.models[j]);
			const common::ModelHeader& rModelHeader = rChunk.pHeader->modelHeader;
			// Ship models require uniform authored scale.
			ASSERT(rModelHeader.f3Scale.x == rModelHeader.f3Scale.y && rModelHeader.f3Scale.x == rModelHeader.f3Scale.z);

			int64_t iOutlineOffset = common::ModelHeader::OutlineOffset(rChunk.pHeader->iSize);
			const common::ModelOutline& rOutline = *reinterpret_cast<const common::ModelOutline*>(rChunk.pData + iOutlineOffset);
			ASSERT(rOutline.iHullVertexCount >= 3 && rOutline.iHullVertexCount <= common::kiModelOutlineVertexMaximum);
			std::span<const XMFLOAT2> hullVertices(rOutline.pf2HullVertices, static_cast<size_t>(rOutline.iHullVertexCount));
			auto it = rChunkMap.find(common::HitShapeCrc(rChunk.pHeader->pcPath));
			ASSERT(it != rChunkMap.end());
			const common::ModelHitShape& rHitShape = *reinterpret_cast<const common::ModelHitShape*>(it->second.pData);

			ShipHitboxShape& rShape = gShipHitboxShapes[i][j];
			rShape.fMinimumOriginZ = 1.0f - rOutline.fMinimumZ;
			rShape.bNavigationObstacle = rOutline.uiNavigationObstacle != 0;

			// Every model chunk carries both hardpoint sections after its outline; Battleship models hold the tubes
			// their launches need.
			int64_t iTubesOffset = common::ModelHeader::MissileTubesOffset(rChunk.pHeader->iSize);
			ASSERT(i != std::to_underlying(ShipType::kBattleship) || rModelHeader.uiMissileTubeCount > 0);
			rShape.missileTubes = std::span<const common::PackedModelHardpoint>(reinterpret_cast<const common::PackedModelHardpoint*>(rChunk.pData + iTubesOffset), rModelHeader.uiMissileTubeCount);
			int64_t iBaysOffset = common::ModelHeader::FighterLaunchBaysOffset(rChunk.pHeader->iSize, rModelHeader.uiMissileTubeCount);
			rShape.fighterLaunchBays = std::span<const common::PackedModelHardpoint>(reinterpret_cast<const common::PackedModelHardpoint*>(rChunk.pData + iBaysOffset), rModelHeader.uiFighterLaunchBayCount);
			rShape.targetPoints = std::span<const XMFLOAT2>(rHitShape.pf2TargetPoints, static_cast<size_t>(rType.iTargetPointCount));

			// A zero-count hit shape is a sphere, whose polygon holds the hull; any other count is the outline the hit shape
			// gives.
			bool bSphere = rHitShape.iVertexCount == 0;
			std::span<const XMFLOAT2> shapeVertices = bSphere ? hullVertices : std::span<const XMFLOAT2>(rHitShape.pf2Vertices, static_cast<size_t>(rHitShape.iVertexCount));
			engine::CollisionHitbox& rHitbox = rShape.hitbox;
			rHitbox.eHitboxLevel = bSphere ? common::ModelHitboxLevel::kSphere : common::ModelHitboxLevel::kOutline;
			rHitbox.fMinimumZ = rOutline.fMinimumZ;
			rHitbox.fMaximumZ = rOutline.fMaximumZ;
			rHitbox.iOutlineVertexCount = std::ssize(shapeVertices);
			std::ranges::copy(shapeVertices, rHitbox.pf2OutlineVertices);

			// The box and radius enclose the hull and the hit shape, whose corners can sit past the hull; a sphere's shape
			// polygon is the hull itself.
			XMFLOAT2 f2BoxMinimum {std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
			XMFLOAT2 f2BoxMaximum {std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};
			float fHullLengthSquared = 0.0f;
			for (std::span<const XMFLOAT2> vertices : {hullVertices, shapeVertices})
			{
				for (XMFLOAT2 f2Vertex : vertices)
				{
					f2BoxMinimum.x = std::min(f2BoxMinimum.x, f2Vertex.x);
					f2BoxMinimum.y = std::min(f2BoxMinimum.y, f2Vertex.y);
					f2BoxMaximum.x = std::max(f2BoxMaximum.x, f2Vertex.x);
					f2BoxMaximum.y = std::max(f2BoxMaximum.y, f2Vertex.y);
					fHullLengthSquared = std::max(fHullLengthSquared, f2Vertex.x * f2Vertex.x + f2Vertex.y * f2Vertex.y);
				}
			}

			rHitbox.pf2BoxVertices[0] = {f2BoxMinimum.x, f2BoxMinimum.y};
			rHitbox.pf2BoxVertices[1] = {f2BoxMaximum.x, f2BoxMinimum.y};
			rHitbox.pf2BoxVertices[2] = {f2BoxMaximum.x, f2BoxMaximum.y};
			rHitbox.pf2BoxVertices[3] = {f2BoxMinimum.x, f2BoxMaximum.y};

			float fHeightSquared = std::max(rHitbox.fMinimumZ * rHitbox.fMinimumZ, rHitbox.fMaximumZ * rHitbox.fMaximumZ);
			rShape.fRadius = std::sqrt(fHullLengthSquared + fHeightSquared);
			rShape.fPusherRadius = rShape.fRadius * rType.fPusherRadiusScale;
			gfLargestShipPusherRadius = std::max(gfLargestShipPusherRadius, rShape.fPusherRadius);
		}
	}
}

void XM_CALLCONV BuildShipHitbox(ShipType eType, ShipController eController, FXMVECTOR vecPosition, FXMVECTOR vecDirection, engine::CollisionHitbox& rHitbox)
{
	const engine::CollisionHitbox& rShapeHitbox = gShipHitboxShapes[std::to_underlying(eType)][std::to_underlying(eController)].hitbox;
	rHitbox.eHitboxLevel = rShapeHitbox.eHitboxLevel;
	if (rShapeHitbox.eHitboxLevel == common::ModelHitboxLevel::kSphere)
	{
		return;
	}

	// The heading is a horizontal unit vector, so (x, y) is the yaw's (cos, sin) with no trigonometry.
	XMFLOAT2 f2Position {XMVectorGetX(vecPosition), XMVectorGetY(vecPosition)};
	float fCos = XMVectorGetX(vecDirection);
	float fSin = XMVectorGetY(vecDirection);
	float fHeight = XMVectorGetZ(vecPosition);
	rHitbox.fMinimumZ = fHeight + rShapeHitbox.fMinimumZ;
	rHitbox.fMaximumZ = fHeight + rShapeHitbox.fMaximumZ;
	common::BuildWorldHull(rShapeHitbox.pf2BoxVertices, f2Position, fCos, fSin, rHitbox.pf2BoxVertices);
	rHitbox.iOutlineVertexCount = rShapeHitbox.iOutlineVertexCount;
	common::BuildWorldHull(std::span<const XMFLOAT2>(rShapeHitbox.pf2OutlineVertices, static_cast<size_t>(rShapeHitbox.iOutlineVertexCount)), f2Position, fCos, fSin, rHitbox.pf2OutlineVertices);
}

XMVECTOR SampleShipHitboxOffset(ShipType eType, ShipController eController, common::RandomEngine& rRandomEngine)
{
	std::span<const XMFLOAT2> targetPoints = gShipHitboxShapes[std::to_underlying(eType)][std::to_underlying(eController)].targetPoints;
	XMFLOAT2 f2Point = targetPoints[common::Random(std::ssize(targetPoints) - 1, rRandomEngine)];
	return XMVectorSet(f2Point.x, f2Point.y, 0.0f, 0.0f);
}

XMVECTOR ShipTargetPoint(ShipType eType, ShipController eController, engine::registry_id_t shooterId, engine::registry_id_t targetId)
{
	std::span<const XMFLOAT2> targetPoints = gShipHitboxShapes[std::to_underlying(eType)][std::to_underlying(eController)].targetPoints;
	// Scales the hash's high half: its low k bits depend only on each input byte's low k bits.
	common::crc_t uiHash = common::Crc(std::array {shooterId.uuid.iValue, targetId.uuid.iValue});
	uint64_t uiIndex = ((uiHash >> 32) * static_cast<uint64_t>(targetPoints.size())) >> 32;
	XMFLOAT2 f2Point = targetPoints[static_cast<size_t>(uiIndex)];
	return XMVectorSet(f2Point.x, f2Point.y, 0.0f, 0.0f);
}

#if defined(BT_CLIENT)
XMVECTOR XM_CALLCONV ShipHullContact(ShipType eType, ShipController eController, FXMVECTOR vecPosition, FXMVECTOR vecDirection, FXMVECTOR vecStart, GXMVECTOR vecPoint)
{
	const engine::CollisionHitbox& rHitbox = gShipHitboxShapes[std::to_underlying(eType)][std::to_underlying(eController)].hitbox;
	XMVECTOR vecOffset = XMVectorSubtract(vecStart, vecPosition);
	float fX = XMVectorGetX(vecOffset);
	float fY = XMVectorGetY(vecOffset);
	float fCosine = XMVectorGetX(vecDirection);
	float fSine = XMVectorGetY(vecDirection);
	XMFLOAT3A f3Start {fCosine * fX + fSine * fY, -fSine * fX + fCosine * fY, XMVectorGetZ(vecOffset)};
	XMFLOAT3A f3Delta {XMVectorGetX(vecPoint) - f3Start.x, XMVectorGetY(vecPoint) - f3Start.y, -f3Start.z};
	float fEnter = 0.0f;
	float fExit = std::numeric_limits<float>::max();
	bool bHit = common::ClipSegmentToPrism(f3Start, f3Delta, rHitbox.pf2BoxVertices, rHitbox.fMinimumZ, rHitbox.fMaximumZ, fEnter, fExit);
	ASSERT(bHit);
	std::span<const XMFLOAT2> outlineVertices(rHitbox.pf2OutlineVertices, static_cast<size_t>(rHitbox.iOutlineVertexCount));
	float fContact = fEnter;
	if (!common::PointInPolygon({f3Start.x + fEnter * f3Delta.x, f3Start.y + fEnter * f3Delta.y}, outlineVertices))
	{
		// The first outline crossing after the box entry; a path that leaves the prism through its top or bottom first
		// ends there, at fExit. An outline edge lying on a box face can round to a crossing just below fEnter, so the
		// search starts slightly earlier.
		static constexpr float kfEnterTolerance = 1.0e-5f;
		fContact = std::min(engine::FirstOutlineCrossing(f3Start, f3Delta, outlineVertices, fEnter - kfEnterTolerance, fExit), fExit);
	}
	XMVECTOR vecEnd = XMVectorSetZ(RotateByHeading(vecDirection, vecPoint, vecPosition), XMVectorGetZ(vecPosition));
	return XMVectorSetW(XMVectorMultiplyAdd(XMVectorReplicate(fContact), XMVectorSubtract(vecEnd, vecStart), vecStart), 1.0f);
}

static void DebugRenderPrism(const engine::RenderBasis& rBasis, std::span<const XMFLOAT2> vertices, float fMinimumZ, float fMaximumZ, const XMFLOAT4A& rf4Color)
{
	auto Corner = [&](int64_t i, float fZ)
	{
		XMFLOAT3A f3Corner {};
		XMStoreFloat3A(&f3Corner, engine::Rebase(rBasis, XMVectorSet(vertices[i].x, vertices[i].y, fZ, 1.0f)));
		return f3Corner;
	};

	for (int64_t i = 0; i < std::ssize(vertices); ++i)
	{
		int64_t iNext = (i + 1) % std::ssize(vertices);
		XMFLOAT3A f3Bottom = Corner(i, fMinimumZ);
		XMFLOAT3A f3Top = Corner(i, fMaximumZ);
		engine::DebugRender::Line(f3Bottom, Corner(iNext, fMinimumZ), rf4Color);
		engine::DebugRender::Line(f3Top, Corner(iNext, fMaximumZ), rf4Color);
		engine::DebugRender::Line(f3Bottom, f3Top, rf4Color);
	}
}

void XM_CALLCONV DebugRenderShipHitbox(const engine::RenderBasis& rBasis, ShipType eType, ShipController eController, FXMVECTOR vecPosition, FXMVECTOR vecDirection)
{
	engine::CollisionHitbox hitbox {};
	BuildShipHitbox(eType, eController, vecPosition, vecDirection, hitbox);

	XMFLOAT3A f3Center {};
	XMStoreFloat3A(&f3Center, engine::Rebase(rBasis, vecPosition));
	engine::DebugRender::Sphere(f3Center, gShipHitboxShapes[std::to_underlying(eType)][std::to_underlying(eController)].fRadius, {1.0f, 1.0f, 1.0f, 1.0f});

	if (hitbox.eHitboxLevel == common::ModelHitboxLevel::kOutline)
	{
		DebugRenderPrism(rBasis, hitbox.pf2BoxVertices, hitbox.fMinimumZ, hitbox.fMaximumZ, {1.0f, 1.0f, 0.0f, 1.0f});
		DebugRenderPrism(rBasis, std::span<const XMFLOAT2>(hitbox.pf2OutlineVertices, static_cast<size_t>(hitbox.iOutlineVertexCount)), hitbox.fMinimumZ, hitbox.fMaximumZ, {0.0f, 1.0f, 1.0f, 1.0f});
	}
}
#endif // BT_CLIENT

} // namespace game
