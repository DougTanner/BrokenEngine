#version 460

#extension GL_EXT_nonuniform_qualifier : require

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

layout (scalar, set = 1, binding = 2) buffer readonly renderUniform
{
	ParticlesLayout render;
};

layout (set = 1, binding = 3) uniform sampler2D smokeSampler;
layout (set = 1, binding = kiParticlesRenderBindingLighting) uniform sampler2D pLightingSamplers[3];
layout (set = 1, binding = kiParticlesRenderBindingObjectShadows) uniform sampler2D objectShadowsTextureSampler;

layout (set = 0, binding = kiGlobalBindingSamplerClamp) uniform sampler particleSampler;
layout (set = 0, binding = kiGlobalBindingBindlessTextures) uniform texture2D pTextures[];

// Input
layout (location = 0) in flat int iInInstanceIndex;
layout (location = 1) in vec3 f3InWorldPosition;
layout (location = 2) in vec2 f2InTexcoord;

// Output
layout (location = 0) out vec4 f4OutColor;

void main()
{
	int i = iInInstanceIndex;

	// Hoist SSBO reads (one access per field)
	float fVisibleIntensity = render.pParticles[i].fVisibleIntensity;
	float fSpawnIntensity = render.pParticles[i].fSpawnIntensity;
	float fIntensityPower = render.pParticles[i].fIntensityPower;
	uint uiColor = render.pParticles[i].iColor;
	uint uiColorEnd = render.pParticles[i].iColorEnd;
	int iCookie = render.pParticles[i].iCookie;
	float fCover = render.pParticles[i].fCover;

	// Blend weight is the fraction of log-intensity decay from spawn to the update free threshold, which this value must
	// match (ParticlesUpdate.comp). Spawn guarantees fSpawnIntensity > 0 and update frees slots below the threshold, so
	// both log2 arguments and the intensity pow base are positive.
	const float fIntensityEpsilon = 0.5f;
	float fFade = clamp(log2(fSpawnIntensity / fVisibleIntensity) / max(log2(fSpawnIntensity / fIntensityEpsilon), kfEpsilon), 0.0f, 1.0f);
	float fIntensity = pow(fVisibleIntensity, fIntensityPower);
	vec4 f4Color = mix(unpackUnorm4x8(uiColor).abgr, unpackUnorm4x8(uiColorEnd).abgr, fFade);
	float fCookie = texture(sampler2D(pTextures[nonuniformEXT(iCookie)], particleSampler), f2InTexcoord).x;

	// Premultiplied RGB for PipelineFlags::kPremultipliedAlpha: alpha 0 only adds light, and alpha above 0 also hides that
	// share of the scene.
	if (fCover > 0.0f)
	{
		vec2 f2PositionAtBaseHeight = BaseHeightPosition(globalLayout, mainLayout, f3InWorldPosition);
		vec4 pf4Lighting[3];
		ReadLighting(pf4Lighting, pLightingSamplers, WorldToVisibleArea(vec3(f2PositionAtBaseHeight, 0.0f), globalLayout.lightingAreaToUv));
		float fObjectShadow = textureLod(objectShadowsTextureSampler, WorldToVisibleArea(vec3(f2PositionAtBaseHeight, 0.0f), globalLayout.objectShadowsAreaToUv), 0.0f).x;

		// Full smoke over black leaves only the light the densest smoke shows.
		vec3 f3Light = AddSmoke(globalLayout, vec3(0.0f), 1.0f, 1.0f, pf4Lighting, fObjectShadow);
		float fAlpha = fCookie * f4Color.w * fCover * (1.0f - fFade);
		f4OutColor = vec4(f4Color.xyz * f3Light * fAlpha, fAlpha);
	}
	else
	{
		f4OutColor = vec4(fCookie * fIntensity * f4Color.w * f4Color.xyz, 0.0f);
	}

	// Scaling alpha with RGB lets the smoke behind a covering particle show through.
	f4OutColor *= SmokeShadow(globalLayout, f3InWorldPosition, smokeSampler, SmokeObjectHeightFade(globalLayout, f3InWorldPosition.z));
}
