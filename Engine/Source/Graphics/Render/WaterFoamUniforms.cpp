#if defined(BT_CLIENT)

#include "Graphics/CameraBase.h"
#include "Ui/GraphicsQualityWrappersBase.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/HeightLerpWrapperQuartet.h"
#include "Ui/WaterWrappersBase.h"
#include "Render.h"
#include "WaterUniformsInternal.h"

namespace engine
{

bool WaterFoamActive()
{
	return gWaterFoamSystemEnabled.Get<bool>() && gWaterLevel.Get<int64_t>() > static_cast<int64_t>(GraphicsQualityLevel::kLow);
}

float ComputeWaterFoamAltitudeBlend(float fCameraFraming)
{
	return engine::LerpAtHeight(fCameraFraming, gWaterFoamAltitudeBlendStart.mfCurrent, gWaterFoamAltitudeBlendEnd.mfCurrent, 0.0f, 1.0f);
}

// End is the hard cutoff when Start >= End so foam generation never stays active at or above End.
float ComputeWaterFoamEmissionRate(float fCameraFraming)
{
	float fStart = gWaterFoamGenerationFadeStart.mfCurrent;
	float fEnd = gWaterFoamGenerationFadeEnd.mfCurrent;
	float fScale = 0.0f;
	if (fCameraFraming < fEnd)
	{
		fScale = fStart < fEnd ? engine::LerpAtHeight(fCameraFraming, fStart, fEnd, 1.0f, 0.0f) : 1.0f;
	}
	float fAltitudeBlend = ComputeWaterFoamAltitudeBlend(fCameraFraming);
	return std::lerp(gWaterFoamLowEmissionRate.mfCurrent, gWaterFoamHighEmissionRate.mfCurrent, fAltitudeBlend) * fScale;
}

constexpr float kfWaterFoamShrinkSettleSeconds = 0.2f;

void PopulateWaterFoam(shaders::GlobalLayout& rGlobalLayout, std::chrono::duration<double> elapsedTime)
{
	static bool sbInitialized = false;
	static bool sbPreviousBeachEnabled = true;
	static bool sbHistoryMayContainBeachFoam = false;
	static RetainedAreaBasis sRetainedBasis {};
	static XMFLOAT4 sf4PreviousArea {};
	static float sfPreviousFullWidth = 0.0f;
	static float sfActiveFraming = 0.0f;
	static float sfLastRequiredFraming = 0.0f;
	static float sfShrinkSettleSeconds = 0.0f;
	static std::chrono::duration<double> sPreviousElapsedTime(0.0);
	static std::chrono::steady_clock::time_point sPreviousUpdate {};

	if (!WaterFoamActive())
	{
		rGlobalLayout.water.iWaterFoamEnabled = 0;
		sbInitialized = false;
		sbHistoryMayContainBeachFoam = false;
		return;
	}

	std::chrono::steady_clock::time_point updateTime = std::chrono::steady_clock::now();
	XMFLOAT2 f2Offset = sRetainedBasis.Advance(engine::gpCamera->mBasisCoordinate);
	bool bBeachEnabled = !gWaterDisableBeachWaves.Get<bool>();
	bool bBeachDisabledEdge = sbInitialized && sbPreviousBeachEnabled && !bBeachEnabled && sbHistoryMayContainBeachFoam;
	bool bClockReset = sbInitialized && (sPreviousElapsedTime - elapsedTime) > kWaterFoamRewindThreshold;
	bool bReset = !sbInitialized || gbWaterFoamReset || bClockReset || bBeachDisabledEdge;
	// Wave elapsedTime follows simulation time; foam lifetime uses wall time across render gaps and holds while gameplay is paused.
	float fWallDeltaTime = !bReset ? std::chrono::duration<float>(updateTime - sPreviousUpdate).count() : 0.0f;
	float fDeltaTime = !gbGameplayPaused ? fWallDeltaTime : 0.0f;

	float fRenderFraming = engine::gpCamera->RenderFraming();
	const XMFLOAT4& rf4VisibleArea = engine::gpCamera->mf4RenderVisibleArea;
	// Derive span from latched quad count and size so panning does not introduce floating-point
	// cancellation jitter into fRequiredFraming.
	const BufferManager::VisibleAreaMeshLod& rWaterLevelOfDetail = gpBufferManager->mpWaterMeshLods[engine::gpCamera->miVisibleAreaLevelOfDetail];
	float fVisibleWidth = static_cast<float>(rWaterLevelOfDetail.iQuadCountX) * engine::gpCamera->mf2VisibleAreaQuadSize.x;
	float fVisibleHeight = static_cast<float>(rWaterLevelOfDetail.iQuadCountY) * engine::gpCamera->mf2VisibleAreaQuadSize.y;
	float fAspectRatio = gpSwapchainManager->mfAspectRatio;
	float fReferenceHeight = 2.0f * std::tan(0.5f * XMConvertToRadians(CameraBase::kfFramingFieldOfView));
	float fReferenceWidth = fReferenceHeight * fAspectRatio;
	VkExtent3D vkFoamExtent = gpTextureManager->mRenderTargetTextures.mWaterFoamHistoryTexture.mInfo.vkExtent3D;
	float fFoamWidth = static_cast<float>(vkFoamExtent.width);
	float fFoamHeight = static_cast<float>(vkFoamExtent.height);
	// Reserve two texels on each axis so floor-snapping in ComputeWorldSizedTexelArea keeps all four
	// edges of rf4VisibleArea inside f4Area, independently of gExtraArea.
	float fRequiredFraming = std::max(fVisibleWidth / (fReferenceWidth * (1.0f - 2.0f / fFoamWidth)), fVisibleHeight / (fReferenceHeight * (1.0f - 2.0f / fFoamHeight)));

	// Expand immediately on zoom-out; hold active framing during zoom-in until framing settles to avoid per-frame resampling.
	if (bReset)
	{
		sfActiveFraming = fRequiredFraming;
		sfLastRequiredFraming = fRequiredFraming;
		sfShrinkSettleSeconds = 0.0f;
	}
	else
	{
		if (fRequiredFraming >= sfActiveFraming)
		{
			sfActiveFraming = fRequiredFraming;
			sfShrinkSettleSeconds = 0.0f;
		}
		else if (fRequiredFraming != sfLastRequiredFraming)
		{
			sfShrinkSettleSeconds = 0.0f;
		}
		else
		{
			sfShrinkSettleSeconds += fWallDeltaTime;
			if (sfShrinkSettleSeconds >= kfWaterFoamShrinkSettleSeconds)
			{
				sfActiveFraming = fRequiredFraming;
				sfShrinkSettleSeconds = 0.0f;
			}
		}
		sfLastRequiredFraming = fRequiredFraming;
	}

	XMVECTOR vecVisibleCenter = XMVectorSet(0.5f * (rf4VisibleArea.x + rf4VisibleArea.z), 0.5f * (rf4VisibleArea.y + rf4VisibleArea.w), 0.0f, 1.0f);
	WorldSizedTexelArea area = ComputeWorldSizedTexelArea(1.0f, sfActiveFraming, fFoamWidth, fFoamHeight, fAspectRatio, vecVisibleCenter);
	XMFLOAT4 f4Area = area.f4Area;
	XMFLOAT4 f4PreviousArea = sf4PreviousArea;
	float fPreviousFullWidth = sfPreviousFullWidth;
	if (bReset)
	{
		f4PreviousArea = f4Area;
		fPreviousFullWidth = area.fFullWidth;
	}
	else
	{
		ShiftArea(f4PreviousArea, f2Offset);
	}
	float fAreaWidth = f4Area.z - f4Area.x;
	float fAreaHeight = f4Area.y - f4Area.w;
	float fPreviousAreaWidth = f4PreviousArea.z - f4PreviousArea.x;
	float fPreviousAreaHeight = f4PreviousArea.y - f4PreviousArea.w;
	float fFootprintRatio = area.fFullWidth / fPreviousFullWidth;
	float fAltitudeBlend = ComputeWaterFoamAltitudeBlend(fRenderFraming);
	float fJStart = std::lerp(gWaterFoamLowJStart.mfCurrent, gWaterFoamHighJStart.mfCurrent, fAltitudeBlend);
	float fJFull = std::min(std::lerp(gWaterFoamLowJFull.mfCurrent, gWaterFoamHighJFull.mfCurrent, fAltitudeBlend), fJStart - 0.001f);
	float fHalfLife = std::lerp(gWaterFoamLowHalfLife.mfCurrent, gWaterFoamHighHalfLife.mfCurrent, fAltitudeBlend);
	rGlobalLayout.water.f4WaterFoamArea = f4Area;
	rGlobalLayout.water.f4WaterFoamPreviousArea = f4PreviousArea;
	rGlobalLayout.water.f2WaterFoamAreaSize.x = fAreaWidth;
	rGlobalLayout.water.f2WaterFoamAreaSize.y = fAreaHeight;
	rGlobalLayout.water.f2WaterFoamAreaInverseSize.x = 1.0f / fAreaWidth;
	rGlobalLayout.water.f2WaterFoamAreaInverseSize.y = 1.0f / fAreaHeight;
	rGlobalLayout.water.f2WaterFoamPreviousAreaInverseSize.x = 1.0f / fPreviousAreaWidth;
	rGlobalLayout.water.f2WaterFoamPreviousAreaInverseSize.y = 1.0f / fPreviousAreaHeight;
	float fEmissionRate = ComputeWaterFoamEmissionRate(fRenderFraming);
	rGlobalLayout.water.fWaterFoamHistoryMip = fFootprintRatio > 1.0f ? std::log2(fFootprintRatio) : 0.0f;
	rGlobalLayout.water.fWaterFoamEmissionRate = fEmissionRate;
	rGlobalLayout.water.fWaterFoamJStart = fJStart;
	rGlobalLayout.water.fWaterFoamJInverseRange = 1.0f / (fJStart - fJFull);
	rGlobalLayout.water.fWaterFoamLowSpawnNoiseWeight = gWaterFoamLowSpawnNoiseAmount.mfCurrent * (1.0f - fAltitudeBlend);
	rGlobalLayout.water.fWaterFoamHighSpawnNoiseWeight = (gWaterFoamHighSpawnNoiseAmount.mfCurrent + gWaterFoamHighStreakStrength.mfCurrent) * fAltitudeBlend;
	float fDecayRate = std::log(2.0f) / fHalfLife;
	rGlobalLayout.water.fWaterFoamDecayRate = fDecayRate;
	rGlobalLayout.water.fWaterBeachSwashFoamInlandDecayRate = fDecayRate * gWaterBeachSwashFoamInlandDecayScale.mfCurrent;
	rGlobalLayout.water.fWaterFoamDeltaTime = fDeltaTime;
	rGlobalLayout.water.iWaterFoamReset = bReset ? 1 : 0;
	rGlobalLayout.water.iWaterFoamEnabled = 1;
	sf4PreviousArea = f4Area;
	sfPreviousFullWidth = area.fFullWidth;
	sPreviousElapsedTime = bReset ? elapsedTime : std::max(sPreviousElapsedTime, elapsedTime);
	sPreviousUpdate = updateTime;
	sbPreviousBeachEnabled = bBeachEnabled;
	if (bReset)
	{
		sbHistoryMayContainBeachFoam = false;
	}
	else if (bBeachEnabled && gWaterBeachSurfFoamEmission.mfCurrent > 0.0f && fEmissionRate > 0.0f && fDeltaTime > 0.0f)
	{
		sbHistoryMayContainBeachFoam = true;
	}
	sbInitialized = true;
	gbWaterFoamReset = false;
}

} // namespace engine

#endif // defined(BT_CLIENT)
