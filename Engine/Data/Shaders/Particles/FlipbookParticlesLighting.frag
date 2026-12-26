#version 460

#extension GL_EXT_nonuniform_qualifier : require

#include "ShaderLayouts.h"
#include "ShaderFunctions.h"

layout (set = 0, binding = kiGlobalBindingGlobalUniform) uniform globalUniform
{
	GlobalLayout globalLayout;
};

layout (set = 1, binding = kiFlipbookRenderBindingTextures) uniform sampler2DArray pFlipbookTextures[kiExplosionFlipbookCount];

layout (location = 0) in vec3 f3InWorldOffset;
layout (location = 1) in vec2 f2InTexcoord;
layout (location = 2) in float fInNormalizedAge;
layout (location = 3) in flat float fInSizePercent;

layout (location = 0) out vec4 f4OutColorRed;
layout (location = 1) out vec4 f4OutColorGreen;
layout (location = 2) out vec4 f4OutColorBlue;

void main()
{
	int32_t iTextureIndex = clamp(globalLayout.iExplosionFlipbookTextureIndex, 0, kiExplosionFlipbookCount - 1);
	float fFireWeight = 0.0f;
	vec4 f4Sample = SampleFlipbookParticle(pFlipbookTextures[nonuniformEXT(iTextureIndex)], f2InTexcoord, fInNormalizedAge, fFireWeight);
	if (f4Sample.a < 0.001f)
	{
		discard;
	}

	vec2 f2Dir = f3InWorldOffset.xy;
	float fDist = length(f2Dir);
	vec4 f4Direction = fDist > 1e-4f ? LightingDepositDirectionEwns(f2Dir / fDist) : vec4(0.25f);

	float fEdgeFade = LightingDepositEdgeFade(gl_FragCoord.xy, globalLayout.f2LightingDepositSizeInverse);
	// The quad's area grows with the square of the picture size, so dividing by the size makes the total light grow with the size instead of its square.
	vec4 f4Base = f4Direction * (globalLayout.fExplosionFlipbookLightingIntensity * f4Sample.a * fFireWeight * fEdgeFade / fInSizePercent);
	f4OutColorRed = f4Base * f4Sample.r;
	f4OutColorGreen = f4Base * f4Sample.g;
	f4OutColorBlue = f4Base * f4Sample.b;
}
