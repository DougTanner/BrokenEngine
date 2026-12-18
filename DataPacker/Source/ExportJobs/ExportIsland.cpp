#include "ExportIsland.h"

#include "Island/BakeIslandIntermediates.h"
#include "Island/BeachPass.h"
#include "Island/PublishedIslandBake.h"
#include "Texture/Texture.h"
#include "FileManager.h"


struct ExportedIsland
{
	std::vector<float> cpuHeightmapData;
	std::vector<float> cpuNegatedShoreDistanceData; // Negated signed distance to shore (-shoreSdf) for VK_BLEND_OP_MAX compositing.
	std::vector<float> cpuMeshPositions;   // float2 XY pairs in island-local meters (origin at center). Z is discarded — Terrain.vert re-derives it from the elevation sampler.
	std::vector<uint32_t> cpuMeshIndices;
	std::vector<float> cpuValidAreaVertices;   // float2 XY pairs in island-local meters (origin at center) — CCW convex hull of pixels at or above the underwater mask threshold.
	std::vector<uint8_t> thumbnailPixels;   // RGBA8 map picture, row 0 north.
	int64_t iThumbnailWidth = 0;
	int64_t iThumbnailHeight = 0;
	int64_t iHeightmapWidth = 0;
	int64_t iHeightmapHeight = 0;
	int64_t iMeshVertexCount = 0;
	int64_t iMeshIndexCount = 0;
	int64_t iValidAreaVertexCount = 0;
	float fWorldFootprintXMeters = 0.0f;
	float fWorldFootprintYMeters = 0.0f;
	float fWorldElevationMeters = 0.0f;
	float fPeakHeightMeters = 0.0f;
};

// Negates shoreSdf for VK_BLEND_OP_MAX compositing and tapers offshore texels (shoreSdf > 0) toward
// -common::kfShoreSdfMaxMeters over an outer border margin so crop edges match the render-target clear.
// Inland texels (shoreSdf <= 0) stay untapered.
static void NegateAndTaperShoreDistanceEdges(std::span<float> shoreDistance, int64_t iWidth, int64_t iHeight, float fMetersPerTexel)
{
	for (int64_t iY = 0; iY < iHeight; ++iY)
	{
		for (int64_t iX = 0; iX < iWidth; ++iX)
		{
			float& rfValue = shoreDistance[iY * iWidth + iX];
			float fShoreDistance = rfValue;
			float fNegatedShoreDistance = 0.0f - fShoreDistance;
			if (fShoreDistance > 0.0f)
			{
				float fEdgeDistanceMeters = static_cast<float>(std::min({iX, iY, iWidth - 1 - iX, iHeight - 1 - iY})) * fMetersPerTexel;
				if (fEdgeDistanceMeters < common::kfShoreDistanceEdgeTaperMeters)
				{
					float fT = Smoothstep(0.0f, common::kfShoreDistanceEdgeTaperMeters, fEdgeDistanceMeters);
					fNegatedShoreDistance = std::lerp(-common::kfShoreSdfMaxMeters, fNegatedShoreDistance, fT);
				}
			}
			rfValue = fNegatedShoreDistance;
		}
	}
}


// Runtime SAT (common::ConvexHullsOverlap) requires convex CCW hulls; verify the hull before
// serialization so invalid winding/convexity cannot let islands overlap at the waterline.
static void VerifyHullCcwConvex(const ExportedIsland& rOut)
{
	// cpuValidAreaVertices is interleaved x,y floats; XMFLOAT2 is a padding-free {float,float}, so
	// it aliases the same bytes as the hull vertices for the shared convexity predicate.
	ASSERT(common::IsPolygonStrictlyConvexCcw(std::span<const XMFLOAT2>(reinterpret_cast<const XMFLOAT2*>(rOut.cpuValidAreaVertices.data()), static_cast<size_t>(rOut.iValidAreaVertexCount))));
}

