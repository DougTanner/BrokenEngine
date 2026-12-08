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
	vec2 f2FoamTextureUv = globalLayout.water.fWaterFoamLowTextureInverseTileSize * f2LocalPosition + globalLayout.water.f2WaterFoamLowReducedTextureOrigin;
	vec2 f2FoamDx = globalLayout.water.fWaterFoamLowTextureInverseTileSize * f2InitialDx;
	vec2 f2FoamDy = globalLayout.water.fWaterFoamLowTextureInverseTileSize * f2InitialDy;
	vec2 f2FoamBreakupUv = globalLayout.water.fWaterFoamLowBreakupInverseTileSize * f2LocalPosition + globalLayout.water.f2WaterFoamLowBreakupReducedTextureOrigin;
	vec2 f2BreakupDx = globalLayout.water.fWaterFoamLowBreakupInverseTileSize * f2InitialDx;
	vec2 f2BreakupDy = globalLayout.water.fWaterFoamLowBreakupInverseTileSize * f2InitialDy;
	return EvaluateFoamMaterial(f2FoamTextureUv, f2FoamDx, f2FoamDy, globalLayout.water.uiWaterFoamLowTextureIndex, globalLayout.water.waterFoamLowTexturePatchLattice, globalLayout.water.fWaterFoamLowTexturePatchBlend, globalLayout.water.fWaterFoamLowTextureStrength, f2FoamBreakupUv, f2BreakupDx, f2BreakupDy, globalLayout.water.uiWaterFoamLowBreakupTextureIndex, globalLayout.water.waterFoamLowBreakupPatchLattice, globalLayout.water.fWaterFoamLowBreakupPatchBlend, globalLayout.water.fWaterFoamLowBreakupAmount, globalLayout.water.fWaterFoamLowEdgeSoftness, globalLayout.water.fWaterFoamLowErosionCurve, globalLayout.water.fWaterFoamLowDistanceSoften, f2WorldInitialPosition, fCoverage);
}

FoamMaterialResult EvaluateHighFoamMaterial(vec2 f2LocalPosition, vec2 f2InitialDx, vec2 f2InitialDy, vec2 f2WorldInitialPosition, float fCoverage)
{
	vec2 f2FoamTextureUv = vec2(dot(globalLayout.water.f2WaterFoamHighTextureUvRowU, f2LocalPosition), dot(globalLayout.water.f2WaterFoamHighTextureUvRowV, f2LocalPosition)) + globalLayout.water.f2WaterFoamHighReducedTextureOrigin;
	vec2 f2FoamDx = vec2(dot(globalLayout.water.f2WaterFoamHighTextureUvRowU, f2InitialDx), dot(globalLayout.water.f2WaterFoamHighTextureUvRowV, f2InitialDx));
	vec2 f2FoamDy = vec2(dot(globalLayout.water.f2WaterFoamHighTextureUvRowU, f2InitialDy), dot(globalLayout.water.f2WaterFoamHighTextureUvRowV, f2InitialDy));
	vec2 f2FoamBreakupUv = vec2(dot(globalLayout.water.f2WaterFoamHighBreakupUvRowU, f2LocalPosition), dot(globalLayout.water.f2WaterFoamHighBreakupUvRowV, f2LocalPosition)) + globalLayout.water.f2WaterFoamHighBreakupReducedTextureOrigin;
	vec2 f2BreakupDx = vec2(dot(globalLayout.water.f2WaterFoamHighBreakupUvRowU, f2InitialDx), dot(globalLayout.water.f2WaterFoamHighBreakupUvRowV, f2InitialDx));
	vec2 f2BreakupDy = vec2(dot(globalLayout.water.f2WaterFoamHighBreakupUvRowU, f2InitialDy), dot(globalLayout.water.f2WaterFoamHighBreakupUvRowV, f2InitialDy));
	return EvaluateFoamMaterial(f2FoamTextureUv, f2FoamDx, f2FoamDy, globalLayout.water.uiWaterFoamHighTextureIndex, globalLayout.water.waterFoamHighTexturePatchLattice, globalLayout.water.fWaterFoamHighTexturePatchBlend, globalLayout.water.fWaterFoamHighTextureStrength, f2FoamBreakupUv, f2BreakupDx, f2BreakupDy, globalLayout.water.uiWaterFoamHighBreakupTextureIndex, globalLayout.water.waterFoamHighBreakupPatchLattice, globalLayout.water.fWaterFoamHighBreakupPatchBlend, globalLayout.water.fWaterFoamHighBreakupAmount, globalLayout.water.fWaterFoamHighEdgeSoftness, globalLayout.water.fWaterFoamHighErosionCurve, globalLayout.water.fWaterFoamHighDistanceSoften, f2WorldInitialPosition, fCoverage);
}

