#include "PublishedIslandBake.h"

#include "ExportJobs/Texture/Texture.h"
#include "BakeIslandIntermediatesInternal.h"
#include "BeachPass.h"
#include "BeachStreams.h"
#include "FileManager.h"
#include "GaeaArchetype.h"

// Compile-time guard: each island texture-intermediate filename constant (ExportIsland.h) must end
// with the canonical suffix for the VkFormat its Save call / CRC build pairs it with, so the constant
// and the format can't silently drift (a mismatch would dangle the island-header texture CRC).
static_assert(std::string_view(kpcIslandAmbientOcclusion).ends_with(TextureIntermediateSuffix(VK_FORMAT_BC4_UNORM_BLOCK)));
static_assert(std::string_view(kpcIslandColor).ends_with(TextureIntermediateSuffix(VK_FORMAT_BC7_UNORM_BLOCK)));
static_assert(std::string_view(kpcIslandMasks).ends_with(TextureIntermediateSuffix(VK_FORMAT_BC7_UNORM_BLOCK)));
static_assert(std::string_view(kpcIslandNormals).ends_with(TextureIntermediateSuffix(VK_FORMAT_BC5_UNORM_BLOCK)));


constexpr const char* kpcPublicationFile = "BakedIsland.json";
constexpr const char* kpcGeometryFiles[] = {"BakedDimensions.json", "Elevation.r32", "MeshProcessed.bin"};
constexpr const char* kpcDeliveredFiles[] =
{
	"BakedDimensions.json", "Elevation.r32", "MeshProcessed.bin",
	kpcIslandAmbientOcclusion, kpcIslandColor, kpcIslandMasks, kpcIslandNormals,
};
constexpr int64_t kiJpegSidecarQuality = 90;

static std::unordered_set<std::filesystem::path> sPublishedLeaves;
static std::string sBeachColorTuningFingerprint;

static nlohmann::json PublicationIdentity(const IslandBakeContext& rContext, const RouteSubdivision& rRoute, int64_t iBakeVersion, int64_t iSplitVersion)
{
	if (sBeachColorTuningFingerprint.empty())
	{
		sBeachColorTuningFingerprint = GetBeachColorTuningFingerprint();
	}
	nlohmann::json identity;
	identity["magic"] = "BrokenEngineIslandBake";
	identity["version"] = 6;
	identity["bakeVersion"] = iBakeVersion;
	identity["splitVersion"] = iSplitVersion;
	identity["textureVersion"] = ExportIsland::kiTextureVersion;
	identity["beachColorTuning"] = sBeachColorTuningFingerprint;
	identity["island"] = VerifiedIslandJsonFingerprint(rContext);
	identity["archetype"] = GetArchetypeIdentity(rContext.rArchetypeFile, rContext.rDimensions, rContext.iSeed, rRoute.iGaeaChoice);
	identity["route"] = rRoute.pcLabel;
	identity["choice"] = rRoute.iGaeaChoice;
	identity["columns"] = rRoute.iColumns;
	identity["rows"] = rRoute.iRows;
	return identity;
}

static std::unordered_set<int64_t> NumericLeaves(const std::filesystem::path& rRoute, int64_t iLeafCount)
{
	std::unordered_set<int64_t> leaves;
	if (!std::filesystem::exists(rRoute))
	{
		return leaves;
	}
	for (const std::filesystem::directory_entry& rEntry : std::filesystem::directory_iterator(rRoute))
	{
		std::string name = rEntry.path().filename().string();
		if (name.empty())
		{
			continue;
		}
		if (!std::ranges::all_of(name, [](char c) { return c >= '0' && c <= '9'; }))
		{
			continue;
		}
		if (!rEntry.is_directory() || std::cmp_greater(name.size(), 18))
		{
			throw std::runtime_error(std::format("Invalid numeric island leaf: {}", rEntry.path()));
		}
		int64_t iIndex = std::stoll(name);
		if (iIndex >= iLeafCount || name != std::to_string(iIndex))
		{
			throw std::runtime_error(std::format("Unexpected numeric island leaf: {}", rEntry.path()));
		}
		leaves.insert(iIndex);
	}
	return leaves;
}

