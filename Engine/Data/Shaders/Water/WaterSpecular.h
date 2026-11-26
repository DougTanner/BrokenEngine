// Reoriented normal mapping tilts a Z-up detail normal into the base normal's tangent frame.
vec3 TiltNormal(vec3 f3BaseNormal, vec3 f3DetailNormal)
{
	vec3 f3T = f3BaseNormal + vec3(0.0f, 0.0f, 1.0f);
	vec3 f3U = vec3(-f3DetailNormal.xy, f3DetailNormal.z);
	return normalize(f3T * dot(f3T, f3U) - f3U * f3T.z);
}

// Blend flat-space texture and medium FFT detail normals before tilting onto the low-wave normal.
vec3 BlendWaterDetailNormal(vec3 f3TextureNormal, vec3 f3FftNormal, float fMediumNormalBlend)
{
	if (fMediumNormalBlend >= 1.0f)
	{
		return f3FftNormal;
	}
	vec3 f3SafeTextureNormal = dot(f3TextureNormal, f3TextureNormal) > 0.0f ? f3TextureNormal : vec3(0.0f, 0.0f, 1.0f);
	if (fMediumNormalBlend <= 0.0f)
	{
		return f3SafeTextureNormal;
	}
	vec3 f3Blended = mix(f3SafeTextureNormal, f3FftNormal, fMediumNormalBlend);
	float fLength = length(f3Blended);
	return fLength > kfEpsilon ? f3Blended / fLength : vec3(0.0f, 0.0f, 1.0f);
}

struct WaterSpecularResult
{
	vec3 f3SkyboxColor;
	vec3 f3SkyboxColorSun;
	float fReflectionTerrainMultiplier;
	float fReflection;
};

float ComputeWaterSkyboxSpecularFactor(vec3 f3ToEyeNormal, vec3 f3SkyboxWaveNormal, vec3 f3BiasedSunNormal)
{
	vec3 f3LightReflectionNormal = reflect(f3BiasedSunNormal, reflect(f3ToEyeNormal, f3SkyboxWaveNormal));
	return dot(vec3(-1.0f, 1.0f, -1.0f) * f3ToEyeNormal, f3LightReflectionNormal);
}

