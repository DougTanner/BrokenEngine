#if defined(BT_CLIENT)

#include "Ui/GraphicsQualityWrappersBase.h"
#include "Ui/WaterWrappersBase.h"
#include "Render.h"

namespace engine
{

int64_t WaterFftActiveCascadeCount()
{
	if (gWaterLevel.Get<int64_t>() == static_cast<int64_t>(GraphicsQualityLevel::kLow))
	{
		return 0;
	}

	if (gWaterDisableMediumWaves.Get<bool>())
	{
		return 0;
	}
	return gWaterMediumCascadeTwoEnabled.Get<bool>() ? shaders::kiWaterFftCascadeCount : shaders::kiWaterFftCascadeCount - 1;
}

float WaterMediumAmplitudeFade(float fCameraFraming)
{
	int64_t iActiveCascadeCount = WaterFftActiveCascadeCount();
	if (iActiveCascadeCount == 0)
	{
		return 0.0f;
	}

	if (gWaterMediumWindSpeed.mfCurrent <= 0.0f)
	{
		return 0.0f;
	}

	if (gWaterMediumAmplitudeScale.mfCurrent <= 0.0f)
	{
		return 0.0f;
	}
	float pfCascadeWeights[shaders::kiWaterFftCascadeCount] = {gWaterMediumCascadeZeroWeight.mfCurrent, gWaterMediumCascadeOneWeight.mfCurrent, gWaterMediumCascadeTwoWeight.mfCurrent};
	if (!std::ranges::any_of(std::span<const float>(pfCascadeWeights, static_cast<size_t>(iActiveCascadeCount)), [](float fWeight)
	{
		return fWeight > 0.0f;
	}))
	{
		return 0.0f;
	}
	float fMediumFadeStart = gWaterMediumAmplitudeFadeStart.mfCurrent;
	float fMediumFadeEnd = gWaterMediumAmplitudeFadeEnd.mfCurrent;
	return std::clamp((fMediumFadeEnd - fCameraFraming) / std::max(fMediumFadeEnd - fMediumFadeStart, 1.0e-3f), 0.0f, 1.0f);
}

static double sfWaterFftTime = 0.0;

void AdvanceWaterFftTime(std::chrono::duration<float> elapsedTime)
{
	static std::chrono::duration<float> sPreviousElapsedTime(0.0f);
	std::chrono::duration<float> deltaTime = std::max(std::chrono::duration<float>(0.0f), elapsedTime - sPreviousElapsedTime);
	sPreviousElapsedTime = elapsedTime;
	if (gbGraphicsPinned)
	{
		sfWaterFftTime = 0.0;
	}
	else
	{
		sfWaterFftTime += static_cast<double>(deltaTime.count()) * static_cast<double>(gWaterMediumTimeScale.mfCurrent);
	}
}

// Spectrum-affecting FFT tunables snapshot; inequality triggers WaterFftSpectrum.comp H0 regeneration.
struct WaterFftSpectrumTunables
{
	float fWindSpeed = -1.0f;
	float fWindDirectionDegrees = 0.0f;
	float fFetch = 0.0f;
	float fWaterDepth = 0.0f;
	float fSwell = 0.0f;
	float fDirectionalSpread = 0.0f;
	float fShortWaveDamping = 0.0f;
	float fCascadeZeroSize = 0.0f;
	float fCascadeOneSize = 0.0f;
	float fCascadeTwoSize = 0.0f;
	int64_t iActiveCascadeCount = 0;

