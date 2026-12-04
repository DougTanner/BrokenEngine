#include "ExportIsland.h"

#include "Island/BakeIslandIntermediates.h"
#include "Island/BeachPass.h"
#include "Island/PublishedIslandBake.h"
#include "Texture/Texture.h"
#include "FileManager.h"

// Compile-time guard: each island texture-intermediate filename constant (ExportIsland.h) must end
// with the canonical suffix for the VkFormat its Save call / CRC build pairs it with, so the constant
// and the format can't silently drift (a mismatch would dangle the island-header texture CRC).
static_assert(std::string_view(kpcIslandAmbientOcclusion).ends_with(TextureIntermediateSuffix(VK_FORMAT_BC4_UNORM_BLOCK)));
static_assert(std::string_view(kpcIslandColor).ends_with(TextureIntermediateSuffix(VK_FORMAT_BC7_UNORM_BLOCK)));
static_assert(std::string_view(kpcIslandMasks).ends_with(TextureIntermediateSuffix(VK_FORMAT_BC7_UNORM_BLOCK)));
static_assert(std::string_view(kpcIslandNormals).ends_with(TextureIntermediateSuffix(VK_FORMAT_BC5_UNORM_BLOCK)));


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
	int64_t iPeakTexelX = 0;
	int64_t iPeakTexelY = 0;
};

constexpr int64_t kiJpegSidecarQuality = 90;

// Negates shoreSdf for VK_BLEND_OP_MAX compositing and tapers offshore texels (shoreSdf > 0) toward
// -common::kfShoreSdfMaxMeters over an outer border margin so crop edges match the render-target clear.
// Inland texels (shoreSdf <= 0) stay untapered.
static void NegateAndTaperShoreDistanceEdges(std::span<float> shoreDistance, int64_t iWidth, int64_t iHeight, float fMetersPerTexel)
{
	static constexpr float kfShoreDistanceEdgeTaperMeters = 2.0f;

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
				if (fEdgeDistanceMeters < kfShoreDistanceEdgeTaperMeters)
				{
					float fT = Smoothstep(0.0f, kfShoreDistanceEdgeTaperMeters, fEdgeDistanceMeters);
					fNegatedShoreDistance = std::lerp(-common::kfShoreSdfMaxMeters, fNegatedShoreDistance, fT);
				}
			}
			rfValue = fNegatedShoreDistance;
		}
	}
}