// Strips Z from the post-beach subdivided mesh so only scaled float2 XY pairs are packed into the
// chunk payload — Terrain.vert re-derives Z from the elevation sampler.
static void ReadProcessedMesh(const std::filesystem::path& rIntermediatesDir, std::span<const float> unscaledHeightmap, int64_t iElevationWidth, int64_t iElevationHeight, float fWidthMeters, float fHeightMeters, ExportedIsland& rOut)
{
	ProcessedMesh mesh = BuildPostBeachProcessedMesh(rIntermediatesDir, unscaledHeightmap, iElevationWidth, iElevationHeight, fWidthMeters, fHeightMeters);
	int64_t iVertexCount = std::ssize(mesh.positionsXYZ) / 3;
	int64_t iIndexCount = std::ssize(mesh.indices);
	std::vector<float> meshPositions(static_cast<size_t>(iVertexCount * 2));

	rOut.iMeshVertexCount = iVertexCount;
	rOut.iMeshIndexCount = iIndexCount;
	rOut.cpuMeshPositions = std::move(meshPositions);
	rOut.cpuMeshIndices = std::move(mesh.indices);
	float fIslandScale = common::IslandScale(ExportIsland::siIslandScalePermille);
	for (int64_t i = 0; i < iVertexCount; ++i)
	{
		rOut.cpuMeshPositions.at(static_cast<size_t>(i * 2))     = mesh.positionsXYZ.at(static_cast<size_t>(i * 3)) * fIslandScale;
		rOut.cpuMeshPositions.at(static_cast<size_t>(i * 2 + 1)) = mesh.positionsXYZ.at(static_cast<size_t>(i * 3 + 1)) * fIslandScale;
	}
}

// Decodes mip 2 of a leaf's BC texture intermediate: the texture is encoded from the crop, kiElevationDivisor
// times the heightmap, so mip 2 matches the heightmap sample for sample.
static std::vector<uint8_t> DecodeIslandTextureMip2(const std::filesystem::path& rFile, VkFormat vkFormat, int64_t iHeightmapWidth, int64_t iHeightmapHeight)
{
	gpFileManager->mpInputFingerprintCache->RequirePinned(rFile);
	std::vector<std::byte> fileBytes = common::ReadEntireFile(rFile);
	TextureIntermediateHeader header = ReadTextureIntermediateHeader(fileBytes);
	if (!header.bHadMagic || std::ssize(fileBytes) <= header.iPayloadOffset || header.iWidth != iHeightmapWidth * kiElevationDivisor
	 || header.iHeight != iHeightmapHeight * kiElevationDivisor || header.iMipCount < kiIslandThumbnailMinimumMipCount
	 || header.iMipCount > common::TextureHeader::kiMaxMipLevels)
	{
		throw std::runtime_error(std::format("Island texture \"{}\" declares {}x{} with {} mips; expected a magic-prefixed {}x{} intermediate with {} to {} mips.", rFile, header.iWidth, header.iHeight, header.iMipCount, iHeightmapWidth * kiElevationDivisor, iHeightmapHeight * kiElevationDivisor, kiIslandThumbnailMinimumMipCount, common::TextureHeader::kiMaxMipLevels));
	}

	int64_t iInflatedSize = common::ComputeImageByteSize(vkFormat, header.iWidth, header.iHeight, header.iMipCount, 1, 1);
	int64_t iPayloadSize = std::ssize(fileBytes) - header.iPayloadOffset;
	if (!std::in_range<uLong>(iPayloadSize))
	{
		throw std::runtime_error(std::format("Island texture \"{}\" has a {}-byte payload inflating to {} bytes, beyond zlib's size range.", rFile, iPayloadSize, iInflatedSize));
	}
	std::vector<std::byte> inflated(static_cast<size_t>(iInflatedSize));
	uLongf uiInflatedSize = static_cast<uLongf>(iInflatedSize);
	int64_t iZlibResult = uncompress(reinterpret_cast<Bytef*>(inflated.data()), &uiInflatedSize, reinterpret_cast<const Bytef*>(fileBytes.data() + header.iPayloadOffset), static_cast<uLong>(iPayloadSize));
	if (iZlibResult != Z_OK || static_cast<int64_t>(uiInflatedSize) != iInflatedSize)
	{
		throw std::runtime_error(std::format("Island texture \"{}\" failed to inflate to its {}-byte mip chain (zlib result {}, {} bytes).", rFile, iInflatedSize, iZlibResult, uiInflatedSize));
	}

	// The exact fill of a chain of at least three mips keeps mip 2 inside the inflated bytes.
	int64_t iMip2Offset = common::ComputeImageByteSize(vkFormat, header.iWidth, header.iHeight, 2, 1, 1);
	return DecodeBcnToRgba8(inflated.data() + iMip2Offset, iHeightmapWidth, iHeightmapHeight, vkFormat);
}

