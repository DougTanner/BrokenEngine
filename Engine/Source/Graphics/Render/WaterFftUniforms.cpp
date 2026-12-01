#if defined(BT_CLIENT)

#include "Ui/GraphicsQualityWrappersBase.h"
#include "Ui/WaterWrappersBase.h"
#include "Render.h"

namespace engine
{

bool WaterFftActive()
{
	return gWaterLevel.Get<int64_t>() == static_cast<int64_t>(GraphicsQualityLevel::kHigh) && !gWaterDisableMediumWaves.Get<bool>();
}

float WaterMediumAmplitudeFade(float fCameraFraming)
{
	if (!WaterFftActive())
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
	if (gWaterMediumCascadeZeroWeight.mfCurrent <= 0.0f && gWaterMediumCascadeOneWeight.mfCurrent <= 0.0f && gWaterMediumCascadeTwoWeight.mfCurrent <= 0.0f)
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

	bool operator==(const WaterFftSpectrumTunables&) const = default;
};
static WaterFftSpectrumTunables sWaterFftSpectrumTunables {};

void WriteZeroWaterFftDispatches(int64_t iCommandBuffer)
{
	for (int64_t i = 0; i < shaders::kiWaterFftCascadeCount; ++i)
	{
		gpPipelineManager->mpWaterFftSpectrumPipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
		gpPipelineManager->mpWaterFftTimeStepPipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
		gpPipelineManager->mpWaterFftInversePipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
		gpPipelineManager->mpWaterFftMergePipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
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

	// Derive integer squared-bin cutoffs from unrounded cycles-per-meter splits so adjacent cascades partition physical
	// modes without binary32 boundary overlap.
	double fHalfSize = 0.5 * static_cast<double>(shaders::kiWaterFftSize);
	double fNyquistCycles0 = fHalfSize * pfCascadeInverseLength[0];
	double fNyquistCycles1 = fHalfSize * pfCascadeInverseLength[1];
	double fNyquistCycles2 = fHalfSize * pfCascadeInverseLength[2];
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
		rMainLayout.pfWaterFftCascadeWeight[i] = fAmplitudeScale * pfCascadeWeights[i];
		float fTexelSize = pfCascadeSizes[i] / static_cast<float>(shaders::kiWaterFftSize);
		rMainLayout.pfWaterFftDisplacementLod[i] = std::clamp(std::log2(std::max(fQuadSize / fTexelSize, 1.0f)), 0.0f, static_cast<float>(shaders::kiWaterFftMipLevels - 1));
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
	};
	bool bSpectrumDirty = gbWaterFftSpectrumDirty || spectrumTunables != sWaterFftSpectrumTunables;
	if (bSpectrumDirty)
	{
		sWaterFftSpectrumTunables = spectrumTunables;
		gbWaterFftSpectrumDirty = false;
	}

	static constexpr int64_t kiFftTileGroups = shaders::kiWaterFftSize / shaders::kiComputeTileSize;
	for (int64_t i = 0; i < shaders::kiWaterFftCascadeCount; ++i)
	{
		if (bSpectrumDirty)
		{
			gpPipelineManager->mpWaterFftSpectrumPipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, kiFftTileGroups, kiFftTileGroups, 1);
		}
		else
		{
			gpPipelineManager->mpWaterFftSpectrumPipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
		}
		gpPipelineManager->mpWaterFftTimeStepPipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, kiFftTileGroups, kiFftTileGroups, 1);
		gpPipelineManager->mpWaterFftInversePipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 1, shaders::kiWaterFftSize, 2);
		gpPipelineManager->mpWaterFftMergePipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, kiFftTileGroups, kiFftTileGroups, 1);
	}
}

} // namespace engine

#endif // defined(BT_CLIENT)
