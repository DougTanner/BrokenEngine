#include "ExportIsland.h"

#include "Island/BakeIslandIntermediates.h"
#include "Island/BeachPass.h"
#include "Island/PublishedIslandBake.h"
#include "Island/SubdivideBeachBand.h"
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
};

constexpr int64_t kiJpegSidecarQuality = 90;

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

static XMFLOAT3 SampleVectorBilinear(std::span<const XMFLOAT3> field, int64_t iWidth, int64_t iHeight, float fSampleX, float fSampleY)
{
	float fClampedX = std::clamp(fSampleX, 0.0f, static_cast<float>(iWidth - 1));
	float fClampedY = std::clamp(fSampleY, 0.0f, static_cast<float>(iHeight - 1));
	int64_t iX0 = static_cast<int64_t>(fClampedX);
	int64_t iY0 = static_cast<int64_t>(fClampedY);
	int64_t iX1 = std::min(iX0 + 1, iWidth - 1);
	int64_t iY1 = std::min(iY0 + 1, iHeight - 1);
	float fFractionX = fClampedX - static_cast<float>(iX0);
	float fFractionY = fClampedY - static_cast<float>(iY0);

	const XMFLOAT3& rf3Sample00 = field[iY0 * iWidth + iX0];
	const XMFLOAT3& rf3Sample10 = field[iY0 * iWidth + iX1];
	const XMFLOAT3& rf3Sample01 = field[iY1 * iWidth + iX0];
	const XMFLOAT3& rf3Sample11 = field[iY1 * iWidth + iX1];

	float fTopX = std::lerp(rf3Sample00.x, rf3Sample10.x, fFractionX);
	float fBottomX = std::lerp(rf3Sample01.x, rf3Sample11.x, fFractionX);
	float fTopY = std::lerp(rf3Sample00.y, rf3Sample10.y, fFractionX);
	float fBottomY = std::lerp(rf3Sample01.y, rf3Sample11.y, fFractionX);
	float fTopZ = std::lerp(rf3Sample00.z, rf3Sample10.z, fFractionX);
	float fBottomZ = std::lerp(rf3Sample01.z, rf3Sample11.z, fFractionX);
	return XMFLOAT3 {std::lerp(fTopX, fBottomX, fFractionY), std::lerp(fTopY, fBottomY, fFractionY), std::lerp(fTopZ, fBottomZ, fFractionY)};
}

static void SyncBeachAmbientOcclusion(Texture& rAmbientOcclusion, std::span<const float> geometryWeight, int64_t iElevationWidth, int64_t iElevationHeight, int64_t iDivisor)
{
	ASSERT(std::ssize(rAmbientOcclusion.mData) == 1);
	std::vector<float>& rPixels = rAmbientOcclusion.mData.at(0);
	float fInverseDivisor = 1.0f / static_cast<float>(iDivisor);
	for (int64_t iY = 0; iY < rAmbientOcclusion.miHeight; ++iY)
	{
		float fSampleY = (static_cast<float>(iY) + 0.5f) * fInverseDivisor - 0.5f;
		int64_t iRowStart = iY * rAmbientOcclusion.miWidth;
		for (int64_t iX = 0; iX < rAmbientOcclusion.miWidth; ++iX)
		{
			float fSampleX = (static_cast<float>(iX) + 0.5f) * fInverseDivisor - 0.5f;
			float fWeight = SampleFieldBilinear(geometryWeight, iElevationWidth, iElevationHeight, fSampleX, fSampleY);
			if (fWeight > 0.0f)
			{
				float* pfPixel = rPixels.data() + (iRowStart + iX) * 4;
				pfPixel[0] = std::lerp(pfPixel[0], 255.0f, fWeight);
			}
		}
	}
}

