#if defined(BT_CLIENT)

#include "Graphics/CameraBase.h"
#include "Ui/GraphicsQualityWrappersBase.h"
#include "Ui/WaterWrappersBase.h"
#include "Render.h"
#include "WaterUniformsInternal.h"

namespace engine
{

// Staging avoids slow reads from write-combined uniform memory. Band tunable changes rebuild direction,
// wavenumber, CPU-only angular frequency, raw amplitude in pf4WavesOne[i].z, and phase offset. Each populated
// band updates reduced phase, mesh-quad Nyquist-filtered amplitude in pf4WavesTwo[i].y, and the foam compression
// coefficient (steepness * wavenumber * raw amplitude * foam tile-texel Nyquist weight) in pf4WavesOne[i].w per frame.
// WaterFoam.comp reads the copied mainLayout.pf4LowWavesOne[i].w for foam compression. Both arrays match shader
// capacity, and each copies to MainLayout in one memcpy that relies on matching XMFLOAT4 and shaders::vec4 element
// layouts.
struct GerstnerWaveBandStaging
{
	XMFLOAT4 pf4WavesOne[256] {};
	XMFLOAT4 pf4WavesTwo[256] {};
	float pfPhaseOffset[256] {};
};

// Consumed band tunables snapshot; inequality vs last frame triggers an invariant rebuild. iCount
// defaults to -1 (never a resolved count) so the first real frame always rebuilds. gWaterLowChoppiness,
// gWaterLowTimeScale, and the framing amplitude-fade scale are deliberately absent because they are
// read per frame.
struct WaveBandTunables
{
	int64_t iCount = -1;
	float fDirectionDegrees = 0.0f;
	float fSpreadDegrees = 0.0f;
	float fWavelengthShortest = 0.0f;
	float fWavelengthLongest = 0.0f;
	float fSlope = 0.0f;

