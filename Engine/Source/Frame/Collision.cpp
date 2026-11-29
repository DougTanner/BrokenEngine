#include "Collision.h"

#include "Frame/Frame.h"
#include "Profile/ProfileRows.h"

namespace engine
{

// The zone grid spans the cell's bounding rectangle.
constexpr float kfCollisionAreaMinimumX = -kfCellHalfWidth;
constexpr float kfCollisionAreaMinimumY = -kfCellHalfHeight;
constexpr float kfCollisionZoneWidth = 2.0f * kfCellHalfWidth / static_cast<float>(kiCollisionZonesX);
constexpr float kfCollisionZoneHeight = 2.0f * kfCellHalfHeight / static_cast<float>(kiCollisionZonesY);

// Accepted collision result retained after globally sorting candidate events.
struct PendingCollisionResult
{
	int64_t iLayerIndex = 0;
	int64_t iObjectIndex = 0;
	CollisionResult result {};
};

// Candidate event collected across every active layer pair before any collision flags mutate.
struct CollisionCandidate
{
	float fTimeOfImpact = 0.0f;
	int64_t iLayerA = 0;
	int64_t iObjectA = 0;
	int64_t iLayerB = 0;
	int64_t iObjectB = 0;
	XMVECTOR vecContactPoint {};
	XMVECTOR vecPositionA {};
	XMVECTOR vecPositionB {};
};

// Values shared by every object pair generated for one layer pair.
struct CollisionPairContext
{
	const Alignments& rAlignments;
	const CollisionLayer& rLayerA;
	const CollisionLayer& rLayerB;
	int64_t iLayerA = 0;
	int64_t iLayerB = 0;
	bool bSweptPair = false;
};

struct CollisionEventScratch
{
	// Reserved counts live here rather than at the growth sites because the owner is default-constructed
	common::StableVector<CollisionCandidate> candidates = common::StableVector<CollisionCandidate>(64 * kiCollisionCandidatePreallocate);
	common::StableVector<PendingCollisionResult> pendingResults = common::StableVector<PendingCollisionResult>(64 * kiCollisionResultPreallocate);
	int64_t iCandidateCount = 0;
	int64_t iPendingResultCount = 0;
};

static CollisionEventScratch& GetCollisionEventScratch()
{
	// Function-local TLS defers construction until first use; StableVector constructors record reservation sizes without allocating.
	static thread_local CollisionEventScratch sScratch;
	return sScratch;
}

struct ZoneRange
{
	int64_t iStartX = 0;
	int64_t iEndX = 0;
	int64_t iStartY = 0;
	int64_t iEndY = 0;
};

struct ZonePair
{
	// Reserved counts live here rather than at the growth sites because the owner is default-constructed
	common::StableVector<int64_t> indicesB = common::StableVector<int64_t>(4 * kiCollisionZonePreallocate);  // Object indices from layer B
	int64_t iCountB = 0;
};

struct LayerPairZones
{
	int64_t iLayerA = 0;
	int64_t iLayerB = 0;
	ZonePair pZones[kiCollisionZonesY][kiCollisionZonesX];