static nlohmann::json DeliveredHashes(const std::filesystem::path& rLeaf)
{
	nlohmann::json hashes;
	for (const char* pcFile : kpcDeliveredFiles)
	{
		if (!std::filesystem::is_regular_file(rLeaf / pcFile))
		{
			throw std::runtime_error(std::format("Missing delivered island file: {}", rLeaf / pcFile));
		}
		hashes[pcFile] = std::string_view(pcFile) == kpcBakedDimensionsFile ? GetBakedDimensionsFingerprint(rLeaf) : gpFileManager->mpInputFingerprintCache->Get(rLeaf / pcFile);
	}
	return hashes;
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
	return XMFLOAT3(std::lerp(fTopX, fBottomX, fFractionY), std::lerp(fTopY, fBottomY, fFractionY), std::lerp(fTopZ, fBottomZ, fFractionY));
}

static void SyncBeachAmbientOcclusion(Texture& rAmbientOcclusion, std::span<const float> geometryWeight, int64_t iElevationWidth, int64_t iElevationHeight, int64_t iDivisor)
{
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

// Blends in the leaf's shallow-water sand colour, shades braided-delta stream crossings, draws the strandline, and
// darkens the damp band, in that order. Widths and strengths exceed physical values so each reads from the RTS camera.
// Callers hold Texture::sEncodeMutex so the row dispatch below cannot overlap Texture.cpp's block-encode dispatch.
static void SyncBeachColor(Texture& rColor, std::span<const float> unscaledHeightmap, const BeachPassMasks& rMasks, std::span<const float> flow, int64_t iElevationWidth, int64_t iElevationHeight, int64_t iDivisor, float fMetersPerTexel, const BeachColorTuning& rColorTuning)
{
	// Swash run-up height over the foreshore slope: the berm-face distance inland of the advanced shoreline.
	float fRunUpDistanceMeters = rColorTuning.fRunUpHeightMeters / kBeachTuning.fBeachForeshoreSlope;
	float pfStrandline[3] = {rColorTuning.fStrandlineColorRed, rColorTuning.fStrandlineColorGreen, rColorTuning.fStrandlineColorBlue};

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

	BeachStreamField streamField = BuildBeachStreamField(unscaledHeightmap, rMasks, flow, iElevationWidth, iElevationHeight, fMetersPerTexel);
	bool bHasStreams = !streamField.polylines.empty();

	float fInverseDivisor = 1.0f / static_cast<float>(iDivisor);
	auto ShadeRows = [&](int64_t iStartY, int64_t iEndY)
	{
		for (int64_t iY = iStartY; iY < iEndY; ++iY)
		{
			float fSampleY = (static_cast<float>(iY) + 0.5f) * fInverseDivisor - 0.5f;
			float fPositionYMeters = fSampleY * fMetersPerTexel;
			float fYMeters = (0.5f * static_cast<float>(iElevationHeight) - fSampleY - 0.5f) * fMetersPerTexel;
			int64_t iRowStart = iY * rColor.miWidth;
			for (int64_t iX = 0; iX < rColor.miWidth; ++iX)
			{
				float fSampleX = (static_cast<float>(iX) + 0.5f) * fInverseDivisor - 0.5f;
				float fWeight = SampleFieldBilinear(rMasks.colorWeight, iElevationWidth, iElevationHeight, fSampleX, fSampleY);
				float fGeometryWeight = SampleFieldBilinear(rMasks.geometryWeight, iElevationWidth, iElevationHeight, fSampleX, fSampleY);
				float fRawHeight = SampleFieldBilinear(unscaledHeightmap, iElevationWidth, iElevationHeight, fSampleX, fSampleY);

				bool bBeachTouched = fWeight > 0.0f || fGeometryWeight > 0.0f;
				bool bCanStream = bHasStreams && fRawHeight >= common::kfUnderwaterMaskThresholdMeters && fRawHeight < kBeachTuning.fBeachMaxHeightMeters;
				if (!bBeachTouched && !bCanStream)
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

				float fBeachPresence = Smoothstep(0.0f, 0.25f, fWeight);
				float fBeachOrSeabed = std::max(fBeachPresence, Smoothstep(0.0f, 0.25f, fGeometryWeight));

				if (bCanStream)
				{
					float fPositionXMeters = fSampleX * fMetersPerTexel;
					ShadeBeachStreamPixel(streamField, fPositionXMeters, fPositionYMeters, fRawHeight, fWeight, fBeachOrSeabed, std::span<float, 3>(pfPixel, 3));
				}

				// Both weights are zero wherever ApplyBeachPass left the texel alone, including when it returned early
				// and left shoreDistance and exposure empty.
				if (!bBeachTouched)
				{
					continue;
				}

				float fXMeters = (fSampleX + 0.5f - 0.5f * static_cast<float>(iElevationWidth)) * fMetersPerTexel;
				float fDistance = SampleFieldBilinear(rMasks.shoreDistance, iElevationWidth, iElevationHeight, fSampleX, fSampleY);
				float fExposure = SampleFieldBilinear(rMasks.exposure, iElevationWidth, iElevationHeight, fSampleX, fSampleY);
				float fRunUp = fRunUpDistanceMeters * std::lerp(rColorTuning.fRunUpExposureMinimum, rColorTuning.fRunUpExposureMaximum, fExposure);

				// Strandline: a wrack line at the run-up limit and a fainter one further inland.
				float fPrimaryOffset = (fDistance + fRunUp + rColorTuning.fStrandlinePrimaryOffsetMeters) / rColorTuning.fStrandlineWidthMeters;
				float fSecondaryOffset = (fDistance + fRunUp + rColorTuning.fStrandlineSecondaryOffsetMeters) / rColorTuning.fStrandlineWidthMeters;
				float fLine = std::exp(-fPrimaryOffset * fPrimaryOffset) + rColorTuning.fStrandlineSecondaryStrength * std::exp(-fSecondaryOffset * fSecondaryOffset);
				float fBreak = Smoothstep(-0.2f, 0.3f, BeachNoise(fXMeters, fYMeters, rColorTuning.fStrandlineBreakWavelengthMeters, 1'001ui32));
				float fStrandline = rColorTuning.fStrandlineStrength * std::min(fLine, 1.0f) * fBreak * fBeachPresence;
				for (int64_t iChannel = 0; iChannel < 3; ++iChannel)
				{
					pfPixel[iChannel] = std::lerp(pfPixel[iChannel], pfStrandline[iChannel], fStrandline);
				}

				// Soft damp: darkened sand seaward of a broken edge inside the run-up.
				float fEdge = -fRunUp * (rColorTuning.fDampReach + rColorTuning.fDampEdgeNoiseAmplitude * WarpedNoise(fXMeters, fYMeters, 30.0f, 8.0f, rColorTuning.fDampEdgeNoiseWavelengthMeters, 1'801ui32));
				float fDamp = Smoothstep(-rColorTuning.fDampEdgeSoftnessMeters, rColorTuning.fDampEdgeSoftnessMeters, fDistance - fEdge) * Smoothstep(-0.6f, 0.3f, Noise(fXMeters, fYMeters, rColorTuning.fDampNoiseWavelengthMeters, 1'802ui32));
				float fDampScale = 1.0f - rColorTuning.fDampDarken * fDamp * fBeachOrSeabed;
				for (int64_t iChannel = 0; iChannel < 3; ++iChannel)
				{
					pfPixel[iChannel] *= fDampScale;
				}
			}
		}
	};
	common::gpMultithreading->Dispatch(rColor.miHeight, ShadeRows);
}

static void SyncBeachNormals(Texture& rNormals, std::span<const float> heightmapData, std::span<const float> geometryWeight, int64_t iElevationWidth, int64_t iElevationHeight, int64_t iDivisor, float fMetersPerTexelX, float fMetersPerTexelY)
{
	std::vector<XMFLOAT3> beachNormals(static_cast<size_t>(iElevationWidth * iElevationHeight));
	for (int64_t iY = 0; iY < iElevationHeight; ++iY)
	{
		int64_t iUpY = std::max(iY - 1, 0i64);
		int64_t iDownY = std::min(iY + 1, iElevationHeight - 1);
		float fSpanY = static_cast<float>(iDownY - iUpY) * fMetersPerTexelY;
		int64_t iRowStart = iY * iElevationWidth;
		for (int64_t iX = 0; iX < iElevationWidth; ++iX)
		{
			int64_t iLeftX = std::max(iX - 1, 0i64);
			int64_t iRightX = std::min(iX + 1, iElevationWidth - 1);
			float fSpanX = static_cast<float>(iRightX - iLeftX) * fMetersPerTexelX;
			float fSlopeX = (heightmapData[iRowStart + iRightX] - heightmapData[iRowStart + iLeftX]) / fSpanX;
			// Row 0 is north (+Y), so north-minus-south matches Normals.exr's +Y north convention.
			float fSlopeY = (heightmapData[iUpY * iElevationWidth + iX] - heightmapData[iDownY * iElevationWidth + iX]) / fSpanY;
			float fNormalX = -fSlopeX;
			float fNormalY = -fSlopeY;
			float fInverseLength = 1.0f / std::sqrt(fNormalX * fNormalX + fNormalY * fNormalY + 1.0f);
			beachNormals.at(iRowStart + iX) = XMFLOAT3(fNormalX * fInverseLength, fNormalY * fInverseLength, fInverseLength);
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
	std::vector<float>& rPixels = rMasks.mData.at(0);
	int64_t iPixelCount = rMasks.miWidth * rMasks.miHeight;
	std::span<const float> colorWeight = rBeachMasks.colorWeight;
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
			rPixels.at(i * 4 + 1) *= 1.0f - rBeachMasks.duneWeight.at(i);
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
		packedRgba.at(i * 4 + 0) = static_cast<std::byte>(ppMaskPixels[0][i]);
		packedRgba.at(i * 4 + 1) = static_cast<std::byte>(ppMaskPixels[1][i]);
		packedRgba.at(i * 4 + 2) = static_cast<std::byte>(ppMaskPixels[2][i]);
		packedRgba.at(i * 4 + 3) = static_cast<std::byte>(ppMaskPixels[3][i]);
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
			for (int64_t iOffsetY = 0; iOffsetY < kiElevationDivisor; ++iOffsetY)
			{
				int64_t iRowStart = (iY * kiElevationDivisor + iOffsetY) * texture.miWidth + iX * kiElevationDivisor;
				for (int64_t iOffsetX = 0; iOffsetX < kiElevationDivisor; ++iOffsetX)
				{
					iSum += static_cast<int64_t>(rCroppedPixels.at((iRowStart + iOffsetX) * 4 + 3));
				}
			}
			flow.at(iY * iElevationWidth + iX) = static_cast<float>(iSum) * fInverseSum;
		}
	}

	// Downsize matches the elevation reduction set by kiElevationDivisor. The bake's kiCropAlignment keeps
	// the downsized mask BC-block aligned.
	texture.Downsize(2);
	SyncBeachMasks(texture, rBeachMasks);
	// Post-Downsize dimensions match the kiElevationDivisor-reduced heightmap, so iMaskDivisor is 1;
	// all four mask channels go to zero underwater (no rock/sand/snow/flow override below the cut line).
	static constexpr float kpfFlatMasks[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	// kVerifyNoAlpha omitted: A channel carries real data (Flow mask).
	MaskMipSaveTexture(texture, rHeightmapData, iElevationWidth, iElevationHeight, 1, kpfFlatMasks, VK_FORMAT_BC7_UNORM_BLOCK, rInputPath / kpcIslandMasks, {}, rDiagnosticsDirectory / "Masks.jpg", {});
	return flow;
}

static void EncodeLeafTextures(const std::filesystem::path& rLeaf, const std::filesystem::path& rCacheLeaf, const std::filesystem::path& rCacheRoute, const UnscaledIslandLeaf& rUnscaledLeaf, const BeachPassMasks& rBeachMasks, const BeachColorTuning& rColorTuning)
{
	std::filesystem::path diagnosticsDirectory = GetIslandDiagnosticsPath(rLeaf);
	std::filesystem::create_directories(diagnosticsDirectory);

	{
		std::lock_guard<std::mutex> lock(Texture::sEncodeMutex);
		Texture texture(rCacheLeaf / "AmbientOcclusion.r16", FileType::kUint16Raw, rUnscaledLeaf.baked.iCropWidth, rUnscaledLeaf.baked.iCropHeight);
		SyncBeachAmbientOcclusion(texture, rBeachMasks.geometryWeight, rUnscaledLeaf.iElevationWidth, rUnscaledLeaf.iElevationHeight, kiElevationDivisor);
		static constexpr float kpfFlatAmbientOcclusion[4] = {0.0f, 0.0f, 0.0f, 0.0f};
		MaskMipSaveTexture(texture, rUnscaledLeaf.elevationMeters, rUnscaledLeaf.iElevationWidth, rUnscaledLeaf.iElevationHeight, kiElevationDivisor, kpfFlatAmbientOcclusion, VK_FORMAT_BC4_UNORM_BLOCK, rLeaf / kpcIslandAmbientOcclusion, {}, diagnosticsDirectory / "AmbientOcclusion.jpg", TextureOptions::kGrayscale);
	}

	// Material masks: pack Rock / Sand / Snow / Flow PNGs into a single BC7 RGBA texture cropped to
	// match Color / Normals UVs, then downsampled by kiElevationDivisor per axis. R=Rock, G=Sand,
	// B=Snow, A=Flow (Flow channel reserved; Terrain.frag ignores it today). Source PNGs are 8-bit
	// palette grayscale at the same dimensions as Color.png (stb decodes the palette to luminance).
	// Runs before Color, whose stream crossings read the returned flow.
	std::vector<float> flow = EncodeMaterialMasks(rLeaf, rCacheRoute, diagnosticsDirectory, rUnscaledLeaf.baked, rUnscaledLeaf.elevationMeters, rBeachMasks, rUnscaledLeaf.iElevationWidth, rUnscaledLeaf.iElevationHeight);

	{
		std::lock_guard<std::mutex> lock(Texture::sEncodeMutex);
		Texture texture(rCacheRoute / "Color.png", FileType::kImage);
		texture.Crop(rUnscaledLeaf.baked.iCropX, rUnscaledLeaf.baked.iCropY, rUnscaledLeaf.baked.iCropWidth, rUnscaledLeaf.baked.iCropHeight);
		SyncBeachColor(texture, rUnscaledLeaf.elevationMeters, rBeachMasks, flow, rUnscaledLeaf.iElevationWidth, rUnscaledLeaf.iElevationHeight, kiElevationDivisor, rUnscaledLeaf.fMetersPerTexelX, rColorTuning);
		// Flat alpha stays 255 so BC7 keeps its alpha-free mode and the kVerifyNoAlpha assert
		// at Save still passes — RGB carries the underwater zero, alpha is invariant.
		static constexpr float kpfFlatColor[4] = {0.0f, 0.0f, 0.0f, 255.0f};
		MaskMipSaveTexture(texture, rUnscaledLeaf.elevationMeters, rUnscaledLeaf.iElevationWidth, rUnscaledLeaf.iElevationHeight, kiElevationDivisor, kpfFlatColor, VK_FORMAT_BC7_UNORM_BLOCK, rLeaf / kpcIslandColor, TextureOptions::kVerifyNoAlpha, diagnosticsDirectory / "Color.jpg", {});
	}

	{
		std::lock_guard<std::mutex> lock(Texture::sEncodeMutex);
		Texture texture(rCacheRoute / "Normals.exr", FileType::kExr);
		texture.Crop(rUnscaledLeaf.baked.iCropX, rUnscaledLeaf.baked.iCropY, rUnscaledLeaf.baked.iCropWidth, rUnscaledLeaf.baked.iCropHeight);
		SyncBeachNormals(texture, rUnscaledLeaf.elevationMeters, rBeachMasks.geometryWeight, rUnscaledLeaf.iElevationWidth, rUnscaledLeaf.iElevationHeight, kiElevationDivisor, rUnscaledLeaf.fMetersPerTexelX, rUnscaledLeaf.fMetersPerTexelY);
		// Flat (127.5, 127.5) → shader 2x-1 → (0, 0) → reconstructed Z=1 → flat tangent normal (0,0,1).
		static constexpr float kpfFlatNormals[4] = {127.5f, 127.5f, 0.0f, 0.0f};
		MaskMipSaveTexture(texture, rUnscaledLeaf.elevationMeters, rUnscaledLeaf.iElevationWidth, rUnscaledLeaf.iElevationHeight, kiElevationDivisor, kpfFlatNormals, VK_FORMAT_BC5_UNORM_BLOCK, rLeaf / kpcIslandNormals, {}, diagnosticsDirectory / "Normals.jpg", {});
	}
}

bool UsePublishedIslandBake(const IslandBakeContext& rContext, const RouteSubdivision& rRoute, int64_t iBakeVersion, int64_t iSplitVersion)
{
	std::filesystem::path route = rContext.rIslandFolder / rRoute.pcLabel;
	nlohmann::json identity = PublicationIdentity(rContext, rRoute, iBakeVersion, iSplitVersion);
	std::filesystem::path publicationFile = route / kpcPublicationFile;
	try
	{
		if (!std::filesystem::is_regular_file(publicationFile))
		{
			throw std::runtime_error(std::format("missing {}", kpcPublicationFile));
		}
		std::ifstream stream(publicationFile);
		nlohmann::json publication = nlohmann::json::parse(stream);
		nlohmann::json leaves = publication.at("leaves");
		publication.erase("leaves");
		if (publication != identity || !leaves.is_array() || leaves.empty())
		{
			throw std::runtime_error("source identity, stage version, or accepted leaf set differs");
		}
		std::unordered_set<int64_t> indices;
		for (const nlohmann::json& rLeaf : leaves)
		{
			if (!rLeaf.at("index").is_number_integer())
			{
				throw std::runtime_error("leaf index is not an integer");
			}
			int64_t iIndex = rLeaf.at("index").get<int64_t>();
			if (iIndex < 0 || iIndex >= rRoute.iColumns * rRoute.iRows || !indices.insert(iIndex).second)
			{
				throw std::runtime_error("duplicate or out-of-range leaf index");
			}
			if (rLeaf.at("files") != DeliveredHashes(route / std::to_string(iIndex)))
			{
				throw std::runtime_error("delivered file hash mismatch for leaf " + std::to_string(iIndex));
			}
		}
		if (NumericLeaves(route, rRoute.iColumns * rRoute.iRows) != indices)
		{
			throw std::runtime_error("unexpected numeric source leaves");
		}
		for (int64_t iIndex : indices)
		{
			sPublishedLeaves.insert(route / std::to_string(iIndex));
		}
		return true;
	}
	catch (const std::exception& rException)
	{
		if (!(gpFileManager->mExportFlags & FileManager::ExportFlags::kAllowGaeaExport))
		{
			throw std::runtime_error(std::format("Invalid published island route \"{}\": {}. Restore its delivered assets or explicitly authorize authoring with BT_DATAPACKER_ALLOW_GAEA_EXPORT=1.", route, common::Utf8ToWide(rException.what())));
		}
		if (gpFileManager->mbForbidExpensiveExport)
		{
			throw std::runtime_error(std::format("Island route \"{}\" authoring blocked by BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT=1", route));
		}
		std::filesystem::remove(publicationFile);
	}
	return false;
}

static void RequirePublishedBeachColorTuningFingerprint()
{
	if (GetBeachColorTuningFingerprint() != sBeachColorTuningFingerprint)
	{
		throw std::runtime_error(std::format("\"{}\" changed after island prepass validation", GetBeachColorTuningPath()));
	}
}

void PublishIslandRoute(const IslandBakeContext& rContext, const RouteSubdivision& rRoute, int64_t iBakeVersion, int64_t iSplitVersion)
{
	gpFileManager->mpInputFingerprintCache->RequirePinned(rContext.rIslandJsonFile);
	gpFileManager->mpInputFingerprintCache->RequirePinned(rContext.rArchetypeFile);

	std::filesystem::path routeDirectory = rContext.rIslandFolder / rRoute.pcLabel;
	std::filesystem::path cacheRoute = GetIslandCachePath(routeDirectory);
	int64_t iLeafCount = rRoute.iColumns * rRoute.iRows;

	nlohmann::json identity = PublicationIdentity(rContext, rRoute, iBakeVersion, iSplitVersion);
	RequirePublishedBeachColorTuningFingerprint();
	std::filesystem::path beachColorTuningFile = GetBeachColorTuningPath();
	gpFileManager->mpInputFingerprintCache->RequirePinned(beachColorTuningFile);
	BeachColorTuning beachColorTuning = ReadBeachColorTuning(beachColorTuningFile);
	identity["leaves"] = nlohmann::json::array();

	std::unordered_set<int64_t> indices = NumericLeaves(cacheRoute, iLeafCount);
	if (indices.empty() || NumericLeaves(routeDirectory, iLeafCount) != indices)
	{
		throw std::runtime_error(std::format("Incomplete accepted island leaf set: {}", routeDirectory));
	}

	std::vector<int64_t> sortedIndices(indices.begin(), indices.end());
	std::ranges::sort(sortedIndices);

	for (const char* pcFile : {"Color.png", "Flow.png", "Normals.exr", "Rock.png", "Sand.png", "Snow.png"})
	{
		gpFileManager->mpInputFingerprintCache->Pin(cacheRoute / pcFile);
	}

	struct ValidatedLeaf
	{
		int64_t iIndex = 0;
		UnscaledIslandLeaf unscaledLeaf;
		BeachPassMasks beachMasks;
	};
	std::vector<ValidatedLeaf> validatedLeaves;
	validatedLeaves.reserve(static_cast<size_t>(std::ssize(sortedIndices)));
	for (int64_t iIndex : sortedIndices)
	{
		std::filesystem::path cacheLeaf = cacheRoute / std::to_string(iIndex);
		for (const char* pcFile : kpcGeometryFiles)
		{
			gpFileManager->mpInputFingerprintCache->Pin(cacheLeaf / pcFile);
		}
		gpFileManager->mpInputFingerprintCache->Pin(cacheLeaf / "AmbientOcclusion.r16");

		UnscaledIslandLeaf unscaledLeaf = LoadUnscaledIslandLeaf(cacheLeaf);
		if (unscaledLeaf.baked.iFullTexturePixels != rContext.iTexturePixels)
		{
			throw std::runtime_error(std::format("Island leaf \"{}\" fullTexturePixels {} does not match route texturePixels {}.", cacheLeaf, unscaledLeaf.baked.iFullTexturePixels, rContext.iTexturePixels));
		}
		BeachPassMasks beachMasks = ApplyBeachPass(unscaledLeaf.elevationMeters, unscaledLeaf.iElevationWidth, unscaledLeaf.iElevationHeight, unscaledLeaf.fMetersPerTexelX, beachColorTuning);
		BuildIslandValidAreaHull(cacheLeaf, unscaledLeaf.elevationMeters, unscaledLeaf.iElevationWidth, unscaledLeaf.iElevationHeight, unscaledLeaf.baked.fWidthMeters, unscaledLeaf.baked.fHeightMeters);
		{
			ProcessedMesh subdividedMesh = BuildPostBeachProcessedMesh(cacheLeaf, unscaledLeaf.elevationMeters, unscaledLeaf.iElevationWidth, unscaledLeaf.iElevationHeight, unscaledLeaf.baked.fWidthMeters, unscaledLeaf.baked.fHeightMeters);
			// Row-extreme candidates cap the scaled convex hull at 2 * iElevationHeight vertices.
			ComputeValidatedIslandChunkPayloadSizes(cacheLeaf, unscaledLeaf.iElevationWidth, unscaledLeaf.iElevationHeight, std::ssize(subdividedMesh.positionsXYZ) / 3, std::ssize(subdividedMesh.indices), unscaledLeaf.iThumbnailWidth, unscaledLeaf.iThumbnailHeight, 2 * unscaledLeaf.iElevationHeight);
		}

		validatedLeaves.push_back(ValidatedLeaf
		{
			.iIndex = iIndex,
			.unscaledLeaf = std::move(unscaledLeaf),
			.beachMasks = std::move(beachMasks),
		});
	}

	for (const ValidatedLeaf& rValidatedLeaf : validatedLeaves)
	{
		std::filesystem::path leaf = routeDirectory / std::to_string(rValidatedLeaf.iIndex);
		std::filesystem::path cacheLeaf = cacheRoute / std::to_string(rValidatedLeaf.iIndex);
		for (const char* pcFile : kpcGeometryFiles)
		{
			std::filesystem::path destination = leaf / pcFile;
			std::filesystem::path temporary = destination;
			temporary += ".tmp";
			PublishFileResult publishResult;
			if (std::string_view(pcFile) == "Elevation.r32")
			{
				// Delivered Elevation.r32 carries post-BeachPass heights while cacheLeaf stays pre-BeachPass.
				std::filesystem::path stagePath = GetStagingDirectory() / std::format("IslandElevationStage.{}.{}.tmp", GetCurrentProcessId(), rValidatedLeaf.iIndex);
				common::ScopedLambda stageCleanup([&stagePath]()
				{
					std::error_code removeError;
					std::filesystem::remove(stagePath, removeError);
				});
				WriteEntireFile(stagePath, std::string_view(reinterpret_cast<const char*>(rValidatedLeaf.unscaledLeaf.elevationMeters.data()), static_cast<size_t>(std::ssize(rValidatedLeaf.unscaledLeaf.elevationMeters)) * sizeof(float)));
				publishResult = PublishFileIfChanged(stagePath, destination, temporary, []() {});
			}
			else
			{
				publishResult = PublishFileIfChanged(cacheLeaf / pcFile, destination, temporary, []() {}, PublishSourceMode::kPreserveSource);
			}
			if (gpFileManager->mpInputFingerprintCache->Get(destination) != publishResult.hash)
			{
				throw std::runtime_error(std::format("Published island geometry file \"{}\" changed immediately after publish", destination));
			}
		}

		EncodeLeafTextures(leaf, cacheLeaf, cacheRoute, rValidatedLeaf.unscaledLeaf, rValidatedLeaf.beachMasks, beachColorTuning);
		identity["leaves"].push_back({{"index", rValidatedLeaf.iIndex}, {"files", DeliveredHashes(leaf)}});
	}

	if (NumericLeaves(routeDirectory, iLeafCount) != indices)
	{
		throw std::runtime_error(std::format("Accepted island leaf set changed before publication: {}", routeDirectory));
	}

	std::filesystem::path publicationFile = routeDirectory / kpcPublicationFile;
	std::filesystem::path temporary = publicationFile;
	temporary += ".tmp";
	WriteEntireFile(temporary, identity.dump(2) + '\n');
	VERIFY_SUCCESS(MoveFileExW(temporary.c_str(), publicationFile.c_str(), MOVEFILE_REPLACE_EXISTING));

	for (int64_t iIndex : sortedIndices)
	{
		sPublishedLeaves.insert(routeDirectory / std::to_string(iIndex));
	}
}

void ResetPublishedIslandBakes()
{
	sPublishedLeaves.clear();
	sBeachColorTuningFingerprint.clear();
}

bool IsPublishedIslandLeaf(const std::filesystem::path& rLeaf)
{
	return sPublishedLeaves.contains(rLeaf);
}
