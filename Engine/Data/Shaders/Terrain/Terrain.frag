#version 460

#extension GL_EXT_nonuniform_qualifier : require

#include "ShaderLayouts.h"
#include "ShaderFunctions.h"
#include "ShaderPatchBlending.h"

// Uniform buffers
layout (set = 0, binding = kiGlobalBindingGlobalUniform) uniform globalUniform
{
	GlobalLayout globalLayout;
};

layout (set = 0, binding = kiGlobalBindingMainUniform) uniform mainUniform
{
	MainLayout mainLayout;
};

layout (set = 0, binding = kiGlobalBindingSamplerRepeat) uniform sampler samplerRepeat;
layout (set = 0, binding = kiGlobalBindingBindlessTextures) uniform texture2D pTextures[];

layout (set = 1, binding = 2) uniform sampler2D pLightingSamplers[3];
layout (set = 1, binding = 5) uniform sampler2D elevationTextureSampler;
// Bindless per-island arrays; each is indexed
// per-fragment by the flat-interpolated `uiInTextureSlot` forwarded from Terrain.vert.
layout (set = 1, binding = 6) uniform sampler2D colorTextureSamplers[kiMaxIslands];
layout (set = 1, binding = 7) uniform sampler2D normalTextureSamplers[kiMaxIslands];
layout (set = 1, binding = 8) uniform sampler2D ambientOcclusionTextureSamplers[kiMaxIslands];
layout (set = 1, binding = 9) uniform sampler2D smokeSampler;
layout (set = 1, binding = kiTerrainBindingAmbientLighting) uniform sampler2D ambientLightingSampler;
layout (set = 1, binding = 17) uniform sampler2D shadowTextureSampler;
layout (set = 1, binding = 18) uniform sampler2D objectShadowsTextureSampler;
// Per-island material masks (BC7 RGBA). R=Rock, G=Sand, B=Snow, A=Flow (reserved) — drives material
// detail blending. Bound at binding 20 — the SSBO at
// binding 19 is owned by Terrain.vert (AxisAlignedQuadLayout instance buffer).
layout (set = 1, binding = 20) uniform sampler2D masksTextureSamplers[kiMaxIslands];
layout (set = 1, binding = kiTerrainBindingOwnHeightmap) uniform sampler2D ownHeightmapSamplers[kiMaxIslands];

// Input
layout (location = 0) in vec2 f2InVisibleAreaTexcoord;
layout (location = 1) in vec2 f2InIslandTexcoord;
layout (location = 2) in flat uint uiInTextureSlot;
layout (location = 3) in flat vec2 f2InRotationCosSin;
layout (location = 4) in vec2 f2InIslandLocalPosition;

// Output
layout (location = 0) out vec4 f4OutColor;

// Tilts f3Normal toward a decoded detail normal at fWeight, its Z kept positive.
vec3 ApplyWeightedTerrainNormal(vec3 f3Normal, vec3 f3DetailNormal, float fWeight)
{
	return TiltNormal(f3Normal, vec3(f3DetailNormal.xy * fWeight, max(mix(1.0f, f3DetailNormal.z, min(fWeight, 1.0f)), kfEpsilon)));
}

// Two-octave macro-breakup noise height at island-local f2Position, read with the footprint gradients of the fragment.
float VegetationNoiseHeight(vec2 f2Position, vec2 f2LocalGradX, vec2 f2LocalGradY, PatchTriangle patchTriangle, bool bPatchEnabled)
{
	float fNoiseMacroLow = TextureGradPatched(pTextures[nonuniformEXT(globalLayout.uiTerrainNoiseTextureIndex)], samplerRepeat, globalLayout.fTerrainMacroBreakupScale * f2Position, globalLayout.fTerrainMacroBreakupScale * f2LocalGradX, globalLayout.fTerrainMacroBreakupScale * f2LocalGradY, patchTriangle, bPatchEnabled).x;
	float fNoiseMacroHigh = TextureGradPatched(pTextures[nonuniformEXT(globalLayout.uiTerrainNoiseTextureIndex)], samplerRepeat, globalLayout.fTerrainMacroBreakupScaleHigh * f2Position.yx, globalLayout.fTerrainMacroBreakupScaleHigh * f2LocalGradX.yx, globalLayout.fTerrainMacroBreakupScaleHigh * f2LocalGradY.yx, patchTriangle, bPatchEnabled).x;
	return 0.65f * fNoiseMacroLow + 0.35f * fNoiseMacroHigh;
}