// Builds the map picture from the leaf's encoded Color and AO. Each thumbnail texel covers a block of heightmap
// samples: alpha is the fraction at or above the underwater mask threshold, and RGB the mean of Color times AO
// over only those samples, because underwater texels are already masked to black and straight-alpha blending
// would darken the coastline a second time.
static void BuildIslandThumbnail(const std::filesystem::path& rInputPath, ExportedIsland& rOut)
{
	int64_t iHeightmapWidth = rOut.iHeightmapWidth;
	int64_t iHeightmapHeight = rOut.iHeightmapHeight;

	std::vector<uint8_t> color = DecodeIslandTextureMip2(rInputPath / kpcIslandColor, VK_FORMAT_BC7_UNORM_BLOCK, iHeightmapWidth, iHeightmapHeight);
	std::vector<uint8_t> ambientOcclusion = DecodeIslandTextureMip2(rInputPath / kpcIslandAmbientOcclusion, VK_FORMAT_BC4_UNORM_BLOCK, iHeightmapWidth, iHeightmapHeight);

	rOut.thumbnailPixels.resize(static_cast<size_t>(rOut.iThumbnailWidth * rOut.iThumbnailHeight * 4));
	for (int64_t iY = 0; iY < rOut.iThumbnailHeight; ++iY)
	{
		int64_t iRowBegin = iY * iHeightmapHeight / rOut.iThumbnailHeight;
		int64_t iRowEnd = (iY + 1) * iHeightmapHeight / rOut.iThumbnailHeight;
		for (int64_t iX = 0; iX < rOut.iThumbnailWidth; ++iX)
		{
			int64_t iColumnBegin = iX * iHeightmapWidth / rOut.iThumbnailWidth;
			int64_t iColumnEnd = (iX + 1) * iHeightmapWidth / rOut.iThumbnailWidth;
			int64_t iLandCount = 0;
			int64_t piSums[3] = {};
			for (int64_t i = iRowBegin; i < iRowEnd; ++i)
			{
				for (int64_t j = iColumnBegin; j < iColumnEnd; ++j)
				{
					int64_t iSample = i * iHeightmapWidth + j;
					if (rOut.cpuHeightmapData.at(iSample) >= common::kfUnderwaterMaskThresholdMeters)
					{
						++iLandCount;
						int64_t iAmbientOcclusion = ambientOcclusion.at(iSample * 4);
						for (int64_t k = 0; k < 3; ++k)
						{
							piSums[k] += color.at(iSample * 4 + k) * iAmbientOcclusion;
						}
					}
				}
			}

			// Rounded integer means; a texel with no land stays the resize's transparent black.
			if (iLandCount > 0)
			{
				int64_t iSampleCount = (iRowEnd - iRowBegin) * (iColumnEnd - iColumnBegin);
				int64_t iDivisor = iLandCount * 255;
				int64_t iPixel = (iY * rOut.iThumbnailWidth + iX) * 4;
				for (int64_t k = 0; k < 3; ++k)
				{
					rOut.thumbnailPixels.at(iPixel + k) = static_cast<uint8_t>((piSums[k] + iDivisor / 2) / iDivisor);
				}
				rOut.thumbnailPixels.at(iPixel + 3) = static_cast<uint8_t>((iLandCount * 255 + iSampleCount / 2) / iSampleCount);
			}
		}
	}
}

