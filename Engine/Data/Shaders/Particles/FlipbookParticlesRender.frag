#version 460

#extension GL_EXT_nonuniform_qualifier : require

#include "ShaderLayouts.h"
#include "ShaderFunctions.h"

// Uniforms
layout (set = 0, binding = kiGlobalBindingGlobalUniform) uniform globalUniform
{
	GlobalLayout globalLayout;
};

layout (set = 1, binding = kiFlipbookRenderBindingSmoke) uniform sampler2D smokeSampler;
layout (set = 1, binding = kiFlipbookRenderBindingElevation) uniform sampler2D elevationTextureSampler;
layout (set = 1, binding = kiFlipbookRenderBindingTextures) uniform sampler2DArray pFlipbookTextures[kiExplosionFlipbookCount];

// Input
layout (location = 0) in vec3 f3InWorldPosition;
layout (location = 1) in vec2 f2InTexcoord;
layout (location = 2) in float fInNormalizedAge;
// Match FlipbookParticlesRender.vert output so SPIR-V interface validation passes; not read here.
layout (location = 3) in flat float fInSizePercentUnused;

// Output
layout (location = 0) out vec4 f4OutColor;

void main()
{
	int32_t iTextureIndex = clamp(globalLayout.iExplosionFlipbookTextureIndex, 0, kiExplosionFlipbookCount - 1);
	float fBrightness = globalLayout.fExplosionFlipbookBrightness;
	float fOpacity = globalLayout.fExplosionFlipbookOpacity;
	float fSoftFadeDistance = globalLayout.fExplosionFlipbookSoftFade;

	float fFireWeight = 0.0f;
	vec4 f4Sample = SampleFlipbookParticle(pFlipbookTextures[nonuniformEXT(iTextureIndex)], f2InTexcoord, fInNormalizedAge, fFireWeight);

	float fTerrainElevation = texture(elevationTextureSampler, WorldToVisibleArea(f3InWorldPosition, globalLayout.visibleAreaToUv)).x;
	float fSoftFade = fSoftFadeDistance > kfEpsilon ? smoothstep(0.0f, fSoftFadeDistance, f3InWorldPosition.z - fTerrainElevation) : 1.0f;

	float fAlpha = clamp(f4Sample.a * fOpacity * fSoftFade, 0.0f, 1.0f);
	float fSmokeShadow = SmokeShadow(globalLayout, f3InWorldPosition, smokeSampler, SmokeObjectHeightFade(globalLayout, f3InWorldPosition.z));
	float fEmissiveBoost = mix(1.0f, fBrightness, fFireWeight);

	// Premultiplied linear HDR RGB paired with effective alpha for PipelineFlags::kPremultipliedAlpha.
	f4OutColor = vec4(f4Sample.rgb * fAlpha * fEmissiveBoost * fSmokeShadow, fAlpha);
}
