struct FoamMaterialResult
{
	float fShade;
	vec3 f3Color;
};

FoamMaterialResult EvaluateFoamMaterial(vec2 f2LocalPosition, vec2 f2InitialDx, vec2 f2InitialDy, vec2 f2WorldInitialPosition, float fCoverage)
{
	vec2 f2FoamTextureUv = globalLayout.water.fWaterFoamTextureInverseTileSize * f2LocalPosition + globalLayout.water.f2WaterFoamReducedTextureOrigin;
	vec2 f2FoamDx = globalLayout.water.fWaterFoamTextureInverseTileSize * f2InitialDx;
	vec2 f2FoamDy = globalLayout.water.fWaterFoamTextureInverseTileSize * f2InitialDy;
	vec2 f2FoamBreakupUv = globalLayout.water.fWaterFoamBreakupInverseTileSize * f2LocalPosition + globalLayout.water.f2WaterFoamBreakupReducedTextureOrigin;
	vec2 f2BreakupDx = globalLayout.water.fWaterFoamBreakupInverseTileSize * f2InitialDx;
	vec2 f2BreakupDy = globalLayout.water.fWaterFoamBreakupInverseTileSize * f2InitialDy;
	vec4 f4FoamSample = TextureGradPatched(globalLayout, pFoamColorTextureSamplers[globalLayout.water.uiWaterFoamTextureIndex], f2FoamTextureUv, f2FoamDx, f2FoamDy, false, globalLayout.water.waterFoamTexturePatchLattice, f2WorldInitialPosition, globalLayout.water.fWaterFoamTexturePatchBlend);
	float fFoamMask = 1.0f;
	float fBreakupAmount = globalLayout.water.fWaterFoamBreakupAmount;
	if (fBreakupAmount != 0.0f)
	{
		float fFoamBreakupOpacity = TextureGradPatched(globalLayout, pFoamBreakupTextureSamplers[globalLayout.water.uiWaterFoamBreakupTextureIndex], f2FoamBreakupUv, f2BreakupDx, f2BreakupDy, false, globalLayout.water.waterFoamBreakupPatchLattice, f2WorldInitialPosition, globalLayout.water.fWaterFoamBreakupPatchBlend).x;
		fFoamMask = mix(1.0f, fFoamBreakupOpacity, fBreakupAmount);
	}
	float fFoamPattern = min(f4FoamSample.a * fFoamMask, 1.0f);
	float fShapedCoverage = pow(fCoverage, globalLayout.water.fWaterFoamErosionCurve);
	float fUvFootprint = max(length(f2FoamDx), length(f2FoamDy));
	float fEdgeSoftness = globalLayout.water.fWaterFoamEdgeSoftness;
	float fEdgeWidth = min(fEdgeSoftness + fUvFootprint * globalLayout.water.fWaterFoamDistanceSoften, 0.5f);
	float fLowerEdge = 1.0f - fShapedCoverage;
	float fUpperEdge = fLowerEdge + 2.0f * min(fEdgeWidth, max(0.5f * fShapedCoverage, fEdgeSoftness));
	float fErodedMask = smoothstep(fLowerEdge, fUpperEdge, fFoamPattern);
	float fShade = clamp(fErodedMask * globalLayout.water.fWaterFoamTextureStrength, 0.0f, 1.0f);
	vec3 f3Color = fShade > 0.0f ? pow(f4FoamSample.rgb, vec3(2.2)) : vec3(0.0f);
	return FoamMaterialResult(fShade, f3Color);
}

// Bounded retained coverage is the one foam source.
FoamMaterialResult EvaluateWaterFoamPresentation(vec2 f2LocalPosition, vec2 f2InitialDx, vec2 f2InitialDy, vec2 f2WorldInitialPosition)
{
	if (globalLayout.water.fWaterFoamTextureStrength > 0.0f && globalLayout.water.iWaterFoamEnabled != 0)
	{
		vec2 f2FoamUv = vec2(f2WorldInitialPosition.x - globalLayout.water.f4WaterFoamArea.x, globalLayout.water.f4WaterFoamArea.y - f2WorldInitialPosition.y) * globalLayout.water.f2WaterFoamAreaInverseSize;
		float fCoverage = textureGrad(foamTextureSampler, f2FoamUv, vec2(f2InitialDx.x, -f2InitialDx.y) * globalLayout.water.f2WaterFoamAreaInverseSize, vec2(f2InitialDy.x, -f2InitialDy.y) * globalLayout.water.f2WaterFoamAreaInverseSize).x;
		if (fCoverage > 0.0f)
		{
			return EvaluateFoamMaterial(f2LocalPosition, f2InitialDx, f2InitialDy, f2WorldInitialPosition, fCoverage);
		}
	}
	return FoamMaterialResult(0.0f, vec3(0.0f));
}
