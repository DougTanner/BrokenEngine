#version 460

#include "ShaderLayouts.h"
#include "ShaderFunctions.h"

// Uniforms
layout (set = 0, binding = kiGlobalBindingMainUniform) uniform mainUniform
{
	MainLayout mainLayout;
};

layout (scalar, set = 1, binding = 2) buffer readonly debugRenderUniform
{
	DebugRenderLayout pDebugRenders[];
};

// Input
layout (location = 0) in vec3 f3InPosition;

// Output
layout (location = 0) out flat vec4 f4OutColor;

void main()
{
	int32_t i = int32_t(gl_InstanceIndex);
	f4OutColor = pDebugRenders[i].f4Color;

	vec4 row0 = pDebugRenders[i].f3x4Transform[0];
	vec4 row1 = pDebugRenders[i].f3x4Transform[1];
	vec4 row2 = pDebugRenders[i].f3x4Transform[2];

	vec3 center = vec3(row0.w, row1.w, row2.w);
	float scale = length(vec3(row0.x, row1.x, row2.x));

	// Camera-facing basis: right/up folded CPU-side (MainUniforms.cpp) since f4ToEyeNormal is invocation-invariant; forward stays direct.
	vec3 forward = mainLayout.f4ToEyeNormal.xyz;
	vec3 right = mainLayout.f4BillboardRight.xyz;
	vec3 up = mainLayout.f4BillboardUp.xyz;

	vec3 f3WorldPosition = center + scale * (f3InPosition.x * right + f3InPosition.y * up + f3InPosition.z * forward);
	gl_Position = Transform(vec4(f3WorldPosition, 1.0f), mainLayout.f4x4ViewProjection);
}