// Applies a grass or soil detail layer at fWeight: albedo modulation of f3Color around layer.f3MeanColor and a weighted
// detail-normal tilt of f3Normal, both reads sharing one PatchTriangle seeded with uiPatchSeed when bPatchEnabled.
// Callers test the weight and blends first so an inactive layer skips loading its uniform struct.
void ApplyTerrainDetailLayer(TerrainDetailLayerLayout layer, float fWeight, uint32_t uiPatchSeed, bool bPatchEnabled, vec2 f2LocalGradX, vec2 f2LocalGradY, inout vec3 f3Color, inout vec3 f3Normal)
{
	PatchTriangle patchTriangle;
	if (bPatchEnabled)
	{
		patchTriangle = MakeLocalPatchTriangle(f2InIslandLocalPosition, layer.fDetailScale, uiPatchSeed, globalLayout.fTerrainPatchWeightThreshold);
	}
	vec2 f2Uv = layer.fDetailScale * f2InIslandLocalPosition;
	vec2 f2GradX = layer.fDetailScale * f2LocalGradX;
	vec2 f2GradY = layer.fDetailScale * f2LocalGradY;
	if (layer.fDetailBlend > 0.0f)
	{
		vec3 f3Albedo = TextureGradPatched(pTextures[nonuniformEXT(layer.uiAlbedoTextureIndex)], samplerRepeat, f2Uv, f2GradX, f2GradY, patchTriangle, bPatchEnabled).xyz;
		vec3 f3Modulation = max(vec3(1.0f) + 2.0f * (f3Albedo - layer.f3MeanColor) * layer.fDetailBlend * fWeight, vec3(0.0f));
		f3Color *= f3Modulation;
	}
	if (layer.fNormalBlend > 0.0f)
	{
		vec3 f3DetailNormal = DecodeTerrainNormal(TextureGradPatched(pTextures[nonuniformEXT(layer.uiNormalTextureIndex)], samplerRepeat, f2Uv, f2GradX, f2GradY, patchTriangle, bPatchEnabled).rg);
		f3Normal = ApplyWeightedTerrainNormal(f3Normal, f3DetailNormal, layer.fNormalBlend * fWeight);
	}
}

