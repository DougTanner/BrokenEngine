#version 460

#extension GL_EXT_nonuniform_qualifier : require

#include "ShaderLayouts.h"
#include "ShaderFunctions.h"

// Uniforms
layout (set = 0, binding = kiGlobalBindingGlobalUniform) uniform globalUniform
{
    GlobalLayout globalLayout;
};

layout (set = 1, binding = 2) uniform sampler2D textureSampler[kiMaxIslands];

// Input
layout (location = 0) in flat int iInInstanceIndex;
layout (location = 1) in vec4 f4InMisc;
layout (location = 2) in vec2 f2InTexcoord;
layout (location = 7) in flat uint uiInTextureSlot;

// Output
layout (location = 0) out vec4 f4OutElevation;

void main()
{
	// DataPacker shifts heightmaps by the archetype Sea Level * elevationMeters: zero is beach, negative water,
	// positive land. Islands.cpp sets f4InMisc.x to zero and f4InMisc.yz to the island footprint in meters.
	// Underwater depth uses a sea-floor-anchored power curve with beach/floor fixed points; gWaterUnderseaCompression=1
	// is identity, and smaller values upload a larger reciprocal exponent to raise shallow water.
	// Shared with kPipelineShadowElevation (R16F); Vulkan writes only R there and RGBA into mTerrainElevationTexture (RGBA16F).
	vec2 f2Sample = texture(textureSampler[nonuniformEXT(uiInTextureSlot)], f2InTexcoord).rg;
	float fRaw = f2Sample.x - f4InMisc.x;
	float fElevation = fRaw;
	if (fRaw < 0.0f)
	{
		float fT = clamp(fRaw * globalLayout.fSeaFloorElevationInverse, 0.0f, 1.0f);
		fElevation = pow(fT, globalLayout.water.fWaterUnderseaCompressionInverse) * globalLayout.fSeaFloorElevation;
	}

	// Separate unwarped shore distance (B) from crop-edge fade weight (A) before VK_BLEND_OP_MAX: B stays unwarped
	// outside the packed edge taper so phase and shore gradient never reverse, while A fades amplitude/coverage to 0
	// ahead of a 2-texel zero-weight margin before the B cutoff so single-island bilinear and +-1 stencil reads never cross the discontinuity.
	vec2 f2SourceDims = vec2(textureSize(textureSampler[nonuniformEXT(uiInTextureSlot)], 0));
	vec2 f2SourceTexelMeters = f4InMisc.yz / max(f2SourceDims, vec2(1.0f));
	vec2 f2CompositeMarginMeters = fwidth(f2InTexcoord) * f4InMisc.yz;
	vec2 f2EdgeDistRaw = min(f2InTexcoord, 1.0f - f2InTexcoord) * f4InMisc.yz - 1.5f * f2SourceTexelMeters;
	float fEdgeDistRaw = min(f2EdgeDistRaw.x, f2EdgeDistRaw.y);
	float fCropEligibleShore = fEdgeDistRaw >= globalLayout.water.fWaterBeachCropFadeStart ? f2Sample.y : -globalLayout.water.fWaterBeachShoreSdfMax;
	vec2 f2EdgeDistFade = f2EdgeDistRaw - 2.0f * f2CompositeMarginMeters;
	float fEdgeDistFade = min(f2EdgeDistFade.x, f2EdgeDistFade.y);
	float fCropFade = smoothstep(0.0f, 4.0f, fEdgeDistFade - globalLayout.water.fWaterBeachCropFadeStart);
	float fCropWeight = f2Sample.y > -globalLayout.water.fWaterBeachShoreSdfMax + 1.0e-3f ? fCropFade : 0.0f;

	f4OutElevation = vec4(fElevation, f2Sample.y, fCropEligibleShore, fCropWeight);
}
