#version 460

#extension GL_EXT_nonuniform_qualifier : require

#include "ShaderLayouts.h"
#include "ShaderFunctions.h"
#include "ShaderPatchBlending.h"
#include "Water/WaterBeach.h"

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
layout (set = 1, binding = 10) uniform sampler2D sandNormalsSampler0;
layout (set = 1, binding = 11) uniform sampler2D rockNormalsSampler2;
layout (set = 1, binding = 12) uniform sampler2D ambientLightingSampler;
layout (set = 1, binding = 17) uniform sampler2D shadowTextureSampler;
layout (set = 1, binding = 18) uniform sampler2D objectShadowsTextureSampler;
// Per-island material masks (BC7 RGBA). R=Rock, G=Sand, B=Snow, A=Flow (reserved) — drives material
// detail blending. Bound at binding 20 — the SSBO at
// binding 19 is owned by Terrain.vert (AxisAlignedQuadLayout instance buffer).
layout (set = 1, binding = 20) uniform sampler2D masksTextureSamplers[kiMaxIslands];
layout (set = 1, binding = kiTerrainBindingOwnHeightmap) uniform sampler2D ownHeightmapSamplers[kiMaxIslands];
layout (set = 1, binding = kiTerrainBindingNoise) uniform sampler2D noiseTextureSampler;

// Input
layout (location = 0) in vec2 f2InVisibleAreaTexcoord;
layout (location = 1) in vec2 f2InIslandTexcoord;
layout (location = 2) in flat uint uiInTextureSlot;
layout (location = 3) in flat vec2 f2InRotationCosSin;
layout (location = 4) in vec2 f2InIslandLocalPosition;

// Output
layout (location = 0) out vec4 f4OutColor;

