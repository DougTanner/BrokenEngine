#version 460

#include "ShaderLayouts.h"
#include "ShaderFunctions.h"
#include "ShaderPatchBlending.h"

// Uniforms
layout (set = 0, binding = kiGlobalBindingGlobalUniform) uniform globalUniform
{
	GlobalLayout globalLayout;
};

layout (set = 0, binding = kiGlobalBindingMainUniform) uniform mainUniform
{
	MainLayout mainLayout;
};

layout (set = 1, binding = 2) uniform sampler2D pLightingSamplers[3];
layout (set = 1, binding = 3) uniform sampler2D shadowTextureSampler;
layout (set = 1, binding = 4) uniform sampler2D objectShadowsTextureSampler;
layout (set = 1, binding = 5) uniform sampler2D elevationTextureSampler;
layout (set = 1, binding = 6) uniform samplerCube skyboxSampler;
layout (set = 1, binding = 7) uniform sampler2D noiseTextureSampler;
layout (set = 1, binding = 8) uniform sampler2D pWaterNormalSamplers[kiWaterNormalCount];
layout (set = 1, binding = 9) uniform sampler2D depthLutSampler;
layout (set = 1, binding = 10) uniform sampler2D smokeSampler;
layout (set = 1, binding = 11) uniform sampler2D ambientLightingSampler;
layout (set = 1, binding = kiWaterBindingFoam) uniform sampler2D foamTextureSampler;
layout (set = 1, binding = kiWaterBindingFoamColor) uniform sampler2D pFoamColorTextureSamplers[kiWaterFoamTextureCount];
layout (set = 1, binding = kiWaterBindingFoamBreakup) uniform sampler2D pFoamBreakupTextureSamplers[kiWaterFoamBreakupTextureCount];
layout (set = 1, binding = kiWaterBindingFftDisplacement) uniform sampler2D pWaterFftDisplacementSamplers[kiWaterFftCascadeCount];
layout (set = 1, binding = kiWaterBindingFftDerivatives) uniform sampler2D pWaterFftDerivativesSamplers[kiWaterFftCascadeCount];

// Input
layout (location = 0) in vec2 f2InInitialPosition;
layout (location = 1) in vec3 f3InPosition;
layout (location = 2) in float fInMediumWeight;
layout (location = 3) in vec3 f3InNormal;

// Output
layout (location = 0) out vec4 f4OutColor;

#include "WaterNormalSampling.h"
#include "WaterSpecular.h"
#include "WaterReflectionProjection.h"
#include "Water/WaterBeach.h"

struct FoamMaterialResult
{
	float fShade;
	vec3 f3Color;
};

FoamMaterialResult EvaluateFoamMaterial(vec2 f2FoamTextureUv, vec2 f2FoamDx, vec2 f2FoamDy, uint uiTextureIndex, PatchLatticeLayout textureLattice, float fTexturePatchBlend, float fTextureStrength, vec2 f2FoamBreakupUv, vec2 f2BreakupDx, vec2 f2BreakupDy, uint uiBreakupTextureIndex, PatchLatticeLayout breakupLattice, float fBreakupPatchBlend, float fBreakupAmount, float fEdgeSoftness, float fErosionCurve, float fDistanceSoften, vec2 f2WorldInitialPosition, float fCoverage)
{
	if (fTextureStrength <= 0.0f)
	{
		return FoamMaterialResult(0.0f, vec3(0.0f));
	}
	vec4 f4FoamSample = TextureGradPatched(globalLayout, pFoamColorTextureSamplers[uiTextureIndex], f2FoamTextureUv, f2FoamDx, f2FoamDy, false, textureLattice, f2WorldInitialPosition, fTexturePatchBlend);
	// mix(1, opacity, 0) is exactly 1, so a zero breakup amount skips the breakup read.
	float fFoamMask = 1.0f;
	if (fBreakupAmount != 0.0f)
	{
		float fFoamBreakupOpacity = TextureGradPatched(globalLayout, pFoamBreakupTextureSamplers[uiBreakupTextureIndex], f2FoamBreakupUv, f2BreakupDx, f2BreakupDy, false, breakupLattice, f2WorldInitialPosition, fBreakupPatchBlend).x;
		fFoamMask = mix(1.0f, fFoamBreakupOpacity, fBreakupAmount);
	}
	float fFoamPattern = min(f4FoamSample.a * fFoamMask, 1.0f);
	float fShapedCoverage = pow(fCoverage, fErosionCurve);
	float fUvFootprint = max(length(f2FoamDx), length(f2FoamDy));
	float fEdgeWidth = min(fEdgeSoftness + fUvFootprint * fDistanceSoften, 0.5f);
	float fLowerEdge = 1.0f - fShapedCoverage;
	float fUpperEdge = fLowerEdge + 2.0f * min(fEdgeWidth, max(0.5f * fShapedCoverage, fEdgeSoftness));
	float fErodedMask = smoothstep(fLowerEdge, fUpperEdge, fFoamPattern);
	float fShade = clamp(fErodedMask * fTextureStrength, 0.0f, 1.0f);
	vec3 f3Color = fShade > 0.0f ? pow(f4FoamSample.rgb, vec3(2.2)) : vec3(0.0f);
	return FoamMaterialResult(fShade, f3Color);
}

