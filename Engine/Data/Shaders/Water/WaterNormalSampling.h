struct WaterNormalSamplingResult
{
	vec3 f3SampledNormal;
};

// Each normal band's octave One patch triangle at f2InitialPosition, built only for a drawn band with a positive patch
// blend strength; every SampleWaterNormals call of one fragment that sets bPatchBlend reads the same three.
void MakeWaterNormalPatchTriangles(vec2 f2InitialPosition, out PatchTriangle pPatchTriangles[3])
{
	// Undisplaced, unrotated camera-cell position, so each lattice stays still under band rotation and scroll.
	vec2 f2LatticePosition = f2InitialPosition + vec2(globalLayout.water.fWaterOriginX, globalLayout.water.fWaterOriginY);
	if (mainLayout.fWaterNormalWeightOne > 0.0f && globalLayout.water.fWaterNormalPatchBlendOne > 0.0f)
	{
		pPatchTriangles[0] = MakePatchTriangle(globalLayout, globalLayout.water.pWaterNormalPatchLattices[0], f2LatticePosition);
	}
	if (mainLayout.fWaterNormalWeightTwo > 0.0f && globalLayout.water.fWaterNormalPatchBlendTwo > 0.0f)
	{
		pPatchTriangles[1] = MakePatchTriangle(globalLayout, globalLayout.water.pWaterNormalPatchLattices[1], f2LatticePosition);
	}
	if (mainLayout.fWaterNormalWeightThree > 0.0f && globalLayout.water.fWaterNormalPatchBlendThree > 0.0f)
	{
		pPatchTriangles[2] = MakePatchTriangle(globalLayout, globalLayout.water.pWaterNormalPatchLattices[2], f2LatticePosition);
	}
}

