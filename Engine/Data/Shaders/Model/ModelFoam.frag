#version 460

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

layout (set = 1, binding = kiModelBindingElevation) uniform sampler2D elevationTextureSampler;

// Input
layout (location = 0) in vec3 f3InWorldPosition;
layout (location = 1) in vec3 f3InNormal;
layout (location = 2) in vec2 f2InUV;
layout (location = 3) in vec2 f2InUV1;
layout (location = 4) in vec2 f2InUV2;
layout (location = 5) in vec2 f2InUV3;
layout (location = 6) in vec2 f2InUV4;
layout (location = 7) in vec4 f4InColorAdd;
layout (location = 8) in float fInHeightAboveBase;
layout (location = 10) in vec4 f4InTangent;

// Output
layout (location = 0) out float fOutFoam;

void main()
{
	// Foam coverage merged by MAX blending into the retained foam: the instance's strength, faded linearly below sea level.
	fOutFoam = f4InColorAdd.w * clamp(1.0f + f3InWorldPosition.z * globalLayout.water.fWaterFoamModelDepthInverse, 0.0f, 1.0f);

	// Inside the visible-area elevation crop, dry land gets zero foam, as in WaterFoam.comp: the next frame's update reads
	// this copy as history, so foam left on land would be carried onto wet water when the foam texel size changes. The
	// position comes from the foam texel because the interpolated position rounds differently at the crop edge and the shore.
	vec2 f2Uv = gl_FragCoord.xy * globalLayout.water.f2WaterFoamTextureSizeInverse;
	vec2 f2WorldPosition = VisibleAreaToWorld(f2Uv, globalLayout.water.f4WaterFoamArea);
	vec2 f2VisibleUv = WorldToVisibleArea(vec3(f2WorldPosition, 0.0f), globalLayout.visibleAreaToUv);
	bool bInCrop = all(greaterThanEqual(f2WorldPosition, globalLayout.f4VisibleArea.xw)) && all(lessThanEqual(f2WorldPosition, globalLayout.f4VisibleArea.zy));
	if (bInCrop && textureLod(elevationTextureSampler, f2VisibleUv, 0.0f).x >= 0.0f)
	{
		fOutFoam = 0.0f;
	}
}
