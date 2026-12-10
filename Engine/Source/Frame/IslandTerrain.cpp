#include "IslandTerrain.h"

#include "File/PackChunks.h"
#include "Frame/CellStaticData.h"
#include "Frame/IslandChainPlacement.h"

namespace engine
{

// Footprint-AREA thresholds (engine m^2) for the IslandChainPlacement size buckets. The multi-island
// export tiles a ~400 m master into 1x1 (400x400 Huge), 2x1/3x1 strips (Large), mid tiles (Medium), and
// 4x4 (100x100 Small). Area separates them where the larger dimension cannot — a 2x1 strip (200x400) and
// the 1x1 master (400x400) share the same long edge. Those sizes are baked meters; the footprints these
// thresholds read carry common::kfIslandScale on both axes, so each threshold carries it squared.
constexpr float kfHugeIslandAreaMeters = 100'000.0f * common::kfIslandScale * common::kfIslandScale;   // 1x1 full tiles    = 115k-160k
constexpr float kfLargeIslandAreaMeters = 48'000.0f * common::kfIslandScale * common::kfIslandScale;   // 2x1/3x1 strips    = 53k-80k
constexpr float kfMediumIslandAreaMeters = 16'000.0f * common::kfIslandScale * common::kfIslandScale;  // mid tiles; 4x4 (10k) falls below -> Small

IslandTerrain::IslandTerrain()
: common::Singleton<IslandTerrain>(gpIslandTerrain, this)
{
	for (int64_t j = 0; j < kiElevationGridDimension; ++j)
	{
		auto& [rFirst, rEnd] = mElevationRowSpans.at(j);
		rFirst = kiElevationGridDimension;
		rEnd = kiElevationGridDimension;
		float fTexelY = kfCellOriginY + (static_cast<float>(j) + 0.5f) * kfGridPitchY;
		for (int64_t i = 0; i < kiElevationGridDimension; ++i)
		{
			float fTexelX = kfCellOriginX + (static_cast<float>(i) + 0.5f) * kfGridPitchX;
			if (common::IsInsideHex(XMVectorSet(fTexelX, fTexelY, 0.0f, 1.0f), kCellDirections, -kfCellLandMarginMeters))
			{
				rFirst = std::min(rFirst, i);
				rEnd = i + 1;
			}
		}
	}

	const std::unordered_map<common::crc_t, LazyChunk>& rChunkMap = gpFileManager->mpPackChunks->mLazyChunkMap;
	for (const auto& [rCrc, rLazyChunk] : rChunkMap)
	{
		if (!(rLazyChunk.header.flags & common::ChunkFlags::kIsland))
		{
			continue;
		}

		IslandTemplate& rTemplate = mIslands.try_emplace(rCrc).first->second;
		rTemplate.islandCrc = rCrc;
		rTemplate.fQuadFootprintX = rLazyChunk.header.islandHeader.fWorldFootprintXMeters;
		rTemplate.fQuadFootprintY = rLazyChunk.header.islandHeader.fWorldFootprintYMeters;
		rTemplate.fWorldElevationMeters = rLazyChunk.header.islandHeader.fWorldElevationMeters;
		ASSERT(rTemplate.fQuadFootprintX > 0.0f);
		ASSERT(rTemplate.fQuadFootprintY > 0.0f);
		const common::IslandHeader& rIslandHeader = rLazyChunk.header.islandHeader;
		rTemplate.fPeakHeightMeters = rIslandHeader.fPeakHeightMeters;
		rTemplate.iPeakTexelX = rIslandHeader.uiPeakTexelX;
		rTemplate.iPeakTexelY = rIslandHeader.uiPeakTexelY;
		ASSERT(std::isfinite(rTemplate.fPeakHeightMeters));
		ASSERT(rTemplate.iPeakTexelX < rIslandHeader.iHeightmapWidth);
		ASSERT(rTemplate.iPeakTexelY < rIslandHeader.iHeightmapHeight);
	}

	// Stable, deterministic iteration order for slot assignment.
	mIslandCrcsSorted.reserve(static_cast<size_t>(std::ssize(mIslands)));
	for (const auto& [rCrc, rTemplate] : mIslands)
	{
		mIslandCrcsSorted.push_back(rCrc);
	}
	std::sort(mIslandCrcsSorted.begin(), mIslandCrcsSorted.end());

	for (int64_t i = 0; i < std::ssize(mIslandCrcsSorted); ++i)
	{
		mIslands.at(mIslandCrcsSorted.at(i)).iTemplateArrayIndex = i;
	}

	mIslandCrcsByArea = mIslandCrcsSorted;
	std::sort(mIslandCrcsByArea.begin(), mIslandCrcsByArea.end(), [this](common::crc_t crcA, common::crc_t crcB)
		{
			const IslandTemplate& rTemplateA = mIslands.at(crcA);
			const IslandTemplate& rTemplateB = mIslands.at(crcB);
			float fAreaA = rTemplateA.fQuadFootprintX * rTemplateA.fQuadFootprintY;
			float fAreaB = rTemplateB.fQuadFootprintX * rTemplateB.fQuadFootprintY;
			if (fAreaA != fAreaB)
			{
				return fAreaA > fAreaB;
			}
			return crcA < crcB;
		});

	for (common::crc_t islandCrc : mIslandCrcsSorted)
	{
		const IslandTemplate& rTemplate = mIslands.at(islandCrc);
		float fAreaMeters = rTemplate.fQuadFootprintX * rTemplate.fQuadFootprintY;

		if (fAreaMeters >= kfHugeIslandAreaMeters)
		{
			mHugeCrcs.push_back(islandCrc);
		}
		else if (fAreaMeters >= kfLargeIslandAreaMeters)
		{
			mLargeCrcs.push_back(islandCrc);
		}
		else if (fAreaMeters >= kfMediumIslandAreaMeters)
		{
			mMediumCrcs.push_back(islandCrc);
		}
		else
		{
			mSmallCrcs.push_back(islandCrc);
		}
	}

#if defined(BT_CLIENT)
	// Color/normals/AO/masks chunk CRCs must be unique across templates; DataPacker derives them from each
	// island's separate path, and boot asserts uniqueness. Eviction uses no refcounts: TextureDescriptors
	// unregisters all five slot channels before IslandTerrainResidency frees channel textures. Sharing a channel
	// leaves another template sampling freed storage after its generation-verifier record is removed.
	{
		std::vector<common::crc_t> channelCrcs;
		channelCrcs.reserve(static_cast<size_t>(std::ssize(mIslandCrcsSorted) * 4));
		for (common::crc_t islandCrc : mIslandCrcsSorted)
		{
			const common::IslandHeader& rIslandHeader = rChunkMap.at(islandCrc).header.islandHeader;
			channelCrcs.insert(channelCrcs.end(), {rIslandHeader.colorsCrc, rIslandHeader.normalsCrc, rIslandHeader.ambientOcclusionCrc, rIslandHeader.masksCrc});
		}
		std::sort(channelCrcs.begin(), channelCrcs.end());
		ASSERT(std::adjacent_find(channelCrcs.begin(), channelCrcs.end()) == channelCrcs.end());
	}
#endif

	// IslandChainPlacement::PickBucket reads each role's own size bucket with no fallback, so every bucket must hold an island.
	ASSERT(!mHugeCrcs.empty());
	ASSERT(!mLargeCrcs.empty());
	ASSERT(!mMediumCrcs.empty());
	ASSERT(!mSmallCrcs.empty());


	gpFileManager->mpPackChunks->mLoader.RequestChunkLoad(mIslandCrcsSorted, LoadPriority::kRealtime);
}

#if defined(BT_SERVER)
void IslandTerrain::WaitForElevationMaps(std::span<const NavigationGraphSpec> navigationGraphs)
#else
void IslandTerrain::WaitForElevationMaps()
#endif
{
	gpFileManager->mpPackChunks->WaitForChunks(mIslandCrcsSorted);

	float fMinimumNegatedShoreDistance = DirectX::PackedVector::XMConvertHalfToFloat(DirectX::PackedVector::XMConvertFloatToHalf(-common::kfShoreSdfMaxMeters));
	float fMaximumNegatedShoreDistance = DirectX::PackedVector::XMConvertHalfToFloat(DirectX::PackedVector::XMConvertFloatToHalf(-common::kfShoreSdfMinInlandMeters));

	const std::unordered_map<common::crc_t, LazyChunk>& rChunkMap = gpFileManager->mpPackChunks->mLazyChunkMap;
	for (auto& [rCrc, rTemplate] : mIslands)
	{
		const LazyChunk& rLazyChunk = rChunkMap.at(rCrc);
		const common::IslandHeader& rIslandHeader = rLazyChunk.header.islandHeader;

		// Chunk payload layout (set by ExportIsland::Export): [heightmap RG16 halfs (R=elevation, G=-shoreSdf)][float2 mesh positions][uint32 mesh indices]
		// [int32 thumbnail width, height][RGBA8 thumbnail][float2 valid-area hull verts].
		// Validate every count from the pack header before forming payload pointers.
		// Island chunks are compressed, so iDataSize is the decompressed payload extent, which must describe the
		// layout exactly.
		if (rIslandHeader.iHeightmapWidth <= 0 || rIslandHeader.iHeightmapHeight <= 0 || rIslandHeader.iMeshVertexCount <= 0
		 || rIslandHeader.iMeshIndexCount <= 0 || rIslandHeader.iValidAreaVertexCount < 3)
		{
			throw std::ios_base::failure("IslandTerrain::WaitForElevationMaps");
		}

		static constexpr int64_t kiHeightmapTexelBytes = 2 * static_cast<int64_t>(sizeof(uint16_t));
		int64_t iBytesRemaining = rLazyChunk.iDataSize;
		if (rIslandHeader.iHeightmapWidth > iBytesRemaining / kiHeightmapTexelBytes / rIslandHeader.iHeightmapHeight)
		{
			throw std::ios_base::failure("IslandTerrain::WaitForElevationMaps");
		}
		int64_t iHeightmapBytes = static_cast<int64_t>(rIslandHeader.iHeightmapWidth) * rIslandHeader.iHeightmapHeight * kiHeightmapTexelBytes;
		iBytesRemaining -= iHeightmapBytes;

		auto ConsumeSection = [&iBytesRemaining](int64_t iElementCount, int64_t iElementBytes)
		{
			if (iElementCount > iBytesRemaining / iElementBytes)
			{
				throw std::ios_base::failure("IslandTerrain::WaitForElevationMaps");
			}
			int64_t iSectionBytes = iElementCount * iElementBytes;
			iBytesRemaining -= iSectionBytes;
			return iSectionBytes;
		};

		int64_t iMeshPositionBytes = ConsumeSection(rIslandHeader.iMeshVertexCount, 2 * static_cast<int64_t>(sizeof(float)));
		int64_t iMeshIndexBytes = ConsumeSection(rIslandHeader.iMeshIndexCount, static_cast<int64_t>(sizeof(uint32_t)));
		int64_t iMeshBytes = iMeshPositionBytes + iMeshIndexBytes;
		const std::byte* pAfterHeightmap = rLazyChunk.pData.get() + iHeightmapBytes;

		int64_t iThumbnailSizeBytes = ConsumeSection(2, static_cast<int64_t>(sizeof(int32_t)));
		int32_t piThumbnailSize[2] {};
		std::memcpy(piThumbnailSize, pAfterHeightmap + iMeshBytes, sizeof(piThumbnailSize));
		if (piThumbnailSize[0] < 1 || piThumbnailSize[0] > common::kiIslandThumbnailRouteSize || piThumbnailSize[1] < 1 || piThumbnailSize[1] > common::kiIslandThumbnailRouteSize)
		{
			throw std::ios_base::failure("IslandTerrain::WaitForElevationMaps");
		}
		int64_t iThumbnailBytes = iThumbnailSizeBytes + ConsumeSection(static_cast<int64_t>(piThumbnailSize[0]) * piThumbnailSize[1], 4);

		ConsumeSection(rIslandHeader.iValidAreaVertexCount, static_cast<int64_t>(sizeof(XMFLOAT2)));
		if (iBytesRemaining != 0)
		{
			throw std::ios_base::failure("IslandTerrain::WaitForElevationMaps");
		}

		const uint16_t* puiHeightmapHalf = reinterpret_cast<const uint16_t*>(rLazyChunk.pData.get());
		int64_t iHeightmapTexels = static_cast<int64_t>(rIslandHeader.iHeightmapWidth) * rIslandHeader.iHeightmapHeight;
		for (int64_t iTexel = 0; iTexel < iHeightmapTexels; ++iTexel)
		{
			float fNegatedShoreDistance = DirectX::PackedVector::XMConvertHalfToFloat(puiHeightmapHalf[iTexel * 2 + 1]);
			if (!std::isfinite(fNegatedShoreDistance) || fNegatedShoreDistance < fMinimumNegatedShoreDistance || fNegatedShoreDistance > fMaximumNegatedShoreDistance)
			{
				throw std::ios_base::failure("IslandTerrain::WaitForElevationMaps");
			}
		}

		rTemplate.puiHeightmapHalf = puiHeightmapHalf;
		rTemplate.iHeightmapWidth = rIslandHeader.iHeightmapWidth;
		rTemplate.iHeightmapHeight = rIslandHeader.iHeightmapHeight;
		rTemplate.iMeshVertexCount = rIslandHeader.iMeshVertexCount;
		rTemplate.iMeshIndexCount = rIslandHeader.iMeshIndexCount;
		rTemplate.iValidAreaVertexCount = rIslandHeader.iValidAreaVertexCount;
		// Not validated here: DataPacker's VerifyHullCcwConvex (ExportIsland.cpp) already fails the bake on a
		// non-CCW or non-convex hull, which is what ConvexHullsOverlap's SAT requires of these vertices.
		rTemplate.pf2ValidAreaVertices = reinterpret_cast<const XMFLOAT2*>(pAfterHeightmap + iMeshBytes + iThumbnailBytes);

#if defined(BT_CLIENT)
		rTemplate.puiThumbnailPixels = reinterpret_cast<const uint8_t*>(pAfterHeightmap + iMeshBytes + iThumbnailSizeBytes);
		rTemplate.iThumbnailWidth = piThumbnailSize[0];
		rTemplate.iThumbnailHeight = piThumbnailSize[1];

		rTemplate.pfMeshPositions = reinterpret_cast<const float*>(pAfterHeightmap);
		rTemplate.puiMeshIndices = reinterpret_cast<const uint32_t*>(pAfterHeightmap + iMeshPositionBytes);
#endif
	}

#if defined(BT_SERVER)
	// Cell graph i reads contour i from every placement's template.
	miNavigationGraphCount = std::ssize(navigationGraphs);
	LOG(kLoading, kInfo, "Building NavContour for {} island templates", mIslands.size());
	ScopedBootTimer scopedTimer(kBootTimerIslands);
	for (auto& [rCrc, rTemplate] : mIslands)
	{
		// BuildNavContour consumes full-precision floats; dequantize the R channel of the RG16 heightmap into a
		// transient boot buffer (one template at a time, freed each iteration).
		int64_t iHeightmapTexels = static_cast<int64_t>(rTemplate.iHeightmapWidth) * static_cast<int64_t>(rTemplate.iHeightmapHeight);
		std::vector<float> heightmapFloats(static_cast<size_t>(iHeightmapTexels));
		DirectX::PackedVector::XMConvertHalfToFloatStream(heightmapFloats.data(), sizeof(float), rTemplate.puiHeightmapHalf, 2 * sizeof(uint16_t), static_cast<size_t>(iHeightmapTexels));
		rTemplate.navContours.resize(static_cast<size_t>(miNavigationGraphCount));
		for (const auto& [i, rGraph] : std::views::enumerate(navigationGraphs))
		{
			BuildNavContour(rTemplate.navContours.at(i), heightmapFloats, rTemplate.iHeightmapWidth, rTemplate.iHeightmapHeight, rGraph.fThresholdElevation, rGraph.fClearanceMeters, rTemplate.fQuadFootprintX, rTemplate.fQuadFootprintY);
		}
	}
#endif
}

template <bool MULTIPLY_UV>
static bool SamplePlacementHeightmap(float fDeltaX, float fDeltaY, float fCosine, float fSine, float fFootprintX, float fFootprintY, float fHalfX, float fHalfY, const uint16_t* puiHeightmapHalf, int64_t iHeightmapWidth, int64_t iHeightmapHeight, float fInverseFootprintX, float fInverseFootprintY, float fHeightmapMaximumU, float fHeightmapMaximumV, float& rfSample)
{
	float fLocalX = fDeltaX * fCosine - fDeltaY * fSine;
	float fLocalY = fDeltaX * fSine + fDeltaY * fCosine;

	if (std::abs(fLocalX) > fHalfX || std::abs(fLocalY) > fHalfY)
	{
		return false;
	}

	// UV from local frame; V axis is world-Y inverted.
	float fU = 0.0f;
	float fV = 0.0f;
	if constexpr (MULTIPLY_UV)
	{
		fU = fLocalX * fInverseFootprintX + 0.5f;
		fV = 0.5f - fLocalY * fInverseFootprintY;
	}
	else
	{
		fU = fLocalX / fFootprintX + 0.5f;
		fV = 0.5f - fLocalY / fFootprintY;
	}

	int64_t iX = static_cast<int64_t>(fU * fHeightmapMaximumU);
	int64_t iY = static_cast<int64_t>(fV * fHeightmapMaximumV);
	iX = std::clamp(iX, 0i64, static_cast<int64_t>(iHeightmapWidth - 1));
	iY = std::clamp(iY, 0i64, static_cast<int64_t>(iHeightmapHeight - 1));

	rfSample = DirectX::PackedVector::XMConvertHalfToFloat(puiHeightmapHalf[(iY * iHeightmapWidth + iX) * 2]);
	return true;
}

#if defined(BT_CLIENT)
// CellElevation takes the MAX elevation over a resolved cell for GlobalElevation. Hull-based placement permits
// overlapping footprint rectangles, so the highest terrain wins, matching the GPU prepass and remaining
// order-independent and deterministic. BuildRenderPlacementCache stores inverse rotation, footprint, and heightmap
// data in island-parallel queries, avoiding per-island hashes and trig. Placement edits clear the cache, which
// can lag RunFrameTick's rebuild by one tick; the server never builds it. Until available, reconstruct
// each query from placement/template with inline trig and one mIslands.at lookup.
float IslandTerrain::CellElevation(const CellStaticData& rStaticData, const XMFLOAT4A& rf4Position) const
{
	const std::vector<IslandPlacement>& rIslands = rStaticData.islands;
	const std::vector<IslandRenderQuery>& rQueries = rStaticData.islandRenderQueries;
	bool bHaveQueryCache = std::ssize(rQueries) == std::ssize(rIslands);

	// Reused across the fallback path's iterations (every field overwritten before use each time), so the
	// common cache-hit path constructs nothing per island.
	IslandRenderQuery fallbackQuery;
	float fMaximumElevation = mfSeaFloorElevation;
	for (int64_t i = 0; i < std::ssize(rIslands); ++i)
	{
		const IslandRenderQuery* pQuery = nullptr;
		if (bHaveQueryCache)
		{
			pQuery = &rQueries.at(i);
		}
		else
		{
			const IslandPlacement& rPlacement = rIslands.at(i);
			const IslandTemplate& rTemplate = mIslands.at(rPlacement.islandCrc);
			fallbackQuery.fCosine = std::cos(-rPlacement.fRotation);
			fallbackQuery.fSine = std::sin(-rPlacement.fRotation);
			fallbackQuery.f2WorldPosition = rPlacement.f2WorldPosition;
			fallbackQuery.fFootprintX = rTemplate.fQuadFootprintX;
			fallbackQuery.fFootprintY = rTemplate.fQuadFootprintY;
			fallbackQuery.puiHeightmapHalf = rTemplate.puiHeightmapHalf;
			fallbackQuery.iHeightmapWidth = rTemplate.iHeightmapWidth;
			fallbackQuery.iHeightmapHeight = rTemplate.iHeightmapHeight;
			pQuery = &fallbackQuery;
		}
		const IslandRenderQuery& rQuery = *pQuery;

		float fDeltaX = rf4Position.x - rQuery.f2WorldPosition.x;
		float fDeltaY = rf4Position.y - rQuery.f2WorldPosition.y;
		float fSample = 0.0f;
		if (!SamplePlacementHeightmap<false>(fDeltaX, fDeltaY, rQuery.fCosine, rQuery.fSine, rQuery.fFootprintX, rQuery.fFootprintY, 0.5f * rQuery.fFootprintX, 0.5f * rQuery.fFootprintY, rQuery.puiHeightmapHalf, rQuery.iHeightmapWidth, rQuery.iHeightmapHeight, 0.0f, 0.0f, static_cast<float>(rQuery.iHeightmapWidth - 1), static_cast<float>(rQuery.iHeightmapHeight - 1), fSample))
		{
			continue;
		}

		fMaximumElevation = std::max(fMaximumElevation, fSample);
	}

	return fMaximumElevation;
}
#endif

// Splat one island placement's heightmap into the per-cell elevation grid (max-blend over the rotated
// footprint). Pure deterministic computation — the grid feeds CellElevationSampler::Sample, which steers CRC'd sim
// positions, so client and server must build a bit-identical grid. Every position is centered cell-local
// meters, so grid texel 0,0 sits at the grid rectangle's south-west corner, (kfCellOriginX, kfCellOriginY). A texel
// whose center lies past the hexagon grown by kfCellLandMarginMeters keeps the sea floor: hulls beyond that margin are
// not listed here, and a footprint rectangle can extend past its placement's hull, so land there would depend on which
// neighbours list the island.
static void BlendPlacementIntoGrid(const IslandPlacement& rPlacement, const IslandTemplate& rTemplate, const std::array<std::pair<int64_t, int64_t>, kiElevationGridDimension>& rRowSpans, std::vector<float>& rOutGrid)
{
	float fFootprintX = rTemplate.fQuadFootprintX;
	float fFootprintY = rTemplate.fQuadFootprintY;
	float fHalfX = 0.5f * fFootprintX;
	float fHalfY = 0.5f * fFootprintY;

	// Negated rotation maps cell-local positions into the island's local frame, matching GlobalElevation.
	common::SinCos rotation = common::DeterministicSinCos(-rPlacement.fRotation);
	float fCosine = rotation.fCos;
	float fSine = rotation.fSin;

	// Cell-local AABB of the rotated quad: the 4 corners of the rotated footprint, projected onto X/Y.
	float fAbsoluteCosine = std::abs(fCosine);
	float fAbsoluteSine = std::abs(fSine);
	float fAxisAlignedBoundingBoxHalfX = fAbsoluteCosine * fHalfX + fAbsoluteSine * fHalfY;
	float fAxisAlignedBoundingBoxHalfY = fAbsoluteSine * fHalfX + fAbsoluteCosine * fHalfY;
	float fAxisAlignedBoundingBoxMinimumX = rPlacement.f2WorldPosition.x - fAxisAlignedBoundingBoxHalfX;
	float fAxisAlignedBoundingBoxMaximumX = rPlacement.f2WorldPosition.x + fAxisAlignedBoundingBoxHalfX;
	float fAxisAlignedBoundingBoxMinimumY = rPlacement.f2WorldPosition.y - fAxisAlignedBoundingBoxHalfY;
	float fAxisAlignedBoundingBoxMaximumY = rPlacement.f2WorldPosition.y + fAxisAlignedBoundingBoxHalfY;

	// Clamp AABB to this cell's grid index range. Texel center at (ix + 0.5) * pitch.
	int64_t iMinimumGridX = common::ClampGridIndex((fAxisAlignedBoundingBoxMinimumX - kfCellOriginX) / kfGridPitchX - 0.5f, kiElevationGridDimension);
	int64_t iMaximumGridX = common::ClampGridIndex((fAxisAlignedBoundingBoxMaximumX - kfCellOriginX) / kfGridPitchX - 0.5f, kiElevationGridDimension);
	int64_t iMinimumGridY = common::ClampGridIndex((fAxisAlignedBoundingBoxMinimumY - kfCellOriginY) / kfGridPitchY - 0.5f, kiElevationGridDimension);
	int64_t iMaximumGridY = common::ClampGridIndex((fAxisAlignedBoundingBoxMaximumY - kfCellOriginY) / kfGridPitchY - 0.5f, kiElevationGridDimension);

	float fHeightmapMaximumU = static_cast<float>(rTemplate.iHeightmapWidth - 1);
	float fHeightmapMaximumV = static_cast<float>(rTemplate.iHeightmapHeight - 1);
	float fInverseFootprintX = 1.0f / fFootprintX;
	float fInverseFootprintY = 1.0f / fFootprintY;

	for (int64_t j = iMinimumGridY; j <= iMaximumGridY; ++j)
	{
		float fTexelY = kfCellOriginY + (static_cast<float>(j) + 0.5f) * kfGridPitchY;
		float fDeltaY = fTexelY - rPlacement.f2WorldPosition.y;
		int64_t iFirst = std::max(iMinimumGridX, rRowSpans.at(j).first);
		int64_t iEnd = std::min(iMaximumGridX + 1, rRowSpans.at(j).second);
		for (int64_t i = iFirst; i < iEnd; ++i)
		{
			float fTexelX = kfCellOriginX + (static_cast<float>(i) + 0.5f) * kfGridPitchX;
			float fDeltaX = fTexelX - rPlacement.f2WorldPosition.x;
			float fSample = 0.0f;
			if (!SamplePlacementHeightmap<true>(fDeltaX, fDeltaY, fCosine, fSine, fFootprintX, fFootprintY, fHalfX, fHalfY, rTemplate.puiHeightmapHalf, rTemplate.iHeightmapWidth, rTemplate.iHeightmapHeight, fInverseFootprintX, fInverseFootprintY, fHeightmapMaximumU, fHeightmapMaximumV, fSample))
			{
				continue;
			}
			float& rfCell = rOutGrid.at(static_cast<size_t>(j * kiElevationGridDimension + i));
			rfCell = std::max(rfCell, fSample);
		}
	}
}

void XM_CALLCONV IslandTerrain::BuildElevationGrid(const std::vector<IslandPlacement>& rPlacements, std::vector<float>& rOutGrid) const
{
	// Sea floor everywhere first; each placement then max-blends its footprint over the top
	// (commutative max → splat order doesn't matter, matches GlobalElevation's per-point semantics).
	rOutGrid.assign(static_cast<size_t>(kiElevationGridDimension * kiElevationGridDimension), mfSeaFloorElevation);

	for (const IslandPlacement& rPlacement : rPlacements)
	{
		BlendPlacementIntoGrid(rPlacement, mIslands.at(rPlacement.islandCrc), mElevationRowSpans, rOutGrid);
	}
}

#if defined(BT_CLIENT)
XMFLOAT2 IslandTerrain::PlacementPeakPosition(const IslandPlacement& rPlacement) const
{
	const IslandTemplate& rTemplate = mIslands.at(rPlacement.islandCrc);
	float fLocalX = (static_cast<float>(rTemplate.iPeakTexelX) / static_cast<float>(rTemplate.iHeightmapWidth - 1) - 0.5f) * rTemplate.fQuadFootprintX;
	float fLocalY = (0.5f - static_cast<float>(rTemplate.iPeakTexelY) / static_cast<float>(rTemplate.iHeightmapHeight - 1)) * rTemplate.fQuadFootprintY;

	// Transpose of the sampling rotation, which maps cell-local deltas into the island's local frame.
	common::SinCos rotation = common::DeterministicSinCos(-rPlacement.fRotation);
	float fDeltaX = fLocalX * rotation.fCos + fLocalY * rotation.fSin;
	float fDeltaY = fLocalY * rotation.fCos - fLocalX * rotation.fSin;
	return XMFLOAT2 {rPlacement.f2WorldPosition.x + fDeltaX, rPlacement.f2WorldPosition.y + fDeltaY};
}
#endif

CellElevationSampler XM_CALLCONV IslandTerrain::MakeCellElevationSampler(const CellStaticData& rStaticData) const
{
	CellElevationSampler sampler;
	sampler.fSeaFloor = mfSeaFloorElevation;
	if (rStaticData.elevationGrid.empty())
	{
		// Leave pGrid null so Sample returns fSeaFloor for an empty elevation grid.
		return sampler;
	}

	sampler.pGrid = &rStaticData.elevationGrid;
	return sampler;
}

float XM_CALLCONV CellElevationSampler::Sample(FXMVECTOR vecLocalPosition) const
{
	if (pGrid == nullptr)
	{
		return fSeaFloor;
	}

	XMFLOAT4A f4Position {};
	XMStoreFloat4A(&f4Position, vecLocalPosition);

	float fGridX = (f4Position.x - kfCellOriginX) / kfGridPitchX;
	float fGridY = (f4Position.y - kfCellOriginY) / kfGridPitchY;
	if (!IsInsideElevationGrid(fGridX, fGridY))
	{
		return fSeaFloor;
	}

	int64_t iGridX = static_cast<int64_t>(fGridX);
	int64_t iGridY = static_cast<int64_t>(fGridY);
	return pGrid->at(static_cast<size_t>(iGridY * kiElevationGridDimension + iGridX));
}

XMVECTOR XM_CALLCONV IslandTerrain::CellNormal(const CellStaticData& rStaticData, FXMVECTOR vecLocalPosition) const
{
	// 4-tap finite-difference over CellElevationSampler::Sample, each tap offset +/-2 units on X and Y (2 m, since
	// islands use 1 m = 1 engine unit); that spacing captures normals without falling below per-pixel heightmap noise.
	float fDistance = 2.0f;
	CellElevationSampler sampler = MakeCellElevationSampler(rStaticData);

	auto vecTopLeft = XMVectorAdd(vecLocalPosition, XMVectorSet(-fDistance, fDistance, 0.0f, 0.0f));
	vecTopLeft = XMVectorSetZ(vecTopLeft, sampler.Sample(vecTopLeft));
	auto vecTopRight = XMVectorAdd(vecLocalPosition, XMVectorSet(fDistance, fDistance, 0.0f, 0.0f));
	vecTopRight = XMVectorSetZ(vecTopRight, sampler.Sample(vecTopRight));
	auto vecBottomLeft = XMVectorAdd(vecLocalPosition, XMVectorSet(-fDistance, -fDistance, 0.0f, 0.0f));
	vecBottomLeft = XMVectorSetZ(vecBottomLeft, sampler.Sample(vecBottomLeft));
	auto vecBottomRight = XMVectorAdd(vecLocalPosition, XMVectorSet(fDistance, -fDistance, 0.0f, 0.0f));
	vecBottomRight = XMVectorSetZ(vecBottomRight, sampler.Sample(vecBottomRight));

	return XMVector3Normalize(XMVector3Cross(XMVectorSubtract(vecTopRight, vecBottomLeft), XMVectorSubtract(vecTopLeft, vecBottomRight)));
}

} // namespace engine