FoamMaterialResult EvaluateLowFoamMaterial(vec2 f2LocalPosition, vec2 f2InitialDx, vec2 f2InitialDy, vec2 f2WorldInitialPosition, float fCoverage)
{
	vec2 f2FoamTextureUv = globalLayout.fWaterFoamLowTextureInverseTileSize * f2LocalPosition + globalLayout.f2WaterFoamLowReducedTextureOrigin;
	vec2 f2FoamDx = globalLayout.fWaterFoamLowTextureInverseTileSize * f2InitialDx;
	vec2 f2FoamDy = globalLayout.fWaterFoamLowTextureInverseTileSize * f2InitialDy;
	vec2 f2FoamBreakupUv = globalLayout.fWaterFoamLowBreakupInverseTileSize * f2LocalPosition + globalLayout.f2WaterFoamLowBreakupReducedTextureOrigin;
	vec2 f2BreakupDx = globalLayout.fWaterFoamLowBreakupInverseTileSize * f2InitialDx;
	vec2 f2BreakupDy = globalLayout.fWaterFoamLowBreakupInverseTileSize * f2InitialDy;
	return EvaluateFoamMaterial(f2FoamTextureUv, f2FoamDx, f2FoamDy, globalLayout.uiWaterFoamLowTextureIndex, globalLayout.waterFoamLowTexturePatchLattice, globalLayout.fWaterFoamLowTexturePatchBlend, globalLayout.fWaterFoamLowTextureStrength, f2FoamBreakupUv, f2BreakupDx, f2BreakupDy, globalLayout.uiWaterFoamLowBreakupTextureIndex, globalLayout.waterFoamLowBreakupPatchLattice, globalLayout.fWaterFoamLowBreakupPatchBlend, globalLayout.fWaterFoamLowBreakupAmount, globalLayout.fWaterFoamLowEdgeSoftness, globalLayout.fWaterFoamLowErosionCurve, globalLayout.fWaterFoamLowDistanceSoften, f2WorldInitialPosition, fCoverage);
}

FoamMaterialResult EvaluateHighFoamMaterial(vec2 f2LocalPosition, vec2 f2InitialDx, vec2 f2InitialDy, vec2 f2WorldInitialPosition, float fCoverage)
{
	vec2 f2FoamTextureUv = vec2(dot(globalLayout.f2WaterFoamHighTextureUvRowU, f2LocalPosition), dot(globalLayout.f2WaterFoamHighTextureUvRowV, f2LocalPosition)) + globalLayout.f2WaterFoamHighReducedTextureOrigin;
	vec2 f2FoamDx = vec2(dot(globalLayout.f2WaterFoamHighTextureUvRowU, f2InitialDx), dot(globalLayout.f2WaterFoamHighTextureUvRowV, f2InitialDx));
	vec2 f2FoamDy = vec2(dot(globalLayout.f2WaterFoamHighTextureUvRowU, f2InitialDy), dot(globalLayout.f2WaterFoamHighTextureUvRowV, f2InitialDy));
	vec2 f2FoamBreakupUv = vec2(dot(globalLayout.f2WaterFoamHighBreakupUvRowU, f2LocalPosition), dot(globalLayout.f2WaterFoamHighBreakupUvRowV, f2LocalPosition)) + globalLayout.f2WaterFoamHighBreakupReducedTextureOrigin;
	vec2 f2BreakupDx = vec2(dot(globalLayout.f2WaterFoamHighBreakupUvRowU, f2InitialDx), dot(globalLayout.f2WaterFoamHighBreakupUvRowV, f2InitialDx));
	vec2 f2BreakupDy = vec2(dot(globalLayout.f2WaterFoamHighBreakupUvRowU, f2InitialDy), dot(globalLayout.f2WaterFoamHighBreakupUvRowV, f2InitialDy));
	return EvaluateFoamMaterial(f2FoamTextureUv, f2FoamDx, f2FoamDy, globalLayout.uiWaterFoamHighTextureIndex, globalLayout.waterFoamHighTexturePatchLattice, globalLayout.fWaterFoamHighTexturePatchBlend, globalLayout.fWaterFoamHighTextureStrength, f2FoamBreakupUv, f2BreakupDx, f2BreakupDy, globalLayout.uiWaterFoamHighBreakupTextureIndex, globalLayout.waterFoamHighBreakupPatchLattice, globalLayout.fWaterFoamHighBreakupPatchBlend, globalLayout.fWaterFoamHighBreakupAmount, globalLayout.fWaterFoamHighEdgeSoftness, globalLayout.fWaterFoamHighErosionCurve, globalLayout.fWaterFoamHighDistanceSoften, f2WorldInitialPosition, fCoverage);
}