void main()
{
	vec3 f3InPosition = vec3
	(
		VisibleAreaToWorld(f2InVisibleAreaTexcoord, globalLayout.f4VisibleArea),
		texture(elevationTextureSampler, f2InVisibleAreaTexcoord).x
	);

	// No terrain early-out discard here: the per-island Gaea Mesher mesh only draws where geometry
	// exists (including the underwater skirt), so a discard would black-out valid underwater content.
	// The mesh is cropped to the heightmap bbox at bake time (ProcessBakedRegion.cpp), so no fringe
	// overshoot survives to sample neighbouring composite content.

	vec3 f3Color = texture(colorTextureSamplers[nonuniformEXT(uiInTextureSlot)], f2InIslandTexcoord).xyz;

	// BC5 normal: source stores RG (tangent X, Y) only. Decode `2x-1` to [-1, +1], rotate by the
	// per-island (cos, sin), reconstruct Z.
	vec2 f2NormalRG = texture(normalTextureSamplers[nonuniformEXT(uiInTextureSlot)], f2InIslandTexcoord).rg;
	vec2 f2NormalXY = 2.0f * f2NormalRG - 1.0f;
	float fNormalCos = f2InRotationCosSin.x;
	float fNormalSin = f2InRotationCosSin.y;
	vec2 f2NormalRot = vec2(f2NormalXY.x * fNormalCos - f2NormalXY.y * fNormalSin,
	                        f2NormalXY.x * fNormalSin + f2NormalXY.y * fNormalCos);
	float fNormalZ = sqrt(clamp(1.0f - dot(f2NormalRot, f2NormalRot), 0.0f, 1.0f));
	vec3 f3Normal = normalize(vec3(f2NormalRot, fNormalZ));

	// Hoist per-island AO and own elevation so grass/soil classification reads unmodified
	// island-local inputs once, before rock/beach modulation alters f3Color or f3Normal.
	float fAmbientOcclusionRaw = texture(ambientOcclusionTextureSamplers[nonuniformEXT(uiInTextureSlot)], f2InIslandTexcoord).x;
	float fOwnElevation = textureLod(ownHeightmapSamplers[nonuniformEXT(uiInTextureSlot)], f2InIslandTexcoord, 0.0f).x;
	float fGreenness = f3Color.g - max(f3Color.r, f3Color.b);
	float fGrassFromGreenness = smoothstep(-0.03f, 0.03f, fGreenness - globalLayout.fTerrainVegetationGreennessThreshold);
	float fGrassFromSlope = smoothstep(-0.1f, 0.1f, f3Normal.z - globalLayout.fTerrainVegetationSlopeCutoff);
	float fGrassFromElevation = smoothstep(0.5f, 3.0f, fOwnElevation);
	float fGrassFromAo = smoothstep(0.25f, 0.75f, fAmbientOcclusionRaw);
	float fGrassFraction = fGrassFromGreenness * fGrassFromSlope * fGrassFromElevation * mix(0.5f, 1.0f, fGrassFromAo);

	// Material masks: R=Rock, G=Sand, B=Snow, A=Flow (reserved). DataPacker packs four Gaea-authored
	// grayscale masks into a single BC7 RGBA texture per island, driving material detail blending.
	// Snow takes priority over rock/sand — snow-painted pixels suppress those blends proportionally.
	vec4 f4Masks = texture(masksTextureSamplers[nonuniformEXT(uiInTextureSlot)], f2InIslandTexcoord);
	float fSnowPercent = f4Masks.b;
	float fNonSnow = 1.0f - fSnowPercent;
	float fRockMaskRaw = f4Masks.r * fNonSnow;
	float fBeachMaskRaw = f4Masks.g * fNonSnow;
	float fVegetationMaskRaw = max(0.0f, fNonSnow - fRockMaskRaw - fBeachMaskRaw);
	vec2 f2LocalGradX = dFdx(f2InIslandLocalPosition);
	vec2 f2LocalGradY = dFdy(f2InIslandLocalPosition);
	vec2 f2RockUvBase = f2InIslandLocalPosition + fOwnElevation;
	vec2 f2RockGradX = dFdx(f2RockUvBase);
	vec2 f2RockGradY = dFdy(f2RockUvBase);

	bool bHasRock = fRockMaskRaw > 0.001f;
	bool bHasBeach = fBeachMaskRaw > 0.001f;
	bool bHasVegetation = fVegetationMaskRaw > 0.001f;
	float fSharpness = globalLayout.fTerrainMaskHeightSharpness;

	float fPatchWeightThreshold = globalLayout.fTerrainPatchWeightThreshold;
	uint32_t uiPatchBlendMask = globalLayout.uiTerrainPatchBlendMask;
	bool bRockPatchEnabled = (uiPatchBlendMask & kuiTerrainPatchBlendRockBit) != 0u;
	bool bBeachPatchEnabled = (uiPatchBlendMask & kuiTerrainPatchBlendBeachBit) != 0u;
	bool bGrassPatchEnabled = (uiPatchBlendMask & kuiTerrainPatchBlendGrassBit) != 0u;
	bool bSoilPatchEnabled = (uiPatchBlendMask & kuiTerrainPatchBlendSoilBit) != 0u;
	bool bMacroBreakupPatchEnabled = (uiPatchBlendMask & kuiTerrainPatchBlendMacroBreakupBit) != 0u;

	// Gate land coverage by per-fragment own-island elevation so submerged skirts (z <= 0) receive zero grass,
	// soil, and macro-breakup weight and shoreline coverage stays invariant across camera-cell crossings.
	// Sharpening stays decoupled so submerged rock/beach masks do not jump at sea level.
	float fLandWeight = smoothstep(0.0f, 1.0f, fOwnElevation);
	bool bNeedsMacroBreakup = fLandWeight > 0.0f && globalLayout.fTerrainMacroBreakupBlend > 0.0f;
	bool bNeedsSharpVegetation = fSharpness > 0.0f && (bHasRock || bHasBeach);
	bool bNeedsCanopy = fLandWeight > 0.0f && globalLayout.fTerrainCanopyNormalBlend > 0.0f;
	bool bHasVegetationHeight = bHasVegetation && (bNeedsMacroBreakup || bNeedsSharpVegetation || bNeedsCanopy);
	float fVegetationHeight = 0.5f;
	PatchTriangle macroBreakupPatchTriangle;
	if (bHasVegetationHeight)
	{
		if (bMacroBreakupPatchEnabled)
		{
			macroBreakupPatchTriangle = MakeLocalPatchTriangle(f2InIslandLocalPosition, globalLayout.fTerrainMacroBreakupScale, 102u, fPatchWeightThreshold);
		}
		fVegetationHeight = VegetationNoiseHeight(f2InIslandLocalPosition, f2LocalGradX, f2LocalGradY, macroBreakupPatchTriangle, bMacroBreakupPatchEnabled);
	}

	PatchTriangle rockPatchTriangle;
	vec3 f3RockAlbedo;
	float fRockHeight = 0.5f;
	if (bHasRock)
	{
		if (bRockPatchEnabled)
		{
			rockPatchTriangle = MakeLocalPatchTriangle(f2InIslandLocalPosition, globalLayout.terrainRockDetail.fAlbedoScale, 100u, fPatchWeightThreshold);
		}
		f3RockAlbedo = TextureGradPatched(pTextures[nonuniformEXT(globalLayout.terrainRockDetail.uiAlbedoTextureIndex)], samplerRepeat, globalLayout.terrainRockDetail.fAlbedoScale * f2InIslandLocalPosition, globalLayout.terrainRockDetail.fAlbedoScale * f2LocalGradX, globalLayout.terrainRockDetail.fAlbedoScale * f2LocalGradY, rockPatchTriangle, bRockPatchEnabled).xyz;
		fRockHeight = dot(f3RockAlbedo, kRec709);
	}

	PatchTriangle beachPatchTriangle;
	float fBeachHeight = 0.5f;
	if (bHasBeach)
	{
		if (bBeachPatchEnabled)
		{
			beachPatchTriangle = MakeLocalPatchTriangle(f2InIslandLocalPosition, globalLayout.terrainBeachDetail.fAlbedoScale, 101u, fPatchWeightThreshold);
		}
		vec3 f3BeachAlbedo = TextureGradPatched(pTextures[nonuniformEXT(globalLayout.terrainBeachDetail.uiAlbedoTextureIndex)], samplerRepeat, globalLayout.terrainBeachDetail.fAlbedoScale * f2InIslandLocalPosition, globalLayout.terrainBeachDetail.fAlbedoScale * f2LocalGradX, globalLayout.terrainBeachDetail.fAlbedoScale * f2LocalGradY, beachPatchTriangle, bBeachPatchEnabled).xyz;
		fBeachHeight = dot(f3BeachAlbedo, kRec709);
	}

	// Height-lerp mask sharpening across rock/beach/vegetation borders while preserving snow priority.
	// Mask excess above 0.001 makes each candidate enter continuously at its sampling cutoff and guarantees
	// a strictly positive denominator whenever bHasRock || bHasBeach.
	float fRockPercent = fRockMaskRaw;
	float fBeachPercent = fBeachMaskRaw;
	if (fSharpness > 0.0f && (bHasRock || bHasBeach))
	{
		float fDepth = globalLayout.fTerrainMaskHeightDepth;
		float fRockActive = max(fRockMaskRaw - 0.001f, 0.0f);
		float fBeachActive = max(fBeachMaskRaw - 0.001f, 0.0f);
		float fVegetationActive = max(fVegetationMaskRaw - 0.001f, 0.0f);
		float fRockCandidateHeight = fRockActive * (1.0f + fRockHeight);
		float fBeachCandidateHeight = fBeachActive * (1.0f + fBeachHeight);
		float fVegetationCandidateHeight = fVegetationActive * (1.0f + fVegetationHeight);
		float fMaximumHeight = max(max(fRockCandidateHeight, fBeachCandidateHeight), fVegetationCandidateHeight);
		float fRockSharp = fRockActive * max(fRockCandidateHeight - (fMaximumHeight - fDepth), 0.0f);
		float fBeachSharp = fBeachActive * max(fBeachCandidateHeight - (fMaximumHeight - fDepth), 0.0f);
		float fVegetationSharp = fVegetationActive * max(fVegetationCandidateHeight - (fMaximumHeight - fDepth), 0.0f);
		float fInverseSum = fNonSnow / (fRockSharp + fBeachSharp + fVegetationSharp);
		float fSharpenBlend = fSharpness * smoothstep(0.0f, 0.01f, max(fRockActive, fBeachActive));
		fRockPercent = mix(fRockMaskRaw, fRockSharp * fInverseSum, fSharpenBlend);
		fBeachPercent = mix(fBeachMaskRaw, fBeachSharp * fInverseSum, fSharpenBlend);
	}

	if (bHasRock && fRockPercent > 0.001f)
	{
		if (globalLayout.terrainRockDetail.fNormalBlend > 0.0f)
		{
			vec3 f3RockNormalSum =
				DecodeTerrainNormal(TextureGradPatched(pTextures[nonuniformEXT(globalLayout.terrainRockDetail.puiNormalTextureIndices[0])], samplerRepeat, globalLayout.terrainRockDetail.pfNormalScales[0] * f2RockUvBase, globalLayout.terrainRockDetail.pfNormalScales[0] * f2RockGradX, globalLayout.terrainRockDetail.pfNormalScales[0] * f2RockGradY, rockPatchTriangle, bRockPatchEnabled).rg) +
				DecodeTerrainNormal(TextureGradPatched(pTextures[nonuniformEXT(globalLayout.terrainRockDetail.puiNormalTextureIndices[1])], samplerRepeat, globalLayout.terrainRockDetail.pfNormalScales[1] * f2RockUvBase, globalLayout.terrainRockDetail.pfNormalScales[1] * f2RockGradX, globalLayout.terrainRockDetail.pfNormalScales[1] * f2RockGradY, rockPatchTriangle, bRockPatchEnabled).rg) +
				DecodeTerrainNormal(TextureGradPatched(pTextures[nonuniformEXT(globalLayout.terrainRockDetail.puiNormalTextureIndices[2])], samplerRepeat, globalLayout.terrainRockDetail.pfNormalScales[2] * f2RockUvBase, globalLayout.terrainRockDetail.pfNormalScales[2] * f2RockGradX, globalLayout.terrainRockDetail.pfNormalScales[2] * f2RockGradY, rockPatchTriangle, bRockPatchEnabled).rg);
			f3Normal = ApplyWeightedTerrainNormal(f3Normal, normalize(f3RockNormalSum), globalLayout.terrainRockDetail.fNormalBlend * fRockPercent);
		}

		if (globalLayout.terrainRockDetail.fAlbedoBlend > 0.0f)
		{
			vec3 f3RockModulation = vec3(1.0f) + 2.0f * (f3RockAlbedo - globalLayout.terrainRockDetail.f3MeanColor) * clamp(globalLayout.terrainRockDetail.fAlbedoBlend * fRockPercent, 0.0f, 1.0f);
			f3Color *= f3RockModulation;
		}
	}

	if (bHasBeach && fBeachPercent > 0.001f)
	{
		if (globalLayout.terrainBeachDetail.fNormalBlend > 0.0f)
		{
			vec3 f3BeachNormalSum =
				2.0f * DecodeTerrainNormal(TextureGradPatched(pTextures[nonuniformEXT(globalLayout.terrainBeachDetail.puiNormalTextureIndices[0])], samplerRepeat, globalLayout.terrainBeachDetail.pfNormalScales[0] * f2InIslandLocalPosition, globalLayout.terrainBeachDetail.pfNormalScales[0] * f2LocalGradX, globalLayout.terrainBeachDetail.pfNormalScales[0] * f2LocalGradY, beachPatchTriangle, bBeachPatchEnabled).rg) +
				0.5f * DecodeTerrainNormal(TextureGradPatched(pTextures[nonuniformEXT(globalLayout.terrainBeachDetail.puiNormalTextureIndices[1])], samplerRepeat, globalLayout.terrainBeachDetail.pfNormalScales[1] * f2InIslandLocalPosition.yx, globalLayout.terrainBeachDetail.pfNormalScales[1] * f2LocalGradX.yx, globalLayout.terrainBeachDetail.pfNormalScales[1] * f2LocalGradY.yx, beachPatchTriangle, bBeachPatchEnabled).rg) +
				1.0f * DecodeTerrainNormal(TextureGradPatched(pTextures[nonuniformEXT(globalLayout.terrainBeachDetail.puiNormalTextureIndices[2])], samplerRepeat, globalLayout.terrainBeachDetail.pfNormalScales[2] * f2InIslandLocalPosition.yx, globalLayout.terrainBeachDetail.pfNormalScales[2] * f2LocalGradX.yx, globalLayout.terrainBeachDetail.pfNormalScales[2] * f2LocalGradY.yx, beachPatchTriangle, bBeachPatchEnabled).rg);
			f3Normal = ApplyWeightedTerrainNormal(f3Normal, normalize(f3BeachNormalSum), globalLayout.terrainBeachDetail.fNormalBlend * fBeachPercent);
		}

		if (globalLayout.terrainBeachDetail.fAlbedoBlend > 0.0f)
		{
			float fBeachModulation = 1.0f + 2.0f * (fBeachHeight - globalLayout.terrainBeachDetail.f3MeanColor.x) * clamp(globalLayout.terrainBeachDetail.fAlbedoBlend * fBeachPercent, 0.0f, 1.0f);
			f3Color *= max(fBeachModulation, 0.0f);
		}
	}

	float fVegetationArea = fLandWeight * max(0.0f, 1.0f - fSnowPercent - fRockPercent - fBeachPercent);
	if (fVegetationArea > 0.001f)
	{
		// Mean of [BC4]Noise.png so macro breakup modulates around 1.0 without darkening baked color.
		const float kfNoiseMean = 0.29446f;
		if (globalLayout.fTerrainMacroBreakupBlend > 0.0f)
		{
			float fMacroModulation = 1.0f + 2.0f * (fVegetationHeight - kfNoiseMean) * globalLayout.fTerrainMacroBreakupBlend * fVegetationArea;
			f3Color *= fMacroModulation;
		}

		float fGrassWeight = fVegetationArea * fGrassFraction;

		// Canopy normal from the vegetation noise height, tilting grass on slopes by the sine of the baked slope (zero on
		// flat ground). The +X and +Y taps reuse f2LocalGradX, f2LocalGradY, and macroBreakupPatchTriangle.
		float fCanopyWeight = globalLayout.fTerrainCanopyNormalBlend * fGrassWeight * sqrt(max(1.0f - fNormalZ * fNormalZ, 0.0f));
		if (bHasVegetationHeight && fCanopyWeight > 0.001f)
		{
			const float kfCanopyTapOffsetMeters = 4.0f;
			const float kfCanopyReliefMeters = 8.0f;
			float fCanopyHeightEast = VegetationNoiseHeight(f2InIslandLocalPosition + vec2(kfCanopyTapOffsetMeters, 0.0f), f2LocalGradX, f2LocalGradY, macroBreakupPatchTriangle, bMacroBreakupPatchEnabled);
			float fCanopyHeightNorth = VegetationNoiseHeight(f2InIslandLocalPosition + vec2(0.0f, kfCanopyTapOffsetMeters), f2LocalGradX, f2LocalGradY, macroBreakupPatchTriangle, bMacroBreakupPatchEnabled);
			vec3 f3CanopyNormal = normalize(vec3(kfCanopyReliefMeters * (fVegetationHeight - fCanopyHeightEast), kfCanopyReliefMeters * (fVegetationHeight - fCanopyHeightNorth), kfCanopyTapOffsetMeters));
			f3Normal = ApplyWeightedTerrainNormal(f3Normal, f3CanopyNormal, fCanopyWeight);
		}

		if (fGrassWeight > 0.001f && (globalLayout.terrainGrassDetail.fDetailBlend > 0.0f || globalLayout.terrainGrassDetail.fNormalBlend > 0.0f))
		{
			ApplyTerrainDetailLayer(globalLayout.terrainGrassDetail, fGrassWeight, 103u, bGrassPatchEnabled, f2LocalGradX, f2LocalGradY, f3Color, f3Normal);
		}

		float fSoilWeight = fVegetationArea * (1.0f - fGrassFraction);
		if (fSoilWeight > 0.001f && (globalLayout.terrainSoilDetail.fDetailBlend > 0.0f || globalLayout.terrainSoilDetail.fNormalBlend > 0.0f))
		{
			ApplyTerrainDetailLayer(globalLayout.terrainSoilDetail, fSoilWeight, 104u, bSoilPatchEnabled, f2LocalGradX, f2LocalGradY, f3Color, f3Normal);
		}
	}

	// f4TerrainSnowSunNormal = fTerrainSnowBlend * f4SunMoonNormal (uniform product folded CPU-side).
	vec3 f3SunNormal = normalize(f3Normal + fSnowPercent * globalLayout.f4TerrainSnowSunNormal.xyz);

	// Sample world lighting at world x/y (directional) and projected base-height x/y (ambient).
	vec2 f2PositionAtBaseHeight = BaseHeightPosition(globalLayout, mainLayout, f3InPosition);
	vec2 f2LightingTexcoordBaseHeight = WorldToVisibleArea(vec3(f2PositionAtBaseHeight, 0.0f), globalLayout.lightingAreaToUv);
	vec4 pf4Lighting[3];
	ReadLighting(pf4Lighting, pLightingSamplers, WorldToVisibleArea(f3InPosition, globalLayout.lightingAreaToUv));
	vec3 f3AmbientSum = ReadAmbientLighting(ambientLightingSampler, f2LightingTexcoordBaseHeight);

	// Apply directional and ambient lighting
	vec3 f3Directional = DirectionalLighting(pf4Lighting, f3Normal, mainLayout.fLightingDirectionalIntensity, mainLayout.fLightingDirectionalPower, mainLayout.fLightingDirectionalPowerMode);
	vec3 f3Ambient = AmbientLightingPrecomputed(f3AmbientSum, mainLayout.fLightingAmbientIntensity, mainLayout.fLightingAmbientPower, mainLayout.fLightingAmbientPowerMode);
	vec3 f3Lighting = globalLayout.fLightingTerrain * globalLayout.fLightingTimeOfDayMultiplier * (f3Directional + f3Ambient);
	float fHeightRatio = clamp(f3InPosition.z * globalLayout.fBaseHeightInverse, 0.0, 1.0);
	f3Lighting *= mix(mainLayout.fLightingTerrainBelowBaseMultiplier, 1.0, pow(fHeightRatio, mainLayout.fLightingTerrainBelowBasePower));

	// DT: TEMP — show only lighting texture contributions (with normals and base color)
#ifdef DT_LIGHTING_ONLY
	f4OutColor = vec4(f3Lighting * mix(f3Color, vec3(1.0f), globalLayout.fLightingAddTerrain), 1.0f);
	return;
#endif

	// Shadow with smoke at world position. Moon bypasses the terrain ray-march shadow only;
	// object shadows and smoke volumetric attenuation still apply to both lights.
	float fShadowMoon = SmokeShadow(globalLayout, f3InPosition, smokeSampler, mainLayout.fSmokeShadowIntensity) * texture(objectShadowsTextureSampler, WorldToVisibleArea(f3InPosition, globalLayout.objectShadowsAreaToUv)).x;
	float fShadowSun  = fShadowMoon * SampleTerrainShadow(shadowTextureSampler, WorldToVisibleArea(f3InPosition, globalLayout.shadowAreaToUv));
	// Snow pixels skip AO darkening so accumulated snow looks fresh / bright rather than crevice-shaded.
	float fAmbientOcclusionFactor = 1.0f - (1.0f - fSnowPercent * globalLayout.fTerrainSnowAmbientOcclusionExclusion) * globalLayout.fIslandAmbientOcclusion * (1.0f - fAmbientOcclusionRaw);
	f4OutColor = vec4(SunLighting(f3Color, globalLayout, vec4(f3InPosition, 1.0f), f3SunNormal, fShadowSun, fShadowMoon, fAmbientOcclusionFactor), 1.0f);
	f4OutColor.xyz += f3Lighting * mix(f3Color, vec3(1.0f), globalLayout.fLightingAddTerrain);

	// Blend smoke at the base-height projection using directional lighting (matching Model.frag).
	float fSmokePow = ReadSmoke(globalLayout, f2PositionAtBaseHeight, smokeSampler);
	if (fSmokePow > 0.0f)
	{
		float fSmokeObjectShadow = textureLod(objectShadowsTextureSampler, WorldToVisibleArea(vec3(f2PositionAtBaseHeight, 0.0f), globalLayout.objectShadowsAreaToUv), 0.0f).x;
		vec4 pf4SmokeLighting[3];
		ReadLighting(pf4SmokeLighting, pLightingSamplers, f2LightingTexcoordBaseHeight);
		f4OutColor.xyz = AddSmoke(globalLayout, f4OutColor.xyz, fSmokePow, 1.0f, pf4SmokeLighting, fSmokeObjectShadow);
	}
}