// Blends in the leaf's shallow-water sand colour, then darkens stream crossings, draws the strandline, and darkens the
// damp band, in that order. Widths and strengths exceed physical values so each reads from the RTS camera.
static void SyncBeachColor(Texture& rColor, std::span<const float> unscaledHeightmap, const BeachPassMasks& rMasks, std::span<const float> flow, int64_t iElevationWidth, int64_t iElevationHeight, int64_t iDivisor, float fMetersPerTexel)
{
	static constexpr float kpfStreamScale[3] = {0.60f, 0.62f, 0.66f};
	static constexpr float kfStreamFlowLow = 0.12f;
	static constexpr float kfStreamFlowHigh = 0.30f;
	static constexpr float kfStreamStepMeters = 2.0f;
	static constexpr float kfStreamStrength = 0.75f;
	// How far an inland channel is carried seaward across the beach, in raw meters.
	static constexpr float kfStreamCarryMeters = 30.0f;

	static constexpr float kfDampReach = 0.85f;
	static constexpr float kfDampDarken = 0.13f;

	// Swash run-up height over the foreshore slope: the berm-face distance inland of the advanced shoreline.
	static constexpr float kfRunUpDistanceMeters = 0.35f / kBeachTuning.fBeachForeshoreSlope;
	static constexpr float kpfStrandline[3] = {92.0f, 82.0f, 58.0f};

	ASSERT(std::ssize(rColor.mData) == 1);
	std::vector<float>& rPixels = rColor.mData.at(0);

	double pfSandSums[3] = {};
	int64_t iSandCount = 0;
	for (int64_t iY = 0; iY < rColor.miHeight; ++iY)
	{
		int64_t iElevationRow = (iY / iDivisor) * iElevationWidth;
		int64_t iRowStart = iY * rColor.miWidth;
		for (int64_t iX = 0; iX < rColor.miWidth; ++iX)
		{
			float fHeight = unscaledHeightmap[iElevationRow + (iX / iDivisor)];
			if (fHeight >= common::kfUnderwaterMaskThresholdMeters && fHeight < -0.25f)
			{
				const float* pfPixel = rPixels.data() + (iRowStart + iX) * 4;
				pfSandSums[0] += pfPixel[0];
				pfSandSums[1] += pfPixel[1];
				pfSandSums[2] += pfPixel[2];
				++iSandCount;
			}
		}
	}

	float pfSandColor[3] = {232.0f, 195.0f, 141.0f};
	if (iSandCount > 0)
	{
		double fInverseCount = 1.0 / static_cast<double>(iSandCount);
		pfSandColor[0] = static_cast<float>(pfSandSums[0] * fInverseCount);
		pfSandColor[1] = static_cast<float>(pfSandSums[1] * fInverseCount);
		pfSandColor[2] = static_cast<float>(pfSandSums[2] * fInverseCount);
	}

	float fInverseDivisor = 1.0f / static_cast<float>(iDivisor);
	float fInverseMetersPerTexel = 1.0f / fMetersPerTexel;
	for (int64_t iY = 0; iY < rColor.miHeight; ++iY)
	{
		float fSampleY = (static_cast<float>(iY) + 0.5f) * fInverseDivisor - 0.5f;
		float fYMeters = (0.5f * static_cast<float>(iElevationHeight) - fSampleY - 0.5f) * fMetersPerTexel;
		int64_t iRowStart = iY * rColor.miWidth;
		for (int64_t iX = 0; iX < rColor.miWidth; ++iX)
		{
			float fSampleX = (static_cast<float>(iX) + 0.5f) * fInverseDivisor - 0.5f;
			float fWeight = SampleFieldBilinear(rMasks.colorWeight, iElevationWidth, iElevationHeight, fSampleX, fSampleY);
			float fGeometryWeight = SampleFieldBilinear(rMasks.geometryWeight, iElevationWidth, iElevationHeight, fSampleX, fSampleY);
			// Both weights are zero wherever the pass left the texel alone, which is every texel when it returned early and
			// left shoreDistance and exposure empty.
			if (fWeight <= 0.0f && fGeometryWeight <= 0.0f)
			{
				continue;
			}

			float* pfPixel = rPixels.data() + (iRowStart + iX) * 4;
			if (fWeight > 0.0f)
			{
				pfPixel[0] = std::lerp(pfPixel[0], pfSandColor[0], fWeight);
				pfPixel[1] = std::lerp(pfPixel[1], pfSandColor[1], fWeight);
				pfPixel[2] = std::lerp(pfPixel[2], pfSandColor[2], fWeight);
			}

			float fXMeters = (fSampleX + 0.5f - 0.5f * static_cast<float>(iElevationWidth)) * fMetersPerTexel;
			float fDistance = SampleFieldBilinear(rMasks.shoreDistance, iElevationWidth, iElevationHeight, fSampleX, fSampleY);
			float fExposure = SampleFieldBilinear(rMasks.exposure, iElevationWidth, iElevationHeight, fSampleX, fSampleY);
			float fRunUp = kfRunUpDistanceMeters * std::lerp(0.6f, 1.6f, fExposure);
			float fBeachPresence = Smoothstep(0.0f, 0.25f, fWeight);
			float fBeachOrSeabed = std::max(fBeachPresence, Smoothstep(0.0f, 0.25f, fGeometryWeight));

			// Stream crossings: the seabed presence carries lines over the advanced beach to the waterline; the raw-height
			// gate keeps them off texels at or above the beach ceiling.
			float fZone = Smoothstep(-fRunUp - kfStreamCarryMeters, -fRunUp - 0.5f * kfStreamCarryMeters, fDistance) * Smoothstep(1.0f, 0.0f, fDistance) * fBeachOrSeabed;
			if (fZone > 0.0f)
			{
				float fRawHeight = SampleFieldBilinear(unscaledHeightmap, iElevationWidth, iElevationHeight, fSampleX, fSampleY);
				fZone *= Smoothstep(kBeachTuning.fBeachMaxHeightMeters, kBeachTuning.fBeachHeightFadeStartMeters, fRawHeight);
			}
			if (fZone > 0.0f)
			{
				// Carry each inland channel seaward across the beach along the shore normal (texel space, offshore).
				float fGradientX = SampleFieldBilinear(rMasks.shoreDistance, iElevationWidth, iElevationHeight, fSampleX + 1.0f, fSampleY) - SampleFieldBilinear(rMasks.shoreDistance, iElevationWidth, iElevationHeight, fSampleX - 1.0f, fSampleY);
				float fGradientY = SampleFieldBilinear(rMasks.shoreDistance, iElevationWidth, iElevationHeight, fSampleX, fSampleY + 1.0f) - SampleFieldBilinear(rMasks.shoreDistance, iElevationWidth, iElevationHeight, fSampleX, fSampleY - 1.0f);
				float fLength = std::sqrt(fGradientX * fGradientX + fGradientY * fGradientY);
				float fFlow = SampleFieldBilinear(flow, iElevationWidth, iElevationHeight, fSampleX, fSampleY);
				if (fLength > 1.0e-4f)
				{
					float fNormalX = fGradientX / fLength;
					float fNormalY = fGradientY / fLength;
					for (float fStepMeters = kfStreamStepMeters; fStepMeters <= kfStreamCarryMeters; fStepMeters += kfStreamStepMeters)
					{
						float fStepTexels = fStepMeters * fInverseMetersPerTexel;
						fFlow = std::max(fFlow, SampleFieldBilinear(flow, iElevationWidth, iElevationHeight, fSampleX - fNormalX * fStepTexels, fSampleY - fNormalY * fStepTexels));
					}
				}
				float fAmount = kfStreamStrength * Smoothstep(kfStreamFlowLow, kfStreamFlowHigh, fFlow) * fZone;
				for (int64_t iChannel = 0; iChannel < 3; ++iChannel)
				{
					pfPixel[iChannel] *= std::lerp(1.0f, kpfStreamScale[iChannel], fAmount);
				}
			}

			// Strandline: a wrack line at the run-up limit and a fainter one further inland.
			float fPrimaryOffset = (fDistance + fRunUp + 0.3f) / 0.7f;
			float fSecondaryOffset = (fDistance + fRunUp + 2.8f) / 0.7f;
			float fLine = std::exp(-fPrimaryOffset * fPrimaryOffset) + 0.5f * std::exp(-fSecondaryOffset * fSecondaryOffset);
			float fBreak = Smoothstep(-0.2f, 0.3f, BeachNoise(fXMeters, fYMeters, 15.0f, 1'001ui32));
			float fStrandline = 0.75f * std::min(fLine, 1.0f) * fBreak * fBeachPresence;
			for (int64_t iChannel = 0; iChannel < 3; ++iChannel)
			{
				pfPixel[iChannel] = std::lerp(pfPixel[iChannel], kpfStrandline[iChannel], fStrandline);
			}

			// Soft damp: darkened sand seaward of a broken edge inside the run-up.
			float fEdge = -fRunUp * (kfDampReach + 0.35f * WarpedNoise(fXMeters, fYMeters, 30.0f, 8.0f, 10.0f, 1'801ui32));
			float fDamp = Smoothstep(fEdge - 1.2f, fEdge + 1.2f, fDistance) * Smoothstep(-0.6f, 0.3f, Noise(fXMeters, fYMeters, 18.0f, 1'802ui32));
			float fDampScale = 1.0f - kfDampDarken * fDamp * fBeachOrSeabed;
			for (int64_t iChannel = 0; iChannel < 3; ++iChannel)
			{
				pfPixel[iChannel] *= fDampScale;
			}
		}
	}
}

static void SyncBeachNormals(Texture& rNormals, std::span<const float> heightmapData, std::span<const float> geometryWeight, int64_t iElevationWidth, int64_t iElevationHeight, int64_t iDivisor, float fScaledMetersPerTexelX, float fScaledMetersPerTexelY)
{
	ASSERT(std::ssize(rNormals.mData) == 1);
	std::vector<XMFLOAT3> beachNormals(static_cast<size_t>(iElevationWidth * iElevationHeight));
	for (int64_t iY = 0; iY < iElevationHeight; ++iY)
	{
		int64_t iUpY = std::max(iY - 1, 0i64);
		int64_t iDownY = std::min(iY + 1, iElevationHeight - 1);
		float fSpanY = static_cast<float>(iDownY - iUpY) * fScaledMetersPerTexelY;
		int64_t iRowStart = iY * iElevationWidth;
		for (int64_t iX = 0; iX < iElevationWidth; ++iX)
		{
			int64_t iLeftX = std::max(iX - 1, 0i64);
			int64_t iRightX = std::min(iX + 1, iElevationWidth - 1);
			float fSpanX = static_cast<float>(iRightX - iLeftX) * fScaledMetersPerTexelX;
			float fSlopeX = (heightmapData[iRowStart + iRightX] - heightmapData[iRowStart + iLeftX]) / fSpanX;
			// Row 0 is north (+Y), so north-minus-south matches Normals.exr's +Y north convention.
			float fSlopeY = (heightmapData[iUpY * iElevationWidth + iX] - heightmapData[iDownY * iElevationWidth + iX]) / fSpanY;
			float fNormalX = -fSlopeX;
			float fNormalY = -fSlopeY;
			float fInverseLength = 1.0f / std::sqrt(fNormalX * fNormalX + fNormalY * fNormalY + 1.0f);
			beachNormals.at(iRowStart + iX) = XMFLOAT3 {fNormalX * fInverseLength, fNormalY * fInverseLength, fInverseLength};
		}
	}

	std::vector<float>& rPixels = rNormals.mData.at(0);
	float fInverseDivisor = 1.0f / static_cast<float>(iDivisor);
	for (int64_t iY = 0; iY < rNormals.miHeight; ++iY)
	{
		float fSampleY = (static_cast<float>(iY) + 0.5f) * fInverseDivisor - 0.5f;
		int64_t iRowStart = iY * rNormals.miWidth;
		for (int64_t iX = 0; iX < rNormals.miWidth; ++iX)
		{
			float fSampleX = (static_cast<float>(iX) + 0.5f) * fInverseDivisor - 0.5f;
			float fWeight = SampleFieldBilinear(geometryWeight, iElevationWidth, iElevationHeight, fSampleX, fSampleY);
			if (fWeight > 0.0f)
			{
				XMFLOAT3 f3BeachNormal = SampleVectorBilinear(beachNormals, iElevationWidth, iElevationHeight, fSampleX, fSampleY);
				float* pfPixel = rPixels.data() + (iRowStart + iX) * 4;
				float fExistingX = 2.0f * (pfPixel[0] / 255.0f) - 1.0f;
				float fExistingY = 2.0f * (pfPixel[1] / 255.0f) - 1.0f;
				float fExistingZ = 2.0f * (pfPixel[2] / 255.0f) - 1.0f;
				float fBlendedX = std::lerp(fExistingX, f3BeachNormal.x, fWeight);
				float fBlendedY = std::lerp(fExistingY, f3BeachNormal.y, fWeight);
				float fBlendedZ = std::lerp(fExistingZ, f3BeachNormal.z, fWeight);
				float fLength = std::sqrt(fBlendedX * fBlendedX + fBlendedY * fBlendedY + fBlendedZ * fBlendedZ);
				if (fLength > 1.0e-6f)
				{
					float fInverseLength = 1.0f / fLength;
					fBlendedX *= fInverseLength;
					fBlendedY *= fInverseLength;
					fBlendedZ *= fInverseLength;
				}
				else
				{
					fBlendedX = 0.0f;
					fBlendedY = 0.0f;
					fBlendedZ = 1.0f;
				}
				pfPixel[0] = std::clamp((fBlendedX * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f);
				pfPixel[1] = std::clamp((fBlendedY * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f);
				pfPixel[2] = std::clamp((fBlendedZ * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f);
			}
		}
	}
}

static void SyncBeachMasks(Texture& rMasks, const BeachPassMasks& rBeachMasks)
{
	ASSERT(std::ssize(rMasks.mData) == 1);
	std::vector<float>& rPixels = rMasks.mData.at(0);
	int64_t iPixelCount = rMasks.miWidth * rMasks.miHeight;
	std::span<const float> colorWeight = rBeachMasks.colorWeight;
	ASSERT(std::ssize(colorWeight) == iPixelCount);
	for (int64_t i = 0; i < iPixelCount; ++i)
	{
		float fWeight = colorWeight[i];
		if (fWeight > 0.0f)
		{
			float* pfPixel = rPixels.data() + i * 4;
			float fInverseWeight = 1.0f - fWeight;
			pfPixel[0] *= fInverseWeight;
			pfPixel[1] = std::lerp(pfPixel[1], 255.0f, fWeight);
			pfPixel[2] *= fInverseWeight;
		}
	}

	// Dune clumps drop sand so the runtime draws vegetation there.
	if (!rBeachMasks.duneWeight.empty())
	{
		for (int64_t i = 0; i < iPixelCount; ++i)
		{
			rPixels[i * 4 + 1] *= 1.0f - rBeachMasks.duneWeight[i];
		}
	}
}

// Loads the four grayscale material-mask PNGs (Rock/Sand/Snow/Flow), packs them into one BC7 RGBA texture
// cropped and downsampled by kiElevationDivisor to match the heightmap footprint, and saves it. Serialized behind
// Texture::sEncodeMutex like the other island textures. Returns the cropped Flow channel box-averaged to
// elevation resolution, 0..1, for the Color encode's stream crossings.
static std::vector<float> EncodeMaterialMasks(const std::filesystem::path& rInputPath, const std::filesystem::path& rTextureSourceDirectory, const std::filesystem::path& rDiagnosticsDirectory, const BakedDimensions& rBaked, const std::vector<float>& rHeightmapData, const BeachPassMasks& rBeachMasks, int64_t iElevationWidth, int64_t iElevationHeight)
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

	// The 8-bit decode stores each Flow (A) sample as an exact integer, so the box sum is exact before scaling.
	std::vector<float> flow(static_cast<size_t>(iElevationWidth * iElevationHeight));
	const std::vector<float>& rCroppedPixels = texture.mData.at(0);
	float fInverseSum = 1.0f / (255.0f * static_cast<float>(kiElevationDivisor * kiElevationDivisor));
	for (int64_t iY = 0; iY < iElevationHeight; ++iY)
	{
		for (int64_t iX = 0; iX < iElevationWidth; ++iX)
		{
			int64_t iSum = 0;
			for (int64_t iSubY = 0; iSubY < kiElevationDivisor; ++iSubY)
			{
				int64_t iRowStart = (iY * kiElevationDivisor + iSubY) * texture.miWidth + iX * kiElevationDivisor;
				for (int64_t iSubX = 0; iSubX < kiElevationDivisor; ++iSubX)
				{
					iSum += static_cast<int64_t>(rCroppedPixels[(iRowStart + iSubX) * 4 + 3]);
				}
			}
			flow.at(iY * iElevationWidth + iX) = static_cast<float>(iSum) * fInverseSum;
		}
	}

	// Downsize matches the elevation reduction set by kiElevationDivisor. The bake's kiCropAlignment keeps
	// the downsized mask BC-block aligned.
	texture.Downsize(2);
	SyncBeachMasks(texture, rBeachMasks);
	// Post-Downsize dims (cropW/4 × cropH/4) match the heightmap exactly, so divisor = 1. All four
	// mask channels go to zero underwater (no rock/sand/snow/flow override below the cut line).
	const float pfFlatMasks[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	// kVerifyNoAlpha omitted: A channel carries real data (Flow mask).
	MaskMipSaveTexture(texture, rHeightmapData, iElevationWidth, iElevationHeight, 1, pfFlatMasks, VK_FORMAT_BC7_UNORM_BLOCK, rInputPath / kpcIslandMasks, {}, rDiagnosticsDirectory / "Masks.jpg", {});
	return flow;
}

// Reads MeshProcessed.bin ([int32 vertexCount, int32 indexCount, float3 positions, uint32 indices]),
// re-samples vertex Z from the post-BeachPass unscaled heightmap and subdivides triangles overlapping
// the underwater-mask-to-beach band so raised beach geometry cannot straddle Terrain.vert's sink
// threshold, then strips Z so only float2 XY pairs are kept.
static void ReadProcessedMesh(const std::filesystem::path& rIntermediatesDir, std::span<const float> unscaledHeightmap, int64_t iElevationWidth, int64_t iElevationHeight, float fWidthMeters, float fHeightMeters, ExportedIsland& rOut)
{
	std::filesystem::path meshFile = rIntermediatesDir / "MeshProcessed.bin";
	std::ifstream meshStream(meshFile, std::ios::binary);
	if (!meshStream)
	{
		throw std::runtime_error(std::format("Failed to open processed mesh file \"{}\".", meshFile));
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
		throw std::runtime_error(std::format("Failed to read the processed mesh header from \"{}\".", meshFile));
	}
	if (iMeshVertexCount < 0 || iMeshIndexCount < 0)
	{
		throw std::runtime_error(std::format("Processed mesh file \"{}\" declares negative counts (vertices {}, indices {}).", meshFile, iMeshVertexCount, iMeshIndexCount));
	}
	if (iMeshVertexCount == 0)
	{
		throw std::runtime_error(std::format("Processed mesh file \"{}\" declares empty mesh data (vertices {}, indices {}).", meshFile, iMeshVertexCount, iMeshIndexCount));
	}
	if (iMeshIndexCount == 0)
	{
		throw std::runtime_error(std::format("Processed mesh file \"{}\" declares empty mesh data (vertices {}, indices {}).", meshFile, iMeshVertexCount, iMeshIndexCount));
	}
	if (iMeshIndexCount % 3 != 0)
	{
		throw std::runtime_error(std::format("Processed mesh file \"{}\" declares {} indices, which does not form complete triangles.", meshFile, iMeshIndexCount));
	}

	int64_t iVertexCount = iMeshVertexCount;
	int64_t iIndexCount = iMeshIndexCount;
	int64_t iPositionElementCount = iVertexCount * 3;
	int64_t iPositionBytes = iPositionElementCount * static_cast<int64_t>(sizeof(float));
	int64_t iIndexBytes = iIndexCount * static_cast<int64_t>(sizeof(uint32_t));
	int64_t iExpectedFileBytes = kiMeshHeaderBytes + iPositionBytes + iIndexBytes;
	if (uiMeshFileBytes != static_cast<uintmax_t>(iExpectedFileBytes))
	{
		throw std::runtime_error(std::format("Processed mesh file \"{}\" is {} bytes; expected {} bytes for {} vertices and {} indices.", meshFile, uiMeshFileBytes, iExpectedFileBytes, iMeshVertexCount, iMeshIndexCount));
	}

	std::vector<float> meshPositionsXYZ(static_cast<size_t>(iPositionElementCount));
	std::vector<uint32_t> meshIndices(static_cast<size_t>(iIndexCount));
	if (!meshStream.read(reinterpret_cast<char*>(meshPositionsXYZ.data()), static_cast<std::streamsize>(iPositionBytes)) || meshStream.gcount() != static_cast<std::streamsize>(iPositionBytes))
	{
		throw std::runtime_error(std::format("Failed to read processed mesh positions from \"{}\".", meshFile));
	}
	if (!meshStream.read(reinterpret_cast<char*>(meshIndices.data()), static_cast<std::streamsize>(iIndexBytes)) || meshStream.gcount() != static_cast<std::streamsize>(iIndexBytes))
	{
		throw std::runtime_error(std::format("Failed to read processed mesh indices from \"{}\".", meshFile));
	}
	for (int64_t i = 0; i < iVertexCount; ++i)
	{
		const float* pfPosition = meshPositionsXYZ.data() + i * 3;
		if (!std::isfinite(pfPosition[0]))
		{
			throw std::runtime_error(std::format("Processed mesh file \"{}\" vertex {} has a non-finite position ({}, {}, {}).", meshFile, i, pfPosition[0], pfPosition[1], pfPosition[2]));
		}
		if (!std::isfinite(pfPosition[1]))
		{
			throw std::runtime_error(std::format("Processed mesh file \"{}\" vertex {} has a non-finite position ({}, {}, {}).", meshFile, i, pfPosition[0], pfPosition[1], pfPosition[2]));
		}
		if (!std::isfinite(pfPosition[2]))
		{
			throw std::runtime_error(std::format("Processed mesh file \"{}\" vertex {} has a non-finite position ({}, {}, {}).", meshFile, i, pfPosition[0], pfPosition[1], pfPosition[2]));
		}
	}
	for (int64_t i = 0; i < iIndexCount; ++i)
	{
		if (meshIndices.at(static_cast<size_t>(i)) >= iVertexCount)
		{
			throw std::runtime_error(std::format("Processed mesh file \"{}\" index {} references vertex {}, but the vertex count is {}.", meshFile, i, meshIndices.at(static_cast<size_t>(i)), iVertexCount));
		}
	}

	for (int64_t i = 0; i < iVertexCount; ++i)
	{
		float fX = meshPositionsXYZ.at(static_cast<size_t>(i * 3));
		float fY = meshPositionsXYZ.at(static_cast<size_t>(i * 3 + 1));
		float fU = std::clamp(0.5f + fX / fWidthMeters, 0.0f, 1.0f);
		float fV = std::clamp(0.5f - fY / fHeightMeters, 0.0f, 1.0f);
		float fSampleX = fU * static_cast<float>(iElevationWidth) - 0.5f;
		float fSampleY = fV * static_cast<float>(iElevationHeight) - 0.5f;
		meshPositionsXYZ.at(static_cast<size_t>(i * 3 + 2)) = SampleFieldBilinear(unscaledHeightmap, iElevationWidth, iElevationHeight, fSampleX, fSampleY);
	}

	SubdivisionConfig subdivisionConfig
	{
		.fBandMinimumMeters = common::kfUnderwaterMaskThresholdMeters - 0.25f,
		.fBandMaximumMeters = 0.5f,
		.fMaximumEdgeMeters = 1.5f,
		.iMaximumDepth = 8,
	};
	int64_t iDepthCapHits = 0;
	SubdivideBeachBand(meshFile, meshPositionsXYZ, meshIndices, subdivisionConfig, iDepthCapHits);
	if (iDepthCapHits > 0)
	{
		LOG(kDefault, kWarning, "Mesh \"{}\": post-beach subdivision hit depth cap ({}) on {} triangle(s)", meshFile, subdivisionConfig.iMaximumDepth, iDepthCapHits);
	}

	iVertexCount = std::ssize(meshPositionsXYZ) / 3;
	iIndexCount = std::ssize(meshIndices);
	std::vector<float> meshPositions(static_cast<size_t>(iVertexCount * 2));

	rOut.iMeshVertexCount = iVertexCount;
	rOut.iMeshIndexCount = iIndexCount;
	rOut.cpuMeshPositions = std::move(meshPositions);
	rOut.cpuMeshIndices = std::move(meshIndices);
	float fIslandScale = common::IslandScale(ExportIsland::siIslandScalePermille);
	for (int64_t i = 0; i < iVertexCount; ++i)
	{
		rOut.cpuMeshPositions.at(static_cast<size_t>(i * 2))     = meshPositionsXYZ.at(static_cast<size_t>(i * 3)) * fIslandScale;
		rOut.cpuMeshPositions.at(static_cast<size_t>(i * 2 + 1)) = meshPositionsXYZ.at(static_cast<size_t>(i * 3 + 1)) * fIslandScale;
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
		throw std::runtime_error(std::format("Island texture \"{}\" declares {}x{} with {} mips; expected a magic-prefixed {}x{} intermediate with 3 to 15 mips.", rFile, header.iWidth, header.iHeight, header.iMipCount, iHeightmapWidth * kiElevationDivisor, iHeightmapHeight * kiElevationDivisor));
	}

	int64_t iInflatedSize = common::ComputeImageByteSize(vkFormat, header.iWidth, header.iHeight, header.iMipCount, 1, 1);
	int64_t iPayloadSize = std::ssize(fileBytes) - header.iPayloadOffset;
	if (!std::in_range<uLong>(iInflatedSize) || !std::in_range<uLong>(iPayloadSize))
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
static void BuildIslandThumbnail(const std::filesystem::path& rInputPath, const BakedDimensions& rBaked, ExportedIsland& rOut)
{
	// The leaf's share of the route picture on each axis: integer ceiling, rounded up to a multiple of 4.
	rOut.iThumbnailWidth = common::RoundUp<int64_t, 4>((rBaked.iCropWidth * common::kiIslandThumbnailRouteSize + rBaked.iFullTexturePixels - 1) / rBaked.iFullTexturePixels);
	rOut.iThumbnailHeight = common::RoundUp<int64_t, 4>((rBaked.iCropHeight * common::kiIslandThumbnailRouteSize + rBaked.iFullTexturePixels - 1) / rBaked.iFullTexturePixels);
	int64_t iHeightmapWidth = rOut.iHeightmapWidth;
	int64_t iHeightmapHeight = rOut.iHeightmapHeight;
	if (iHeightmapWidth < rOut.iThumbnailWidth || iHeightmapHeight < rOut.iThumbnailHeight)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" heightmap {}x{} is smaller than its {}x{} thumbnail.", rInputPath, iHeightmapWidth, iHeightmapHeight, rOut.iThumbnailWidth, rOut.iThumbnailHeight));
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

// bEncodeTextures gates only the four BC encodes below and the beach-pass fields only they read.
// Everything else here feeds the chunk payload and runs unconditionally, so a texture reuse still
// produces a complete ExportedIsland.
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
		throw std::runtime_error(std::format("Island leaf \"{}\" has invalid crop dimensions: crop ({},{} + {}x{}) in full texture {}.", rInputPath, baked.iCropX, baked.iCropY, baked.iCropWidth, baked.iCropHeight, baked.iFullTexturePixels));
	}
	if (!std::isfinite(baked.fWidthMeters) || baked.fWidthMeters <= 0.0f || !std::isfinite(baked.fHeightMeters)
	 || baked.fHeightMeters <= 0.0f || !std::isfinite(baked.fElevationMeters) || baked.fElevationMeters <= 0.0f)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" has invalid world dimensions: {}x{} m footprint, {} m elevation.", rInputPath, baked.fWidthMeters, baked.fHeightMeters, baked.fElevationMeters));
	}

	int64_t iCropPixelCount = baked.iCropWidth * baked.iCropHeight;
	if (iCropPixelCount > std::numeric_limits<int64_t>::max() / 4)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" crop dimensions are too large for texture pixels.", rInputPath));
	}
	std::filesystem::path intermediatesDirectory = GetIslandCachePath(rInputPath);
	std::filesystem::path textureSourceDirectory = intermediatesDirectory.parent_path();
	std::filesystem::path diagnosticsDirectory = GetIslandDiagnosticsPath(rInputPath);
	float fIslandScale = common::IslandScale(ExportIsland::siIslandScalePermille);
	rOut.fWorldFootprintXMeters = baked.fWidthMeters * fIslandScale;
	rOut.fWorldFootprintYMeters = baked.fHeightMeters * fIslandScale;
	rOut.fWorldElevationMeters = baked.fElevationMeters;
	int64_t iElevationWidth = baked.iCropWidth / kiElevationDivisor;
	int64_t iElevationHeight = baked.iCropHeight / kiElevationDivisor;
	float fMetersPerTexelX = baked.fWidthMeters / static_cast<float>(iElevationWidth);
	float fMetersPerTexelY = baked.fHeightMeters / static_cast<float>(iElevationHeight);
	float fScaledMetersPerTexel = rOut.fWorldFootprintXMeters / static_cast<float>(iElevationWidth);
	float fScaledMetersPerTexelY = rOut.fWorldFootprintYMeters / static_cast<float>(iElevationHeight);
	float fPitchTolerance = 1.0e-5f * std::max(fMetersPerTexelX, fMetersPerTexelY);
	if (!std::isfinite(fMetersPerTexelX) || fMetersPerTexelX <= 0.0f || !std::isfinite(fMetersPerTexelY) || fMetersPerTexelY <= 0.0f
	 || std::abs(fMetersPerTexelX - fMetersPerTexelY) > fPitchTolerance || !std::isfinite(rOut.fWorldFootprintXMeters)
	 || !std::isfinite(rOut.fWorldFootprintYMeters) || !std::isfinite(fScaledMetersPerTexel) || fScaledMetersPerTexel <= 0.0f)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" has invalid or unequal texel pitch: {}x{} m/texel (scaled {} m/texel).", rInputPath, fMetersPerTexelX, fMetersPerTexelY, fScaledMetersPerTexel));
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
		throw std::runtime_error(std::format("Failed to open island elevation file \"{}\".", elevationFile));
	}
	uintmax_t uiActualElevationBytes = std::filesystem::file_size(elevationFile);
	if (uiActualElevationBytes != static_cast<uintmax_t>(iElevationBytes))
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" elevation file is {} bytes; expected {} bytes for {}x{} float32.", elevationFile, uiActualElevationBytes, iElevationBytes, iElevationWidth, iElevationHeight));
	}
	rOut.cpuHeightmapData.resize(static_cast<size_t>(iElevationPixelCount));
	if (!rawStream.read(reinterpret_cast<char*>(rOut.cpuHeightmapData.data()), static_cast<std::streamsize>(iElevationBytes)) || rawStream.gcount() != static_cast<std::streamsize>(iElevationBytes))
	{
		throw std::runtime_error(std::format("Failed to read complete island elevation file \"{}\".", elevationFile));
	}
	rOut.iHeightmapWidth = iElevationWidth;
	rOut.iHeightmapHeight = iElevationHeight;
	for (const auto& [i, rfSample] : std::views::enumerate(std::as_const(rOut.cpuHeightmapData)))
	{
		if (!std::isfinite(rfSample))
		{
			throw std::runtime_error(std::format("Island leaf \"{}\" elevation sample {} at texel ({}, {}) is not finite.", elevationFile, rfSample, i % iElevationWidth, i / iElevationWidth));
		}
	}

	BeachPassMasks beachMasks = ApplyBeachPass(rOut.cpuHeightmapData, iElevationWidth, iElevationHeight, fMetersPerTexelX, bEncodeTextures);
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

	rOut.cpuNegatedShoreDistanceData = ComputeSignedShoreDistance(rOut.cpuHeightmapData, iElevationWidth, iElevationHeight, fScaledMetersPerTexel);
	NegateAndTaperShoreDistanceEdges(rOut.cpuNegatedShoreDistanceData, iElevationWidth, iElevationHeight, fScaledMetersPerTexel);

	// Convex hull of the valid (above-threshold) region — same heightmap + threshold as the texture
	// masking. Packed into the chunk payload after the mesh (see Export()); debug render draws it.
	BuildValidAreaHull(rOut);
	if (rOut.iValidAreaVertexCount < 3)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" has a valid-area hull with {} vertices; at least 3 are required.", rInputPath, rOut.iValidAreaVertexCount));
	}

	VerifyHullCcwConvex(rOut);

	// Per-island mesh: BakeIslandIntermediates wrote MeshProcessed.bin with [int32 vertexCount,
	// int32 indexCount, float3 positions, uint32 indices]. Strip Z here — Terrain.vert re-derives
	// it from the elevation sampler — and pack float2 XY pairs into the chunk payload after the
	// heightmap halfs (see Export() and IslandHeader in DataFile.h). Read it before any texture encode
	// writes a derived intermediate, so a malformed mesh cannot leave new BC outputs behind while the
	// owning job is failing.
	ReadProcessedMesh(rInputPath, unscaledHeightmap, iElevationWidth, iElevationHeight, baked.fWidthMeters, baked.fHeightMeters, rOut);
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
			SyncBeachAmbientOcclusion(texture, beachMasks.geometryWeight, iElevationWidth, iElevationHeight, kiElevationDivisor);
			const float pfFlatAmbientOcclusion[4] = {0.0f, 0.0f, 0.0f, 0.0f};
			MaskMipSaveTexture(texture, rOut.cpuHeightmapData, iElevationWidth, iElevationHeight, kiElevationDivisor, pfFlatAmbientOcclusion, VK_FORMAT_BC4_UNORM_BLOCK, rInputPath / kpcIslandAmbientOcclusion, {}, diagnosticsDirectory / "AmbientOcclusion.jpg", TextureOptions::kGrayscale);
		}

		// Material masks: pack Rock / Sand / Snow / Flow PNGs into a single BC7 RGBA texture cropped to
		// match Color / Normals UVs, then downsampled by kiElevationDivisor per axis. R=Rock, G=Sand,
		// B=Snow, A=Flow (Flow channel reserved; Terrain.frag ignores it today). Source PNGs are 8-bit
		// palette grayscale at the same dimensions as Color.png (stb decodes the palette to luminance).
		// Runs before Color, whose stream crossings read the returned flow.
		std::vector<float> flow = EncodeMaterialMasks(rInputPath, textureSourceDirectory, diagnosticsDirectory, baked, rOut.cpuHeightmapData, beachMasks, iElevationWidth, iElevationHeight);

		{
			std::lock_guard<std::mutex> lock(Texture::sEncodeMutex);
			Texture texture(textureSourceDirectory / "Color.png", FileType::kImage);
			texture.Crop(baked.iCropX, baked.iCropY, baked.iCropWidth, baked.iCropHeight);
			SyncBeachColor(texture, unscaledHeightmap, beachMasks, flow, iElevationWidth, iElevationHeight, kiElevationDivisor, fMetersPerTexelX);
			// Flat alpha stays 255 so BC7 keeps its alpha-free mode and the kVerifyNoAlpha assert
			// at Save still passes — RGB carries the underwater zero, alpha is invariant.
			const float pfFlatColor[4] = {0.0f, 0.0f, 0.0f, 255.0f};
			MaskMipSaveTexture(texture, rOut.cpuHeightmapData, iElevationWidth, iElevationHeight, kiElevationDivisor, pfFlatColor, VK_FORMAT_BC7_UNORM_BLOCK, rInputPath / kpcIslandColor, TextureOptions::kVerifyNoAlpha, diagnosticsDirectory / "Color.jpg", {});
		}

		{
			std::lock_guard<std::mutex> lock(Texture::sEncodeMutex);
			Texture texture(textureSourceDirectory / "Normals.exr", FileType::kExr);
			texture.Crop(baked.iCropX, baked.iCropY, baked.iCropWidth, baked.iCropHeight);
			SyncBeachNormals(texture, rOut.cpuHeightmapData, beachMasks.geometryWeight, iElevationWidth, iElevationHeight, kiElevationDivisor, fScaledMetersPerTexel, fScaledMetersPerTexelY);
			// Flat (127.5, 127.5) → shader 2x-1 → (0, 0) → reconstructed Z=1 → flat tangent normal (0,0,1).
			const float pfFlatNormals[4] = {127.5f, 127.5f, 0.0f, 0.0f};
			MaskMipSaveTexture(texture, rOut.cpuHeightmapData, iElevationWidth, iElevationHeight, kiElevationDivisor, pfFlatNormals, VK_FORMAT_BC5_UNORM_BLOCK, rInputPath / kpcIslandNormals, {}, diagnosticsDirectory / "Normals.jpg", {});
		}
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
	fingerprint["beachPass"] = GetBeachPassFingerprint();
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
	std::filesystem::path markerPath = GetCacheDirectory() / mInputPath.filename();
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
	fingerprint["beachPass"] = GetBeachPassFingerprint();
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
	// RunExport calls this only after Export() and the chunk write both succeeded while RunExport's pins remain held,
	// so writing the pre-encode fingerprint binds the texture marker directly to the pinned inputs consumed by Export.
	if (!IsPublishedIslandLeaf(mInputPath))
	{
		ASSERT(!mExportedTextureFingerprint.empty());
		WriteMarkerFile(GetTextureMarkerPath(), mExportedTextureFingerprint);
	}
}

