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

// Output
layout (location = 0) out vec4 f4OutColor;

// Exact piecewise IEC 61966-2-1 sRGB-to-linear inverse of HdrResolve.frag's encoder.
vec3 SrgbToLinear(vec3 f3Srgb)
{
	vec3 f3Clamped = max(f3Srgb, vec3(0.0f));
	return mix(pow((f3Clamped + vec3(0.055f)) / 1.055f, vec3(2.4f)), f3Clamped / 12.92f, lessThanEqual(f3Clamped, vec3(0.04045f)));
}

void main()
{
	int32_t iTextureIndex = clamp(globalLayout.iExplosionFlipbookTextureIndex, 0, kiExplosionFlipbookCount - 1);
	float fBrightness = globalLayout.fExplosionFlipbookBrightness;
	float fOpacity = globalLayout.fExplosionFlipbookOpacity;
	float fSoftFadeDistance = globalLayout.fExplosionFlipbookSoftFade;

	int32_t iLayerCount = max(textureSize(pFlipbookTextures[nonuniformEXT(iTextureIndex)], 0).z, 1);
	float fFramePosition = clamp(fInNormalizedAge, 0.0f, 1.0f) * float(iLayerCount - 1);
	float fFrame0 = floor(fFramePosition);
	float fFrame1 = min(fFrame0 + 1.0f, float(iLayerCount - 1));
	float fFrameFrac = fFramePosition - fFrame0;

	vec4 f4Frame0 = texture(pFlipbookTextures[nonuniformEXT(iTextureIndex)], vec3(f2InTexcoord, fFrame0));
	vec4 f4Frame1 = texture(pFlipbookTextures[nonuniformEXT(iTextureIndex)], vec3(f2InTexcoord, fFrame1));
	vec4 f4Sample = mix(f4Frame0, f4Frame1, fFrameFrac);

	// Flipbook layers are stored as premultiplied sRGB BC7; un-premultiply and clamp BC7 residuals before piecewise sRGB decode.
	vec3 f3StraightSrgb = f4Sample.a > kfEpsilon ? clamp(f4Sample.rgb / f4Sample.a, 0.0f, 1.0f) : vec3(0.0f);
	vec3 f3Linear = SrgbToLinear(f3StraightSrgb);

	float fTerrainElevation = texture(elevationTextureSampler, WorldToVisibleArea(f3InWorldPosition, globalLayout.visibleAreaToUv)).x;
	float fSoftFade = fSoftFadeDistance > kfEpsilon ? smoothstep(0.0f, fSoftFadeDistance, f3InWorldPosition.z - fTerrainElevation) : 1.0f;

	float fAlpha = clamp(f4Sample.a * fOpacity * fSoftFade, 0.0f, 1.0f);
	float fSmokeShadow = SmokeShadow(globalLayout, f3InWorldPosition, smokeSampler, SmokeObjectHeightFade(globalLayout, f3InWorldPosition.z));

	// Weight brightness by linear fire intensity so dark late-stage smoke stays dark instead of glowing/looking opaque.
	float fFireWeight = smoothstep(0.10f, 0.45f, max(f3Linear.r, max(f3Linear.g, f3Linear.b)));
	float fEmissiveBoost = mix(1.0f, fBrightness, fFireWeight);

	// Premultiplied linear HDR RGB paired with effective alpha for PipelineFlags::kPremultipliedAlpha.
	f4OutColor = vec4(f3Linear * fAlpha * fEmissiveBoost * fSmokeShadow, fAlpha);
}