	bool operator==(const WaterFftSpectrumTunables&) const = default;
};
static WaterFftSpectrumTunables sWaterFftSpectrumTunables {};

void WriteZeroWaterFftDispatches(int64_t iCommandBuffer)
{
	int64_t iActiveCascadeCount = WaterFftActiveCascadeCount();
	for (int64_t i = 0; i < iActiveCascadeCount; ++i)
	{
		gpPipelineManager->mpWaterFftSpectrumPipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
		gpPipelineManager->mpWaterFftTimeStepPipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
		gpPipelineManager->mpWaterFftInversePipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
		gpPipelineManager->mpWaterFftMergePipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
	}
	shaders::MainLayout& rMainLayout = *reinterpret_cast<shaders::MainLayout*>(&gpBufferManager->mMainLayoutUniformBuffers.at(iCommandBuffer).mpMappedMemory[0]);
	for (int64_t i = 0; i < shaders::kiWaterFftCascadeCount; ++i)
	{
		rMainLayout.pfWaterFftCascadeWeight[i] = 0.0f;
	}
}

void PopulateWaterFft(int64_t iCommandBuffer, shaders::MainLayout& rMainLayout, double fWaveCameraX, double fWaveCameraY, float fMediumAmplitudeScale, float fQuadSize)
{
	if (fMediumAmplitudeScale <= 0.0f)
	{
		WriteZeroWaterFftDispatches(iCommandBuffer);
		rMainLayout.fWaterMediumAmplitudeScale = 0.0f;
		return;
	}
	int64_t iActiveCascadeCount = WaterFftActiveCascadeCount();
	float fWindSpeed = gWaterMediumWindSpeed.mfCurrent;

	static constexpr float kfGravity = 9.81f;
	// Split adjacent cascades at kfSplitCyclesPerPatch cycles per finer patch, clamped so every cascade retains usable bins without overlap or aliasing.
	static constexpr double kfSplitCyclesPerPatch = 4.0;

	float fCascadeZeroSize = gWaterMediumCascadeZeroSize.mfCurrent;
	float fCascadeOneSize = gWaterMediumCascadeOneSize.mfCurrent;
	float fCascadeTwoSize = gWaterMediumCascadeTwoSize.mfCurrent;
	float pfCascadeSizes[shaders::kiWaterFftCascadeCount] = {fCascadeZeroSize, fCascadeOneSize, fCascadeTwoSize};
	float pfCascadeWeights[shaders::kiWaterFftCascadeCount] = {gWaterMediumCascadeZeroWeight.mfCurrent, gWaterMediumCascadeOneWeight.mfCurrent, gWaterMediumCascadeTwoWeight.mfCurrent};
	double pfCascadeLength[shaders::kiWaterFftCascadeCount] {};
	double pfCascadeInverseLength[shaders::kiWaterFftCascadeCount] {};
	float pfCascadeDeltaK[shaders::kiWaterFftCascadeCount] {};
	for (int64_t i = 0; i < shaders::kiWaterFftCascadeCount; ++i)
	{
		pfCascadeLength[i] = static_cast<double>(pfCascadeSizes[i]);
		pfCascadeInverseLength[i] = 1.0 / pfCascadeLength[i];
		pfCascadeDeltaK[i] = static_cast<float>(kfWaveTwoPi * pfCascadeInverseLength[i]);
	}

	const RenderTargetTextures& rTextures = gpTextureManager->mRenderTargetTextures;
	int64_t piCascadeResolution[shaders::kiWaterFftCascadeCount] {};
	int64_t piCascadeMipLevels[shaders::kiWaterFftCascadeCount] {};
	for (int64_t i = 0; i < shaders::kiWaterFftCascadeCount; ++i)
	{
		piCascadeResolution[i] = static_cast<int64_t>(rTextures.mpWaterFftDisplacementTextures[i].mInfo.vkExtent3D.width);
		piCascadeMipLevels[i] = rTextures.mpWaterFftDisplacementTextures[i].mInfo.iMipLevels;
	}

	// Derive integer squared-bin cutoffs from unrounded cycles-per-meter splits so adjacent cascades partition physical
	// modes without binary32 boundary overlap.
	double fNyquistCycles0 = 0.5 * static_cast<double>(piCascadeResolution[0]) * pfCascadeInverseLength[0];
	double fNyquistCycles1 = 0.5 * static_cast<double>(piCascadeResolution[1]) * pfCascadeInverseLength[1];
	double fNyquistCycles2 = 0.5 * static_cast<double>(piCascadeResolution[2]) * pfCascadeInverseLength[2];
	// The explicit DC guard in WaterFftSpectrum.comp owns the lower cutoff of the coarsest cascade.
	double fCyclesMin2 = 0.0;
	double fSplit12Cycles = std::clamp(kfSplitCyclesPerPatch * pfCascadeInverseLength[1], pfCascadeInverseLength[2], fNyquistCycles2);
	double fSplit01MaxCycles = std::min(fNyquistCycles0, fNyquistCycles1);
	double fSplit01MinCycles = std::min(fSplit12Cycles + 2.0 * pfCascadeInverseLength[1], fSplit01MaxCycles);
	double fSplit01Cycles = std::clamp(kfSplitCyclesPerPatch * pfCascadeInverseLength[0], fSplit01MinCycles, fSplit01MaxCycles);
	double pfCascadeCyclesMin[shaders::kiWaterFftCascadeCount] = {fSplit01Cycles, fSplit12Cycles, fCyclesMin2};
	double pfCascadeCyclesMax[shaders::kiWaterFftCascadeCount] = {fNyquistCycles0, fSplit01Cycles, fSplit12Cycles};
	auto CyclesToBinSquaredCutoff = [](double fCycles, double fLength) -> int32_t
	{
		if (fCycles <= 0.0)
		{
			return 0;
		}
		double fBins = fCycles * fLength;
		return static_cast<int32_t>(std::ceil(fBins * fBins - 1.0e-9));
	};
	float fAmplitudeScale = gWaterMediumAmplitudeScale.mfCurrent;

	for (int64_t i = 0; i < shaders::kiWaterFftCascadeCount; ++i)
	{
		double fInverseLength = pfCascadeInverseLength[i];
		rMainLayout.pf2WaterFftCascadeOriginUv[i].x = static_cast<float>(std::fmod(fWaveCameraX * fInverseLength, 1.0));
		rMainLayout.pf2WaterFftCascadeOriginUv[i].y = static_cast<float>(std::fmod(fWaveCameraY * fInverseLength, 1.0));
		rMainLayout.pfWaterFftCascadeInverseLength[i] = static_cast<float>(fInverseLength);
		rMainLayout.pfWaterFftCascadeDeltaK[i] = pfCascadeDeltaK[i];
		rMainLayout.piWaterFftCascadeBinSquaredMin[i] = CyclesToBinSquaredCutoff(pfCascadeCyclesMin[i], pfCascadeLength[i]);
		rMainLayout.piWaterFftCascadeBinSquaredMax[i] = CyclesToBinSquaredCutoff(pfCascadeCyclesMax[i], pfCascadeLength[i]);
		rMainLayout.pfWaterFftCascadeWeight[i] = i < iActiveCascadeCount ? fAmplitudeScale * pfCascadeWeights[i] : 0.0f;
		float fTexelSize = pfCascadeSizes[i] / static_cast<float>(piCascadeResolution[i]);
		rMainLayout.pfWaterFftDisplacementLod[i] = std::clamp(std::log2(std::max(fQuadSize / fTexelSize, 1.0f)), 0.0f, static_cast<float>(piCascadeMipLevels[i] - 1));
	}

	float fWindDirectionDegrees = gWaterMediumWindDirectionDegrees.mfCurrent;
	float fFetch = gWaterMediumFetch.mfCurrent;
	float fWaterDepth = gWaterMediumWaterDepth.mfCurrent;
	float fSwell = gWaterMediumSwell.mfCurrent;
	float fDirectionalSpread = std::clamp(gWaterMediumDirectionalSpread.mfCurrent, 0.0f, 1.0f);
	float fShortWaveDamping = gWaterMediumShortWaveDamping.mfCurrent;

	float fWindRadians = XMConvertToRadians(fWindDirectionDegrees);
	float fWindCosine = std::cos(fWindRadians);
	float fWindSine = std::sin(fWindRadians);
	float fAlpha = 0.076f * std::pow((fWindSpeed * fWindSpeed) / (fFetch * kfGravity), 0.22f);
	float fPeakOmega = 22.0f * std::cbrt((kfGravity * kfGravity) / (fWindSpeed * fFetch));

	rMainLayout.f2WaterFftWindDirection.x = fWindCosine;
	rMainLayout.f2WaterFftWindDirection.y = fWindSine;
	rMainLayout.fWaterFftDepth = fWaterDepth;
	rMainLayout.fWaterFftDepthOverGravitySquareRoot = std::sqrt(fWaterDepth / kfGravity);
	rMainLayout.fWaterFftSwellScale = 16.0f * fSwell * fSwell;
	rMainLayout.fWaterFftDirectionalSpread = fDirectionalSpread;
	rMainLayout.fWaterFftShortWaveDampingSquared = fShortWaveDamping * fShortWaveDamping;
	rMainLayout.fWaterFftAlphaGravitySquared = fAlpha * kfGravity * kfGravity;
	rMainLayout.fWaterFftPeakOmega = fPeakOmega;
	rMainLayout.fWaterFftHasselmannTailSlope = -2.33f - 1.45f * (fWindSpeed * fPeakOmega / kfGravity - 1.17f);
	rMainLayout.fWaterFftTime = static_cast<float>(sfWaterFftTime);
	rMainLayout.fWaterFftChoppiness = gWaterMediumChoppiness.mfCurrent;
	rMainLayout.fWaterFftAsymmetrySkew = gWaterMediumAsymmetrySkew.mfCurrent;
	rMainLayout.fWaterMediumAmplitudeScale = fMediumAmplitudeScale;

	WaterFftSpectrumTunables spectrumTunables
	{
		.fWindSpeed = fWindSpeed,
		.fWindDirectionDegrees = fWindDirectionDegrees,
		.fFetch = fFetch,
		.fWaterDepth = fWaterDepth,
		.fSwell = fSwell,
		.fDirectionalSpread = fDirectionalSpread,
		.fShortWaveDamping = fShortWaveDamping,
		.fCascadeZeroSize = fCascadeZeroSize,
		.fCascadeOneSize = fCascadeOneSize,
		.fCascadeTwoSize = fCascadeTwoSize,
		.iActiveCascadeCount = iActiveCascadeCount,
	};
	bool bSpectrumDirty = gbWaterFftSpectrumDirty || spectrumTunables != sWaterFftSpectrumTunables;
	if (bSpectrumDirty)
	{
		sWaterFftSpectrumTunables = spectrumTunables;
		gbWaterFftSpectrumDirty = false;
	}

	for (int64_t i = 0; i < iActiveCascadeCount; ++i)
	{
		int64_t iTileGroups = piCascadeResolution[i] / shaders::kiComputeTileSize;
		if (bSpectrumDirty)
		{
			gpPipelineManager->mpWaterFftSpectrumPipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, iTileGroups, iTileGroups, 1);
		}
		else
		{
			gpPipelineManager->mpWaterFftSpectrumPipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
		}
		gpPipelineManager->mpWaterFftTimeStepPipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, iTileGroups, iTileGroups, 1);
		gpPipelineManager->mpWaterFftInversePipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 1, piCascadeResolution[i], 2);
		gpPipelineManager->mpWaterFftMergePipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, iTileGroups, iTileGroups, 1);
	}
}

} // namespace engine

#endif // defined(BT_CLIENT)
