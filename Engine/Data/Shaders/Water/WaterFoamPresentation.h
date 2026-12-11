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
	vec4 f4FoamSample = TextureGradPatched(globalLayout, foamColorSampler, f2FoamTextureUv, f2FoamDx, f2FoamDy, false, globalLayout.water.waterFoamTexturePatchLattice, f2WorldInitialPosition, globalLayout.water.fWaterFoamTexturePatchBlend);
	float fFoamMask = 1.0f;
	float fBreakupAmount = globalLayout.water.fWaterFoamBreakupAmount;
	if (fBreakupAmount != 0.0f)
	{
		float fFoamBreakupOpacity = TextureGradPatched(globalLayout, foamBreakupSampler, f2FoamBreakupUv, f2BreakupDx, f2BreakupDy, false, globalLayout.water.waterFoamBreakupPatchLattice, f2WorldInitialPosition, globalLayout.water.fWaterFoamBreakupPatchBlend).x;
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

// Bounded retained coverage is the one foam source. f2LocalPosition, the undisplaced position relative to
// fWaterOriginX/Y, selects the kept tile holding it, and no foam shows outside the kept rectangle. Coverage fades across
// the kept rectangle's outer tile ring, which lies beyond the visible area unless storage clamps the rectangle.
FoamMaterialResult EvaluateWaterFoamPresentation(vec2 f2LocalPosition, vec2 f2InitialDx, vec2 f2InitialDy, vec2 f2WorldInitialPosition)
{
	if (globalLayout.water.fWaterFoamTextureStrength > 0.0f && globalLayout.water.iWaterFoamEnabled != 0)
	{
		vec2 f2Tiles = (f2LocalPosition - globalLayout.water.f2WaterFoamReferenceOrigin) * globalLayout.water.fWaterFoamTileInverseSize;
		ivec2 i2Tile = ivec2(floor(f2Tiles));
		ivec2 i2Kept = ivec2(globalLayout.water.puiWaterFoamKeptTiles[0], globalLayout.water.puiWaterFoamKeptTiles[1]);
		float fCoverage = 0.0f;
		if (all(greaterThanEqual(i2Tile, ivec2(0))) && all(lessThan(i2Tile, i2Kept)))
		{
			ivec2 i2Pool = ivec2(globalLayout.water.puiWaterFoamPool[0], globalLayout.water.puiWaterFoamPool[1]);
			ivec2 i2Slot = (ivec2(globalLayout.water.puiWaterFoamReferenceSlot[0], globalLayout.water.puiWaterFoamReferenceSlot[1]) + i2Tile) % i2Pool;
			vec2 f2LayerUv = globalLayout.water.fWaterFoamLayerBorderUv + (f2Tiles - vec2(i2Tile)) * globalLayout.water.fWaterFoamLayerInteriorUv;
			vec3 f3FoamUv = vec3(f2LayerUv, float(i2Slot.x + i2Pool.x * i2Slot.y));
			float fUvPerMeter = globalLayout.water.fWaterFoamLayerUvPerMeter;
			vec2 f2FoamDx = f2InitialDx * fUvPerMeter;
			vec2 f2FoamDy = f2InitialDy * fUvPerMeter;
			// A footprint wider than the border would select mips whose border no longer covers one texel, so bilinear
			// reads near a tile edge would clamp at the layer edge instead of reaching the simulated border.
			float fBorderUv = globalLayout.water.fWaterFoamLayerBorderUv;
			float fGradientScale = fBorderUv / max(max(length(f2FoamDx), length(f2FoamDy)), fBorderUv);
			vec2 f2EdgeTiles = min(f2Tiles, vec2(i2Kept) - f2Tiles);
			float fEdgeWeight = clamp(min(f2EdgeTiles.x, f2EdgeTiles.y), 0.0f, 1.0f);
			fCoverage = textureGrad(foamTextureSampler, f3FoamUv, f2FoamDx * fGradientScale, f2FoamDy * fGradientScale).x * fEdgeWeight * globalLayout.water.fWaterFoamPresentationWeight;
		}
		if (fCoverage > 0.0f)
		{
			return EvaluateFoamMaterial(f2LocalPosition, f2InitialDx, f2InitialDy, f2WorldInitialPosition, fCoverage);
		}
	}
	return FoamMaterialResult(0.0f, vec3(0.0f));
}