// bPatchBlend false passes strength 0 to every octave One read, so none reads its patch triangle.
WaterNormalSamplingResult SampleWaterNormals(vec2 f2InitialPosition, vec2 f2LocalDx, vec2 f2LocalDy, PatchTriangle pPatchTriangles[3], bool bPatchBlend)
{
	WaterNormalSamplingResult result;
	float fPatchBlendOne = bPatchBlend ? globalLayout.water.fWaterNormalPatchBlendOne : 0.0f;
	float fPatchBlendTwo = bPatchBlend ? globalLayout.water.fWaterNormalPatchBlendTwo : 0.0f;
	float fPatchBlendThree = bPatchBlend ? globalLayout.water.fWaterNormalPatchBlendThree : 0.0f;

	// Per-sample weights resolved CPU-side by camera framing (LightingUniforms.cpp), then weighted-sum-then-normalize.
	// normalize() is scale-invariant so absolute weight magnitudes don't matter; only ratios do. Weight 0 disables a
	// band entirely — the weight is a uniform (warp-coherent branch), so the band skips all of its octave reads.
	float fWeightOne = mainLayout.fWaterNormalWeightOne;
	float fWeightTwo = mainLayout.fWaterNormalWeightTwo;
	float fWeightThree = mainLayout.fWaterNormalWeightThree;

	// m2UvRot=R(-theta) maps world UV to texture UV, making the pattern appear rotated CCW by theta; inverse
	// m2NormalRot=R(+theta) returns sampled tangent normal XY to world space. Each published phase is already in rotated
	// texture UV (WaterUniforms.cpp), and rotating it again breaks orientation and the integral fract-wrap shift for
	// arbitrary angles; apply m2UvRot only to camera-relative positions and derivatives. Only each band's octave One, its
	// largest tile, is patch blended: octaves Two and Three pass strength 0 and keep their plain read.
	#define SAMPLE_NORMAL_PRECISE(sampler, octaveIndex, m2UvRot, patchTriangle, patchBlend) \
	{ \
		float fScale = globalLayout.water.pfWaterNormalScales[octaveIndex]; \
		vec2 f2UV = fScale * (m2UvRot * f2InitialPosition) + globalLayout.water.pf2WaterNormalPhases[octaveIndex]; \
		vec2 f2Dx = fScale * (m2UvRot * f2LocalDx); \
		vec2 f2Dy = fScale * (m2UvRot * f2LocalDy); \
		f3Accum += WaterNormalGradPatched(sampler, f2UV, f2Dx, f2Dy, patchTriangle, patchBlend); \
	}

	vec3 f3SampledNormalOne = vec3(0.0f);
	if (fWeightOne > 0.0f)
	{
		mat2 m2UvRotOne = mat2(globalLayout.water.f4WaterNormalRotationOne);
		mat2 m2NormalRotOne = mat2(globalLayout.water.f4WaterNormalRotationOne.xzyw);
		vec3 f3Accum = vec3(0.0f);
		SAMPLE_NORMAL_PRECISE(waterNormalOneSampler, 0, m2UvRotOne, pPatchTriangles[0], fPatchBlendOne)
		SAMPLE_NORMAL_PRECISE(waterNormalOneSampler, 1, m2UvRotOne, pPatchTriangles[0], 0.0f)
		SAMPLE_NORMAL_PRECISE(waterNormalOneSampler, 2, m2UvRotOne, pPatchTriangles[0], 0.0f)
		f3SampledNormalOne = f3Accum;
		f3SampledNormalOne.xy = m2NormalRotOne * f3SampledNormalOne.xy;
	}

	vec3 f3SampledNormalTwo = vec3(0.0f);
	if (fWeightTwo > 0.0f)
	{
		mat2 m2UvRotTwo = mat2(globalLayout.water.f4WaterNormalRotationTwo);
		mat2 m2NormalRotTwo = mat2(globalLayout.water.f4WaterNormalRotationTwo.xzyw);
		vec3 f3Accum = vec3(0.0f);
		SAMPLE_NORMAL_PRECISE(waterNormalTwoSampler, 3, m2UvRotTwo, pPatchTriangles[1], fPatchBlendTwo)
		SAMPLE_NORMAL_PRECISE(waterNormalTwoSampler, 4, m2UvRotTwo, pPatchTriangles[1], 0.0f)
		SAMPLE_NORMAL_PRECISE(waterNormalTwoSampler, 5, m2UvRotTwo, pPatchTriangles[1], 0.0f)
		f3SampledNormalTwo = f3Accum;
		f3SampledNormalTwo.xy = m2NormalRotTwo * f3SampledNormalTwo.xy;
	}

	vec3 f3SampledNormalThree = vec3(0.0f);
	if (fWeightThree > 0.0f)
	{
		mat2 m2UvRotThree = mat2(globalLayout.water.f4WaterNormalRotationThree);
		mat2 m2NormalRotThree = mat2(globalLayout.water.f4WaterNormalRotationThree.xzyw);
		vec3 f3Accum = vec3(0.0f);
		SAMPLE_NORMAL_PRECISE(waterNormalThreeSampler, 6, m2UvRotThree, pPatchTriangles[2], fPatchBlendThree)
		SAMPLE_NORMAL_PRECISE(waterNormalThreeSampler, 7, m2UvRotThree, pPatchTriangles[2], 0.0f)
		SAMPLE_NORMAL_PRECISE(waterNormalThreeSampler, 8, m2UvRotThree, pPatchTriangles[2], 0.0f)
		f3SampledNormalThree = f3Accum;
		f3SampledNormalThree.xy = m2NormalRotThree * f3SampledNormalThree.xy;
	}

	#undef SAMPLE_NORMAL_PRECISE

	// Guard against NaN: if all three weight sliders resolve to 0 the sum is the zero vector and normalize() returns NaN.
	vec3 f3WeightedSum = fWeightOne * f3SampledNormalOne + fWeightTwo * f3SampledNormalTwo + fWeightThree * f3SampledNormalThree;
	result.f3SampledNormal = f3WeightedSum / max(length(f3WeightedSum), kfEpsilon);
	return result;
}