void main()
{
	vec2 f2InitialDx = dFdx(f2InInitialPosition);
	vec2 f2InitialDy = dFdy(f2InInitialPosition);

	// Compute low-wave normal and flat-space per-pixel FFT normal before terrain discard so 2x2 quad
	// derivatives stay valid for mip selection and Skybox One multi-tap specular.
	vec3 f3LowNormal = normalize(f3InNormal);
	vec3 f3LowWaveNormal = normalize(mix(vec3(0.0f, 0.0f, 1.0f), f3LowNormal, globalLayout.fWaterWaveNormalBlend));
	vec3 f3FftNormal = vec3(0.0f, 0.0f, 1.0f);
	bool bFftNormalActive = mainLayout.fWaterMediumAmplitudeScale > 0.0f && mainLayout.fWaterMediumNormalBlend > 0.0f;
	float fMediumNormalBlend = bFftNormalActive ? mainLayout.fWaterMediumNormalBlend * fInMediumWeight : 0.0f;
	if (bFftNormalActive)
	{
		float fMediumScale = fInMediumWeight * mainLayout.fWaterMediumAmplitudeScale;
		float fFftDDzDx = 0.0f;
		float fFftDDzDy = 0.0f;
		float fFftDDxDx = 0.0f;
		float fFftDDyDy = 0.0f;
		float fFftDDxDy = 0.0f;
		for (int iCascade = 0; iCascade < kiWaterFftCascadeCount; ++iCascade)
		{
			if (mainLayout.pfWaterFftCascadeWeight[iCascade] <= 0.0f)
			{
				continue;
			}
			vec2 f2CascadeUv = f2InInitialPosition * mainLayout.pfWaterFftCascadeInverseLength[iCascade] + mainLayout.pf2WaterFftCascadeOriginUv[iCascade];
			vec4 f4FftDisplacement = texture(pWaterFftDisplacementSamplers[iCascade], f2CascadeUv);
			vec4 f4FftDerivatives = texture(pWaterFftDerivativesSamplers[iCascade], f2CascadeUv);
			fFftDDzDx += f4FftDerivatives.x;
			fFftDDzDy += f4FftDerivatives.y;
			fFftDDxDx += f4FftDerivatives.z;
			fFftDDyDy += f4FftDerivatives.w;
			fFftDDxDy += f4FftDisplacement.w;
		}
		vec3 f3FftTangent = vec3(1.0f + fMediumScale * fFftDDxDx, fMediumScale * fFftDDxDy, fMediumScale * fFftDDzDx);
		vec3 f3FftBitangent = vec3(fMediumScale * fFftDDxDy, 1.0f + fMediumScale * fFftDDyDy, fMediumScale * fFftDDzDy);
		vec3 f3FftCross = cross(f3FftTangent, f3FftBitangent);
		float fFftCrossLength = length(f3FftCross);
		f3FftNormal = fFftCrossLength > kfEpsilon ? f3FftCross / fFftCrossLength : vec3(0.0f, 0.0f, 1.0f);
	}
	vec3 f3LowWaveNormalDx = dFdx(f3LowWaveNormal);
	vec3 f3LowWaveNormalDy = dFdy(f3LowWaveNormal);
	vec3 f3FftNormalDx = dFdx(f3FftNormal);
	vec3 f3FftNormalDy = dFdy(f3FftNormal);
	vec2 f2VisibleAreaTexcoord = WorldToVisibleArea(f3InPosition, globalLayout.visibleAreaToUv);

	vec4 f4ElevationSample = texture(elevationTextureSampler, f2VisibleAreaTexcoord);
	float fTerrainElevation = f4ElevationSample.x;

	// Camera-relative to world-space reconstruction
	vec2 f2WaterOrigin = vec2(globalLayout.fWaterOriginX, globalLayout.fWaterOriginY);
	vec2 f2WorldInitialPosition = f2InInitialPosition + f2WaterOrigin;
	vec2 f2LocalDisplacedPos = f3InPosition.xy - f2WaterOrigin;
	vec2 f2NoiseLocalDx = dFdx(f2LocalDisplacedPos);
	vec2 f2NoiseLocalDy = dFdy(f2LocalDisplacedPos);

	// Compute eye-to-water in camera-relative space rather than reconstructing world position and
	// subtracting f4WaterEyePosition: at large camera coords, the world round-trip drops low bits
	// from f2InInitialPosition (small + large then subtract large), and the lost bits shift with
	// camera motion — visible as a velocity-correlated specular darkening at intermediate skybox
	// normal soften. The water eye is directly above the water origin by construction
	// (CameraBase.cpp sets it above the look-at at any tilt), so eye - waterWorld = -f2InInitial.
	vec3 f3ToEyeNormal = normalize(vec3(-f2InInitialPosition, mainLayout.f4WaterEyePosition.z));

	if (fTerrainElevation > 0.0f)
	{
		f4OutColor = vec4(0.0f, 0.0f, 0.0f, 0.0f);
		discard;
		return;
	}
	PatchTriangle pWaterNormalPatchTriangles[3];
	WaterNormalSamplingResult normalResult = WaterNormalSamplingResult(vec3(0.0f, 0.0f, 1.0f));
	if (fMediumNormalBlend < 1.0f)
	{
		MakeWaterNormalPatchTriangles(f2InInitialPosition, pWaterNormalPatchTriangles);
		normalResult = SampleWaterNormals(f2InInitialPosition, f2InitialDx, f2InitialDy, pWaterNormalPatchTriangles, true);
	}
	vec3 f3DetailNormal = BlendWaterDetailNormal(normalResult.f3SampledNormal, f3FftNormal, fMediumNormalBlend);
	normalResult.f3SampledNormal = TiltNormal(f3LowWaveNormal, f3DetailNormal);
	WaterSpecularResult specularResult = ComposeWaterSpecular(normalResult, f3ToEyeNormal, f3LowWaveNormal, f3FftNormal, fMediumNormalBlend, globalLayout.f4WaterSunOrMoon.xyz, fTerrainElevation, f2InInitialPosition, f2InitialDx, f2InitialDy, f3LowWaveNormalDx, f3LowWaveNormalDy, f3FftNormalDx, f3FftNormalDy, pWaterNormalPatchTriangles);

	// Color (noise with precision-safe UV — same contract as SAMPLE_NORMAL_PRECISE above).
	// CPU stores fmod(freq*camera, 10.0) so mult * 10 must be integer for fract() to absorb the wrap.
	// gWaterColorNoiseMultiplierOne/Two sliders (WaterWrappersBase.h) snap to a 0.1 grid so the
	// product stays integer for any tuning (0.0, 0.1, 0.2, ...). Derivatives taken from the un-scaled
	// local position and scaled the same way as the UV keep mip selection stable across the wrap
	// (plain texture() pops at the seam).
	vec2 f2ReducedNoiseOrigin = vec2(globalLayout.fWaterReducedNoiseOriginX, globalLayout.fWaterReducedNoiseOriginY);
	float fMultOne = globalLayout.fWaterColorNoiseMultiplierOne;
	float fMultTwo = globalLayout.fWaterColorNoiseMultiplierTwo;
	// A noise weight is a uniform and may be negative; at zero the read contributes nothing, so it is skipped whole.
	float fNoiseWeightOne = globalLayout.fWaterColorNoiseWeightOne * globalLayout.fWaterColorNoiseAmount;
	float fNoiseColorOne = 0.0f;
	if (fNoiseWeightOne != 0.0f)
	{
		float fScaleOne = fMultOne * globalLayout.fWaterColorNoiseFrequency;
		vec2 f2NoiseUvOne = fScaleOne * f2LocalDisplacedPos + fMultOne * f2ReducedNoiseOrigin;
		fNoiseColorOne = clamp(fNoiseWeightOne * TextureGradPatched(globalLayout, noiseTextureSampler, f2NoiseUvOne, fScaleOne * f2NoiseLocalDx, fScaleOne * f2NoiseLocalDy, true, globalLayout.pWaterColorNoisePatchLattices[0], f3InPosition.xy, globalLayout.fWaterColorNoisePatchBlend).x, -1.0f, 1.0f);
	}
	float fNoiseWeightTwo = globalLayout.fWaterColorNoiseWeightTwo * globalLayout.fWaterColorNoiseAmount;
	float fNoiseColorTwo = 0.0f;
	if (fNoiseWeightTwo != 0.0f)
	{
		float fScaleTwo = fMultTwo * globalLayout.fWaterColorNoiseFrequency;
		vec2 f2NoiseUvTwo = fScaleTwo * f2LocalDisplacedPos + fMultTwo * f2ReducedNoiseOrigin;
		fNoiseColorTwo = clamp(fNoiseWeightTwo * TextureGradPatched(globalLayout, noiseTextureSampler, f2NoiseUvTwo, fScaleTwo * f2NoiseLocalDx, fScaleTwo * f2NoiseLocalDy, true, globalLayout.pWaterColorNoisePatchLattices[1], f3InPosition.xy, globalLayout.fWaterColorNoisePatchBlend).x, -1.0f, 1.0f);
	}
	vec3 f3WaterColor = mix(1.0f * vec3(0.0f, 15.0f / 100.0f, 25.0f / 100.0f), 1.5f * vec3(15.0f / 100.0f, 30.0f / 100.0f, 50.0f / 100.0f), clamp(fNoiseColorOne + fNoiseColorTwo + (f3InPosition.z * globalLayout.fWaterColorHeightInverse + globalLayout.fWaterColorBottom), 0.0f, 1.0f));

	vec3 f3DepthColor = texture(depthLutSampler, vec2(globalLayout.fWaterDepthLookupTableFeather * -fTerrainElevation, 0.0f)).xyz;

	float fHeight = f3InPosition.z - fTerrainElevation;
	vec3 f3PreLightingColor = mix(f3DepthColor, f3WaterColor, clamp(fHeight * globalLayout.fWaterDepthColorFeather + globalLayout.fWaterDepthLookupTableSunsetFade, globalLayout.fWaterDepthColorFloor, 1.0f));

	// Single bounded foam path: check texture strength once, gather only enabled sources, and skip foam texture
	// sampling/erosion whenever combined coverage is zero (e.g., open ocean on Low quality or history foam off).
	vec3 f3FoamColor = kf3BeachSwashFoamAlbedo;
	float fFoamShade = 0.0f;
	if (globalLayout.fWaterFoamTextureStrength > 0.0f)
	{
		float fCoverage = 0.0f;
		if (globalLayout.iWaterFoamEnabled != 0)
		{
			vec2 f2FoamUv = vec2(f2WorldInitialPosition.x - globalLayout.f4WaterFoamArea.x, globalLayout.f4WaterFoamArea.y - f2WorldInitialPosition.y) * globalLayout.f2WaterFoamAreaInverseSize;
			fCoverage = textureGrad(foamTextureSampler, f2FoamUv, vec2(f2InitialDx.x, -f2InitialDx.y) * globalLayout.f2WaterFoamAreaInverseSize, vec2(f2InitialDy.x, -f2InitialDy.y) * globalLayout.f2WaterFoamAreaInverseSize).x;
		}
		if (globalLayout.iWaterBeachEnabled != 0)
		{
			float fCropShoreSdf = -f4ElevationSample.z;
			float fCropWeight = f4ElevationSample.w;
			if (fCropWeight > 0.0f && fCropShoreSdf < globalLayout.fWaterBeachShoreSdfMax)
			{
				fCoverage = max(fCoverage, BeachBreakerFoamCoverage(globalLayout, fCropShoreSdf, f3InPosition.xy) * fCropWeight);
			}
		}
		float fTextureFoamShade = 0.0f;
		if (fCoverage > 0.0f)
		{
			float fAltitudeBlend = globalLayout.fWaterFoamAltitudeBlend;
			if (fAltitudeBlend <= 0.0f)
			{
				FoamMaterialResult lowFoam = EvaluateLowFoamMaterial(f2InInitialPosition, f2InitialDx, f2InitialDy, f2WorldInitialPosition, fCoverage);
				fTextureFoamShade = lowFoam.fShade;
				if (fTextureFoamShade > 0.0f)
				{
					f3FoamColor = lowFoam.f3Color;
				}
			}
			else if (fAltitudeBlend >= 1.0f)
			{
				FoamMaterialResult highFoam = EvaluateHighFoamMaterial(f2InInitialPosition, f2InitialDx, f2InitialDy, f2WorldInitialPosition, fCoverage);
				fTextureFoamShade = highFoam.fShade;
				if (fTextureFoamShade > 0.0f)
				{
					f3FoamColor = highFoam.f3Color;
				}
			}
			else
			{
				FoamMaterialResult lowFoam = EvaluateLowFoamMaterial(f2InInitialPosition, f2InitialDx, f2InitialDy, f2WorldInitialPosition, fCoverage);
				FoamMaterialResult highFoam = EvaluateHighFoamMaterial(f2InInitialPosition, f2InitialDx, f2InitialDy, f2WorldInitialPosition, fCoverage);
				float fLowWeight = (1.0f - fAltitudeBlend) * lowFoam.fShade;
				float fHighWeight = fAltitudeBlend * highFoam.fShade;
				fTextureFoamShade = fLowWeight + fHighWeight;
				if (fTextureFoamShade > 0.0f)
				{
					f3FoamColor = (lowFoam.f3Color * fLowWeight + highFoam.f3Color * fHighWeight) / fTextureFoamShade;
				}
			}
		}
		fFoamShade = fTextureFoamShade;
		if (globalLayout.iWaterBeachEnabled != 0)
		{
			float fSwashAlpha = BeachSwashFoamAlpha(globalLayout, -f4ElevationSample.z, f3InPosition.xy) * f4ElevationSample.w;
			if (fSwashAlpha > 0.0f)
			{
				fFoamShade = max(fTextureFoamShade, fSwashAlpha);
				if (fTextureFoamShade > 0.0f)
				{
					f3FoamColor = (f3FoamColor * fTextureFoamShade + kf3BeachSwashFoamAlbedo * fSwashAlpha) / (fTextureFoamShade + fSwashAlpha);
				}
			}
		}
	}

	float fDirectionalLighting = max(1.0f - globalLayout.fWaterDirectional, dot(normalResult.f3SampledNormal, globalLayout.f4SunMoonNormal.xyz));
	vec3 f3DirectionalLighting = f3PreLightingColor * fDirectionalLighting;
	vec3 f3LightingColor = mix(f3PreLightingColor, f3DirectionalLighting, 0.75f);
	// GlobalUniforms.cpp folds max-combined water sun/moon color plus /3 sun and ambient scalars from uniform inputs;
	// at noon the moon color is near zero. Separate scalars keep fShadowAffectAmbient on ambient while the combined
	// sun/moon color modulates skybox color and foam.
	float fSunScalar     = globalLayout.fWaterSunScalar;
	float fAmbientScalar = globalLayout.fWaterAmbientScalar;

	vec3 f3SkyboxColor = specularResult.f3SkyboxColor;
	vec3 f3SkyboxColorSun = specularResult.f3SkyboxColorSun;
	float fReflectionTerrainMultiplier = specularResult.fReflectionTerrainMultiplier;
	float fReflection = specularResult.fReflection;

	// Factor the skybox combine so Height Darken can weight the skybox specular without the base color:
	// mix(A, B, t) + add*t*B = (1-t)*A + (1+add)*t*B → base = (1-fReflection)*f3LightingColor, specular = (1+fSkyboxAdd)*fReflection*f3SkyboxColorSun.
	float fSkyboxAdd = mainLayout.fLightingWaterSkyboxAdd;
	// fReflection is unbounded (~2.5 at defaults at highlight peaks); clamp only this attenuation use so
	// (1-fReflection) can't go negative and drive negative RGB into the F16 target (UNORM used to clamp this).
	vec3 f3WaterBase = (1.0f - min(fReflection, 1.0f)) * f3LightingColor;
	vec3 f3SunLightingColor;
	vec3 f3AmbientLightingColor;
	vec3 f3SkyboxSpecular;
	if (fFoamShade > 0.0f)
	{
		vec3 f3FoamLightingColor = mix(f3FoamColor, f3FoamColor * fDirectionalLighting, 0.75f);
		f3SkyboxSpecular = (1.0f - fFoamShade) * (1.0f + fSkyboxAdd) * fReflection * f3SkyboxColorSun;
		f3SunLightingColor = mix(fSunScalar * f3WaterBase, globalLayout.f4WaterSunOrMoon.xyz * f3FoamLightingColor, fFoamShade);
		f3AmbientLightingColor = mix(fAmbientScalar * f3WaterBase, globalLayout.f4AmbientColor.xyz * f3FoamLightingColor, fFoamShade);
		f3PreLightingColor = mix(f3PreLightingColor, f3FoamColor, fFoamShade);
	}
	else
	{
		f3SkyboxSpecular = (1.0f + fSkyboxAdd) * fReflection * f3SkyboxColorSun;
		f3SunLightingColor = fSunScalar * f3WaterBase;
		f3AmbientLightingColor = fAmbientScalar * f3WaterBase;
	}

	// Wave trough darken: at z >= Top no darkening (multiplier 1.0); at z <= Bottom max darkening (multiplier 1.0 - Target).
	// The Lighting weight mixes the multiplier toward 1.0; it covers only the skybox specular and the EWNS lighting
	// deposit (applied at f3WaterLightingMults below).
	float fHeightT = clamp((f3InPosition.z - mainLayout.fWaterHeightDarkenBottom) * mainLayout.fWaterHeightDarkenRangeInverse, 0.0f, 1.0f);
	float fHeightDarken = mix(1.0f - mainLayout.fWaterHeightDarkenTarget, 1.0f, fHeightT);
	float fHeightDarkenLighting = mix(1.0f, fHeightDarken, mainLayout.fWaterHeightDarkenLighting);
	vec3 f3SkyboxSpecularDarkened = fHeightDarkenLighting * f3SkyboxSpecular;

	// Shadow with smoke at world position. Moon bypasses the terrain ray-march shadow only;
	// object shadows + smoke volumetric attenuation still apply to both lights. Use a scalar
	// luminance-weighted blend of the two shadow values rather than a per-channel split: the
	// f3SkyboxColor mix above breaks pure linearity in (Sun + Moon), so a per-channel divide
	// would zero entire channels when Sun.c + Moon.c happens to be ~0 (e.g. morning sun has B=0).
	float fShadowMoon = SmokeShadow(globalLayout, f3InPosition, smokeSampler, mainLayout.fSmokeShadowIntensity) * texture(objectShadowsTextureSampler, WorldToVisibleArea(f3InPosition, globalLayout.objectShadowsAreaToUv)).x;
	float fShadowSun  = fShadowMoon * SampleTerrainShadow(shadowTextureSampler, WorldToVisibleArea(f3InPosition, globalLayout.shadowAreaToUv));
	// Rec.601 sun/moon weights and their guarded reciprocal-sum are folded CPU-side (GlobalUniforms.cpp).
	float fEffectiveShadow = (fShadowSun * globalLayout.fWaterSunWeight + fShadowMoon * globalLayout.fWaterMoonWeight) * globalLayout.fWaterShadowWeightSumInverse;
	// fShadowAffectAmbient relaxes shadow on the sky-ambient half only; sun + skybox specular keep full shadow.
	// Mirrors SunLighting() at ShaderFunctions.h:103-104, reusing fEffectiveShadow as its fAmbientShadow (identical Rec.601-weighted formula).
	float fAmbientShadowApplied = mix(1.0f, fEffectiveShadow, globalLayout.fShadowAffectAmbient);
	vec3 f3SunContribution     = fEffectiveShadow      * (f3SunLightingColor + f3SkyboxSpecularDarkened);
	vec3 f3AmbientContribution = fAmbientShadowApplied *  f3AmbientLightingColor;
	f4OutColor.xyz = f3SunContribution + f3AmbientContribution;
	// Cubemap-colored 0.5 ambient floor lifts only darker shadowed water; componentwise max preserves
	// brighter lighting/highlights, while fAmbientShadowApplied keeps Affect Ambient control.
	f4OutColor.xyz = max(f4OutColor.xyz, 0.5f * fAmbientShadowApplied * globalLayout.f4AmbientColor.xyz * f3SkyboxColor);

	// Terrain elevation (for water transparency)
	f4OutColor.w = clamp(-fTerrainElevation * globalLayout.fWaterTerrainFadeInverse, 0.0f, 1.0f);

	// Directional lighting samples the base-height projection blended with the wave-reflected position.
	vec2 f2PositionAtBaseHeight = BaseHeightPosition(globalLayout, mainLayout, vec3(f2WorldInitialPosition, 0.0f));
	vec2 f2PositionAtBaseHeightFinal = ProjectWaterReflection(normalResult, f3LowWaveNormal, f2WorldInitialPosition, f2PositionAtBaseHeight);

	vec2 f2LightingTexcoordBaseHeight = WorldToVisibleArea(vec3(f2PositionAtBaseHeightFinal, 0.0f), globalLayout.lightingAreaToUv);
	vec4 pf4LightingBaseHeight[3];
	ReadLighting(pf4LightingBaseHeight, pLightingSamplers, f2LightingTexcoordBaseHeight);

	// Ambient sample — straight-down base-height projection, no reflection offset.
	// Uses the precomputed direction-averaged ambient texture from a single fetch.
	vec2 f2LightingTexcoordBaseHeightAmbient = WorldToVisibleArea(vec3(f2PositionAtBaseHeight, 0.0f), globalLayout.lightingAreaToUv);
	vec3 f3AmbientSum = ReadAmbientLighting(ambientLightingSampler, f2LightingTexcoordBaseHeightAmbient);

	// Scale base-height lighting (hue-preserving: pow applied to per-direction luminance/average scalar)
	float fWaterEwnsPowMode = mainLayout.fLightingWaterEastWestNorthSouthPowerMode;
	// Skip the pow for whichever ratio the mode discards at its extremes (mode is a uniform, so the branch is warp-coherent)
	bool bNeedLumRatio = fWaterEwnsPowMode < 0.999f;
	bool bNeedAvgRatio = fWaterEwnsPowMode > 0.001f;
	for (int i = 0; i < 4; i++)
	{
		vec3 f3Dir = vec3(pf4LightingBaseHeight[0][i], pf4LightingBaseHeight[1][i], pf4LightingBaseHeight[2][i]);
		float fLum = dot(f3Dir, kRec709);
		float fAvg = (f3Dir.x + f3Dir.y + f3Dir.z) / 3.0f;
		float fLumRatio = bNeedLumRatio ? pow(max(fLum, 0.001f), mainLayout.fLightingWaterEastWestNorthSouthPower) / max(fLum, 0.001f) : 0.0f;
		float fAvgRatio = bNeedAvgRatio ? pow(max(fAvg, 0.001f), mainLayout.fLightingWaterEastWestNorthSouthPower) / max(fAvg, 0.001f) : 0.0f;
		float fRatio = mix(fLumRatio, fAvgRatio, fWaterEwnsPowMode);
		pf4LightingBaseHeight[0][i] *= fRatio;
		pf4LightingBaseHeight[1][i] *= fRatio;
		pf4LightingBaseHeight[2][i] *= fRatio;
	}

	// Water lighting
	const float fWaterNormalBlendWave = mainLayout.fLightingWaterNormalBlendWave;
	vec3 f3LightingNormal = (1.0f - fWaterNormalBlendWave) * normalResult.f3SampledNormal + fWaterNormalBlendWave * f3LowWaveNormal;
	vec3 f3WaterLighting = WaterLighting(pf4LightingBaseHeight, f3LightingNormal, mainLayout.fLightingWaterNormalSoften, mainLayout.fLightingWaterOne, mainLayout.fLightingWaterOnePower, mainLayout.fLightingWaterTwo, mainLayout.fLightingWaterTwoPower, mainLayout.fLightingWaterThree, mainLayout.fLightingWaterThreePower, mainLayout.fLightingWaterPowerMode);
	float fDepthAttenuation = clamp(-fTerrainElevation * globalLayout.fWaterDepthReflectionFeatherInverse, 0.0f, 1.0f);
	vec3 f3WaterLightingScaled = fDepthAttenuation * globalLayout.fLightingTimeOfDayMultiplier * mainLayout.fLightingWaterIntensity * f3WaterLighting;
	// Mix between water-tinted lighting (Add=0) and pure lighting color (Add=1).
	// Total contribution magnitude is conserved across the mix.
	float fWaterLightingAdd = mainLayout.fLightingWaterAdd;
	vec3 f3WaterLightingMults = fHeightDarkenLighting * fReflectionTerrainMultiplier * f3WaterLightingScaled;
	f4OutColor.xyz += (1.0f - fWaterLightingAdd) * f3PreLightingColor * f3WaterLightingMults + fWaterLightingAdd * f3WaterLightingMults;

	// Water ambient (terrain-style, sampled without reflection offset)
	vec3 f3WaterAmbient = globalLayout.fLightingTimeOfDayMultiplier * AmbientLightingPrecomputed(f3AmbientSum, mainLayout.fLightingWaterAmbientIntensity, mainLayout.fLightingWaterAmbientPower, mainLayout.fLightingWaterAmbientPowerMode);
	f4OutColor.xyz += f3WaterAmbient;

	// DT: TEMP — show only lighting texture contributions (with normals and base color)
#ifdef DT_LIGHTING_ONLY
	f4OutColor.xyz = (1.0f - fWaterLightingAdd) * f3PreLightingColor * f3WaterLightingMults + fWaterLightingAdd * f3WaterLightingMults + f3WaterAmbient;
	return;
#endif

	// Blend smoke at the base-height projection using directional lighting (matching Terrain.frag and Model.frag,
	// decoupled from wave normals).
	float fSmokePow = ReadSmoke(globalLayout, f2PositionAtBaseHeight, smokeSampler);
	if (fSmokePow > 0.0f)
	{
		float fSmokeObjectShadow = textureLod(objectShadowsTextureSampler, WorldToVisibleArea(vec3(f2PositionAtBaseHeight, 0.0f), globalLayout.objectShadowsAreaToUv), 0.0f).x;
		vec4 pf4SmokeLighting[3];
		ReadLighting(pf4SmokeLighting, pLightingSamplers, f2LightingTexcoordBaseHeightAmbient);
		f4OutColor.xyz = AddSmoke(globalLayout, f4OutColor.xyz, fSmokePow, 1.0f, pf4SmokeLighting, fSmokeObjectShadow);
	}
}