void ExportIsland::CleanupOnFailure()
{
	// A partially written BC output must never be adopted as fresh by a later run, and dropping the
	// primary metadata alongside it keeps the whole job unambiguously dirty (RunExport removes that file
	// only after Export returns, so a throw inside Export leaves it behind).
	std::filesystem::remove(GetTextureMarkerPath());
	std::filesystem::remove(GetCacheMetadataFile());
}

void ExportIsland::Export()
{
	mExportedTextureFingerprint.clear();
	bool bTexturesFresh = true;
	if (!IsPublishedIslandLeaf(mInputPath))
	{
		// Pin all author texture inputs (including BakedDimensions.json) in RunExport's active ScopedInputPins
		// before checking outputs or reading them inside ExportIslandData.
		mExportedTextureFingerprint = GetTextureFingerprint();
		std::optional<std::string> optionalMarkerFingerprint = ReadMarkerFile(GetTextureMarkerPath());
		bTexturesFresh = AreTextureOutputsPresent() && optionalMarkerFingerprint.has_value() && optionalMarkerFingerprint.value() == mExportedTextureFingerprint;
	}
	if (bTexturesFresh)
	{
		LOG(kDefault, kDebug, "Reusing island textures for \"{}\": BC encode inputs and texture version unchanged", mInputPath);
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
	std::memcpy(dataSpan.data(), compressed.data(), static_cast<size_t>(std::ssize(compressed)));
}