// Convex hull (Andrew's monotone chain) of the island's valid area — the pixels at or above
// common::kfUnderwaterMaskThresholdMeters, the same cut line the texture masking uses. Per heightmap
// row we keep only the leftmost and rightmost qualifying pixel: the hull of those row extremes equals
// the hull of all qualifying pixels (any interior same-row pixel is a convex combination of its two
// extremes), so candidates stay O(H) rather than O(W·H). Pixels map to island-local meters via
// GlobalElevation's UV convention (origin at center, +Y north), matching cpuMeshPositions' frame.
// Output (rOut.cpuValidAreaVertices) is a CCW hull as flat float XY pairs; fewer than 3 hull vertices
// yields an empty hull.
static void BuildValidAreaHull(ExportedIsland& rOut)
{
	int64_t iWidth = rOut.iHeightmapWidth;
	int64_t iHeight = rOut.iHeightmapHeight;
	float fFootprintX = rOut.fWorldFootprintXMeters;
	float fFootprintY = rOut.fWorldFootprintYMeters;

	auto PixelToLocal = [&](int64_t iX, int64_t iY)
	{
		float fLocalX = (static_cast<float>(iX) / static_cast<float>(iWidth - 1) - 0.5f) * fFootprintX;
		float fLocalY = (0.5f - static_cast<float>(iY) / static_cast<float>(iHeight - 1)) * fFootprintY;
		return XMFLOAT2 {fLocalX, fLocalY};
	};

	std::vector<XMFLOAT2> candidates;
	candidates.reserve(static_cast<size_t>(iHeight) * 2);
	for (int64_t i = 0; i < iHeight; ++i)
	{
		int64_t iLeft = -1;
		int64_t iRight = -1;
		for (int64_t j = 0; j < iWidth; ++j)
		{
			if (rOut.cpuHeightmapData.at(static_cast<size_t>(i) * static_cast<size_t>(iWidth) + static_cast<size_t>(j)) >= common::kfUnderwaterMaskThresholdMeters)
			{
				if (iLeft < 0)
				{
					iLeft = j;
				}
				iRight = j;
			}
		}
		if (iLeft < 0)
		{
			continue;
		}
		candidates.push_back(PixelToLocal(iLeft, i));
		if (iRight != iLeft)
		{
			candidates.push_back(PixelToLocal(iRight, i));
		}
	}

	std::vector<XMFLOAT2> hull = common::BuildConvexHull(candidates);
	if (std::ssize(hull) < 3)
	{
		return;
	}

	rOut.iValidAreaVertexCount = std::ssize(hull);
	rOut.cpuValidAreaVertices.reserve(static_cast<size_t>(std::ssize(hull) * 2));
	for (const XMFLOAT2& rVert : hull)
	{
		rOut.cpuValidAreaVertices.insert(rOut.cpuValidAreaVertices.end(), {rVert.x, rVert.y});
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

// Shared encode tail: mask invisible underwater texels flat, build the BC mip chain, write the
// committed intermediate, then the debug JPEG sidecar. Each caller still constructs / crops / packs
// its own Texture and holds Texture::sEncodeMutex; only this trailing sequence is shared.
static void MaskMipSaveTexture(Texture& rTexture, const std::vector<float>& rHeightmapData, int64_t iElevationWidth, int64_t iElevationHeight, int64_t iMaskDivisor, const float (&rFlatValues)[4], VkFormat vkFormat, const std::filesystem::path& rSavePath, TextureOptions_t saveOptions, const std::filesystem::path& rJpegPath, TextureOptions_t jpegOptions)
{
	rTexture.MaskByHeightmap(rHeightmapData, iElevationWidth, iElevationHeight, iMaskDivisor, common::kfUnderwaterMaskThresholdMeters, rFlatValues);
	rTexture.MakeMipmaps(vkFormat);
	rTexture.Save(rSavePath, vkFormat, saveOptions);
	rTexture.SaveJpegSidecar(rJpegPath, kiJpegSidecarQuality, jpegOptions);
}

// Loads the four grayscale material-mask PNGs (Rock/Sand/Snow/Flow), packs them into one BC7 RGBA texture
// cropped + 4x downsampled to match the heightmap footprint, and saves it. Serialized behind
// Texture::sEncodeMutex like the other island textures.
static void EncodeMaterialMasks(const std::filesystem::path& rInputPath, const std::filesystem::path& rTextureSourceDirectory, const std::filesystem::path& rDiagnosticsDirectory, const BakedDimensions& rBaked, const std::vector<float>& rHeightmapData, int64_t iElevationWidth, int64_t iElevationHeight)
{
	std::lock_guard<std::mutex> lock(Texture::sEncodeMutex);

	const char* pcMaskNames[4] = {"Rock.png", "Sand.png", "Snow.png", "Flow.png"};
	stbi_uc* ppMaskPixels[4] = {};
	int64_t iMaskWidth = 0;
	int64_t iMaskHeight = 0;
	common::ScopedLambda freeMaskPixels([&]()
	{
		for (stbi_uc* pPixels : ppMaskPixels)
		{
			if (pPixels != nullptr)
			{
				stbi_image_free(pPixels);
			}
		}
	});

	for (int64_t i = 0; i < 4; ++i)
	{
		int iWidth = 0;
		int iHeight = 0;
		int iChannelsInFile = 0;
		ppMaskPixels[i] = stbi_load(reinterpret_cast<const char*>((rTextureSourceDirectory / pcMaskNames[i]).u8string().c_str()), &iWidth, &iHeight, &iChannelsInFile, STBI_grey);
		ASSERT(ppMaskPixels[i] != nullptr);
		if (i == 0)
		{
			iMaskWidth = iWidth;
			iMaskHeight = iHeight;
		}
		else
		{
			ASSERT(iWidth == iMaskWidth && iHeight == iMaskHeight);
		}
	}

	std::vector<std::byte> packedRgba(static_cast<size_t>(iMaskWidth) * static_cast<size_t>(iMaskHeight) * 4);
	int64_t iPixelCount = static_cast<int64_t>(iMaskWidth) * static_cast<int64_t>(iMaskHeight);
	for (int64_t i = 0; i < iPixelCount; ++i)
	{
		packedRgba.at(i * 4 + 0) = std::byte {ppMaskPixels[0][i]};
		packedRgba.at(i * 4 + 1) = std::byte {ppMaskPixels[1][i]};
		packedRgba.at(i * 4 + 2) = std::byte {ppMaskPixels[2][i]};
		packedRgba.at(i * 4 + 3) = std::byte {ppMaskPixels[3][i]};
	}

	Texture texture(packedRgba.data(), iMaskWidth, iMaskHeight, 4);
	texture.Crop(rBaked.iCropX, rBaked.iCropY, rBaked.iCropWidth, rBaked.iCropHeight);
	// Downsize matches the elevation reduction set by kiElevationDivisor. The bake's kiCropAlignment keeps
	// the downsized mask BC-block aligned.
	texture.Downsize(2);
	// Post-Downsize dims (cropW/4 × cropH/4) match the heightmap exactly, so divisor = 1. All four
	// mask channels go to zero underwater (no rock/sand/snow/flow override below the cut line).
	const float pfFlatMasks[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	// kVerifyNoAlpha omitted: A channel carries real data (Flow mask).
	MaskMipSaveTexture(texture, rHeightmapData, iElevationWidth, iElevationHeight, 1, pfFlatMasks, VK_FORMAT_BC7_UNORM_BLOCK, rInputPath / kpcIslandMasks, {}, rDiagnosticsDirectory / "Masks.jpg", {});
}

// Reads MeshProcessed.bin ([int32 vertexCount, int32 indexCount, float3 positions, uint32 indices]) into
// rOut, stripping Z so only float2 XY pairs are kept (Terrain.vert re-derives Z from the elevation sampler).
static void ReadProcessedMesh(const std::filesystem::path& rIntermediatesDir, ExportedIsland& rOut)
{
	std::filesystem::path meshFile = rIntermediatesDir / "MeshProcessed.bin";
	std::ifstream meshStream(meshFile, std::ios::binary);
	if (!meshStream)
	{
		throw std::runtime_error(std::format("Failed to open processed mesh file \"{}\".", meshFile.string()));
	}

	static constexpr int64_t kiMeshHeaderBytes = static_cast<int64_t>(sizeof(int32_t)) * 2;
	uintmax_t uiMeshFileBytes = std::filesystem::file_size(meshFile);

	int32_t iMeshVertexCount = 0;
	int32_t iMeshIndexCount = 0;
	if (!meshStream.read(reinterpret_cast<char*>(&iMeshVertexCount), sizeof(iMeshVertexCount))
	 || meshStream.gcount() != static_cast<std::streamsize>(sizeof(iMeshVertexCount))
	 || !meshStream.read(reinterpret_cast<char*>(&iMeshIndexCount), sizeof(iMeshIndexCount))
	 || meshStream.gcount() != static_cast<std::streamsize>(sizeof(iMeshIndexCount)))
	{
		throw std::runtime_error(std::format("Failed to read the processed mesh header from \"{}\".", meshFile.string()));
	}
	if (iMeshVertexCount < 0 || iMeshIndexCount < 0)
	{
		throw std::runtime_error(std::format("Processed mesh file \"{}\" declares negative counts (vertices {}, indices {}).", meshFile.string(), iMeshVertexCount, iMeshIndexCount));
	}
	if (iMeshVertexCount == 0)
	{
		throw std::runtime_error(std::format("Processed mesh file \"{}\" declares empty mesh data (vertices {}, indices {}).", meshFile.string(), iMeshVertexCount, iMeshIndexCount));
	}
	if (iMeshIndexCount == 0)
	{
		throw std::runtime_error(std::format("Processed mesh file \"{}\" declares empty mesh data (vertices {}, indices {}).", meshFile.string(), iMeshVertexCount, iMeshIndexCount));
	}
	if (iMeshIndexCount % 3 != 0)
	{
		throw std::runtime_error(std::format("Processed mesh file \"{}\" declares {} indices, which does not form complete triangles.", meshFile.string(), iMeshIndexCount));
	}

	int64_t iVertexCount = iMeshVertexCount;
	int64_t iIndexCount = iMeshIndexCount;
	int64_t iPositionElementCount = iVertexCount * 3;
	int64_t iPositionBytes = iPositionElementCount * static_cast<int64_t>(sizeof(float));
	int64_t iMeshPositionElementCount = iVertexCount * 2;
	int64_t iIndexBytes = iIndexCount * static_cast<int64_t>(sizeof(uint32_t));
	int64_t iExpectedFileBytes = kiMeshHeaderBytes + iPositionBytes + iIndexBytes;
	if (uiMeshFileBytes != static_cast<uintmax_t>(iExpectedFileBytes))
	{
		throw std::runtime_error(std::format("Processed mesh file \"{}\" is {} bytes; expected {} bytes for {} vertices and {} indices.", meshFile.string(), uiMeshFileBytes, iExpectedFileBytes, iMeshVertexCount, iMeshIndexCount));
	}

	std::vector<float> meshPositionsXYZ(static_cast<size_t>(iPositionElementCount));
	std::vector<float> meshPositions(static_cast<size_t>(iMeshPositionElementCount));
	std::vector<uint32_t> meshIndices(static_cast<size_t>(iIndexCount));
	if (!meshStream.read(reinterpret_cast<char*>(meshPositionsXYZ.data()), static_cast<std::streamsize>(iPositionBytes)) || meshStream.gcount() != static_cast<std::streamsize>(iPositionBytes))
	{
		throw std::runtime_error(std::format("Failed to read processed mesh positions from \"{}\".", meshFile.string()));
	}
	if (!meshStream.read(reinterpret_cast<char*>(meshIndices.data()), static_cast<std::streamsize>(iIndexBytes)) || meshStream.gcount() != static_cast<std::streamsize>(iIndexBytes))
	{
		throw std::runtime_error(std::format("Failed to read processed mesh indices from \"{}\".", meshFile.string()));
	}
	for (int64_t i = 0; i < iVertexCount; ++i)
	{
		const float* pfPosition = meshPositionsXYZ.data() + i * 3;
		if (!std::isfinite(pfPosition[0]))
		{
			throw std::runtime_error(std::format("Processed mesh file \"{}\" vertex {} has a non-finite position ({}, {}, {}).", meshFile.string(), i, pfPosition[0], pfPosition[1], pfPosition[2]));
		}
		if (!std::isfinite(pfPosition[1]))
		{
			throw std::runtime_error(std::format("Processed mesh file \"{}\" vertex {} has a non-finite position ({}, {}, {}).", meshFile.string(), i, pfPosition[0], pfPosition[1], pfPosition[2]));
		}
		if (!std::isfinite(pfPosition[2]))
		{
			throw std::runtime_error(std::format("Processed mesh file \"{}\" vertex {} has a non-finite position ({}, {}, {}).", meshFile.string(), i, pfPosition[0], pfPosition[1], pfPosition[2]));
		}
	}
	for (int64_t i = 0; i < iIndexCount; ++i)
	{
		if (meshIndices.at(static_cast<size_t>(i)) >= iVertexCount)
		{
			throw std::runtime_error(std::format("Processed mesh file \"{}\" index {} references vertex {}, but the vertex count is {}.", meshFile.string(), i, meshIndices.at(static_cast<size_t>(i)), iVertexCount));
		}
	}

	rOut.iMeshVertexCount = iMeshVertexCount;
	rOut.iMeshIndexCount = iMeshIndexCount;
	rOut.cpuMeshPositions = std::move(meshPositions);
	rOut.cpuMeshIndices = std::move(meshIndices);
	for (int64_t i = 0; i < iMeshVertexCount; ++i)
	{
		rOut.cpuMeshPositions.at(i * 2)     = meshPositionsXYZ.at(i * 3) * common::kfIslandScale;
		rOut.cpuMeshPositions.at(i * 2 + 1) = meshPositionsXYZ.at(i * 3 + 1) * common::kfIslandScale;
	}
}

// Decodes mip 2 of a leaf's BC texture intermediate: the texture is encoded from the crop, kiElevationDivisor
// times the heightmap, so mip 2 matches the heightmap sample for sample.
static std::vector<uint8_t> DecodeIslandTextureMip2(const std::filesystem::path& rFile, VkFormat vkFormat, int64_t iHeightmapWidth, int64_t iHeightmapHeight)
{
	std::vector<std::byte> fileBytes = common::ReadEntireFile(rFile);
	TextureIntermediateHeader header = ReadTextureIntermediateHeader(fileBytes);
	// 15 is the mip ceiling ExportTexture enforces on the same intermediate.
	if (!header.bHadMagic || std::ssize(fileBytes) <= header.iPayloadOffset || header.iWidth != iHeightmapWidth * kiElevationDivisor
	 || header.iHeight != iHeightmapHeight * kiElevationDivisor || header.iMipCount < 3 || header.iMipCount > 15)
	{
		throw std::runtime_error(std::format("Island texture \"{}\" declares {}x{} with {} mips; expected a magic-prefixed {}x{} intermediate with 3 to 15 mips.", rFile.string(), header.iWidth, header.iHeight, header.iMipCount, iHeightmapWidth * kiElevationDivisor, iHeightmapHeight * kiElevationDivisor));
	}

	int64_t iInflatedSize = common::ComputeImageByteSize(vkFormat, header.iWidth, header.iHeight, header.iMipCount, 1, 1);
	int64_t iPayloadSize = std::ssize(fileBytes) - header.iPayloadOffset;
	if (!std::in_range<uLong>(iInflatedSize) || !std::in_range<uLong>(iPayloadSize))
	{
		throw std::runtime_error(std::format("Island texture \"{}\" has a {}-byte payload inflating to {} bytes, beyond zlib's size range.", rFile.string(), iPayloadSize, iInflatedSize));
	}
	std::vector<std::byte> inflated(static_cast<size_t>(iInflatedSize));
	uLongf uiInflatedSize = static_cast<uLongf>(iInflatedSize);
	int64_t iZlibResult = uncompress(reinterpret_cast<Bytef*>(inflated.data()), &uiInflatedSize, reinterpret_cast<const Bytef*>(fileBytes.data() + header.iPayloadOffset), static_cast<uLong>(iPayloadSize));
	if (iZlibResult != Z_OK || static_cast<int64_t>(uiInflatedSize) != iInflatedSize)
	{
		throw std::runtime_error(std::format("Island texture \"{}\" failed to inflate to its {}-byte mip chain (zlib result {}, {} bytes).", rFile.string(), iInflatedSize, iZlibResult, uiInflatedSize));
	}

	// The exact fill of a chain of at least three mips keeps mip 2 inside the inflated bytes.
	int64_t iMip2Offset = common::ComputeImageByteSize(vkFormat, header.iWidth, header.iHeight, 2, 1, 1);
	return DecodeBcnToRgba8(inflated.data() + iMip2Offset, iHeightmapWidth, iHeightmapHeight, vkFormat);
}

// Builds the map picture from the leaf's encoded Color and AO. Each thumbnail texel covers a block of heightmap
// samples: alpha is the fraction at or above the underwater mask threshold, and RGB the mean of Color times AO
// over only those samples, because underwater texels are already masked to black and straight-alpha blending
// would darken the coastline a second time.
static void BuildIslandThumbnail(const std::filesystem::path& rInputPath, const BakedDimensions& rBaked, ExportedIsland& rOut)
{
	// The leaf's share of the route picture on each axis: integer ceiling, rounded up to a multiple of 4.
	rOut.iThumbnailWidth = common::RoundUp<int64_t, 4>((rBaked.iCropWidth * common::kiIslandThumbnailRouteSize + rBaked.iFullTexturePixels - 1) / rBaked.iFullTexturePixels);
	rOut.iThumbnailHeight = common::RoundUp<int64_t, 4>((rBaked.iCropHeight * common::kiIslandThumbnailRouteSize + rBaked.iFullTexturePixels - 1) / rBaked.iFullTexturePixels);
	int64_t iHeightmapWidth = rOut.iHeightmapWidth;
	int64_t iHeightmapHeight = rOut.iHeightmapHeight;
	if (iHeightmapWidth < rOut.iThumbnailWidth || iHeightmapHeight < rOut.iThumbnailHeight)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" heightmap {}x{} is smaller than its {}x{} thumbnail.", rInputPath.string(), iHeightmapWidth, iHeightmapHeight, rOut.iThumbnailWidth, rOut.iThumbnailHeight));
	}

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

// bEncodeTextures gates only the four BC encodes below. Everything else here feeds the chunk payload
// and runs unconditionally, so a texture reuse still produces a complete ExportedIsland.
static void ExportIslandData(const std::filesystem::path& rInputPath, ExportedIsland& rOut, bool bEncodeTextures)
{
	// Source geometry is canonical; raw cache textures are read only for an authorized encode.
	BakedDimensions baked = ReadBakedDimensions(rInputPath);
	if (baked.iFullTexturePixels <= 0 || !std::in_range<int32_t>(baked.iFullTexturePixels) || baked.iCropX < 0 || baked.iCropY < 0
	 || baked.iCropWidth < 2 * kiElevationDivisor || baked.iCropHeight < 2 * kiElevationDivisor || !std::in_range<int32_t>(baked.iCropWidth)
	 || !std::in_range<int32_t>(baked.iCropHeight) || baked.iCropWidth % kiElevationDivisor != 0
	 || baked.iCropHeight % kiElevationDivisor != 0 || baked.iCropX > std::numeric_limits<int64_t>::max() - baked.iCropWidth
	 || baked.iCropY > std::numeric_limits<int64_t>::max() - baked.iCropHeight || baked.iCropX + baked.iCropWidth > baked.iFullTexturePixels
	 || baked.iCropY + baked.iCropHeight > baked.iFullTexturePixels)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" has invalid crop dimensions: crop ({},{} + {}x{}) in full texture {}.", rInputPath.string(), baked.iCropX, baked.iCropY, baked.iCropWidth, baked.iCropHeight, baked.iFullTexturePixels));
	}
	if (!std::isfinite(baked.fWidthMeters) || baked.fWidthMeters <= 0.0f || !std::isfinite(baked.fHeightMeters)
	 || baked.fHeightMeters <= 0.0f || !std::isfinite(baked.fElevationMeters) || baked.fElevationMeters <= 0.0f)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" has invalid world dimensions: {}x{} m footprint, {} m elevation.", rInputPath.string(), baked.fWidthMeters, baked.fHeightMeters, baked.fElevationMeters));
	}

	int64_t iCropPixelCount = baked.iCropWidth * baked.iCropHeight;
	if (iCropPixelCount > std::numeric_limits<int64_t>::max() / 4)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" crop dimensions are too large for texture pixels.", rInputPath.string()));
	}
	std::filesystem::path intermediatesDirectory = GetIslandCachePath(rInputPath);
	std::filesystem::path textureSourceDirectory = intermediatesDirectory.parent_path();
	std::filesystem::path diagnosticsDirectory = GetIslandDiagnosticsPath(rInputPath);
	rOut.fWorldFootprintXMeters = baked.fWidthMeters * common::kfIslandScale;
	rOut.fWorldFootprintYMeters = baked.fHeightMeters * common::kfIslandScale;
	rOut.fWorldElevationMeters = baked.fElevationMeters;
	int64_t iElevationWidth = baked.iCropWidth / kiElevationDivisor;
	int64_t iElevationHeight = baked.iCropHeight / kiElevationDivisor;
	float fMetersPerTexelX = baked.fWidthMeters / static_cast<float>(iElevationWidth);
	float fMetersPerTexelY = baked.fHeightMeters / static_cast<float>(iElevationHeight);
	float fScaledMetersPerTexel = rOut.fWorldFootprintXMeters / static_cast<float>(iElevationWidth);
	float fPitchTolerance = 1.0e-5f * std::max(fMetersPerTexelX, fMetersPerTexelY);
	if (!std::isfinite(fMetersPerTexelX) || fMetersPerTexelX <= 0.0f || !std::isfinite(fMetersPerTexelY) || fMetersPerTexelY <= 0.0f
	 || std::abs(fMetersPerTexelX - fMetersPerTexelY) > fPitchTolerance || !std::isfinite(rOut.fWorldFootprintXMeters)
	 || !std::isfinite(rOut.fWorldFootprintYMeters) || !std::isfinite(fScaledMetersPerTexel) || fScaledMetersPerTexel <= 0.0f)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" has invalid or unequal texel pitch: {}x{} m/texel (scaled {} m/texel).", rInputPath.string(), fMetersPerTexelX, fMetersPerTexelY, fScaledMetersPerTexel));
	}
	int64_t iElevationPixelCount = iElevationWidth * iElevationHeight;
	int64_t iElevationBytes = iElevationPixelCount * static_cast<int64_t>(sizeof(float));

	// Read the downsampled engine-meter elevation up front so it can drive both the per-texture
	// underwater mask (below) and the chunk payload heightmap (further down). Same buffer, single
	// read.
	std::filesystem::path elevationFile = rInputPath / "Elevation.r32";
	std::ifstream rawStream(elevationFile, std::ios::in | std::ios::binary);
	if (!rawStream)
	{
		throw std::runtime_error(std::format("Failed to open island elevation file \"{}\".", elevationFile.string()));
	}
	uintmax_t uiActualElevationBytes = std::filesystem::file_size(elevationFile);
	if (uiActualElevationBytes != static_cast<uintmax_t>(iElevationBytes))
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" elevation file is {} bytes; expected {} bytes for {}x{} float32.", elevationFile.string(), uiActualElevationBytes, iElevationBytes, iElevationWidth, iElevationHeight));
	}
	rOut.cpuHeightmapData.resize(static_cast<size_t>(iElevationPixelCount));
	if (!rawStream.read(reinterpret_cast<char*>(rOut.cpuHeightmapData.data()), static_cast<std::streamsize>(iElevationBytes)) || rawStream.gcount() != static_cast<std::streamsize>(iElevationBytes))
	{
		throw std::runtime_error(std::format("Failed to read complete island elevation file \"{}\".", elevationFile.string()));
	}
	rOut.iHeightmapWidth = iElevationWidth;
	rOut.iHeightmapHeight = iElevationHeight;
	for (const auto& [i, rfSample] : std::views::enumerate(std::as_const(rOut.cpuHeightmapData)))
	{
		if (!std::isfinite(rfSample))
		{
			throw std::runtime_error(std::format("Island leaf \"{}\" elevation sample {} at texel ({}, {}) is not finite.", elevationFile.string(), rfSample, i % iElevationWidth, i / iElevationWidth));
		}
	}

	ApplyBeachPass(rOut.cpuHeightmapData, iElevationWidth, iElevationHeight, fMetersPerTexelX);

	// Only land scales: the sea floor and underwater mask threshold are constants at or below 0, so
	// the masks, and with them the tracked BC textures, stay byte-identical.
	for (float& rfSample : rOut.cpuHeightmapData)
	{
		if (rfSample > 0.0f)
		{
			rfSample *= common::kfIslandScale;
		}
	}

	auto peakIterator = std::ranges::max_element(rOut.cpuHeightmapData);
	int64_t iPeakIndex = peakIterator - rOut.cpuHeightmapData.begin();
	rOut.fPeakHeightMeters = *peakIterator;
	rOut.iPeakTexelX = iPeakIndex % iElevationWidth;
	rOut.iPeakTexelY = iPeakIndex / iElevationWidth;
	// The samples were read finite, so this catches a sample the island scale overflowed.
	if (!std::isfinite(rOut.fPeakHeightMeters))
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" elevation peak {} at texel ({}, {}) is not finite.", rInputPath.string(), rOut.fPeakHeightMeters, rOut.iPeakTexelX, rOut.iPeakTexelY));
	}
	if (!std::in_range<uint16_t>(rOut.iPeakTexelX) || !std::in_range<uint16_t>(rOut.iPeakTexelY))
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" elevation peak texel ({}, {}) does not fit 16 bits.", rInputPath.string(), rOut.iPeakTexelX, rOut.iPeakTexelY));
	}

	rOut.cpuNegatedShoreDistanceData = ComputeSignedShoreDistance(rOut.cpuHeightmapData, iElevationWidth, iElevationHeight, fScaledMetersPerTexel);
	NegateAndTaperShoreDistanceEdges(rOut.cpuNegatedShoreDistanceData, iElevationWidth, iElevationHeight, fScaledMetersPerTexel);

	// Convex hull of the valid (above-threshold) region — same heightmap + threshold as the texture
	// masking. Packed into the chunk payload after the mesh (see Export()); debug render draws it.
	BuildValidAreaHull(rOut);
	if (rOut.iValidAreaVertexCount < 3)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" has a valid-area hull with {} vertices; at least 3 are required.", rInputPath.string(), rOut.iValidAreaVertexCount));
	}

	VerifyHullCcwConvex(rOut);

	// Per-island mesh: BakeIslandIntermediates wrote MeshProcessed.bin with [int32 vertexCount,
	// int32 indexCount, float3 positions, uint32 indices]. Strip Z here — Terrain.vert re-derives
	// it from the elevation sampler — and pack float2 XY pairs into the chunk payload after the
	// heightmap halfs (see Export() and IslandHeader in DataFile.h). Read it before any texture encode
	// writes a derived intermediate, so a malformed mesh cannot leave new BC outputs behind while the
	// owning job is failing.
	ReadProcessedMesh(rInputPath, rOut);
	std::filesystem::create_directories(diagnosticsDirectory);

	// Encode each intermediate as a BC-compressed mip chain in turn (MakeMipmaps walks down to the
	// BC 4-divisibility floor). sEncodeMutex serializes the BC encoder across textures while each encode
	// uses the shared bounded worker pool; the mutex also bounds source-pixel memory. A JPEG sidecar is written next to each
	// output for visual diagnosis of the bake input (mip 0 only). MaskByHeightmap runs before
	// MakeMipmaps on each so the flat-value underwater regions propagate down the mip chain via
	// the box / linear downsample naturally — the BC encoder then sees long constant runs at every
	// mip, and zlib catches the across-block repetition for free.
	if (bEncodeTextures)
	{
		{
			std::lock_guard<std::mutex> lock(Texture::sEncodeMutex);
			Texture texture(intermediatesDirectory / "AmbientOcclusion.r16", FileType::kUint16Raw, baked.iCropWidth, baked.iCropHeight);
			const float pfFlatAmbientOcclusion[4] = {0.0f, 0.0f, 0.0f, 0.0f};
			MaskMipSaveTexture(texture, rOut.cpuHeightmapData, iElevationWidth, iElevationHeight, kiElevationDivisor, pfFlatAmbientOcclusion, VK_FORMAT_BC4_UNORM_BLOCK, rInputPath / kpcIslandAmbientOcclusion, {}, diagnosticsDirectory / "AmbientOcclusion.jpg", TextureOptions::kGrayscale);
		}

		{
			std::lock_guard<std::mutex> lock(Texture::sEncodeMutex);
			Texture texture(textureSourceDirectory / "Color.png", FileType::kImage);
			texture.Crop(baked.iCropX, baked.iCropY, baked.iCropWidth, baked.iCropHeight);
			// Flat alpha stays 255 so BC7 keeps its alpha-free mode and the kVerifyNoAlpha assert
			// at Save still passes — RGB carries the underwater zero, alpha is invariant.
			const float pfFlatColor[4] = {0.0f, 0.0f, 0.0f, 255.0f};
			MaskMipSaveTexture(texture, rOut.cpuHeightmapData, iElevationWidth, iElevationHeight, kiElevationDivisor, pfFlatColor, VK_FORMAT_BC7_UNORM_BLOCK, rInputPath / kpcIslandColor, TextureOptions::kVerifyNoAlpha, diagnosticsDirectory / "Color.jpg", {});
		}

		{
			std::lock_guard<std::mutex> lock(Texture::sEncodeMutex);
			Texture texture(textureSourceDirectory / "Normals.exr", FileType::kExr);
			texture.Crop(baked.iCropX, baked.iCropY, baked.iCropWidth, baked.iCropHeight);
			// Flat (127.5, 127.5) → shader 2x-1 → (0, 0) → reconstructed Z=1 → flat tangent normal (0,0,1).
			const float pfFlatNormals[4] = {127.5f, 127.5f, 0.0f, 0.0f};
			MaskMipSaveTexture(texture, rOut.cpuHeightmapData, iElevationWidth, iElevationHeight, kiElevationDivisor, pfFlatNormals, VK_FORMAT_BC5_UNORM_BLOCK, rInputPath / kpcIslandNormals, {}, diagnosticsDirectory / "Normals.jpg", {});
		}

		// Material masks: pack Rock / Sand / Snow / Flow PNGs into a single BC7 RGBA texture cropped to
		// match Color / Normals UVs, then 4x downsampled for ~25% of Color's footprint. R=Rock, G=Sand,
		// B=Snow, A=Flow (Flow channel reserved; Terrain.frag ignores it today). Source PNGs are 8-bit
		// palette grayscale at the same dimensions as Color.png (stb decodes the palette to luminance).
		EncodeMaterialMasks(rInputPath, textureSourceDirectory, diagnosticsDirectory, baked, rOut.cpuHeightmapData, iElevationWidth, iElevationHeight);
	}

	// After the encode, so a re-encode's Color and AO feed the picture.
	BuildIslandThumbnail(rInputPath, baked, rOut);
}

