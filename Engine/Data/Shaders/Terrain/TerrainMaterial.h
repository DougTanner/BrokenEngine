// Tilts f3Normal toward a detail normal at fWeight, its Z kept positive.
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

// Height-lerp mask sharpening across rock/beach/vegetation borders while preserving snow priority.
// Mask excess above 0.001 makes each candidate enter continuously at its sampling cutoff and guarantees
// a strictly positive denominator whenever bHasRock || bHasBeach.
void SharpenTerrainMasks(float fSharpness, bool bHasRock, bool bHasBeach, float fNonSnow, float fRockMaskRaw, float fBeachMaskRaw, float fVegetationMaskRaw, float fRockHeight, float fBeachHeight, float fVegetationHeight, out float fRockPercent, out float fBeachPercent)
{
	fRockPercent = fRockMaskRaw;
	fBeachPercent = fBeachMaskRaw;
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
}

void ApplyTerrainRockDetail(float fRockPercent, vec3 f3RockAlbedo, vec2 f2RockUvBase, vec2 f2RockGradX, vec2 f2RockGradY, PatchTriangle rockPatchTriangle, bool bRockPatchEnabled, inout vec3 f3Color, inout vec3 f3Normal)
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

void ApplyTerrainBeachDetail(float fBeachPercent, float fBeachHeight, vec2 f2LocalGradX, vec2 f2LocalGradY, PatchTriangle beachPatchTriangle, bool bBeachPatchEnabled, inout vec3 f3Color, inout vec3 f3Normal)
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

void ApplyTerrainVegetationDetail(float fLandWeight, float fSnowPercent, float fRockPercent, float fBeachPercent, float fGrassFraction, float fNormalZ, bool bHasVegetationHeight, float fVegetationHeight, PatchTriangle macroBreakupPatchTriangle, bool bMacroBreakupPatchEnabled, bool bGrassPatchEnabled, bool bSoilPatchEnabled, vec2 f2LocalGradX, vec2 f2LocalGradY, inout vec3 f3Color, inout vec3 f3Normal)
{
	float fVegetationArea = fLandWeight * max(0.0f, 1.0f - fSnowPercent - fRockPercent - fBeachPercent);
	if (fVegetationArea > 0.001f)
	{
		if (globalLayout.fTerrainMacroBreakupBlend > 0.0f)
		{
			// Subtracting the bound texture's own mean keeps macro breakup modulating around 1.0. Four bilinear reads at
			// these UVs weight every texel equally when each side of the mip is 1, 2, or 4 texels.
			float fLastMip = float(textureQueryLevels(sampler2D(pTextures[nonuniformEXT(globalLayout.uiTerrainNoiseTextureIndex)], samplerRepeat)) - 1);
			float fNoiseMean = 0.25f * (
				textureLod(sampler2D(pTextures[nonuniformEXT(globalLayout.uiTerrainNoiseTextureIndex)], samplerRepeat), vec2(0.25f, 0.25f), fLastMip).x +
				textureLod(sampler2D(pTextures[nonuniformEXT(globalLayout.uiTerrainNoiseTextureIndex)], samplerRepeat), vec2(0.75f, 0.25f), fLastMip).x +
				textureLod(sampler2D(pTextures[nonuniformEXT(globalLayout.uiTerrainNoiseTextureIndex)], samplerRepeat), vec2(0.25f, 0.75f), fLastMip).x +
				textureLod(sampler2D(pTextures[nonuniformEXT(globalLayout.uiTerrainNoiseTextureIndex)], samplerRepeat), vec2(0.75f, 0.75f), fLastMip).x);
			float fMacroModulation = 1.0f + 2.0f * (fVegetationHeight - fNoiseMean) * globalLayout.fTerrainMacroBreakupBlend * fVegetationArea;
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
}