static void ExportIslandData(const std::filesystem::path& rInputPath, ExportedIsland& rOut)
{
	UnscaledIslandLeaf leaf = LoadUnscaledIslandLeaf(rInputPath);
	float fIslandScale = common::IslandScale(ExportIsland::siIslandScalePermille);
	rOut.fWorldFootprintXMeters = leaf.baked.fWidthMeters * fIslandScale;
	rOut.fWorldFootprintYMeters = leaf.baked.fHeightMeters * fIslandScale;
	rOut.fWorldElevationMeters = leaf.baked.fElevationMeters;
	rOut.iHeightmapWidth = leaf.iElevationWidth;
	rOut.iHeightmapHeight = leaf.iElevationHeight;
	rOut.iThumbnailWidth = leaf.iThumbnailWidth;
	rOut.iThumbnailHeight = leaf.iThumbnailHeight;
	rOut.cpuHeightmapData = std::move(leaf.elevationMeters);
	float fScaledMetersPerTexel = rOut.fWorldFootprintXMeters / static_cast<float>(leaf.iElevationWidth);
	if (!std::isfinite(rOut.fWorldFootprintXMeters) || !std::isfinite(rOut.fWorldFootprintYMeters) || !std::isfinite(fScaledMetersPerTexel)
	 || fScaledMetersPerTexel <= 0.0f)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" has invalid scaled footprint or texel pitch: {}x{} m ({} m/texel).", rInputPath, rOut.fWorldFootprintXMeters, rOut.fWorldFootprintYMeters, fScaledMetersPerTexel));
	}

	std::filesystem::path beachColorTuningFile = GetBeachColorTuningPath();
	gpFileManager->mpInputFingerprintCache->RequirePinned(beachColorTuningFile);
	BeachColorTuning beachColorTuning = ReadBeachColorTuning(beachColorTuningFile);

	ApplyBeachPass(rOut.cpuHeightmapData, leaf.iElevationWidth, leaf.iElevationHeight, leaf.fMetersPerTexelX, false, beachColorTuning);
	std::vector<float> unscaledHeightmap = rOut.cpuHeightmapData;

	// Only land scales: the sea floor and underwater mask threshold are constants at or below 0, so
	// the masks, and with them the tracked BC textures, stay byte-identical.
	for (float& rfSample : rOut.cpuHeightmapData)
	{
		if (rfSample > 0.0f)
		{
			rfSample *= fIslandScale;
		}
	}

	auto peakIterator = std::ranges::max_element(rOut.cpuHeightmapData);
	rOut.fPeakHeightMeters = *peakIterator;
	// The samples were read finite, so this catches a sample the island scale overflowed.
	if (!std::isfinite(rOut.fPeakHeightMeters))
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" elevation peak {} is not finite.", rInputPath, rOut.fPeakHeightMeters));
	}

	rOut.cpuNegatedShoreDistanceData = ComputeSignedShoreDistance(rOut.cpuHeightmapData, leaf.iElevationWidth, leaf.iElevationHeight, fScaledMetersPerTexel);
	NegateAndTaperShoreDistanceEdges(rOut.cpuNegatedShoreDistanceData, leaf.iElevationWidth, leaf.iElevationHeight, fScaledMetersPerTexel);

	// Convex hull of the valid (above-threshold) region — same heightmap + threshold as the texture
	// masking. Packed into the chunk payload after the mesh (see Export()); debug render draws it.
	std::vector<XMFLOAT2> validAreaHull = BuildIslandValidAreaHull(rInputPath, rOut.cpuHeightmapData, rOut.iHeightmapWidth, rOut.iHeightmapHeight, rOut.fWorldFootprintXMeters, rOut.fWorldFootprintYMeters);
	rOut.iValidAreaVertexCount = std::ssize(validAreaHull);
	rOut.cpuValidAreaVertices.reserve(static_cast<size_t>(rOut.iValidAreaVertexCount * 2));
	for (const XMFLOAT2& rf2Vertex : validAreaHull)
	{
		rOut.cpuValidAreaVertices.insert(rOut.cpuValidAreaVertices.end(), {rf2Vertex.x, rf2Vertex.y});
	}

	VerifyHullCcwConvex(rOut);

	// Per-island mesh: BakeIslandIntermediates wrote MeshProcessed.bin with [int32 vertexCount,
	// int32 indexCount, float3 positions, uint32 indices]. Strip Z here — Terrain.vert re-derives
	// it from the elevation sampler — and pack float2 XY pairs into the chunk payload after the
	// heightmap halfs (see Export() and IslandHeader in DataFile.h).
	ReadProcessedMesh(rInputPath, unscaledHeightmap, leaf.iElevationWidth, leaf.iElevationHeight, leaf.baked.fWidthMeters, leaf.baked.fHeightMeters, rOut);

	BuildIslandThumbnail(rInputPath, rOut);
}

