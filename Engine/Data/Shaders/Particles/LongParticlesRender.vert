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

layout (scalar, set = 1, binding = 2) buffer readonly particlesUniform
{
	ParticlesLayout particles;
};

// Input
layout (location = 0) in vec2 f2InQuadVertex;

// Output
layout (location = 0) out flat int iOutInstanceIndex;
layout (location = 1) out vec3 f3OutWorldPosition;
layout (location = 2) out vec2 f2OutTexcoord;

void main()
{
	int32_t i = int32_t(gl_InstanceIndex);
	iOutInstanceIndex = i;
#if defined(ENABLE_32_BIT_BOOL)
	if ((particles.puiAllocated[i / 32] & (1u << (uint(i) % 32u))) == 0u)
#else
	if (particles.pbAllocated[i] == 0)
#endif
	{
		gl_Position = vec4(0.0f, 0.0f, 0.0f, 1.0f);
		return;
	}

	vec4 f4Center = particles.pParticles[i].f4Position;
	vec3 f3ToEyeNormal = normalize(mainLayout.f4EyePosition.xyz - f4Center.xyz);

	vec3 f3LeftNormal;
	vec3 f3UpNormal;
	EyeFacingAxes(f3ToEyeNormal, f3LeftNormal, f3UpNormal);

	// Length axis along the velocity; at zero velocity the up axis makes the quad face the eye
	vec3 f3Velocity = particles.pParticles[i].f4Velocity.xyz;
	float fVelocitySquared = dot(f3Velocity, f3Velocity);
	float fVelocityLength = sqrt(fVelocitySquared);
	vec3 f3Direction = (fVelocitySquared > kfEpsilon * kfEpsilon) ? f3Velocity / fVelocityLength : f3UpNormal;

	float fWidth = particles.pParticles[i].fSize;
	float fLength = particles.pParticles[i].fLength;

	// Width axis perpendicular to the eye and length directions; the eye-facing left axis stays when the velocity runs along the view
	vec3 f3CrossCandidate = cross(f3ToEyeNormal, f3Direction);
	float fCrossSquared = dot(f3CrossCandidate, f3CrossCandidate);
	if (fCrossSquared > kfEpsilon * kfEpsilon)
	{
		f3LeftNormal = f3CrossCandidate * inversesqrt(fCrossSquared);
	}

	// Calculate length multiplier of particle based on velocity (stretch-range reciprocal folded CPU-side)
	float fLengthMultiplier = 1.0f + globalLayout.fParticlesStretchVelocityMultiplier * clamp((fVelocityLength - globalLayout.fParticlesStretchVelocityStart) * globalLayout.fParticlesStretchRangeInverse, 0.0f, 1.0f);
	
	// Use the vertex texcoords to place the vertex at the correct corner
	vec4 f4Position = f4Center;
	f4Position.xyz += fWidth * -f3LeftNormal + f2InQuadVertex.x * 2.0f * fWidth * f3LeftNormal;
	f4Position.xyz += fLengthMultiplier * fLength * f3Direction + f2InQuadVertex.y * 2.0f * fLengthMultiplier * fLength * -f3Direction;

	// Transform world position into projection space
	f4Position.w = 1.0f;
	gl_Position = Transform(f4Position, mainLayout.f4x4ViewProjection);
	f3OutWorldPosition = f4Position.xyz;

	f2OutTexcoord = f2InQuadVertex;
}