WaterSpecularResult ComposeWaterSpecular(WaterNormalSamplingResult normalResult, vec3 f3ToEyeNormal, vec3 f3LowWaveNormal, vec3 f3FftNormal, float fMediumNormalBlend, vec3 f3SunOrMoon, float fTerrainElevation, vec2 f2InitialPosition, vec2 f2InitialDx, vec2 f2InitialDy, vec3 f3LowWaveNormalDx, vec3 f3LowWaveNormalDy, vec3 f3FftNormalDx, vec3 f3FftNormalDy, PatchTriangle pWaterNormalPatchTriangles[3])
{
	WaterSpecularResult result = WaterSpecularResult(vec3(0.0f), vec3(0.0f), 0.0f, 0.0f);

	vec3 f3ToEyeNormalOne = normalize(mix(f3ToEyeNormal, vec3(0.0f, 0.0f, 1.0f), globalLayout.fLightingWaterSkyboxOneNormalSoften));
	vec3 f3ToEyeNormalTwo = normalize(mix(f3ToEyeNormal, vec3(0.0f, 0.0f, 1.0f), globalLayout.fLightingWaterSkyboxTwoNormalSoften));
	vec3 f3ToEyeNormalThree = normalize(mix(f3ToEyeNormal, vec3(0.0f, 0.0f, 1.0f), globalLayout.fLightingWaterSkyboxThreeNormalSoften));

	// Skybox. The Ryfjallet prefiltered cubemap bound here (kPrefilteredWaterCrc) is oriented to
	// match engine Z-up, so the reflection vector is sampled directly with no Y-up swizzle.
	float fSkyboxNormalBlendWave = mainLayout.fLightingWaterSkyboxNormalBlendWave;
	vec3 f3SkyboxWaveNormal = normalize((1.0f - fSkyboxNormalBlendWave) * normalResult.f3SampledNormal + fSkyboxNormalBlendWave * f3LowWaveNormal);
	result.f3SkyboxColor = textureLod(skyboxSampler, -reflect(f3ToEyeNormalOne, f3SkyboxWaveNormal), mainLayout.fLightingWaterSkyboxLevelOfDetail).xyz;
	result.f3SkyboxColorSun = result.f3SkyboxColor * f3SunOrMoon;

	result.fReflectionTerrainMultiplier = clamp(-fTerrainElevation * globalLayout.fWaterDepthReflectionFeatherInverse, 0.0f, 1.0f);
	// f4WaterBiasedSunNormal = normalize((0,0,fLightingWaterSkyboxSunBias) + f4SunMoonNormal), folded CPU-side.
	vec3 f3BiasedSunNormal = globalLayout.f4WaterBiasedSunNormal.xyz;

	float fBeachBlend = 1.0f - clamp(-fTerrainElevation * globalLayout.fWaterBreakEndDepthInverse, 0.0f, 1.0f);
	float fIntensityOne = globalLayout.fLightingWaterSkyboxOne * (1.0f - fBeachBlend * mainLayout.fLightingWaterSkyboxOneBeachReduction);
	float fPowerOne = mainLayout.fLightingWaterSkyboxOnePower;
	float fIntensityTwo = mainLayout.fLightingWaterSkyboxTwo * (1.0f - fBeachBlend * mainLayout.fLightingWaterSkyboxTwoBeachReduction);
	float fPowerTwo = mainLayout.fLightingWaterSkyboxTwoPower;
	float fIntensityThree = mainLayout.fLightingWaterSkyboxThree * (1.0f - fBeachBlend * mainLayout.fLightingWaterSkyboxThreeBeachReduction);
	float fPowerThree = mainLayout.fLightingWaterSkyboxThreePower;
	float fSpecularSum = 0.0f;
	float fSpecularOne = 0.0f;
	float fSpecularFactorOne = ComputeWaterSkyboxSpecularFactor(f3ToEyeNormalOne, f3SkyboxWaveNormal, f3BiasedSunNormal);
	if (fSpecularFactorOne > 0.0f)
	{
		fSpecularOne = exp2(fPowerOne * log2(fSpecularFactorOne));
	}
	float fSpecularFactorTwo = ComputeWaterSkyboxSpecularFactor(f3ToEyeNormalTwo, f3SkyboxWaveNormal, f3BiasedSunNormal);
	if (fSpecularFactorTwo > 0.0f)
	{
		fSpecularSum += fIntensityTwo * exp2(fPowerTwo * log2(fSpecularFactorTwo));
	}
	float fSpecularFactorThree = ComputeWaterSkyboxSpecularFactor(f3ToEyeNormalThree, f3SkyboxWaveNormal, f3BiasedSunNormal);
	if (fSpecularFactorThree > 0.0f)
	{
		fSpecularSum += fIntensityThree * exp2(fPowerThree * log2(fSpecularFactorThree));
	}

	int iSampleCount = mainLayout.iLightingWaterSkyboxOneSampleCount;
	if (iSampleCount > 1 && mainLayout.fLightingWaterSkyboxOneSampleBlend > 0.0f)
	{
		float fSampleSum = fSpecularOne;
		for (int i = 0; i < iSampleCount - 1; ++i)
		{
			vec2 f2SampleOffset = mainLayout.pf2LightingWaterSkyboxOneSampleOffsets[i];
			vec2 f2SamplePosition = f2InitialPosition + f2SampleOffset.x * f2InitialDx + f2SampleOffset.y * f2InitialDy;
			// While iWaterNormalExtraSamplePatchBlend is set, sample positions at most a pixel away reuse the fragment's patch
			// triangles rather than rebuilding them; otherwise their octave One reads stay plain.
			WaterNormalSamplingResult sampleNormalResult = WaterNormalSamplingResult(vec3(0.0f, 0.0f, 1.0f));
			if (fMediumNormalBlend < 1.0f)
			{
				sampleNormalResult = SampleWaterNormals(f2SamplePosition, f2InitialDx, f2InitialDy, pWaterNormalPatchTriangles, globalLayout.iWaterNormalExtraSamplePatchBlend != 0);
			}
			vec3 f3SampleToEyeNormal = normalize(vec3(-f2SamplePosition, mainLayout.f4WaterEyePosition.z));
			f3SampleToEyeNormal = normalize(mix(f3SampleToEyeNormal, vec3(0.0f, 0.0f, 1.0f), globalLayout.fLightingWaterSkyboxOneNormalSoften));
			vec3 f3SampleLowWaveRaw = f3LowWaveNormal + f2SampleOffset.x * f3LowWaveNormalDx + f2SampleOffset.y * f3LowWaveNormalDy;
			float fSampleLowWaveLength = length(f3SampleLowWaveRaw);
			vec3 f3SampleLowWaveNormal = fSampleLowWaveLength > kfEpsilon ? f3SampleLowWaveRaw / fSampleLowWaveLength : f3LowWaveNormal;
			vec3 f3SampleFftNormal = vec3(0.0f, 0.0f, 1.0f);
			if (mainLayout.fWaterMediumAmplitudeScale > 0.0f && mainLayout.fWaterMediumNormalBlend > 0.0f)
			{
				vec3 f3SampleFftRaw = f3FftNormal + f2SampleOffset.x * f3FftNormalDx + f2SampleOffset.y * f3FftNormalDy;
				float fSampleFftLength = length(f3SampleFftRaw);
				f3SampleFftNormal = fSampleFftLength > kfEpsilon ? f3SampleFftRaw / fSampleFftLength : f3FftNormal;
			}
			vec3 f3SampleDetailNormal = BlendWaterDetailNormal(sampleNormalResult.f3SampledNormal, f3SampleFftNormal, fMediumNormalBlend);
			vec3 f3SampleNormal = TiltNormal(f3SampleLowWaveNormal, f3SampleDetailNormal);
			vec3 f3SampleSkyboxWaveNormal = normalize((1.0f - fSkyboxNormalBlendWave) * f3SampleNormal + fSkyboxNormalBlendWave * f3SampleLowWaveNormal);
			float fSampleFactor = ComputeWaterSkyboxSpecularFactor(f3SampleToEyeNormal, f3SampleSkyboxWaveNormal, f3BiasedSunNormal);
			if (fSampleFactor > 0.0f)
			{
				fSampleSum += exp2(fPowerOne * log2(fSampleFactor));
			}
		}
		float fSampleMean = fSampleSum * mainLayout.fLightingWaterSkyboxOneSampleCountInverse;
		fSpecularOne = mix(fSpecularOne, fSampleMean, mainLayout.fLightingWaterSkyboxOneSampleBlend);
	}
	fSpecularSum += fIntensityOne * fSpecularOne;
	result.fReflection = mainLayout.fLightingWaterSkyboxIntensity * result.fReflectionTerrainMultiplier * fSpecularSum;
	return result;
}