void main()
{
	vec4 f4ElevationSample = texture(elevationTextureSampler, f2InVisibleAreaTexcoord);
	vec3 f3InPosition = vec3
	(
		VisibleAreaToWorld(f2InVisibleAreaTexcoord, globalLayout.f4VisibleArea),
		f4ElevationSample.x
	);
	float fShoreSdf = -f4ElevationSample.z;
	float fCropWeight = f4ElevationSample.w;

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
	float fVegetationPatchStrength = globalLayout.fTerrainVegetationPatchBlendStrength;
	bool bHasVegetationPatchTriangle = false;
	PatchTriangle vegetationPatchTriangle;

	// Gate land coverage by per-fragment own-island elevation so submerged skirts (z <= 0) receive zero grass,
	// soil, and macro-breakup weight and shoreline coverage stays invariant across camera-cell crossings.
	// Sharpening stays decoupled so submerged rock/beach masks do not jump at sea level.
	float fLandWeight = smoothstep(0.0f, 1.0f, fOwnElevation);
	bool bNeedsMacroBreakup = fLandWeight > 0.0f && globalLayout.fTerrainMacroBreakupBlend > 0.0f;
	bool bNeedsSharpVegetation = fSharpness > 0.0f && (bHasRock || bHasBeach);
	float fVegetationHeight = 0.5f;
	if (bHasVegetation && (bNeedsMacroBreakup || bNeedsSharpVegetation))
	{
		if (fVegetationPatchStrength > 0.0f)
		{
			vegetationPatchTriangle = MakeLocalPatchTriangle(f2InIslandLocalPosition, globalLayout.fTerrainVegetationPatchScale, 102u, fPatchWeightThreshold);
			bHasVegetationPatchTriangle = true;
		}
		float fNoiseMacroLow = TextureGradPatched(noiseTextureSampler, globalLayout.fTerrainMacroBreakupScale * f2InIslandLocalPosition, globalLayout.fTerrainMacroBreakupScale * f2LocalGradX, globalLayout.fTerrainMacroBreakupScale * f2LocalGradY, false, vegetationPatchTriangle, fVegetationPatchStrength).x;
		float fNoiseMacroHigh = TextureGradPatched(noiseTextureSampler, globalLayout.fTerrainMacroBreakupScaleHigh * f2InIslandLocalPosition.yx, globalLayout.fTerrainMacroBreakupScaleHigh * f2LocalGradX.yx, globalLayout.fTerrainMacroBreakupScaleHigh * f2LocalGradY.yx, false, vegetationPatchTriangle, fVegetationPatchStrength).x;
		fVegetationHeight = 0.65f * fNoiseMacroLow + 0.35f * fNoiseMacroHigh;
	}

	float fRockPatchStrength = globalLayout.fTerrainRockPatchBlendStrength;
	PatchTriangle rockPatchTriangle;
	vec3 f3RockAlbedo;
	float fRockHeight = 0.5f;
	if (bHasRock)
	{
		if (fRockPatchStrength > 0.0f)
		{
			rockPatchTriangle = MakeLocalPatchTriangle(f2InIslandLocalPosition, globalLayout.fTerrainRockPatchScale, 100u, fPatchWeightThreshold);
		}
		f3RockAlbedo = TextureGradPatched(pTextures[nonuniformEXT(globalLayout.uiTerrainRockTextureIndex)], samplerRepeat, globalLayout.fTerrainRockSize * f2InIslandLocalPosition, globalLayout.fTerrainRockSize * f2LocalGradX, globalLayout.fTerrainRockSize * f2LocalGradY, rockPatchTriangle, fRockPatchStrength).xyz;
		fRockHeight = dot(f3RockAlbedo, kRec709);
	}

	float fBeachPatchStrength = globalLayout.fTerrainBeachPatchBlendStrength;
	PatchTriangle beachPatchTriangle;
	float fBeachHeight = 0.5f;
	if (bHasBeach)
	{
		if (fBeachPatchStrength > 0.0f)
		{
			beachPatchTriangle = MakeLocalPatchTriangle(f2InIslandLocalPosition, globalLayout.fTerrainBeachPatchScale, 101u, fPatchWeightThreshold);
		}
		vec3 f3BeachAlbedo = TextureGradPatched(pTextures[nonuniformEXT(globalLayout.uiTerrainBeachTextureIndex)], samplerRepeat, globalLayout.fTerrainBeachSandSize * f2InIslandLocalPosition, globalLayout.fTerrainBeachSandSize * f2LocalGradX, globalLayout.fTerrainBeachSandSize * f2LocalGradY, beachPatchTriangle, fBeachPatchStrength).xyz;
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
		if (globalLayout.fTerrainRockNormalsBlend > 0.0f)
		{
			vec3 f3RockNormalSum =
				DecodeTerrainNormal(TextureGradPatched(pTextures[nonuniformEXT(globalLayout.puiTerrainRockNormalTextureIndices[0])], samplerRepeat, globalLayout.fTerrainRockNormalsSizeOne * f2RockUvBase, globalLayout.fTerrainRockNormalsSizeOne * f2RockGradX, globalLayout.fTerrainRockNormalsSizeOne * f2RockGradY, rockPatchTriangle, fRockPatchStrength).rg) +
				DecodeTerrainNormal(TextureGradPatched(pTextures[nonuniformEXT(globalLayout.puiTerrainRockNormalTextureIndices[1])], samplerRepeat, globalLayout.fTerrainRockNormalsSizeTwo * f2RockUvBase, globalLayout.fTerrainRockNormalsSizeTwo * f2RockGradX, globalLayout.fTerrainRockNormalsSizeTwo * f2RockGradY, rockPatchTriangle, fRockPatchStrength).rg) +
				DecodeTerrainNormal(TextureGradPatched(pTextures[nonuniformEXT(globalLayout.puiTerrainRockNormalTextureIndices[2])], samplerRepeat, globalLayout.fTerrainRockNormalsSizeThree * f2RockUvBase, globalLayout.fTerrainRockNormalsSizeThree * f2RockGradX, globalLayout.fTerrainRockNormalsSizeThree * f2RockGradY, rockPatchTriangle, fRockPatchStrength).rg);
			vec3 f3RockNormal = normalize(f3RockNormalSum);
			float fRockNormalWeight = globalLayout.fTerrainRockNormalsBlend * fRockPercent;
			f3Normal = TiltNormal(f3Normal, vec3(f3RockNormal.xy * fRockNormalWeight, max(mix(1.0f, f3RockNormal.z, min(fRockNormalWeight, 1.0f)), kfEpsilon)));
		}

		if (globalLayout.fTerrainRockBlend > 0.0f)
		{
			vec3 f3RockModulation = vec3(1.0f) + 2.0f * (f3RockAlbedo - globalLayout.f3TerrainRockMeanColor) * clamp(globalLayout.fTerrainRockBlend * fRockPercent, 0.0f, 1.0f);
			f3Color *= f3RockModulation;
		}
	}

	if (bHasBeach && fBeachPercent > 0.001f)
	{
		if (globalLayout.fTerrainBeachNormalsBlend > 0.0f)
		{
			vec3 f3BeachNormalSum =
				2.0f * DecodeTerrainNormal(TextureGradPatched(pTextures[nonuniformEXT(globalLayout.puiTerrainBeachNormalTextureIndices[0])], samplerRepeat, globalLayout.fTerrainBeachNormalsSizeOne * f2InIslandLocalPosition, globalLayout.fTerrainBeachNormalsSizeOne * f2LocalGradX, globalLayout.fTerrainBeachNormalsSizeOne * f2LocalGradY, beachPatchTriangle, fBeachPatchStrength).rg) +
				0.5f * DecodeTerrainNormal(TextureGradPatched(pTextures[nonuniformEXT(globalLayout.puiTerrainBeachNormalTextureIndices[1])], samplerRepeat, globalLayout.fTerrainBeachNormalsSizeTwo * f2InIslandLocalPosition.yx, globalLayout.fTerrainBeachNormalsSizeTwo * f2LocalGradX.yx, globalLayout.fTerrainBeachNormalsSizeTwo * f2LocalGradY.yx, beachPatchTriangle, fBeachPatchStrength).rg) +
				1.0f * DecodeTerrainNormal(TextureGradPatched(pTextures[nonuniformEXT(globalLayout.puiTerrainBeachNormalTextureIndices[2])], samplerRepeat, globalLayout.fTerrainBeachNormalsSizeThree * f2InIslandLocalPosition.yx, globalLayout.fTerrainBeachNormalsSizeThree * f2LocalGradX.yx, globalLayout.fTerrainBeachNormalsSizeThree * f2LocalGradY.yx, beachPatchTriangle, fBeachPatchStrength).rg);
			vec3 f3BeachNormal = normalize(f3BeachNormalSum);
			float fBeachNormalWeight = globalLayout.fTerrainBeachNormalsBlend * fBeachPercent;
			f3Normal = TiltNormal(f3Normal, vec3(f3BeachNormal.xy * fBeachNormalWeight, max(mix(1.0f, f3BeachNormal.z, min(fBeachNormalWeight, 1.0f)), kfEpsilon)));
		}

		if (globalLayout.fTerrainBeachSandBlend > 0.0f)
		{
			float fBeachModulation = 1.0f + 2.0f * (fBeachHeight - globalLayout.fTerrainBeachMeanLuminance) * clamp(globalLayout.fTerrainBeachSandBlend * fBeachPercent, 0.0f, 1.0f);
			f3Color *= max(fBeachModulation, 0.0f);
		}
	}

	float fVegetationArea = fLandWeight * max(0.0f, 1.0f - fSnowPercent - fRockPercent - fBeachPercent);
	if (fVegetationArea > 0.001f)
	{
		// Mean of [BC4]Noise.png so macro breakup and grass/soil micro-detail modulate around 1.0 without darkening baked color.
		const float kfNoiseMean = 0.29446f;
		if (globalLayout.fTerrainMacroBreakupBlend > 0.0f)
		{
			float fMacroModulation = 1.0f + 2.0f * (fVegetationHeight - kfNoiseMean) * globalLayout.fTerrainMacroBreakupBlend * fVegetationArea;
			f3Color *= fMacroModulation;
		}

		float fGrassWeight = fVegetationArea * fGrassFraction;
		float fSoilWeight = fVegetationArea * (1.0f - fGrassFraction);
		bool bNeedsGrassDetail = fGrassWeight > 0.001f && (globalLayout.fTerrainGrassDetailBlend > 0.0f || globalLayout.fTerrainGrassNormalBlend > 0.0f);
		bool bNeedsSoilDetail = fSoilWeight > 0.001f && (globalLayout.fTerrainSoilDetailBlend > 0.0f || globalLayout.fTerrainSoilNormalBlend > 0.0f);
		if (!bHasVegetationPatchTriangle && fVegetationPatchStrength > 0.0f && (bNeedsGrassDetail || bNeedsSoilDetail))
		{
			vegetationPatchTriangle = MakeLocalPatchTriangle(f2InIslandLocalPosition, globalLayout.fTerrainVegetationPatchScale, 102u, fPatchWeightThreshold);
			bHasVegetationPatchTriangle = true;
		}

		if (fGrassWeight > 0.001f)
		{
			if (globalLayout.fTerrainGrassDetailBlend > 0.0f)
			{
				float fGrassNoise = TextureGradPatched(noiseTextureSampler, globalLayout.fTerrainGrassDetailScale * f2InIslandLocalPosition, globalLayout.fTerrainGrassDetailScale * f2LocalGradX, globalLayout.fTerrainGrassDetailScale * f2LocalGradY, false, vegetationPatchTriangle, fVegetationPatchStrength).x;
				float fGrassModulation = 1.0f + 2.0f * (fGrassNoise - kfNoiseMean) * globalLayout.fTerrainGrassDetailBlend * fGrassWeight;
				f3Color *= fGrassModulation;
			}
			if (globalLayout.fTerrainGrassNormalBlend > 0.0f)
			{
				vec3 f3GrassDetailNormal = DecodeTerrainNormal(TextureGradPatched(sandNormalsSampler0, globalLayout.fTerrainGrassDetailScale * f2InIslandLocalPosition, globalLayout.fTerrainGrassDetailScale * f2LocalGradX, globalLayout.fTerrainGrassDetailScale * f2LocalGradY, false, vegetationPatchTriangle, fVegetationPatchStrength).rg);
				float fGrassNormalWeight = globalLayout.fTerrainGrassNormalBlend * fGrassWeight;
				f3Normal = TiltNormal(f3Normal, vec3(f3GrassDetailNormal.xy * fGrassNormalWeight, max(mix(1.0f, f3GrassDetailNormal.z, min(fGrassNormalWeight, 1.0f)), kfEpsilon)));
			}
		}

		if (fSoilWeight > 0.001f)
		{
			if (globalLayout.fTerrainSoilDetailBlend > 0.0f)
			{
				float fSoilNoise = TextureGradPatched(noiseTextureSampler, globalLayout.fTerrainSoilDetailScale * f2InIslandLocalPosition.yx, globalLayout.fTerrainSoilDetailScale * f2LocalGradX.yx, globalLayout.fTerrainSoilDetailScale * f2LocalGradY.yx, false, vegetationPatchTriangle, fVegetationPatchStrength).x;
				float fSoilModulation = 1.0f + 2.0f * (fSoilNoise - kfNoiseMean) * globalLayout.fTerrainSoilDetailBlend * fSoilWeight;
				f3Color *= fSoilModulation;
			}
			if (globalLayout.fTerrainSoilNormalBlend > 0.0f)
			{
				vec3 f3SoilDetailNormal = DecodeTerrainNormal(TextureGradPatched(rockNormalsSampler2, globalLayout.fTerrainSoilDetailScale * f2InIslandLocalPosition.yx, globalLayout.fTerrainSoilDetailScale * f2LocalGradX.yx, globalLayout.fTerrainSoilDetailScale * f2LocalGradY.yx, false, vegetationPatchTriangle, fVegetationPatchStrength).rg).yxz;
				float fSoilNormalWeight = globalLayout.fTerrainSoilNormalBlend * fSoilWeight;
				f3Normal = TiltNormal(f3Normal, vec3(f3SoilDetailNormal.xy * fSoilNormalWeight, max(mix(1.0f, f3SoilDetailNormal.z, min(fSoilNormalWeight, 1.0f)), kfEpsilon)));
			}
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
	if (fBeachPercent > 0.001f && globalLayout.iWaterBeachEnabled != 0 && globalLayout.fWaterFoamTextureStrength > 0.0f)
	{
		float fSwashAlpha = BeachSwashFoamAlpha(globalLayout, fShoreSdf, f3InPosition.xy) * fCropWeight * fBeachPercent;
		if (fSwashAlpha > 0.0f)
		{
			float fDirectionalLighting = max(1.0f - globalLayout.fWaterDirectional, dot(f3Normal, globalLayout.f4SunMoonNormal.xyz));
			vec3 f3FoamLightingColor = mix(kf3BeachSwashFoamAlbedo, kf3BeachSwashFoamAlbedo * fDirectionalLighting, 0.75f);
			float fEffectiveShadow = (fShadowSun * globalLayout.fWaterSunWeight + fShadowMoon * globalLayout.fWaterMoonWeight) * globalLayout.fWaterShadowWeightSumInverse;
			float fAmbientShadowApplied = mix(1.0f, fEffectiveShadow, globalLayout.fShadowAffectAmbient);
			vec3 f3SwashColor = fEffectiveShadow * globalLayout.f4WaterSunOrMoon.xyz * f3FoamLightingColor + fAmbientShadowApplied * globalLayout.f4AmbientColor.xyz * f3FoamLightingColor;
			f4OutColor.xyz = mix(f4OutColor.xyz, f3SwashColor, fSwashAlpha);
		}
	}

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