std::optional<common::ChunkFlags_t> ExportIsland::Handles(const std::filesystem::directory_entry& rDirectoryEntry)
{
	// The prepass validates each route before source dimensions can identify its accepted leaves.
	if (!rDirectoryEntry.is_directory())
	{
		return std::nullopt;
	}

	// Ancestors only (parent_path) — a leaf directory itself named "Islands" must not match.
	bool bUnderIslands = std::ranges::any_of(rDirectoryEntry.path().parent_path(), [](const std::filesystem::path& rPart)
	{
		return rPart == "Islands";
	});
	if (!bUnderIslands)
	{
		return std::nullopt;
	}
	if (!std::filesystem::exists(rDirectoryEntry.path() / kpcBakedDimensionsFile))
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
	// The map thumbnail reads Color and AO. A published leaf never re-encodes them, so new bytes arriving
	// through Git must dirty the chunk here; an unpublished leaf's texture stage already re-runs Export.
	if (IsPublishedIslandLeaf(mInputPath))
	{
		for (const char* pcFile : {kpcIslandColor, kpcIslandAmbientOcclusion})
		{
			fingerprint[pcFile] = gpFileManager->mpInputFingerprintCache->Get(mInputPath / pcFile);
		}
	}
	fingerprint["beachBarCoveragePercent"] = kfBeachBarCoveragePercent;
	fingerprint["beachBarDepthMeters"] = kfBeachBarDepthMeters;
	return fingerprint.dump();
}

