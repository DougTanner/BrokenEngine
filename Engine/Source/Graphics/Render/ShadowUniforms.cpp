#if defined(BT_CLIENT)

#include "Graphics/CameraBase.h"
#include "Ui/MiscWrappersBase.h"
#include "Ui/ShadowWrappersBase.h"
#include "Ui/SunMoonWrappersBase.h"
#include "Render.h"

namespace engine
{

static void XM_CALLCONV PopulateShadowStretch(shaders::GlobalLayout& rGlobalLayout, float fSunAngle, FXMVECTOR vecSunMoonNormal)
{
	static constexpr float kfSunriseStretchBegin = XM_2PI - XM_PIDIV4;
	static constexpr float kfSunriseStretchEnd = XM_PIDIV2 - XM_PIDIV16;
	static constexpr float kfSunriseStretchTotal = (XM_2PI - kfSunriseStretchBegin) + kfSunriseStretchEnd;
	float fSunriseStretch = 0.0f;
	static constexpr float kfSunsetStretchBegin = XM_PIDIV2 + XM_PIDIV16;
	static constexpr float kfSunsetStretchEnd = XM_PI + XM_PIDIV4;
	static constexpr float kfSunsetStretchTotal = kfSunsetStretchEnd - kfSunsetStretchBegin;
	float fSunsetStretch = 0.0f;
	if (fSunAngle >= kfSunriseStretchBegin || fSunAngle < 0.0f)
	{
		fSunriseStretch = 1.0f - (fSunAngle - kfSunriseStretchBegin) / (kfSunriseStretchTotal);
	}
	else if (fSunAngle >= 0.0f && fSunAngle < kfSunriseStretchEnd)
	{
		fSunriseStretch = 1.0f - (fSunAngle + (XM_2PI - kfSunriseStretchBegin)) / kfSunriseStretchTotal;
	}
	else if (fSunAngle >= kfSunriseStretchEnd && fSunAngle < kfSunsetStretchBegin)
	{
		// No horizon stretch between the sunrise and sunset ramps.
	}
	else if (fSunAngle >= kfSunsetStretchBegin && fSunAngle < kfSunsetStretchEnd)
	{
		fSunsetStretch = (fSunAngle - kfSunsetStretchBegin) / kfSunsetStretchTotal;
	}
	else if (fSunAngle >= kfSunsetStretchEnd)
	{
		fSunriseStretch = 1.0f;
		fSunsetStretch = 1.0f;
	}

	float fStretchScale = gObjectShadowsSunsetStretch.mfCurrent;
	float fSunriseStretchScaled = fSunriseStretch * fStretchScale;
	float fSunsetStretchScaled = fSunsetStretch * fStretchScale;
	float fSunriseStretchCubed = fSunriseStretchScaled * fSunriseStretchScaled * fSunriseStretchScaled;
	float fSunsetStretchCubed = fSunsetStretchScaled * fSunsetStretchScaled * fSunsetStretchScaled;
	rGlobalLayout.fObjectShadowsExtension = std::max(fSunriseStretchCubed, fSunsetStretchCubed);
	float fSunX = XMVectorGetX(vecSunMoonNormal);
	rGlobalLayout.fObjectShadowsAwayLightX = fSunX > 0.0f ? -1.0f : (fSunX < 0.0f ? 1.0f : 0.0f);
	rGlobalLayout.fObjectShadowsStretchPower = gObjectShadowsStretchPower.mfCurrent;
}

static void PopulateShadowArea(int64_t iCommandBuffer, shaders::GlobalLayout& rGlobalLayout, float fShadowTextureSizeWidth, float fShadowTextureSizeHeight, float& rfWorldTexelX, float& rfFullWidth, XMFLOAT4& rf4ShadowArea)
{
	// mfShadowTexelFraming expands immediately on outward zoom, contracts at gShadowTexelRampMetersPerSecond on inward zoom,
	// and stays at or above rendered framing times mfTexelCoverageRatio. ComputeWorldSizedTexelArea derives texel size from
	// mfShadowTexelFraming's analytic reference-angle frustum rather than the snapped render area, so the grid is bit-stable
	// for a settled footprint and integer-texel XY pan does not shimmer. fShadowTextureSizeWidth / gExtraArea pixels span
	// that frustum; RenderTargetTextures::CreateShadowTextures sizes the texture by gExtraArea, so gExtraArea changes
	// coverage past the footprint, not texel size. Passing the actual clamped extent gives device-independent coverage,
	// centered on the tilted footprint and snapped to the texel grid.
	XMVECTOR vecFootprintCenter = XMVectorAdd(engine::gpCamera->mVecPosition, XMVectorSet(0.0f, engine::gpCamera->mfTexelCenterOffsetNorth, 0.0f, 0.0f));
	WorldSizedTexelArea area = ComputeWorldSizedTexelArea(gExtraArea.mfCurrent, engine::gpCamera->mfShadowTexelFraming, fShadowTextureSizeWidth, fShadowTextureSizeHeight, gpSwapchainManager->mfAspectRatio, vecFootprintCenter);

	// The shadow chain's current and previous world areas advance together on a refresh and are both held on a skip,
	// so consumers keep sampling the texture through the area it was written with. A recreate makes the previous
	// area current and forces pure-current temporal output; otherwise ShadowTemporal.comp rejects reprojected
	// samples that land outside the previous footprint.
	static TemporalAreaLatch sTemporalAreaLatch {};
	// Both retained rectangles are in the camera cell's frame; follow a camera cell change before either is compared
	// or published.
	static RetainedAreaBasis sRetainedAreaBasis {};
	XMFLOAT2 f2Shift = sRetainedAreaBasis.Advance(engine::gpCamera->mBasisCoordinate);
	ShiftArea(sTemporalAreaLatch.f4CurrentArea, f2Shift);
	ShiftArea(sTemporalAreaLatch.f4PreviousArea, f2Shift);

	// Refresh on schedule, or early on a teleport. Shadow phase -1 against lighting's phase 0 keeps the two refreshes off
	// the same frame whenever their cadences share a factor.
	bool bShadowRefreshFrame = gbShadowTemporalReset || !sTemporalAreaLatch.bInitialized
	                        || (gpGraphics->miFrameCounter + 1) % gShadowUpdateCadence.Get<int64_t>() == 0
	                        || IsVisibleCenterOutsideArea(engine::gpCamera->mf4RenderVisibleArea, sTemporalAreaLatch.f4CurrentArea);
	if (bShadowRefreshFrame)
	{
		rGlobalLayout.fShadowTemporalBlend = sTemporalAreaLatch.Update(area.f4Area, gbShadowTemporalReset, gShadowTemporalBlend.mfCurrent);
		rGlobalLayout.f4ShadowArea = sTemporalAreaLatch.f4CurrentArea;
	}
	else
	{
		rGlobalLayout.f4ShadowArea = sTemporalAreaLatch.f4CurrentArea;
		rGlobalLayout.fShadowTemporalBlend = sTemporalAreaLatch.fBlend;
	}
	PopulateAreaToUv(rGlobalLayout.shadowAreaToUv, sTemporalAreaLatch.f4CurrentArea);
	PopulateAreaToUv(rGlobalLayout.shadowAreaPreviousToUv, sTemporalAreaLatch.f4PreviousArea);
	gPresentationContinuity.shadow.f4CurrentArea = sTemporalAreaLatch.f4CurrentArea;
	gPresentationContinuity.shadow.f4PreviousArea = sTemporalAreaLatch.f4PreviousArea;

	// The six passes share one refresh: a skip zeroes the elevation instance count and every compute's Z group count,
	// so the recorded Global CB draws and dispatches nothing for them. Pipeline recreation zeroes these slots, so write
	// them every frame, and only iCommandBuffer's slot, since the other slots may still be in use by the GPU.
	VkExtent3D vkShadowTextureExtent = gpTextureManager->mRenderTargetTextures.mShadowTexture.mInfo.vkExtent3D;
	int64_t iShadowGroupsX = TileCount(vkShadowTextureExtent.width);
	int64_t iShadowGroupsY = TileCount(vkShadowTextureExtent.height);
	int64_t iShadowGroupsZ = bShadowRefreshFrame ? 1 : 0;
	Pipeline* pPipelines = gpPipelineManager->mpPipelines;
	pPipelines[kPipelineShadowElevation].WriteIndirectBuffer(iCommandBuffer, bShadowRefreshFrame ? kiMaxActivePlacements : 0);
	pPipelines[kPipelineShadow].WriteIndirectComputeBuffer(iCommandBuffer, iShadowGroupsX, iShadowGroupsY, iShadowGroupsZ);
	pPipelines[kPipelineShadowBlurH].WriteIndirectComputeBuffer(iCommandBuffer, iShadowGroupsX, iShadowGroupsY, iShadowGroupsZ);
	pPipelines[kPipelineShadowBlurV].WriteIndirectComputeBuffer(iCommandBuffer, iShadowGroupsX, iShadowGroupsY, iShadowGroupsZ);
	pPipelines[kPipelineShadowTemporal].WriteIndirectComputeBuffer(iCommandBuffer, iShadowGroupsX, iShadowGroupsY, iShadowGroupsZ);
	pPipelines[kPipelineShadowHistoryCopy].WriteIndirectComputeBuffer(iCommandBuffer, iShadowGroupsX, iShadowGroupsY, iShadowGroupsZ);

	rfWorldTexelX = area.fWorldTexelX;
	rfFullWidth = area.fFullWidth;
	rf4ShadowArea = sTemporalAreaLatch.f4CurrentArea;
}

static void PopulateObjectShadowsArea(int64_t iCommandBuffer, shaders::GlobalLayout& rGlobalLayout)
{
	// The object-shadow raster and both blur passes share one refresh; between refreshes consumers sample the blurred
	// texture through the area it was rasterized for, the visible area scaled about its center by gExtraArea. The held
	// area is in the camera cell's frame; follow a camera cell change before it is compared or published.
	static XMFLOAT4 sf4HeldArea {};
	static RetainedAreaBasis sRetainedAreaBasis {};
	ShiftArea(sf4HeldArea, sRetainedAreaBasis.Advance(engine::gpCamera->mBasisCoordinate));

	// Refresh on schedule, on a forced reset, or early on a teleport. Phase 1 against lighting's and smoke's phase 0 keeps
	// their scheduled refreshes off the same frame whenever the cadences share a factor above 1; against terrain shadow's
	// phase -1 it stays off that frame only when the two cadences share a factor above 2.
	const XMFLOAT4& rf4VisibleArea = engine::gpCamera->mf4RenderVisibleArea;
	int64_t iObjectShadowCadence = gObjectShadowCadence.Get<int64_t>();
	gbObjectShadowsRefreshFrame = gbObjectShadowsReset || gpGraphics->miFrameCounter % iObjectShadowCadence == 1 % iObjectShadowCadence
	                           || IsVisibleCenterOutsideArea(rf4VisibleArea, sf4HeldArea);
	gbObjectShadowsReset = false;
	if (gbObjectShadowsRefreshFrame)
	{
		sf4HeldArea = ScaleAreaAboutCenter(rf4VisibleArea, gExtraArea.mfCurrent);
	}
	PopulateAreaToUv(rGlobalLayout.objectShadowsAreaToUv, sf4HeldArea);
	gPresentationContinuity.f4ObjectShadowArea = sf4HeldArea;

	// Main's recorded blur dispatches read these counts; a skip zeroes Z. As with the terrain chain, write them every
	// frame and only iCommandBuffer's slot.
	VkExtent3D vkObjectShadowsBlurExtent = gpTextureManager->mRenderTargetTextures.mObjectShadowsBlurTexture.mInfo.vkExtent3D;
	// Each blur workgroup is one strip of kiObjectShadowsBlurStripLength texels along its blur axis.
	int64_t iWidth = vkObjectShadowsBlurExtent.width;
	int64_t iHeight = vkObjectShadowsBlurExtent.height;
	int64_t iStripsX = (iWidth + shaders::kiObjectShadowsBlurStripLength - 1) / shaders::kiObjectShadowsBlurStripLength;
	int64_t iStripsY = (iHeight + shaders::kiObjectShadowsBlurStripLength - 1) / shaders::kiObjectShadowsBlurStripLength;
	int64_t iGroupsZ = gbObjectShadowsRefreshFrame ? 1 : 0;
	Pipeline* pPipelines = gpPipelineManager->mpPipelines;
	pPipelines[kPipelineObjectShadowsBlurH].WriteIndirectComputeBuffer(iCommandBuffer, iStripsX, iHeight, iGroupsZ);
	pPipelines[kPipelineObjectShadowsBlurV].WriteIndirectComputeBuffer(iCommandBuffer, iWidth, iStripsY, iGroupsZ);
}

static void PopulateShadowSunExtension(shaders::GlobalLayout& rGlobalLayout, const XMFLOAT4& rf4ShadowArea, float fSunAngle, float fWorldTexelX, float fFullWidth, float fShadowElevationTextureSizeWidth, float fShadowTextureSizeWidth, float& rfShadowSunAngle)
{
	// Sun-direction extension: extend by half the shadow-area width on the sun side. The elevation
	// texture is 1.5x wider than the shadow texture and rasterizes f4ShadowAreaExtra; the extension
	// fills exactly the extra half.
	XMFLOAT4 f4ShadowAreaExtra = rf4ShadowArea;
	float fHalfWidth = fFullWidth * 0.5f;
	if (fSunAngle >= XM_PI + XM_PIDIV2 || fSunAngle < XM_PIDIV2)
	{
		f4ShadowAreaExtra.z += fHalfWidth;

		rGlobalLayout.fShadowWidthScale = fWorldTexelX;
		if (fSunAngle >= 0.0f && fSunAngle < XM_PIDIV2)
		{
			rfShadowSunAngle = fSunAngle;
		}
		else
		{
			rfShadowSunAngle = XM_2PI - fSunAngle;
		}
		rGlobalLayout.fShadowDirectionMultiplier = 1.0f;

		rGlobalLayout.iShadowElevationSize = static_cast<int32_t>(fShadowElevationTextureSizeWidth);
		rGlobalLayout.iShadowIncrement = 1;
		rGlobalLayout.iShadowStartOffset = 0;
	}
	else
	{
		f4ShadowAreaExtra.x -= fHalfWidth;

		rGlobalLayout.fShadowWidthScale = -fWorldTexelX;
		rfShadowSunAngle = fSunAngle >= XM_PI ? fSunAngle - XM_PI : XM_PI - fSunAngle;
		rGlobalLayout.fShadowDirectionMultiplier = -1.0f;

		rGlobalLayout.iShadowElevationSize = 0; // Each corner sample blends two columns, so ending at 0 still reaches column 0, mirroring the eastward march.
		rGlobalLayout.iShadowIncrement = -1;
		rGlobalLayout.iShadowStartOffset = static_cast<int32_t>(fShadowElevationTextureSizeWidth - fShadowTextureSizeWidth); // Elevation extension half-width, from real extents.
	}
	rGlobalLayout.f4ShadowAreaExtra = f4ShadowAreaExtra;
}

void XM_CALLCONV PopulateShadowParameters(int64_t iCommandBuffer, shaders::GlobalLayout& rGlobalLayout, float fSunAngle, float fDayPercent, float fNoonPercent, FXMVECTOR vecSunMoonNormal, FXMVECTOR vecAmbientColor)
{
	VkExtent3D vkShadowTextureExtent = gpTextureManager->mRenderTargetTextures.mShadowTexture.mInfo.vkExtent3D;
	float fShadowTextureSizeWidth = static_cast<float>(vkShadowTextureExtent.width);
	float fShadowTextureSizeHeight = static_cast<float>(vkShadowTextureExtent.height);
	// 1.5x-wide elevation texture: read the created extent so the width factor and the extra area have a single owner
	// at the allocation site (RenderTargetTextures::CreateShadowTextures), like the shadow extent read just above.
	float fShadowElevationTextureSizeWidth = static_cast<float>(gpTextureManager->mRenderTargetTextures.mShadowElevationTexture.mInfo.vkExtent3D.width);

	float fShadowNoon = std::pow(fDayPercent, gShadowFeatherPower.mfCurrent);
	float fShadowEvening = 1.0f - fShadowNoon;
	float fOffsetNoon = std::pow(fNoonPercent, 2.0f);

	rGlobalLayout.fShadowFeather = 1.0f / (fShadowNoon * gShadowFeatherNoon.mfCurrent + fShadowEvening * gShadowFeatherSunset.mfCurrent);
	// fShadowNoonOffset contributes to fShadowAngleOffsetSum after the sun extension resolves the shadow sun angle.
	float fShadowNoonOffset = fOffsetNoon * gShadowFeatherNoonOffset.mfCurrent;

	float fShadowDistanceFalloff = gShadowDistanceFalloff.mfCurrent;
	rGlobalLayout.fShadowDistanceFalloff = fShadowDistanceFalloff;
	rGlobalLayout.fShadowDistanceFalloffInverse = 1.0f / fShadowDistanceFalloff;

	// Separable Gaussian blur kernel precomputed for ShadowBlurH/V: the kernel is symmetric, so store the
	// half-kernel [0, radius] and the reciprocal of the full-span weight sum (center counts once, each side twice).
	float fShadowBlurSigma = gShadowBlurSigma.mfCurrent;
	float fShadowBlurWeightSum = 0.0f;
	for (int64_t i = 0; i <= shaders::kiShadowBlurRadius; ++i)
	{
		float fNormalizedOffset = static_cast<float>(i) / fShadowBlurSigma;
		float fWeight = std::exp(-0.5f * fNormalizedOffset * fNormalizedOffset);
		rGlobalLayout.pfShadowBlurWeights[i] = fWeight;
		fShadowBlurWeightSum += (i == 0) ? fWeight : 2.0f * fWeight;
	}
	rGlobalLayout.fShadowBlurWeightSumInverse = 1.0f / fShadowBlurWeightSum;

	// ObjectShadowsBlurH/V read a radius-scaled Gaussian half-kernel normalized over the full span.
	// The weights are staged locally because the uniform layout is write-only.
	float fObjectShadowsBlurSigma = gObjectShadowsBlurSigma.mfCurrent;
	int64_t iObjectShadowsBlurRadius = std::lround(fDayPercent * gObjectShadowsBlurRadiusNoon.mfCurrent + (1.0f - fDayPercent) * gObjectShadowsBlurRadiusSunset.mfCurrent);
	float pfObjectShadowsBlurWeights[shaders::kiMaxObjectShadowsBlurRadius + 1] {};
	float fObjectShadowsBlurWeightSum = 0.0f;
	for (int64_t i = 0; i <= iObjectShadowsBlurRadius; ++i)
	{
		float fNormalizedOffset = static_cast<float>(i) * fObjectShadowsBlurSigma / static_cast<float>(iObjectShadowsBlurRadius);
		float fWeight = std::exp(-0.5f * fNormalizedOffset * fNormalizedOffset);
		pfObjectShadowsBlurWeights[i] = fWeight;
		fObjectShadowsBlurWeightSum += (i == 0) ? fWeight : 2.0f * fWeight;
	}
	for (int64_t i = 0; i <= iObjectShadowsBlurRadius; ++i)
	{
		rGlobalLayout.pfObjectShadowsBlurWeights[i] = pfObjectShadowsBlurWeights[i] / fObjectShadowsBlurWeightSum;
	}
	rGlobalLayout.iObjectShadowsBlurRadius = static_cast<int32_t>(iObjectShadowsBlurRadius);
	rGlobalLayout.fObjectShadowsTerrainShadowFadeInverse = 1.0f / gObjectShadowsTerrainShadowFade.mfCurrent;
	rGlobalLayout.fObjectShadowsUnderwaterFadeInverse = 1.0f / gObjectShadowsUnderwaterFade.mfCurrent;
	float fObjectShadowsIntensity = fDayPercent * gObjectShadowsNoon.mfCurrent + (1.0f - fDayPercent) * gObjectShadowsSunset.mfCurrent;
	rGlobalLayout.fObjectShadowsIntensity = fObjectShadowsIntensity * std::pow(fDayPercent, 0.1f);
	// fShadowSunsetOffset contributes to fShadowAngleOffsetSum after the sun extension resolves the shadow sun angle.
	float fShadowSunsetOffset = fShadowEvening * gShadowFeatherSunsetOffset.mfCurrent;

	PopulateShadowStretch(rGlobalLayout, fSunAngle, vecSunMoonNormal);
	// fShadowAffectAmbient and the two f4AmbientColor products (SunLighting ambient split) are uniform-only;
	// fold the split here where both fShadowAffectAmbient and the finished ambient color are CPU-local.
	float fShadowAffectAmbient = std::pow(fDayPercent, 0.25f) * gShadowAffectAmbient.mfCurrent;
	rGlobalLayout.fShadowAffectAmbient = fShadowAffectAmbient;
	XMStoreFloat4(&rGlobalLayout.f4AmbientUnshadowed, XMVectorScale(vecAmbientColor, 1.0f - fShadowAffectAmbient));
	XMStoreFloat4(&rGlobalLayout.f4AmbientShadowed, XMVectorScale(vecAmbientColor, fShadowAffectAmbient));

	rGlobalLayout.f2ShadowTextureSizeInverse.x = 1.0f / fShadowTextureSizeWidth;
	rGlobalLayout.f2ShadowTextureSizeInverse.y = 1.0f / fShadowTextureSizeHeight;
	rGlobalLayout.f2ShadowElevationTextureSizeInverse.x = 1.0f / fShadowElevationTextureSizeWidth;
	rGlobalLayout.f2ShadowElevationTextureSizeInverse.y = 1.0f / fShadowTextureSizeHeight; // Elevation texture shares the shadow texture's height.

	float fShadowHeightFadeTop = gShadowHeightFadeTop.mfCurrent;
	float fShadowHeightFadeBottom = gShadowHeightFadeBottom.mfCurrent;
	rGlobalLayout.fShadowHeightFadeBottom = fShadowHeightFadeBottom;
	// gShadowHeightFadeTop is nonnegative and gShadowHeightFadeBottom is nonpositive, so the range is nonnegative; when both
	// are zero the inverse is +inf, which Shadow.comp's final clamp absorbs.
	rGlobalLayout.fShadowHeightFadeRangeInverse = 1.0f / (fShadowHeightFadeTop - fShadowHeightFadeBottom);

	float fWorldTexelX = 0.0f;
	float fFullWidth = 0.0f;
	XMFLOAT4 f4ShadowArea {};
	PopulateShadowArea(iCommandBuffer, rGlobalLayout, fShadowTextureSizeWidth, fShadowTextureSizeHeight, fWorldTexelX, fFullWidth, f4ShadowArea);
	PopulateObjectShadowsArea(iCommandBuffer, rGlobalLayout);

	float fShadowSunAngle = 0.0f;
	PopulateShadowSunExtension(rGlobalLayout, f4ShadowArea, fSunAngle, fWorldTexelX, fFullWidth, fShadowElevationTextureSizeWidth, fShadowTextureSizeWidth, fShadowSunAngle);

	// Shadow.comp's per-occluder feather term uses the sum of the shadow sun angle and noon/sunset offsets.
	rGlobalLayout.fShadowAngleOffsetSum = fShadowSunAngle + fShadowNoonOffset + fShadowSunsetOffset;

	// Shadow night-gate timing is independent of the moon-color envelope.
	// Shadow night-gate envelope — drives fShadowMoonMultiplier (Shadow.comp output scaling).
	rGlobalLayout.fShadowMoonMultiplier = std::lerp(1.0f, gSunMoonShadowNightMultiplier.mfCurrent, ComputeNightEnvelope(fSunAngle, gSunMoonShadowSunsetStart.mfCurrent, gSunMoonShadowSunsetEnd.mfCurrent, gSunMoonShadowSunriseStart.mfCurrent, gSunMoonShadowSunriseEnd.mfCurrent));
}

} // namespace engine

#endif // defined(BT_CLIENT)
