#version 460

#include "ShaderLayouts.h"
#include "ShaderFunctions.h"

// Uniforms
layout (set = 0, binding = kiGlobalBindingGlobalUniform) uniform globalUniform
{
	GlobalLayout globalLayout;
};

layout (set = 0, binding = kiGlobalBindingMainUniform) uniform mainUniform
{
	MainLayout mainLayout;
};

layout (set = 1, binding = 5) uniform sampler2D elevationTextureSampler;
layout (set = 1, binding = 7) uniform sampler2D noiseTextureSampler;
// Pre-computed Gerstner displacement (Δx, Δy, Δz in camera-relative space) and Jacobian-derived
// flat-blended normal. Written by WaterDisplacement.comp once per frame so this vertex shader
// texelFetches one value per vertex instead of summing the wave bands itself.
// Texel grid is in 1:1 alignment with the active LOD's vertex grid — see
// WaterUniforms.cpp where iWaterActiveQuadX/Y populates next to the LOD draw setup, and
// RenderTargetTextures.h for the texture creation comment.
layout (set = 1, binding = kiWaterBindingDisplacement) uniform sampler2D displacementTextureSampler;
layout (set = 1, binding = kiWaterBindingDisplacementNormal) uniform sampler2D displacementNormalTextureSampler;

// Input
layout (location = 0) in vec2 f2InTexcoord;

// Output
layout (location = 0) out vec2 f2OutInitialPosition;
layout (location = 1) out vec3 f3OutPosition;
layout (location = 2) out float fOutMediumWeight;
layout (location = 3) out vec3 f3OutNormal;

void main()
{
	vec2 f2WorldPosition = VisibleAreaToWorld(f2InTexcoord, globalLayout.f4VisibleArea);

	// Camera-relative position for precision in fragment shader UV computation
	f2OutInitialPosition = f2WorldPosition - vec2(globalLayout.water.fWaterOriginX, globalLayout.water.fWaterOriginY);

	// Low quality zeros all visual amplitude scales. Full framing fade, zero slope, or full Nyquist attenuation zeros
	// the affected band's scale. With all scales zero, the surface stays flat and skips displacement fetches. The
	// active LOD's quad counts map each vertex to its matching texel.
	bool bDisplace = mainLayout.fWaterLowAmplitudeScale > 0.0f || mainLayout.fWaterMediumAmplitudeScale > 0.0f || mainLayout.fWaterBeachAmplitudeScale > 0.0f;
	bool bSwashActive = globalLayout.water.iWaterBeachEnabled != 0 && mainLayout.fWaterBeachAmplitudeScale > 0.0f && globalLayout.water.fWaterBeachSwashRunupHeight > 0.0f;

	// Over dry land outside the active swash band: skip the displacement sample and emit a flat vertex at world-Z=0;
	// Water.frag discards fragments where water is not above terrain.
	vec4 f4ElevationSdf = textureLod(elevationTextureSampler, f2InTexcoord, 0.0f);
	float fTerrainElevation = f4ElevationSdf.x;
	if (fTerrainElevation >= 0.0f && (!bSwashActive || f4ElevationSdf.w <= 0.0f || -f4ElevationSdf.z <= -globalLayout.water.fWaterBeachSwashMaxInland))
	{
		f3OutPosition = vec3(f2WorldPosition, 0.0f);
		fOutMediumWeight = 0.0f;
		f3OutNormal = vec3(0.0f, 0.0f, 1.0f);
		gl_Position = Transform(vec4(f3OutPosition, 1.0f), mainLayout.f4x4ViewProjection);
		return;
	}

	vec3 f3Displacement = vec3(0.0f);
	float fMediumWeight = 0.0f;
	vec3 f3WaveNormal = vec3(0.0f, 0.0f, 1.0f);
	if (bDisplace)
	{
		ivec2 i2Grid = ivec2(round(f2InTexcoord * vec2(mainLayout.iWaterActiveQuadX, mainLayout.iWaterActiveQuadY)));
		vec4 f4Displacement = texelFetch(displacementTextureSampler, i2Grid, 0);
		f3Displacement = f4Displacement.xyz;
		fMediumWeight = f4Displacement.w;
		f3WaveNormal = texelFetch(displacementNormalTextureSampler, i2Grid, 0).xyz;
	}

	f3OutPosition = vec3(f2OutInitialPosition + f3Displacement.xy, f3Displacement.z);
	fOutMediumWeight = fMediumWeight;
	f3OutNormal = f3WaveNormal; // unblended combined beach + low-wave unit normal; Water.frag composes FFT slopes and applies fWaterWaveNormalBlend

	f3OutPosition.xy += vec2(globalLayout.water.fWaterOriginX, globalLayout.water.fWaterOriginY);

	if (globalLayout.water.iWaterBeachEnabled != 0 && bDisplace)
	{
		float fDisplacedTerrainElevation = textureLod(elevationTextureSampler, WorldToVisibleArea(vec3(f3OutPosition.xy, 0.0f), globalLayout.visibleAreaToUv), 0.0f).x;
		if (bSwashActive)
		{
			if (fDisplacedTerrainElevation >= -globalLayout.water.fWaterTerrainHeight)
			{
				float fSwashCap = max(fDisplacedTerrainElevation, 0.0f) + globalLayout.water.fWaterBeachSwashSheetThickness;
				float fShoreTaper = clamp(-fDisplacedTerrainElevation / globalLayout.water.fWaterTerrainHeight, 0.0f, 1.0f);
				if (f3OutPosition.z > fSwashCap)
				{
					f3OutPosition.z = fSwashCap + (f3OutPosition.z - fSwashCap) * fShoreTaper;
				}
			}
			f3OutPosition.z = max(f3OutPosition.z, min(0.0f, 0.85f * fDisplacedTerrainElevation));
		}
		else
		{
			if (fDisplacedTerrainElevation >= -globalLayout.water.fWaterTerrainHeight)
			{
				f3OutPosition.z *= clamp(-fDisplacedTerrainElevation / globalLayout.water.fWaterTerrainHeight, 0.0f, 1.0f);
			}
			f3OutPosition.z = max(f3OutPosition.z, min(0.0f, 0.85f * fDisplacedTerrainElevation));
		}
	}
	else if (fTerrainElevation >= -globalLayout.water.fWaterTerrainHeight)
	{
		f3OutPosition.z *= -fTerrainElevation / globalLayout.water.fWaterTerrainHeight;
	}

	gl_Position = Transform(vec4(f3OutPosition, 1.0f), mainLayout.f4x4ViewProjection);
}