bool ExportIsland::HasAuthorTextureProof(const std::filesystem::path& rLeaf)
{
	try
	{
		ExportIsland island(common::ChunkFlags::kIsland, rLeaf);
		if (!island.AreTextureOutputsPresent())
		{
			return false;
		}
		std::optional<std::string> marker = ReadMarkerFile(island.GetTextureMarkerPath());
		return marker && *marker == island.GetTextureFingerprint();
	}
	catch (const std::exception&)
	{
		return false;
	}
}

std::filesystem::path ExportIsland::GetTextureMarkerPath() const
{
	// Keyed by kiTextureVersion alone, never the chunk version: a chunk-payload bump must keep reusing the
	// tracked BC textures. The marker sits beside the job's other cache entries so a cache wipe discards them together.
	std::filesystem::path markerPath = mCacheMetadataFile.parent_path();
	markerPath /= mInputPath.filename();
	markerPath += std::format(".t{}.textures", kiTextureVersion);
	return markerPath;
}

std::string ExportIsland::GetTextureFingerprint() const
{
	std::filesystem::path cacheLeafDirectory = GetIslandCachePath(mInputPath);
	std::filesystem::path cacheRouteDirectory = cacheLeafDirectory.parent_path();
	// Every input the BC encode reads, and nothing else. Elevation.r32 and BakedDimensions.json belong
	// here even though they look payload-only: the underwater mask cut line samples the leaf heightmap
	// and every crop rect comes from the dimensions JSON, so either one changing must re-encode.
	// MeshProcessed.bin is deliberately absent — the mesh reaches the chunk payload alone, so a mesh-only
	// rebake re-packs the chunk without rewriting the tracked textures.
	static constexpr const char* kpcLeafInputs[] = {"AmbientOcclusion.r16", "BakedDimensions.json", "Elevation.r32"};
	static constexpr const char* kpcRouteInputs[] = {"Color.png", "Flow.png", "Normals.exr", "Rock.png", "Sand.png", "Snow.png"};
	nlohmann::json fingerprint;
	fingerprint["textureVersion"] = kiTextureVersion;
	for (const char* pcFile : kpcLeafInputs)
	{
		fingerprint["leaf"][pcFile] = std::string_view(pcFile) == kpcBakedDimensionsFile ? GetBakedDimensionsFingerprint(cacheLeafDirectory) : gpFileManager->mpInputFingerprintCache->GetPersistent(cacheLeafDirectory / pcFile);
	}
	for (const char* pcFile : kpcRouteInputs)
	{
		fingerprint["route"][pcFile] = gpFileManager->mpInputFingerprintCache->GetPersistent(cacheRouteDirectory / pcFile);
	}
	return fingerprint.dump();
}