std::optional<common::ChunkFlags_t> ExportIsland::Handles(const std::filesystem::directory_entry& rDirectoryEntry)
{
	if (!rDirectoryEntry.is_directory())
	{
		return std::nullopt;
	}

	if (!IsPublishedIslandLeaf(rDirectoryEntry.path()))
	{
		return std::nullopt;
	}

	return std::optional<common::ChunkFlags_t>(common::ChunkFlags::kIsland);
}

std::string ExportIsland::GetInputFingerprint() const
{
	nlohmann::json fingerprint;
	for (const char* pcFile : {"BakedDimensions.json", "Elevation.r32", "MeshProcessed.bin"})
	{
		fingerprint[pcFile] = std::string_view(pcFile) == kpcBakedDimensionsFile ? GetBakedDimensionsFingerprint(mInputPath) : gpFileManager->mpInputFingerprintCache->Get(mInputPath / pcFile);
	}
	for (const char* pcFile : {kpcIslandColor, kpcIslandAmbientOcclusion})
	{
		fingerprint[pcFile] = gpFileManager->mpInputFingerprintCache->Get(mInputPath / pcFile);
	}
	fingerprint["beachColorTuning"] = RequirePublishedBeachColorTuningFingerprint();
	fingerprint["textureVersion"] = kiTextureVersion;
	return fingerprint.dump();
}

void ExportIsland::CleanupOnFailure()
{
	// RunExport removes the primary metadata only after Export returns, so a throw inside Export
	// leaves it behind; removing it here keeps the job dirty on the next run.
	std::filesystem::remove(GetCacheMetadataFile());
}