	bool operator==(const WaveBandTunables&) const = default;
};

static GerstnerWaveBandStaging sLowWaveStaging {};
static WaveBandTunables sLowWaveTunables {};

// Cached wave terms require fixed per-wave float expression order and RandomEngine consumption: two draws per wave, both
// always taken.
static void PopulateGerstnerBand(const WaveBandTunables& rTunables, shaders::MainLayout& rMainLayout, double fWaveTime, double fWaveCameraX, double fWaveCameraY, float fAmplitudeScale, float fSteepness, bool bKeepUnfadedForFoam, float fQuadSize, float fFoamTexelSpacing)
{
	if (fAmplitudeScale <= 0.0f && !bKeepUnfadedForFoam)
	{
		rMainLayout.iWaterLowCount = 0;
		rMainLayout.fWaterLowAmplitudeScale = 0.0f;
		return;
	}

	int64_t iCount = rTunables.iCount;
	if (rTunables != sLowWaveTunables)
	{
		sLowWaveTunables = rTunables;

		// Wavelengths are geometric between Shortest and Longest, and dividing amplitude by sqrt(count) keeps the band's
		// RMS slope independent of the count.
		float fWavelengthShortest = rTunables.fWavelengthShortest;
		float fWavelengthLongest = rTunables.fWavelengthLongest;
		float fWavelengthRatio = fWavelengthLongest / fWavelengthShortest;
		float fAmplitudeNumerator = rTunables.fSlope / std::sqrt(static_cast<float>(iCount));
		common::RandomEngine randomEngine(0ui32);
		for (int64_t i = 0; i < iCount; ++i)
		{
			float fDirectionRandom = common::Random(randomEngine);
			float fPhaseRandom = common::Random(randomEngine);

			float fWavelength = fWavelengthShortest * std::pow(fWavelengthRatio, static_cast<float>(i) / static_cast<float>(iCount - 1));
			float fWavenumber = XM_2PI / fWavelength;
			sLowWaveStaging.pf4WavesTwo[i].x = fWavenumber;

			// Counter-clockwise from +x.
			float fAngle = XMConvertToRadians(rTunables.fDirectionDegrees + rTunables.fSpreadDegrees * (2.0f * fDirectionRandom - 1.0f));
			sLowWaveStaging.pf4WavesOne[i].x = std::cos(fAngle);
			sLowWaveStaging.pf4WavesOne[i].y = std::sin(fAngle);
			sLowWaveStaging.pf4WavesOne[i].z = fAmplitudeNumerator / fWavenumber;

			sLowWaveStaging.pf4WavesTwo[i].z = std::sqrt(9.81f * fWavenumber);
			sLowWaveStaging.pfPhaseOffset[i] = XM_2PI * fPhaseRandom;
		}
	}

	// The shader phase is k*dot(D, x) + w, so subtracting the time term makes waves travel along +D.
	double fTimeScale = static_cast<double>(gWaterLowTimeScale.mfCurrent);
	float fAliasWeightSum = 0.0f;
	float fFoamWeightSum = 0.0f;
	for (int64_t i = 0; i < iCount; ++i)
	{
		// A wave shorter than two grid quads aliases on the vertex grid and flickers as the quad size re-latches.
		float fQuads = XM_2PI / (sLowWaveStaging.pf4WavesTwo[i].x * fQuadSize);
		float fAlias = std::clamp((fQuads - 2.0f) * 0.5f, 0.0f, 1.0f);
		float fAliasWeight = fAlias * fAlias * (3.0f - 2.0f * fAlias);
		fAliasWeightSum += fAliasWeight;
		sLowWaveStaging.pf4WavesTwo[i].y = sLowWaveStaging.pf4WavesOne[i].z * fAliasWeight;
		// The foam source is sampled per foam tile texel, so its filter depends only on the fixed texel spacing.
		float fSamples = XM_2PI / (sLowWaveStaging.pf4WavesTwo[i].x * fFoamTexelSpacing);
		float fFoamAlias = std::clamp((fSamples - 2.0f) * 0.5f, 0.0f, 1.0f);
		float fFoamWeight = fFoamAlias * fFoamAlias * (3.0f - 2.0f * fFoamAlias);
		fFoamWeightSum += fFoamWeight;
		sLowWaveStaging.pf4WavesOne[i].w = fSteepness * sLowWaveStaging.pf4WavesTwo[i].x * sLowWaveStaging.pf4WavesOne[i].z * fFoamWeight;
		double fDirectionX = static_cast<double>(sLowWaveStaging.pf4WavesOne[i].x);
		double fDirectionY = static_cast<double>(sLowWaveStaging.pf4WavesOne[i].y);
		double fWavenumber = static_cast<double>(sLowWaveStaging.pf4WavesTwo[i].x);
		double fRate = static_cast<double>(sLowWaveStaging.pf4WavesTwo[i].z);
		double fPhaseOffset = static_cast<double>(sLowWaveStaging.pfPhaseOffset[i]);
		sLowWaveStaging.pf4WavesTwo[i].w = static_cast<float>(std::fmod((fDirectionX * fWaveCameraX + fDirectionY * fWaveCameraY) * fWavenumber + fPhaseOffset - fRate * fTimeScale * fWaveTime, kfWaveTwoPi));
	}

	if (fAliasWeightSum <= 0.0f && (!bKeepUnfadedForFoam || fFoamWeightSum <= 0.0f))
	{
		rMainLayout.iWaterLowCount = 0;
		rMainLayout.fWaterLowAmplitudeScale = 0.0f;
		return;
	}

	std::memcpy(rMainLayout.pf4LowWavesOne, sLowWaveStaging.pf4WavesOne, static_cast<size_t>(iCount) * sizeof(rMainLayout.pf4LowWavesOne[0]));
	std::memcpy(rMainLayout.pf4LowWavesTwo, sLowWaveStaging.pf4WavesTwo, static_cast<size_t>(iCount) * sizeof(rMainLayout.pf4LowWavesTwo[0]));
	rMainLayout.iWaterLowCount = static_cast<int32_t>(iCount);
	rMainLayout.fWaterLowAmplitudeScale = rTunables.fSlope > 0.0f && fAliasWeightSum > 0.0f ? fAmplitudeScale : 0.0f;
}

// Wave phase reduction uses the same elapsed time as RenderFrameGlobal. PopulateGerstnerBand publishes a zero
// count when no wave survives the mesh-quad filter and, while foam generation is active, none survives the foam
// tile-texel filter either, or when framing fully fades the low band while foam generation is inactive, so
// WaterDisplacement.comp and WaterFoam.comp skip that band's Gerstner loop.
static void PopulateWaves(int64_t iCommandBuffer, shaders::MainLayout& rMainLayout, double fCurrentTime, GraphicsQualityLevel eWaterLevel, int64_t iActiveQuadX, int64_t iActiveQuadY)
{
	if (eWaterLevel == GraphicsQualityLevel::kLow)
	{
		rMainLayout.iWaterLowCount = 0;
		rMainLayout.fWaterLowAmplitudeScale = 0.0f;
		rMainLayout.fWaterMediumAmplitudeScale = 0.0f;
		rMainLayout.fWaterBeachAmplitudeScale = 0.0f;
		rMainLayout.fWaterBeachSurfFoamScale = 0.0f;
		rMainLayout.fWaterActiveQuadWavenumber = 0.0f;
		rMainLayout.f2WaterBeachNormalHalfStepUv.x = 0.0f;
		rMainLayout.f2WaterBeachNormalHalfStepUv.y = 0.0f;
		rMainLayout.f2WaterBeachNormalSpanInverse.x = 0.0f;
		rMainLayout.f2WaterBeachNormalSpanInverse.y = 0.0f;
		WriteZeroWaterFftDispatches(iCommandBuffer);
		return;
	}

	double fWaveTime = fCurrentTime;
	XMFLOAT4A f4WaveCameraPosition {};
	XMStoreFloat4A(&f4WaveCameraPosition, engine::gpCamera->mVecPosition);
	// WaterDisplacement.comp adds dot(direction, worldPosition - waterOrigin) to this term, so the term must carry the
	// absolute camera position for the wave phase to be continuous: reconstruct it as a double from the camera cell
	// and the camera's local position, exactly as the reduced water origins do. CPU only — the uploaded phase is
	// already reduced modulo 2*pi.
	auto [fWaveCellX, fWaveCellY] = CellCenterOffsetDouble(kOriginCoordinate, engine::gpCamera->mBasisCoordinate);
	double fWaveCameraX = fWaveCellX + static_cast<double>(f4WaveCameraPosition.x);
	double fWaveCameraY = fWaveCellY + static_cast<double>(f4WaveCameraPosition.y);

	// Camera framing scales geometric wave amplitudes using each band's AmplitudeFadeStart and AmplitudeFadeEnd settings;
	// beach waves share the low band's fade.
	float fCameraFraming = engine::gpCamera->RenderFraming();
	float fQuadSizeX = engine::gpCamera->mf2VisibleAreaQuadSize.x;
	float fQuadSizeY = engine::gpCamera->mf2VisibleAreaQuadSize.y;
	float fQuadSize = std::max(fQuadSizeX, fQuadSizeY);
	float fQuadSizeInverse = 1.0f / fQuadSize;
	rMainLayout.fWaterActiveQuadWavenumber = XM_2PI * fQuadSizeInverse;
	rMainLayout.f2WaterBeachNormalHalfStepUv.x = 0.5f / static_cast<float>(iActiveQuadX);
	rMainLayout.f2WaterBeachNormalHalfStepUv.y = 0.5f / static_cast<float>(iActiveQuadY);
	rMainLayout.f2WaterBeachNormalSpanInverse.x = 1.0f / fQuadSizeX;
	rMainLayout.f2WaterBeachNormalSpanInverse.y = 1.0f / fQuadSizeY;

	float fLowFadeStart = gWaterLowAmplitudeFadeStart.mfCurrent;
	float fLowFadeEnd = gWaterLowAmplitudeFadeEnd.mfCurrent;
	float fLowAmplitudeScale = std::clamp((fLowFadeEnd - fCameraFraming) / std::max(fLowFadeEnd - fLowFadeStart, 1.0e-3f), 0.0f, 1.0f);
	BeachShoalingBounds beachBounds = ComputeBeachShoalingBounds();
	float fBeachNyquistQuads = beachBounds.fMaxEffectiveWavelength * fQuadSizeInverse;
	bool bBeachEnabled = !gWaterDisableBeachWaves.Get<bool>() && gWaterBeachWaveAmplitude.mfCurrent > 0.0f;
	rMainLayout.fWaterBeachAmplitudeScale = bBeachEnabled && fBeachNyquistQuads > 2.0f ? fLowAmplitudeScale : 0.0f;
	// Surf foam is sampled per foam tile texel, so the mesh Nyquist gate does not apply to it, and its camera-height
	// fade is folded into fWaterBeachSurfFoamEmission.
	rMainLayout.fWaterBeachSurfFoamScale = bBeachEnabled ? 1.0f : 0.0f;
	float fMediumAmplitudeScale = WaterMediumAmplitudeFade(fCameraFraming);

	bool bKeepUnfadedForFoam = WaterFoamActive() && gWaterFoamEmissionRate.mfCurrent > 0.0f;

	if (gWaterDisableLowWaves.Get<bool>())
	{
		rMainLayout.iWaterLowCount = 0;
		rMainLayout.fWaterLowAmplitudeScale = 0.0f;
	}
	else
	{
		WaveBandTunables lowTunables {.iCount = gWaterLowCount.Get<int64_t>(), .fDirectionDegrees = gWaterLowDirectionDegrees.mfCurrent, .fSpreadDegrees = gWaterLowSpreadDegrees.mfCurrent, .fWavelengthShortest = gWaterLowWavelengthShortest.mfCurrent, .fWavelengthLongest = gWaterLowWavelengthLongest.mfCurrent, .fSlope = gWaterLowSlope.mfCurrent};
		float fLowSteepness = ComputeGerstnerBandSteepness(lowTunables.fSlope, gWaterLowChoppiness.mfCurrent);
		PopulateGerstnerBand(lowTunables, rMainLayout, fWaveTime, fWaveCameraX, fWaveCameraY, fLowAmplitudeScale, fLowSteepness, bKeepUnfadedForFoam, fQuadSize, 1.0f / static_cast<float>(gWaterFoamTileTextureDensity.Get<int64_t>()));
	}

	PopulateWaterFft(iCommandBuffer, rMainLayout, fWaveCameraX, fWaveCameraY, fMediumAmplitudeScale, fQuadSize);
}

// Every texel of every kept foam tile, one workgroup layer per tile; PopulateWaterFoam set the kept counts in Global.
static void WriteWaterFoamDispatch(int64_t iCommandBuffer)
{
	int64_t iLayerSide = static_cast<int64_t>(gpTextureManager->mRenderTargetTextures.mWaterFoamTexture.mInfo.vkExtent3D.width);
	gpPipelineManager->mpPipelines[kPipelineWaterFoam].WriteIndirectComputeBuffer(iCommandBuffer, TileCount(iLayerSide), TileCount(iLayerSide), giWaterFoamKeptTilesX * giWaterFoamKeptTilesY);
}

void ClearWaterMain(int64_t iCommandBuffer)
{
	shaders::MainLayout& rMainLayout = *reinterpret_cast<shaders::MainLayout*>(&gpBufferManager->mMainLayoutUniformBuffers.at(iCommandBuffer).mpMappedMemory[0]);
	gpPipelineManager->mpPipelines[kPipelineWater].WriteIndirectBuffer(iCommandBuffer, 0);
	gpPipelineManager->mpPipelines[kPipelineWaterDisplacement].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
	WriteZeroWaterFftDispatches(iCommandBuffer);
	WriteWaterFoamDispatch(iCommandBuffer);
	rMainLayout.iWaterLowCount = 0;
	rMainLayout.iWaterActiveQuadX = 0;
	rMainLayout.iWaterActiveQuadY = 0;
	rMainLayout.fWaterLowAmplitudeScale = 0.0f;
	rMainLayout.fWaterMediumAmplitudeScale = 0.0f;
	rMainLayout.fWaterBeachAmplitudeScale = 0.0f;
	rMainLayout.fWaterBeachSurfFoamScale = 0.0f;
	rMainLayout.fWaterActiveQuadWavenumber = 0.0f;
	rMainLayout.f2WaterBeachNormalHalfStepUv.x = 0.0f;
	rMainLayout.f2WaterBeachNormalHalfStepUv.y = 0.0f;
	rMainLayout.f2WaterBeachNormalSpanInverse.x = 0.0f;
	rMainLayout.f2WaterBeachNormalSpanInverse.y = 0.0f;
}

void RenderWaterMain(int64_t iCommandBuffer, std::chrono::duration<double> currentTime)
{
	shaders::MainLayout& rMainLayout = *reinterpret_cast<shaders::MainLayout*>(&gpBufferManager->mMainLayoutUniformBuffers.at(iCommandBuffer).mpMappedMemory[0]);
	GraphicsQualityLevel eWaterLevel = static_cast<GraphicsQualityLevel>(gWaterLevel.Get<int64_t>());

	// Per-frame visible-area LOD draw params for water. The water pipeline binds a single concat
	// mesh buffer holding all LODs; per-frame we tell vkCmdDrawIndexedIndirect which LOD's index
	// range and vertex base to draw. engine::CameraBase computes miVisibleAreaLevelOfDetail from framing with 4×
	// hysteresis bands; mesh density and snap-grid are in lockstep. Terrain draws via one
	// vkCmdDrawIndexedIndirect per island template in CommandBufferRecordMain.cpp.
	int64_t iLevelOfDetail = engine::gpCamera->miVisibleAreaLevelOfDetail;
	const BufferManager::VisibleAreaMeshLod& rWaterLevelOfDetail = gpBufferManager->mpWaterMeshLods[iLevelOfDetail];
	gpPipelineManager->mpPipelines[kPipelineWater].WriteIndirectBuffer(iCommandBuffer, 1, rWaterLevelOfDetail.iIndexCount, rWaterLevelOfDetail.iIndexOffset, rWaterLevelOfDetail.iVertexOffset);

	// Active LOD's vertex-grid dims (iQuadCount* == iMeshX/Y - 1). Read by:
	//   1) WaterDisplacement.comp — bounds-checks each thread, only writes the top-left rectangle.
	//   2) Water.vert — scales f2InTexcoord to the matching texel index via texelFetch.
	// All consumers read the same values, including frames with no renderable camera cell.
	rMainLayout.iWaterActiveQuadX = static_cast<int32_t>(rWaterLevelOfDetail.iQuadCountX);
	rMainLayout.iWaterActiveQuadY = static_cast<int32_t>(rWaterLevelOfDetail.iQuadCountY);

	// Low writes a zero dispatch because Water.vert also bypasses the displacement textures. Medium and High use
	// one workgroup per kiComputeTileSize block over the active LOD sub-region, written per framebuffer to match
	// RecordComputeIndirect's slot indexing.
	if (eWaterLevel == GraphicsQualityLevel::kLow)
	{
		gpPipelineManager->mpPipelines[kPipelineWaterDisplacement].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
	}
	else
	{
		gpPipelineManager->mpPipelines[kPipelineWaterDisplacement].WriteIndirectComputeBuffer(iCommandBuffer, TileCount(rWaterLevelOfDetail.iQuadCountX + 1), TileCount(rWaterLevelOfDetail.iQuadCountY + 1), 1);
	}
	WriteWaterFoamDispatch(iCommandBuffer);

	PopulateWaves(iCommandBuffer, rMainLayout, currentTime.count(), eWaterLevel, rWaterLevelOfDetail.iQuadCountX, rWaterLevelOfDetail.iQuadCountY);
}

} // namespace engine

#endif // defined(BT_CLIENT)