bool ExportIsland::AreTextureOutputsPresent() const
{
	static constexpr const char* kpcOutputs[] = {kpcIslandAmbientOcclusion, kpcIslandColor, kpcIslandMasks, kpcIslandNormals};
	return std::ranges::all_of(kpcOutputs, [this](std::string_view output)
	{
		return std::filesystem::is_regular_file(mInputPath / output);
	});
}

bool ExportIsland::AreTexturesFresh() const
{
	if (IsPublishedIslandLeaf(mInputPath))
	{
		return true;
	}

	// The BC outputs are tracked in Git, but a deleted or restored-from-elsewhere one leaves the marker
	// intact, so existence is checked independently of the fingerprint.
	if (!AreTextureOutputsPresent())
	{
		return false;
	}

	std::optional<std::string> optionalMarkerFingerprint = ReadMarkerFile(GetTextureMarkerPath());
	return optionalMarkerFingerprint.has_value() && optionalMarkerFingerprint.value() == GetTextureFingerprint();
}

bool ExportIsland::CheckDirty(const std::filesystem::path& rPackFile)
{
	// The base check compares only the chunk payload version and its input fingerprint, neither of which
	// moves when kiTextureVersion is bumped or a committed BC output is deleted. Without the texture stage
	// dirtying the job itself, RunExport would serve the cached chunk, Export would never run, and stale
	// textures would keep shipping forever.
	if (ExportJob::CheckDirty(rPackFile))
	{
		return true;
	}

	// A clean chunk cache proves these committed textures match the current inputs, so seeding the marker avoids a byte-identical rewrite.
	if (!IsPublishedIslandLeaf(mInputPath) && !std::filesystem::exists(GetTextureMarkerPath()) && AreTextureOutputsPresent())
	{
		WriteMarkerFile(GetTextureMarkerPath(), GetTextureFingerprint());
	}

	mbDirty = !AreTexturesFresh();
	return mbDirty;
}

