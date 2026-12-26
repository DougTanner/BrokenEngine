float Fresnel(vec3 f3ToEyeNormal, vec3 f3InNormal)
{
	vec3 f3Normal = normalize(f3InNormal);

	// Schlick's approximation fresnel
	float fCosineTheta = dot(f3Normal, f3ToEyeNormal);
	float fWaterFresnel = globalLayout.water.fWaterFresnel;
	float fPower = 1.0f - fCosineTheta;
	fPower = fPower * fPower * fPower * fPower; // Note: ^4 instead of ^5
	return clamp(fWaterFresnel + (1.0f - fWaterFresnel) * fPower, 0.0f, 1.0f);
}

// Additive reflected light: the real eye line (ToEyeLine) at the displaced surface point reflects about the skybox
// wave normal, and the direction-averaged EWNS lighting at the ray's projection onto fBaseHeight, with a grazing-ray
// clamp, is added; a FalloffPower other than 1 remaps an offset beyond FalloffStart. The ray and its Fresnel use that
// same eye line, never f4WaterEyePosition, so both rays meet at the surface point. Distortion scales the normal's tilt,
// 1 being the physical tilt.
vec3 ProjectWaterReflection(vec3 f3SkyboxWaveNormal, vec3 f3SurfacePosition)
{
	float fReflectedAmount = globalLayout.fLightingWaterReflectedAmount;
	if (fReflectedAmount <= 0.0f)
	{
		return vec3(0.0f);
	}

	vec3 f3ReflectedNormal = normalize(vec3(f3SkyboxWaveNormal.xy * mainLayout.fLightingWaterReflectedDistortion, f3SkyboxWaveNormal.z));
	vec3 f3ToEyeNormal = normalize(ToEyeLine(mainLayout, f3SurfacePosition));
	vec3 f3ReflectedRay = reflect(-f3ToEyeNormal, f3ReflectedNormal);

	// The reflected ray hits the base-height plane only while heading toward it: up from below it or down from above it.
	float fHeightDelta = globalLayout.fBaseHeight - f3SurfacePosition.z;
	if (fHeightDelta * f3ReflectedRay.z <= 0.0f)
	{
		return vec3(0.0f);
	}

	// Guard the f3ReflectedRay.z divide: clamp |z| away from zero so fReflectedMultiplier can't overflow to +Inf
	float fReflectedMultiplier = abs(fHeightDelta) / max(abs(f3ReflectedRay.z), 1.0e-4f);
	vec2 f2ReflectedOffset = fReflectedMultiplier * f3ReflectedRay.xy;

	// Power-curve compression on the XY offset above FalloffStart so heavily-bent
	// normals don't sample hundreds of world units away. Power=1 is passthrough and skips the remap.
	float fFalloffPower = mainLayout.fLightingWaterReflectedFalloffPower;
	if (fFalloffPower != 1.0f)
	{
		float fOffsetDistance = length(f2ReflectedOffset);
		float fFalloffStart = mainLayout.fLightingWaterReflectedFalloffStart;
		if (fOffsetDistance > fFalloffStart)
		{
			float fNewDistance = fFalloffStart + pow(fOffsetDistance - fFalloffStart, fFalloffPower);
			f2ReflectedOffset *= fNewDistance / fOffsetDistance;
		}
	}

	float fReflectedFresnel = 1.0f;
	float fFresnelWeight = mainLayout.fLightingWaterReflectedFresnel;
	if (fFresnelWeight > 0.0f)
	{
		fReflectedFresnel = mix(1.0f, Fresnel(f3ToEyeNormal, f3ReflectedNormal), fFresnelWeight);
	}
	vec4 pf4ReflectedLighting[3];
	ReadLighting(pf4ReflectedLighting, pLightingSamplers, WorldToVisibleArea(vec3(f3SurfacePosition.xy + f2ReflectedOffset, 0.0f), globalLayout.lightingAreaToUv));
	vec3 f3ReflectedLighting = vec3(IntensityLighting(pf4ReflectedLighting[0]), IntensityLighting(pf4ReflectedLighting[1]), IntensityLighting(pf4ReflectedLighting[2]));
	return fReflectedAmount * fReflectedFresnel * f3ReflectedLighting;
}