	LayerPairZones()
	{
		for (ZonePair (&rRow)[kiCollisionZonesX] : pZones)
		{
			for (ZonePair& rZonePair : rRow)
			{
				rZonePair.indicesB.Resize(kiCollisionZonePreallocate);
			}
		}
	}
};

// StableVector construction only records the reserved count, so these reserve no address space and make
// no OS call until their first Resize; growth then commits more of that reservation without moving.
thread_local common::StableVector<LayerPairZones> Collision::sLayerPairZones(64 * kiCollisionLayerPairPreallocate);
thread_local common::StableVector<SegmentHit> Collision::sTerrainHits(kiRowReserveCount);
thread_local common::StableVector<SegmentHit> Collision::sBoundaryHits(kiRowReserveCount);

using enum CollisionFlags;

int64_t Collision::AddLayer(const CollisionLayer& rLayer)
{
	ASSERT(rLayer.pVecVelocities != nullptr);
	if (sLayers.empty())
	{
		// Heap: sized once per thread on first use and never grown; a thread_local constructor runs before the allocator is ready
		ScopedSuppressAllocationTracking suppress;
		sLayers.resize(kiCollisionLayerPreallocate);
	}

	int64_t iLayerIndex = siLayerCount;
	// Growing past the pre-allocation would overrun the fixed spiLayerBaseOffsets array; layer count is
	// compile-time-determined by the registering collections, so overflow is a developer error — fail loud
	if (siLayerCount >= std::ssize(sLayers))
	{
		LOG(kDefault, kError, "Collision: sLayers overflow (count: {}, capacity: {}). Increase kiCollisionLayerPreallocate in Collision.h", siLayerCount, std::ssize(sLayers));
		ASSERT(false);
	}

	// The same base AllocateResultStorage later writes to spiLayerBaseOffsets
	int64_t iBase = 0;
	int64_t iHitboxBase = 0;
	for (int64_t i = 0; i < iLayerIndex; ++i)
	{
		const CollisionLayer& rEarlierLayer = sLayers.at(i);
		iBase += rEarlierLayer.iCount;
		if (rEarlierLayer.layerFlags & CollisionLayerFlags::kHitboxes)
		{
			iHitboxBase += rEarlierLayer.iCount;
		}
	}
	int64_t iEnd = iBase + rLayer.iCount;
	int64_t iRowCount = (sMaximumTimes.Size() == 0) ? std::max(kiCollisionResultSpanPreallocate, iEnd) : iEnd;
	if (iRowCount > sMaximumTimes.Size())
	{
		sMaximumTimes.Resize(iRowCount);
		sFlags.Resize(iRowCount);
		sTerrainHits.Resize(iRowCount);
		sBoundaryHits.Resize(iRowCount);
	}

	for (int64_t i = 0; i < rLayer.iCount; ++i)
	{
		SegmentHit boundaryHit = TracePointToCellExit(rLayer.pVecStartPositions[i], rLayer.pVecEndPositions[i]);
		SegmentHit terrainHit {};
		if (rLayer.pTerrainStaticData != nullptr)
		{
			float fMaximumTerrainTime = boundaryHit.bHit ? boundaryHit.fTime : 1.0f;
			terrainHit = TracePointAgainstTerrain(*rLayer.pTerrainStaticData, rLayer.pVecStartPositions[i], rLayer.pVecEndPositions[i], fMaximumTerrainTime);
		}
		// A cell-exit hit time is finite and below float max, so a terrain-free layer's cutoff is exactly the boundary time.
		float fMaximumTime = std::numeric_limits<float>::max();
		if (terrainHit.bHit)
		{
			fMaximumTime = terrainHit.fTime;
		}
		if (boundaryHit.bHit)
		{
			fMaximumTime = std::min(fMaximumTime, boundaryHit.fTime);
		}
		sTerrainHits[iBase + i] = terrainHit;
		sBoundaryHits[iBase + i] = boundaryHit;
		sMaximumTimes[iBase + i] = fMaximumTime;
	}

	CollisionLayer& rStoredLayer = sLayers.at(iLayerIndex);
	rStoredLayer = rLayer;
	rStoredLayer.pfMaxTimes = sMaximumTimes.Data() + iBase;
	rStoredLayer.pFlags = sFlags.Data() + iBase;
	if (rLayer.layerFlags & CollisionLayerFlags::kHitboxes)
	{
		int64_t iHitboxEnd = iHitboxBase + rLayer.iCount;
		if (iHitboxEnd > sRowRadii.Size())
		{
			sRowRadii.Resize(iHitboxEnd);
			sHitboxes.Resize(iHitboxEnd);
		}
		rStoredLayer.pfRowRadii = sRowRadii.Data() + iHitboxBase;
		rStoredLayer.pHitboxes = sHitboxes.Data() + iHitboxBase;
	}
	++siLayerCount;
	return iLayerIndex;
}

std::span<CollisionFlags_t> Collision::GetLayerFlags(int64_t iLayerIndex)
{
	const CollisionLayer& rLayer = sLayers.at(iLayerIndex);
	return {rLayer.pFlags, static_cast<size_t>(rLayer.iCount)};
}

std::span<float> Collision::GetLayerRadii(int64_t iLayerIndex)
{
	const CollisionLayer& rLayer = sLayers.at(iLayerIndex);
	ASSERT(rLayer.layerFlags & CollisionLayerFlags::kHitboxes);
	return {rLayer.pfRowRadii, static_cast<size_t>(rLayer.iCount)};
}

std::span<CollisionHitbox> Collision::GetLayerHitboxes(int64_t iLayerIndex)
{
	const CollisionLayer& rLayer = sLayers.at(iLayerIndex);
	ASSERT(rLayer.layerFlags & CollisionLayerFlags::kHitboxes);
	return {rLayer.pHitboxes, static_cast<size_t>(rLayer.iCount)};
}

// A hitbox layer's row radius replaces its layer radius.
static float RowRadius(const CollisionLayer& rLayer, int64_t iIndex)
{
	return rLayer.pfRowRadii != nullptr ? rLayer.pfRowRadii[iIndex] : rLayer.fRadius;
}

ZoneRange Collision::CalculateZoneRange(float fMinimumX, float fMaximumX, float fMinimumY, float fMaximumY, float fRadius)
{
	ASSERT(std::isfinite(fMinimumX) && std::isfinite(fMaximumX) && std::isfinite(fMinimumY) && std::isfinite(fMaximumY) && std::isfinite(fRadius));
	return
	{
		.iStartX = common::ClampGridIndex((fMinimumX - fRadius - kfCollisionAreaMinimumX) / kfCollisionZoneWidth, kiCollisionZonesX),
		.iEndX = common::ClampGridIndex((fMaximumX + fRadius - kfCollisionAreaMinimumX) / kfCollisionZoneWidth, kiCollisionZonesX),
		.iStartY = common::ClampGridIndex((fMinimumY - fRadius - kfCollisionAreaMinimumY) / kfCollisionZoneHeight, kiCollisionZonesY),
		.iEndY = common::ClampGridIndex((fMaximumY + fRadius - kfCollisionAreaMinimumY) / kfCollisionZoneHeight, kiCollisionZonesY),
	};
}

ZoneRange Collision::CalculateObjectZoneRange(const CollisionLayer& rLayer, int64_t iIndex, bool bSweptPair)
{
	float fMinimumX = 0.0f, fMaximumX = 0.0f, fMinimumY = 0.0f, fMaximumY = 0.0f;
	if (bSweptPair)
	{
		XMVECTOR vecMinimum = XMVectorMin(rLayer.pVecStartPositions[iIndex], rLayer.pVecEndPositions[iIndex]);
		XMVECTOR vecMaximum = XMVectorMax(rLayer.pVecStartPositions[iIndex], rLayer.pVecEndPositions[iIndex]);
		XMFLOAT4A f4Minimum {};
		XMFLOAT4A f4Maximum {};
		XMStoreFloat4A(&f4Minimum, vecMinimum);
		XMStoreFloat4A(&f4Maximum, vecMaximum);
		fMinimumX = f4Minimum.x;
		fMaximumX = f4Maximum.x;
		fMinimumY = f4Minimum.y;
		fMaximumY = f4Maximum.y;
	}
	else
	{
		XMFLOAT4A f4Position {};
		XMStoreFloat4A(&f4Position, rLayer.pVecEndPositions[iIndex]);
		fMinimumX = f4Position.x;
		fMaximumX = f4Position.x;
		fMinimumY = f4Position.y;
		fMaximumY = f4Position.y;
	}
	return CalculateZoneRange(fMinimumX, fMaximumX, fMinimumY, fMaximumY, RowRadius(rLayer, iIndex));
}

void Collision::InsertObjectIntoZones(LayerPairZones& rPairZones, int64_t iIndex, const ZoneRange& rRange)
{
	for (int64_t i = rRange.iStartY; i <= rRange.iEndY; ++i)
	{
		for (int64_t j = rRange.iStartX; j <= rRange.iEndX; ++j)
		{
			ZonePair& rZonePair = rPairZones.pZones[i][j];
			common::StableVector<int64_t>& rIndices = rZonePair.indicesB;
			int64_t& riCount = rZonePair.iCountB;
			if (riCount >= rIndices.Size())
			{
				// sLayers lookups feed only this rare overflow LOG, so fetch them here, not every zone iteration
				const CollisionLayer& rLayerA = sLayers.at(rPairZones.iLayerA);
				const CollisionLayer& rLayerB = sLayers.at(rPairZones.iLayerB);
				LOG(kDefault, kWarning, "Collision: ZonePair.indicesB overflow (count: {}, capacity: {}) pair A={}(cat={},total={}) B={}(cat={},total={}) zone=({},{}). Increase kiCollisionZonePreallocate in Collision.h", riCount, rIndices.Size(), rPairZones.iLayerA, rLayerA.uiCategory, rLayerA.iCount, rPairZones.iLayerB, rLayerB.uiCategory, rLayerB.iCount, j, i);
				DEBUG_BREAK();
				rIndices.Resize(riCount * 2);
			}
			rIndices[riCount] = iIndex;
			++riCount;
		}
	}
}

void Collision::InsertLayerObjectsIntoZones(LayerPairZones& rPairZones, const CollisionLayer& rLayer, bool bSweptPair)
{
	for (int64_t i = 0; i < rLayer.iCount; ++i)
	{
		if (rLayer.pFlags[i] & kAlreadyCollided)
		{
			continue;
		}

		ZoneRange range = CalculateObjectZoneRange(rLayer, i, bSweptPair);
		InsertObjectIntoZones(rPairZones, i, range);
	}
}

static bool XM_CALLCONV SweptSphereTest(FXMVECTOR vecStartA, FXMVECTOR vecEndA, float fRadiusA, FXMVECTOR vecStartB, GXMVECTOR vecEndB, float fRadiusB, float& rfTimeOfImpact)
{
	XMVECTOR vecRelativeStart = XMVectorSubtract(vecStartB, vecStartA);
	XMVECTOR vecRelativeDelta = XMVectorSubtract(XMVectorSubtract(vecEndB, vecStartB), XMVectorSubtract(vecEndA, vecStartA));
	float fCombinedRadius = fRadiusA + fRadiusB;

	float fQuadraticConstant = XMVectorGetX(XMVector3Dot(vecRelativeStart, vecRelativeStart)) - fCombinedRadius * fCombinedRadius;
	if (fQuadraticConstant <= 0.0f)
	{
		rfTimeOfImpact = 0.0f;
		return true;
	}

	float fQuadraticLinear = 2.0f * XMVectorGetX(XMVector3Dot(vecRelativeStart, vecRelativeDelta));
	if (fQuadraticLinear >= 0.0f)
	{
		// Moving apart
		return false;
	}

	float fQuadraticSquared = XMVectorGetX(XMVector3Dot(vecRelativeDelta, vecRelativeDelta));
	if (fQuadraticSquared < 1.0e-8f)
	{
		// No relative motion
		return false;
	}

	float fDiscriminant = fQuadraticLinear * fQuadraticLinear - 4.0f * fQuadraticSquared * fQuadraticConstant;
	if (fDiscriminant < 0.0f)
	{
		return false;
	}

	// Earliest contact time as a fraction of the tick
	float fNormalizedTime = (-fQuadraticLinear - std::sqrt(fDiscriminant)) / (2.0f * fQuadraticSquared);
	if (fNormalizedTime >= 0.0f && fNormalizedTime <= 1.0f)
	{
		rfTimeOfImpact = fNormalizedTime;
		return true;
	}
	return false;
}

void Collision::SetupZones()
{
	if (sLayerPairZones.Size() == 0)
	{
		sLayerPairZones.Resize(kiCollisionLayerPairPreallocate);
	}

	// Reset counts while retaining zone storage.
	for (int64_t i = 0; i < siLayerPairCount; ++i)
	{
		LayerPairZones& rPairZones = sLayerPairZones[i];
		for (ZonePair (&rRow)[kiCollisionZonesX] : rPairZones.pZones)
		{
			for (ZonePair& rZonePair : rRow)
			{
				rZonePair.iCountB = 0;
			}
		}
	}

	// Same-layer collision is unsupported; each layer's collision mask must exclude its own category.
	for (int64_t i = 0; i < siLayerCount; ++i)
	{
		ASSERT((sLayers.at(static_cast<size_t>(i)).uiCollidesWith & sLayers.at(static_cast<size_t>(i)).uiCategory) == 0 && "Same-layer collision not implemented");
	}

	int64_t iPairIndex = 0;
	for (int64_t i = 0; i < siLayerCount; ++i)
	{
		for (int64_t j = i + 1; j < siLayerCount; ++j)
		{
			bool bACollidesWithB = (sLayers.at(static_cast<size_t>(i)).uiCollidesWith & sLayers.at(static_cast<size_t>(j)).uiCategory) != 0;
			bool bBCollidesWithA = (sLayers.at(static_cast<size_t>(j)).uiCollidesWith & sLayers.at(static_cast<size_t>(i)).uiCategory) != 0;

			ASSERT(bACollidesWithB == bBCollidesWithA && "Collision masks must be bi-directional");

			if (!bACollidesWithB)
			{
				continue;
			}

			if (iPairIndex >= sLayerPairZones.Size())
			{
				LOG(kDefault, kWarning, "Collision: sLayerPairZones overflow (index: {}, capacity: {}). Increase kiCollisionLayerPairPreallocate in Collision.h", iPairIndex, sLayerPairZones.Size());
				DEBUG_BREAK();
				sLayerPairZones.Resize(iPairIndex * 2);
			}
			LayerPairZones& rPairZones = sLayerPairZones[iPairIndex];
			rPairZones.iLayerA = i;
			rPairZones.iLayerB = j;

			const CollisionLayer& rLayerA = sLayers.at(static_cast<size_t>(i));
			const CollisionLayer& rLayerB = sLayers.at(static_cast<size_t>(j));
			bool bSweptPair = (rLayerA.layerFlags & CollisionLayerFlags::kSweptTest) || (rLayerB.layerFlags & CollisionLayerFlags::kSweptTest);

			// Only layer B's objects enter the zone grid, since CollideLayerPair computes each layer-A object's zone range
			// itself.
			InsertLayerObjectsIntoZones(rPairZones, rLayerB, bSweptPair);

			++iPairIndex;
		}
	}
	siLayerPairCount = iPairIndex;
}

void Collision::Collide(const Alignments& rAlignments)
{
	CollisionEventScratch& rScratch = GetCollisionEventScratch();
	ScopedCpuProfile scopedCpuProfile(game::kCpuTimerPostRenderCollide);

	// Build zone acceleration structure (includes layer pair filtering and same-layer collision assert)
	SetupZones();

	// Collect every candidate before mutating collision flags so traversal order cannot select winners.
	if (rScratch.candidates.Size() == 0)
	{
		rScratch.candidates.Resize(kiCollisionCandidatePreallocate);
	}
	rScratch.iCandidateCount = 0;
	if (rScratch.pendingResults.Size() == 0)
	{
		rScratch.pendingResults.Resize(kiCollisionResultPreallocate);
	}
	rScratch.iPendingResultCount = 0;

	for (int64_t i = 0; i < siLayerPairCount; ++i)
	{
		CollideLayerPair(rAlignments, sLayerPairZones[i]);
	}

	// Client and server share layer-registration order; sorting globally by time and layer/object keys gives equal-time events a reproducible total order.
	std::sort(rScratch.candidates.Data(), rScratch.candidates.Data() + rScratch.iCandidateCount, [](const CollisionCandidate& rLeftCandidate, const CollisionCandidate& rRightCandidate)
	{
		return std::tie(rLeftCandidate.fTimeOfImpact, rLeftCandidate.iLayerA, rLeftCandidate.iObjectA, rLeftCandidate.iLayerB, rLeftCandidate.iObjectB) < std::tie(rRightCandidate.fTimeOfImpact, rRightCandidate.iLayerA, rRightCandidate.iObjectA, rRightCandidate.iLayerB, rRightCandidate.iObjectB);
	});

	// Commit accepted candidates into retained pending-result scratch.
	for (int64_t i = 0; i < rScratch.iCandidateCount; ++i)
	{
		CommitCandidate(rScratch.candidates[i]);
	}

	AllocateResultStorage();

	for (int64_t i = 0; i < rScratch.iPendingResultCount; ++i)
	{
		const PendingCollisionResult& rPending = rScratch.pendingResults[i];
		int64_t iSpanIndex = spiLayerBaseOffsets[static_cast<size_t>(rPending.iLayerIndex)] + rPending.iObjectIndex;
		++sResultSpans[iSpanIndex].iCount;
	}

	// Counts become fill cursors after offsets are assigned.
	int64_t iTotalResults = 0;
	for (int64_t i = 0; i < siResultSpanCount; ++i)
	{
		CollisionResultSpan& rSpan = sResultSpans[i];
		if (rSpan.iCount > 0)
		{
			rSpan.iOffset = iTotalResults;
			iTotalResults += rSpan.iCount;
			rSpan.iCount = 0;
		}
	}

	if (iTotalResults > 0)
	{
		if (sResultEntries.Size() == 0)
		{
			sResultEntries.Resize(std::max(kiCollisionResultPreallocate, iTotalResults));
		}
		else if (iTotalResults > sResultEntries.Size())
		{
			sResultEntries.Resize(iTotalResults);
		}
	}
	for (int64_t i = 0; i < rScratch.iPendingResultCount; ++i)
	{
		const PendingCollisionResult& rPending = rScratch.pendingResults[i];
		int64_t iSpanIndex = spiLayerBaseOffsets[static_cast<size_t>(rPending.iLayerIndex)] + rPending.iObjectIndex;
		CollisionResultSpan& rSpan = sResultSpans[iSpanIndex];
		sResultEntries[rSpan.iOffset + rSpan.iCount] = rPending.result;
		++rSpan.iCount;
	}

}

void Collision::AllocateResultStorage()
{
	int64_t iTotal = 0;
	for (int64_t i = 0; i < siLayerCount; ++i)
	{
		spiLayerBaseOffsets[static_cast<size_t>(i)] = iTotal;
		iTotal += sLayers.at(static_cast<size_t>(i)).iCount;
	}
	siResultSpanCount = iTotal;

	if (sResultSpans.Size() == 0)
	{
		sResultSpans.Resize(std::max(kiCollisionResultSpanPreallocate, iTotal));
	}
	else if (iTotal > sResultSpans.Size())
	{
		sResultSpans.Resize(iTotal);
	}

	for (int64_t i = 0; i < iTotal; ++i)
	{
		sResultSpans[i] = {.iOffset = -1, .iCount = 0};
	}
}

// Record one side of a bidirectional collision: self receives the other side's damage and velocity.
static void XM_CALLCONV RecordCollision(const CollisionCandidate& rCandidate, FXMVECTOR vecSelfPosition, int64_t iSelf, int64_t iSelfLayer, const CollisionLayer& rOtherLayer, int64_t iOther, int64_t iOtherLayer)
{
	CollisionEventScratch& rScratch = GetCollisionEventScratch();
	if (rScratch.iPendingResultCount >= rScratch.pendingResults.Size()) [[unlikely]]
	{
		LOG(kDefault, kWarning, "Collision: pendingResults overflow (count: {}, capacity: {}). Increase kiCollisionResultPreallocate in Collision.h", rScratch.iPendingResultCount, rScratch.pendingResults.Size());
		DEBUG_BREAK();
		rScratch.pendingResults.Resize(rScratch.iPendingResultCount * 2);
	}
	rScratch.pendingResults[rScratch.iPendingResultCount] =
	{
		.iLayerIndex = iSelfLayer,
		.iObjectIndex = iSelf,
		.result =
		{
			.iOtherIndex = iOther,
			.iOtherLayerIndex = iOtherLayer,
			.uiOtherCategory = rOtherLayer.uiCategory,
			.fDamageReceived = rOtherLayer.fDamage,
			.fTimeOfImpact = rCandidate.fTimeOfImpact,
			.vecContactPoint = rCandidate.vecContactPoint,
			.vecSelfPosition = vecSelfPosition,
			.vecOtherVelocity = rOtherLayer.pVecVelocities[iOther],
		},
	};
	++rScratch.iPendingResultCount;
}

void Collision::CommitCandidate(const CollisionCandidate& rCandidate)
{
	CollisionLayer& rLayerA = Collision::sLayers.at(rCandidate.iLayerA);
	CollisionLayer& rLayerB = Collision::sLayers.at(rCandidate.iLayerB);
	if ((rLayerA.pFlags[rCandidate.iObjectA] & kAlreadyCollided) || (rLayerB.pFlags[rCandidate.iObjectB] & kAlreadyCollided))
	{
		return;
	}

	RecordCollision(rCandidate, rCandidate.vecPositionA, rCandidate.iObjectA, rCandidate.iLayerA, rLayerB, rCandidate.iObjectB, rCandidate.iLayerB);
	RecordCollision(rCandidate, rCandidate.vecPositionB, rCandidate.iObjectB, rCandidate.iLayerB, rLayerA, rCandidate.iObjectA, rCandidate.iLayerA);

	// Mutate flags only after both result sides are committed.
	if (rLayerA.pFlags[rCandidate.iObjectA] & kDestroyOnCollide)
	{
		rLayerA.pFlags[rCandidate.iObjectA].Set(kAlreadyCollided);
	}
	if (rLayerB.pFlags[rCandidate.iObjectB] & kDestroyOnCollide)
	{
		rLayerB.pFlags[rCandidate.iObjectB].Set(kAlreadyCollided);
	}
}

float FirstOutlineCrossing(const XMFLOAT3A& rf3Start, const XMFLOAT3A& rf3Delta, std::span<const XMFLOAT2> vertices, float fFrom, float fTo)
{
	float fFirst = std::numeric_limits<float>::infinity();
	for (int64_t i = 0; i < std::ssize(vertices); ++i)
	{
		const XMFLOAT2& rStartVertex = vertices[i];
		const XMFLOAT2& rEndVertex = vertices[(i + 1) % std::ssize(vertices)];
		float fEdgeX = rEndVertex.x - rStartVertex.x;
		float fEdgeY = rEndVertex.y - rStartVertex.y;
		float fDenominator = rf3Delta.x * fEdgeY - rf3Delta.y * fEdgeX;
		if (fDenominator == 0.0f)
		{
			continue;
		}
		float fOffsetX = rStartVertex.x - rf3Start.x;
		float fOffsetY = rStartVertex.y - rf3Start.y;
		float fTime = (fOffsetX * fEdgeY - fOffsetY * fEdgeX) / fDenominator;
		float fEdgeTime = (fOffsetX * rf3Delta.y - fOffsetY * rf3Delta.x) / fDenominator;
		if (fTime >= fFrom && fTime <= fTo && fEdgeTime >= 0.0f && fEdgeTime <= 1.0f)
		{
			fFirst = std::min(fFirst, fTime);
		}
	}
	return fFirst;
}

// The caller deduplicates each B object for the current A object.
static void TestAndCollectPair(const CollisionPairContext& rPairContext, int64_t i, int64_t j)
{
	const Alignments& rAlignments = rPairContext.rAlignments;
	const CollisionLayer& rLayerA = rPairContext.rLayerA;
	const CollisionLayer& rLayerB = rPairContext.rLayerB;
	int64_t iLayerA = rPairContext.iLayerA;
	int64_t iLayerB = rPairContext.iLayerB;
	bool bSweptPair = rPairContext.bSweptPair;

	// Skip a pair whose start-to-end height ranges are more than the combined radius plus an allowance apart. The
	// allowance exceeds the rounding of both 3D tests below, so neither could accept a skipped pair; a NaN height
	// fails every comparison and keeps the pair.
	static constexpr float kfHeightAllowance = 10.0f;
	float fStartZA = XMVectorGetZ(rLayerA.pVecStartPositions[i]);
	float fEndZA = XMVectorGetZ(rLayerA.pVecEndPositions[i]);
	float fStartZB = XMVectorGetZ(rLayerB.pVecStartPositions[j]);
	float fEndZB = XMVectorGetZ(rLayerB.pVecEndPositions[j]);
	float fRadiusA = RowRadius(rLayerA, i);
	float fRadiusB = RowRadius(rLayerB, j);
	float fHeightLimit = fRadiusA + fRadiusB + kfHeightAllowance;
	float fStartStartZ = fStartZB - fStartZA;
	float fStartEndZ = fStartZB - fEndZA;
	float fEndStartZ = fEndZB - fStartZA;
	float fEndEndZ = fEndZB - fEndZA;
	bool bBAbove = fStartStartZ > fHeightLimit && fStartEndZ > fHeightLimit && fEndStartZ > fHeightLimit && fEndEndZ > fHeightLimit;
	bool bBBelow = fStartStartZ < -fHeightLimit && fStartEndZ < -fHeightLimit && fEndStartZ < -fHeightLimit && fEndEndZ < -fHeightLimit;
	if (bBAbove || bBBelow)
	{
		return;
	}

	if (!rAlignments.CanCollide(rLayerA.pAlignments[i], rLayerB.pAlignments[j]))
	{
		return;
	}

	XMVECTOR vecStartA = XMVectorLerp(rLayerA.pVecStartPositions[i], rLayerA.pVecEndPositions[i], 0.0f);
	XMVECTOR vecEndA = XMVectorLerp(rLayerA.pVecStartPositions[i], rLayerA.pVecEndPositions[i], 1.0f);
	XMVECTOR vecStartB = XMVectorLerp(rLayerB.pVecStartPositions[j], rLayerB.pVecEndPositions[j], 0.0f);
	XMVECTOR vecEndB = XMVectorLerp(rLayerB.pVecStartPositions[j], rLayerB.pVecEndPositions[j], 1.0f);

	bool bCollided = false;
	float fTimeOfImpact = 1.0f;
	XMVECTOR vecImpactA = vecEndA;
	XMVECTOR vecImpactB = vecEndB;

	if (bSweptPair)
	{
		if (SweptSphereTest(vecStartA, vecEndA, fRadiusA, vecStartB, vecEndB, fRadiusB, fTimeOfImpact))
		{
			vecImpactA = XMVectorLerp(rLayerA.pVecStartPositions[i], rLayerA.pVecEndPositions[i], fTimeOfImpact);
			vecImpactB = XMVectorLerp(rLayerB.pVecStartPositions[j], rLayerB.pVecEndPositions[j], fTimeOfImpact);
			bCollided = true;
		}
	}

	if (!bCollided)
	{
		XMVECTOR vecDifference = XMVectorSubtract(vecImpactA, vecImpactB);
		float fDistanceSquared = XMVectorGetX(XMVector3LengthSq(vecDifference));
		float fCombinedRadius = fRadiusA + fRadiusB;

		if (fDistanceSquared > fCombinedRadius * fCombinedRadius)
		{
			return;
		}

	}

	// A box or outline row narrows the sphere hit to its box prism, then an outline row moves the contact to where the
	// path is first inside the outline. The box clip supplies the Z range. The hitbox holds the ship's end pose, so the
	// projectile point's path is taken relative to the ship's motion.
	const CollisionHitbox* pHitbox = rLayerA.pHitboxes != nullptr ? &rLayerA.pHitboxes[i] : (rLayerB.pHitboxes != nullptr ? &rLayerB.pHitboxes[j] : nullptr);
	bool bHitboxContact = pHitbox != nullptr && pHitbox->eHitboxLevel != common::ModelHitboxLevel::kSphere;
	XMVECTOR vecContactPoint = vecImpactA;
	if (bHitboxContact)
	{
		ASSERT(bSweptPair && (rLayerA.pHitboxes == nullptr || rLayerB.pHitboxes == nullptr));
		bool bHitboxA = rLayerA.pHitboxes != nullptr;
		XMVECTOR vecShipDelta = bHitboxA ? XMVectorSubtract(vecEndA, vecStartA) : XMVectorSubtract(vecEndB, vecStartB);
		XMVECTOR vecPathStart = XMVectorAdd(bHitboxA ? vecStartB : vecStartA, vecShipDelta);
		XMVECTOR vecPathDelta = XMVectorSubtract(bHitboxA ? vecEndB : vecEndA, vecPathStart);
		XMFLOAT3A f3PathStart {};
		XMFLOAT3A f3PathDelta {};
		XMStoreFloat3A(&f3PathStart, vecPathStart);
		XMStoreFloat3A(&f3PathDelta, vecPathDelta);

		float fEnter = 0.0f;
		float fExit = 1.0f;
		if (!common::ClipSegmentToPrism(f3PathStart, f3PathDelta, pHitbox->pf2BoxVertices, pHitbox->fMinimumZ, pHitbox->fMaximumZ, fEnter, fExit))
		{
			return;
		}
		if (pHitbox->eHitboxLevel == common::ModelHitboxLevel::kOutline)
		{
			std::span<const XMFLOAT2> outlineVertices(pHitbox->pf2OutlineVertices, static_cast<size_t>(pHitbox->iOutlineVertexCount));
			if (!common::PointInPolygon({f3PathStart.x + fEnter * f3PathDelta.x, f3PathStart.y + fEnter * f3PathDelta.y}, outlineVertices))
			{
				// A crossing lost to rounding at a vertex is caught next tick, when the path starts inside.
				fEnter = FirstOutlineCrossing(f3PathStart, f3PathDelta, outlineVertices, fEnter, fExit);
				if (!std::isfinite(fEnter))
				{
					return;
				}
			}
		}

		fTimeOfImpact = fEnter;
		vecImpactA = XMVectorLerp(rLayerA.pVecStartPositions[i], rLayerA.pVecEndPositions[i], fTimeOfImpact);
		vecImpactB = XMVectorLerp(rLayerB.pVecStartPositions[j], rLayerB.pVecEndPositions[j], fTimeOfImpact);
		vecContactPoint = bHitboxA ? vecImpactB : vecImpactA;
	}

	float fMaximumTimeA = rLayerA.pfMaxTimes[i];
	float fMaximumTimeB = rLayerB.pfMaxTimes[j];
	if (fTimeOfImpact >= fMaximumTimeA || fTimeOfImpact >= fMaximumTimeB)
	{
		return;
	}

	if (!bHitboxContact)
	{
		XMVECTOR vecDifference = XMVectorSubtract(vecImpactA, vecImpactB);
		float fDistance = XMVectorGetX(XMVector3Length(vecDifference));
		if (fDistance > 0.0f)
		{
			vecContactPoint = XMVectorSubtract(vecImpactA, XMVectorScale(vecDifference, fRadiusA / fDistance));
		}
	}

	CollisionEventScratch& rScratch = GetCollisionEventScratch();
	if (rScratch.iCandidateCount >= rScratch.candidates.Size()) [[unlikely]]
	{
		LOG(kDefault, kWarning, "Collision: candidates overflow (count: {}, capacity: {}). Increase kiCollisionCandidatePreallocate in Collision.h", rScratch.iCandidateCount, rScratch.candidates.Size());
		DEBUG_BREAK();
		rScratch.candidates.Resize(rScratch.iCandidateCount * 2);
	}
	rScratch.candidates[rScratch.iCandidateCount] =
	{
		.fTimeOfImpact = fTimeOfImpact,
		.iLayerA = iLayerA,
		.iObjectA = i,
		.iLayerB = iLayerB,
		.iObjectB = j,
		.vecContactPoint = vecContactPoint,
		.vecPositionA = vecImpactA,
		.vecPositionB = vecImpactB,
	};
	++rScratch.iCandidateCount;
}

void Collision::CollideLayerPair(const Alignments& rAlignments, const LayerPairZones& rPairZones)
{
	int64_t iLayerA = rPairZones.iLayerA;
	int64_t iLayerB = rPairZones.iLayerB;

	const CollisionLayer& rLayerA = sLayers.at(iLayerA);
	const CollisionLayer& rLayerB = sLayers.at(iLayerB);

	bool bSweptPair = (rLayerA.layerFlags & CollisionLayerFlags::kSweptTest) || (rLayerB.layerFlags & CollisionLayerFlags::kSweptTest);
	CollisionPairContext pairContext
	{
		.rAlignments = rAlignments,
		.rLayerA = rLayerA,
		.rLayerB = rLayerB,
		.iLayerA = iLayerA,
		.iLayerB = iLayerB,
		.bSweptPair = bSweptPair,
	};

	// Track tested B objects to avoid duplicates from multi-zone presence (generation counter)
	if (rLayerB.iCount > sTestedBGeneration.Size())
	{
		sTestedBGeneration.Resize(rLayerB.iCount);
	}

	for (int64_t i = 0; i < rLayerA.iCount; ++i)
	{
		if (rLayerA.pFlags[i] & kAlreadyCollided)
		{
			continue;
		}

		// Calculate A's zone range with clamping (expand to swept AABB if swept)
		ZoneRange range = CalculateObjectZoneRange(rLayerA, i, bSweptPair);

		// A generation identifies B objects tested for one A object; clear stored generations only on wraparound.
		++suiTestedBCurrentGeneration;
		if (suiTestedBCurrentGeneration == 0)
		{
			std::memset(sTestedBGeneration.Data(), 0, static_cast<size_t>(sTestedBGeneration.Size()) * sizeof(uint32_t));
			suiTestedBCurrentGeneration = 1;
		}

		for (int64_t j = range.iStartY; j <= range.iEndY; ++j)
		{
			for (int64_t k = range.iStartX; k <= range.iEndX; ++k)
			{
				const ZonePair& rZonePair = rPairZones.pZones[j][k];
				if (rZonePair.iCountB == 0)
				{
					continue;
				}

				// Layer filtering is complete before object pairs are tested.
				for (int64_t iOther : std::span(rZonePair.indicesB.Data(), static_cast<size_t>(rZonePair.iCountB)))
				{
					if (sTestedBGeneration[iOther] == suiTestedBCurrentGeneration)
					{
						continue;
					}
					sTestedBGeneration[iOther] = suiTestedBCurrentGeneration;

					TestAndCollectPair(pairContext, i, iOther);
				}
			}
		}
	}
}

std::span<const CollisionResult> Collision::GetCollisions(int64_t iLayerIndex, int64_t iIndex)
{
	const CollisionResultSpan& rSpan = sResultSpans[spiLayerBaseOffsets[iLayerIndex] + iIndex];
	if (rSpan.iCount > 0)
	{
		return {sResultEntries.Data() + rSpan.iOffset, static_cast<size_t>(rSpan.iCount)};
	}
	return {};
}

CollisionOutcome Collision::GetOutcome(int64_t iLayerIndex, int64_t iIndex)
{
	if (!GetCollisions(iLayerIndex, iIndex).empty())
	{
		return {.eType = CollisionOutcomeType::kEntity};
	}

	int64_t iRow = spiLayerBaseOffsets[iLayerIndex] + iIndex;
	const SegmentHit& rTerrainHit = sTerrainHits[iRow];
	const SegmentHit& rBoundaryHit = sBoundaryHits[iRow];
	if (rTerrainHit.bHit && (!rBoundaryHit.bHit || rTerrainHit.fTime <= rBoundaryHit.fTime))
	{
		return {.eType = CollisionOutcomeType::kTerrain, .vecTerrainPosition = rTerrainHit.vecPosition};
	}
	if (rBoundaryHit.bHit)
	{
		return {.eType = CollisionOutcomeType::kCellExit};
	}
	return {};
}

} // namespace engine