void ExportIsland::UpdateCacheMetadata()
{
	// RunExport calls this only after Export() and the chunk write both succeeded, so the marker can only
	// ever record a complete encode. A run that reused the textures rewrites the same fingerprint.
	if (!IsPublishedIslandLeaf(mInputPath))
	{
		WriteMarkerFile(GetTextureMarkerPath(), GetTextureFingerprint());
	}
}

void ExportIsland::CleanupOnFailure()
{
	// A partially written BC output must never be adopted as fresh by a later run, and dropping the
	// primary metadata alongside it keeps the whole job unambiguously dirty (RunExport removes that file
	// only after Export returns, so a throw inside Export leaves it behind).
	std::filesystem::remove(GetTextureMarkerPath());
	std::filesystem::remove(mCacheMetadataFile);
}

void ExportIsland::Export()
{
	bool bTexturesFresh = AreTexturesFresh();
	if (bTexturesFresh)
	{
		LOG(kDefault, kDebug, "Reusing island textures for \"{}\": BC encode inputs and texture version unchanged", mInputPath.string());
	}
	else
	{
		// Texture writes are not transactional, and a kill (rather than a throw) mid-encode never reaches
		// CleanupOnFailure. Dropping the marker before the first output is touched keeps a half-written set
		// from being vouched for as current by a marker that still matches — the next run would skip the
		// encode and ship the truncated texture.
		std::filesystem::remove(GetTextureMarkerPath());
	}

	ExportedIsland exported;
	ExportIslandData(mInputPath, exported, !bTexturesFresh);

	std::filesystem::path relativeFile = mRelativeDirectory;
	relativeFile /= mInputPath.filename();

	// Quantize elevation and -shoreSdf to interleaved IEEE half-floats (RG16: R = elevation, G = -shoreSdf)
	// for the resident payload. Sample 0 is beach/sea level, so elevation precision is sub-mm near the
	// waterline (nav/gameplay) and ~0.25 m worst-case at the highest peaks. The runtime dequantizes R via
	// XMConvertHalfToFloat with a 2-half stride; hull/masks above stay full-precision (computed pre-quant).
	int64_t iSampleCount = std::ssize(exported.cpuHeightmapData);
	std::vector<uint16_t> heightmapHalf(static_cast<size_t>(iSampleCount * 2));
	DirectX::PackedVector::XMConvertFloatToHalfStream(heightmapHalf.data(), 2 * sizeof(uint16_t), exported.cpuHeightmapData.data(), sizeof(float), static_cast<size_t>(iSampleCount));
	DirectX::PackedVector::XMConvertFloatToHalfStream(heightmapHalf.data() + 1, 2 * sizeof(uint16_t), exported.cpuNegatedShoreDistanceData.data(), sizeof(float), static_cast<size_t>(iSampleCount));
	int64_t iHeightmapDataSize = std::ssize(heightmapHalf) * static_cast<int64_t>(sizeof(uint16_t));
	int64_t iMeshPositionBytes = std::ssize(exported.cpuMeshPositions) * static_cast<int64_t>(sizeof(float));
	int64_t iMeshIndexBytes = std::ssize(exported.cpuMeshIndices) * static_cast<int64_t>(sizeof(uint32_t));
	int64_t iThumbnailDimensionBytes = 2 * static_cast<int64_t>(sizeof(int32_t));
	int64_t iThumbnailPixelBytes = std::ssize(exported.thumbnailPixels);
	int64_t iValidAreaBytes = std::ssize(exported.cpuValidAreaVertices) * static_cast<int64_t>(sizeof(float));
	int64_t iUncompressedSize = iHeightmapDataSize + iMeshPositionBytes + iMeshIndexBytes + iThumbnailDimensionBytes + iThumbnailPixelBytes + iValidAreaBytes;

	// Chunk payload: [heightmap RG16 halfs][mesh positions][mesh indices][int32 thumbnail width, height]
	// [RGBA8 thumbnail][valid-area hull verts]. Runtime IslandTerrain slices these contiguously using
	// IslandHeader's count fields and the thumbnail's own dimensions.
	std::vector<std::byte> payload(static_cast<size_t>(iUncompressedSize));
	int32_t piThumbnailDimensions[2] = {static_cast<int32_t>(exported.iThumbnailWidth), static_cast<int32_t>(exported.iThumbnailHeight)};
	std::byte* pData = payload.data();
	std::memcpy(pData, heightmapHalf.data(), static_cast<size_t>(iHeightmapDataSize));
	pData += iHeightmapDataSize;
	std::memcpy(pData, exported.cpuMeshPositions.data(), static_cast<size_t>(iMeshPositionBytes));
	pData += iMeshPositionBytes;
	std::memcpy(pData, exported.cpuMeshIndices.data(), static_cast<size_t>(iMeshIndexBytes));
	pData += iMeshIndexBytes;
	std::memcpy(pData, piThumbnailDimensions, static_cast<size_t>(iThumbnailDimensionBytes));
	pData += iThumbnailDimensionBytes;
	std::memcpy(pData, exported.thumbnailPixels.data(), static_cast<size_t>(iThumbnailPixelBytes));
	pData += iThumbnailPixelBytes;
	std::memcpy(pData, exported.cpuValidAreaVertices.data(), static_cast<size_t>(iValidAreaBytes));

	std::vector<std::byte> compressed = Lz4Compress(payload);

	auto [pHeader, dataSpan] = AllocateHeaderAndData(std::ssize(compressed));
	pHeader->iUncompressedSize = iUncompressedSize;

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
	pHeader->islandHeader.uiPeakTexelX = static_cast<uint16_t>(exported.iPeakTexelX);
	pHeader->islandHeader.uiPeakTexelY = static_cast<uint16_t>(exported.iPeakTexelY);
	std::memcpy(dataSpan.data(), compressed.data(), static_cast<size_t>(std::ssize(compressed)));
}