void ExportIsland::Export()
{
	ExportedIsland exported;
	ExportIslandData(mInputPath, exported);

	std::filesystem::path relativeFile = mRelativeDirectory;
	relativeFile /= mInputPath.filename();

	IslandChunkPayloadSizes payloadSizes = ComputeValidatedIslandChunkPayloadSizes(mInputPath, exported.iHeightmapWidth, exported.iHeightmapHeight, exported.iMeshVertexCount, exported.iMeshIndexCount, exported.iThumbnailWidth, exported.iThumbnailHeight, exported.iValidAreaVertexCount);

	// Quantize elevation and -shoreSdf to interleaved IEEE half-floats (RG16: R = elevation, G = -shoreSdf)
	// for the resident payload. Sample 0 is beach/sea level, so elevation precision is sub-mm near the
	// waterline (nav/gameplay) and ~0.25 m worst-case at the highest peaks. The runtime dequantizes R via
	// XMConvertHalfToFloat with a 2-half stride; hull/masks above stay full-precision (computed pre-quant).
	int64_t iSampleCount = std::ssize(exported.cpuHeightmapData);
	std::vector<uint16_t> heightmapHalf(static_cast<size_t>(iSampleCount * 2));
	DirectX::PackedVector::XMConvertFloatToHalfStream(heightmapHalf.data(), 2 * sizeof(uint16_t), exported.cpuHeightmapData.data(), sizeof(float), static_cast<size_t>(iSampleCount));
	DirectX::PackedVector::XMConvertFloatToHalfStream(heightmapHalf.data() + 1, 2 * sizeof(uint16_t), exported.cpuNegatedShoreDistanceData.data(), sizeof(float), static_cast<size_t>(iSampleCount));

	// Chunk payload: [heightmap RG16 halfs][mesh positions][mesh indices][int32 thumbnail width, height]
	// [RGBA8 thumbnail][valid-area hull verts]. Runtime IslandTerrain slices these contiguously using
	// IslandHeader's count fields and the thumbnail's own dimensions.
	std::vector<std::byte> payload(static_cast<size_t>(payloadSizes.iTotalBytes));
	int32_t piThumbnailDimensions[2] = {static_cast<int32_t>(exported.iThumbnailWidth), static_cast<int32_t>(exported.iThumbnailHeight)};
	std::byte* pData = payload.data();
	std::memcpy(pData, heightmapHalf.data(), static_cast<size_t>(payloadSizes.iHeightmapBytes));
	pData += payloadSizes.iHeightmapBytes;
	std::memcpy(pData, exported.cpuMeshPositions.data(), static_cast<size_t>(payloadSizes.iMeshPositionBytes));
	pData += payloadSizes.iMeshPositionBytes;
	std::memcpy(pData, exported.cpuMeshIndices.data(), static_cast<size_t>(payloadSizes.iMeshIndexBytes));
	pData += payloadSizes.iMeshIndexBytes;
	std::memcpy(pData, piThumbnailDimensions, static_cast<size_t>(payloadSizes.iThumbnailDimensionBytes));
	pData += payloadSizes.iThumbnailDimensionBytes;
	std::memcpy(pData, exported.thumbnailPixels.data(), static_cast<size_t>(payloadSizes.iThumbnailPixelBytes));
	pData += payloadSizes.iThumbnailPixelBytes;
	std::memcpy(pData, exported.cpuValidAreaVertices.data(), static_cast<size_t>(payloadSizes.iValidAreaBytes));

	std::vector<std::byte> compressed = Lz4Compress(payload);

	auto [pHeader, dataSpan] = AllocateHeaderAndData(std::ssize(compressed));
	pHeader->iUncompressedSize = payloadSizes.iTotalBytes;

	std::filesystem::path ambientOcclusionFile(relativeFile);
	ambientOcclusionFile /= kpcIslandAmbientOcclusion;
	pHeader->islandHeader.ambientOcclusionCrc = common::Crc(ambientOcclusionFile.string());

	std::filesystem::path colorsFile(relativeFile);
	colorsFile /= kpcIslandColor;
	pHeader->islandHeader.colorsCrc = common::Crc(colorsFile.string());

	std::filesystem::path normalsFile(relativeFile);
	normalsFile /= kpcIslandNormals;
	pHeader->islandHeader.normalsCrc = common::Crc(normalsFile.string());

	std::filesystem::path masksFile(relativeFile);
	masksFile /= kpcIslandMasks;
	pHeader->islandHeader.masksCrc = common::Crc(masksFile.string());

	pHeader->islandHeader.iHeightmapWidth = static_cast<int32_t>(exported.iHeightmapWidth);
	pHeader->islandHeader.iHeightmapHeight = static_cast<int32_t>(exported.iHeightmapHeight);
	pHeader->islandHeader.fWorldFootprintXMeters = exported.fWorldFootprintXMeters;
	pHeader->islandHeader.fWorldFootprintYMeters = exported.fWorldFootprintYMeters;
	pHeader->islandHeader.fWorldElevationMeters = exported.fWorldElevationMeters;
	pHeader->islandHeader.iMeshVertexCount = static_cast<int32_t>(exported.iMeshVertexCount);
	pHeader->islandHeader.iMeshIndexCount = static_cast<int32_t>(exported.iMeshIndexCount);
	pHeader->islandHeader.iValidAreaVertexCount = static_cast<int32_t>(exported.iValidAreaVertexCount);
	pHeader->islandHeader.fPeakHeightMeters = exported.fPeakHeightMeters;
	std::memcpy(dataSpan.data(), compressed.data(), static_cast<size_t>(std::ssize(compressed)));
}
