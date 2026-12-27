#version 460

#extension GL_EXT_nonuniform_qualifier : require

#include "ShaderLayouts.h"
#include "ShaderFunctions.h"

// Push constants
layout(push_constant) uniform pushConstants
{
	PushConstantsLayout pushConstantsLayout;
};

// Uniforms
layout (set = 0, binding = kiGlobalBindingGlobalUniform) uniform globalUniform
{
	GlobalLayout globalLayout;
};

layout (scalar, set = 1, binding = 1) buffer readonly quadsUniform
{
	QuadLayout pQuads[];
};

layout (set = 0, binding = kiGlobalBindingSamplerRepeat) uniform sampler texturesSampler;
layout (set = 0, binding = kiGlobalBindingBindlessTextures) uniform texture2D pTextures[];

// Input
layout (location = 0) in flat int iInInstanceIndex;
layout (location = 1) in vec4 f4InParams;
layout (location = 2) in vec2 f2InTexcoord;
layout (location = 4) in vec2 f2InWorldPosition;
layout (location = 5) in flat vec2 f2InWorldCenter;
// Declared so the validation layer's WARNING-Shader-OutputNotConsumed stays quiet; not read here.
layout (location = 7) in flat uint uiInTextureSlotUnused;

// Output
layout (location = 0) out vec4 f4OutColorRed;
layout (location = 1) out vec4 f4OutColorGreen;
layout (location = 2) out vec4 f4OutColorBlue;

void main()
{
	// Compute all color channels simultaneously
	vec4 f4Color = unpackUnorm4x8(pQuads[iInInstanceIndex].uiColor).abgr;

	// Early-out before the bindless sample: a zero per-quad alpha forces fAlpha to 0 regardless of the texture
	if (f4Color.a < 0.001f)
		discard;

	vec4 f4Picture = SampleLightPicture(pTextures[nonuniformEXT(int32_t(f4InParams.x + 0.4f))], texturesSampler, f2InTexcoord, dFdx(f2InTexcoord), dFdy(f2InTexcoord));
	float fAlpha = f4Color.a * f4Picture.a;

	// Calculate EWNS directional weights from world-space direction
	vec2 f2WorldDir = f2InWorldPosition - f2InWorldCenter;
	float fDist = length(f2WorldDir);
	vec4 f4Direction;
	if (fDist > 1e-4f)
	{
		vec2 f2NormDir = f2WorldDir / fDist;
		f4Direction = LightingDepositDirectionEwns(f2NormDir);
	}
	else
	{
		f4Direction = vec4(0.25f);
	}

	if (fAlpha < 0.001f)
		discard;

	float fEdgeFade = LightingDepositEdgeFade(gl_FragCoord.xy, globalLayout.f2LightingDepositSizeInverse);
	vec4 f4Base = f4Direction * (f4InParams.y * f4Color.a * fEdgeFade);
	f4OutColorRed = f4Base * (f4Color.r * f4Picture.r);
	f4OutColorGreen = f4Base * (f4Color.g * f4Picture.g);
	f4OutColorBlue = f4Base * (f4Color.b * f4Picture.b);
}