// Bounded retained coverage is the one foam source.
FoamMaterialResult EvaluateWaterFoamPresentation(vec2 f2LocalPosition, vec2 f2InitialDx, vec2 f2InitialDy, vec2 f2WorldInitialPosition)
{
	vec3 f3FoamColor = vec3(0.0f);
	float fFoamShade = 0.0f;
	if (globalLayout.water.fWaterFoamTextureStrength > 0.0f && globalLayout.water.iWaterFoamEnabled != 0)
	{
		vec2 f2FoamUv = vec2(f2WorldInitialPosition.x - globalLayout.water.f4WaterFoamArea.x, globalLayout.water.f4WaterFoamArea.y - f2WorldInitialPosition.y) * globalLayout.water.f2WaterFoamAreaInverseSize;
		float fCoverage = textureGrad(foamTextureSampler, f2FoamUv, vec2(f2InitialDx.x, -f2InitialDx.y) * globalLayout.water.f2WaterFoamAreaInverseSize, vec2(f2InitialDy.x, -f2InitialDy.y) * globalLayout.water.f2WaterFoamAreaInverseSize).x;
		if (fCoverage > 0.0f)
		{
			float fAltitudeBlend = globalLayout.water.fWaterFoamAltitudeBlend;
			if (fAltitudeBlend <= 0.0f)
			{
				FoamMaterialResult lowFoam = EvaluateLowFoamMaterial(f2LocalPosition, f2InitialDx, f2InitialDy, f2WorldInitialPosition, fCoverage);
				fFoamShade = lowFoam.fShade;
				if (fFoamShade > 0.0f)
				{
					f3FoamColor = lowFoam.f3Color;
				}
			}
			else if (fAltitudeBlend >= 1.0f)
			{
				FoamMaterialResult highFoam = EvaluateHighFoamMaterial(f2LocalPosition, f2InitialDx, f2InitialDy, f2WorldInitialPosition, fCoverage);
				fFoamShade = highFoam.fShade;
				if (fFoamShade > 0.0f)
				{
					f3FoamColor = highFoam.f3Color;
				}
			}
			else
			{
				FoamMaterialResult lowFoam = EvaluateLowFoamMaterial(f2LocalPosition, f2InitialDx, f2InitialDy, f2WorldInitialPosition, fCoverage);
				FoamMaterialResult highFoam = EvaluateHighFoamMaterial(f2LocalPosition, f2InitialDx, f2InitialDy, f2WorldInitialPosition, fCoverage);
				float fLowWeight = (1.0f - fAltitudeBlend) * lowFoam.fShade;
				float fHighWeight = fAltitudeBlend * highFoam.fShade;
				fFoamShade = fLowWeight + fHighWeight;
				if (fFoamShade > 0.0f)
				{
					f3FoamColor = (lowFoam.f3Color * fLowWeight + highFoam.f3Color * fHighWeight) / fFoamShade;
				}
			}
		}
	}
	return FoamMaterialResult(fFoamShade, f3FoamColor);
}
