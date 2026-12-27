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

layout (set = 1, binding = 1) uniform sampler2D redSampler;
layout (set = 1, binding = 2) uniform sampler2D greenSampler;
layout (set = 1, binding = 3) uniform sampler2D blueSampler;
layout (set = 1, binding = 4) uniform sampler2D elevationSampler;

// Input
layout (location = 0) in flat int iInInstanceIndex;
layout (location = 1) in vec2 f2InTexcoord;

// Output
layout (location = 0) out vec4 f4OutRed;
layout (location = 1) out vec4 f4OutGreen;
layout (location = 2) out vec4 f4OutBlue;

// Pass 0 scales each color by its share of the strongest color raised to this power, so weaker colors fade and the strongest is unchanged.
const float kfColorDeepenPower = 3.3f;

const uint32_t kuiMinRingDirectionCount = 4u;
const uint32_t kuiMaxRingDirectionCount = 31u;

// Precomputed per-ring (cosStep, sinStep) for kuiMinRingDirectionCount through kuiMaxRingDirectionCount.
const vec2 kRingConstants[28] = vec2[28](
	vec2(0.0f, 1.0f),
	vec2(0.309017003f, 0.95105654f),
	vec2(0.5f, 0.866025388f),
	vec2(0.623489797f, 0.781831503f),
	vec2(0.707106769f, 0.707106769f),
	vec2(0.766044438f, 0.642787635f),
	vec2(0.809017003f, 0.587785244f),
	vec2(0.841253519f, 0.540640831f),
	vec2(0.866025388f, 0.5f),
	vec2(0.885456026f, 0.46472317f),
	vec2(0.90096885f, 0.433883727f),
	vec2(0.91354543f, 0.406736642f),
	vec2(0.923879504f, 0.382683426f),
	vec2(0.932472229f, 0.361241668f),
	vec2(0.939692616f, 0.342020154f),
	vec2(0.945817232f, 0.324699461f),
	vec2(0.95105654f, 0.309017003f),
	vec2(0.955572784f, 0.294755161f),
	vec2(0.959492981f, 0.281732559f),
	vec2(0.962917268f, 0.269796759f),
	vec2(0.965925813f, 0.258819044f),
	vec2(0.968583167f, 0.24868989f),
	vec2(0.970941842f, 0.239315659f),
	vec2(0.973044872f, 0.230615869f),
	vec2(0.974927902f, 0.222520933f),
	vec2(0.976620555f, 0.21497044f),
	vec2(0.978147626f, 0.207911685f),
	vec2(0.979529917f, 0.20129852f)
);

// Mean of four reads 0.375 of an output texel from its center along both axes. On the deposit's last mip, twice pass 0's
// resolution, they form a tent one output texel wide each way; a box one texel wide lets a moving light jump from texel to
// texel. No tap directions enter, so the deposit's own direction reaches the next pass unchanged.
vec4 SampleTent(sampler2D lightSampler, vec2 f2Uv)
{
	vec2 f2Offset = 0.375f * fwidth(f2Uv);
	vec4 f4Sum = texture(lightSampler, f2Uv + f2Offset);
	f4Sum += texture(lightSampler, f2Uv - f2Offset);
	f4Sum += texture(lightSampler, f2Uv + vec2(f2Offset.x, -f2Offset.y));
	f4Sum += texture(lightSampler, f2Uv + vec2(-f2Offset.x, f2Offset.y));
	return 0.25f * f4Sum;
}

// One tap's light of one color, weighted up when it arrived from the tap's direction so that light keeps moving away from its source.
float PushedLight(vec4 f4Ewns, vec2 f2WorldDirection, float fDirectionality)
{
	float fTotal = dot(f4Ewns, vec4(1.0f));
	// The cos^2 encoding makes this the arrival direction times sqrt(fTotal).
	vec2 f2Arrival = sqrt(f4Ewns.xz) - sqrt(f4Ewns.yw);
	// Rounding can take light that arrives straight against the tap just below zero, which the next square root and pass 0's color power cannot take.
	return max(fTotal + fDirectionality * sqrt(fTotal) * dot(f2Arrival, f2WorldDirection), 0.0f);
}

void main()
{
	// Per-pass interpolation: t=0 at pass 0 (Start values), t=1 at last pass (End values)
	float fPassIndex = pushConstantsLayout.f4Pipeline.z;
	const uint32_t uiPassIndex = uint32_t(fPassIndex);
	float fT = fPassIndex / max(globalLayout.fSpreadPassCount - 1.0f, 1.0f);

	// Interpolate spread parameters between Start and End
	float fSpreadDistance = mix(globalLayout.fSpreadDistanceStart, globalLayout.fSpreadDistanceEnd, fT);
	const bool bZeroSpreadDistance = fSpreadDistance == 0.0f;

	// Height fade: attenuate spread above base height.
	vec2 f2WorldPos = VisibleAreaToWorld(f2InTexcoord, globalLayout.f4LightingArea);
	vec2 f2ElevTexcoord = WorldToVisibleArea(vec3(f2WorldPos, 0.0f), globalLayout.visibleAreaToUv);

	float fElevation = texture(elevationSampler, f2ElevTexcoord).x;
	float fHeightT = clamp((fElevation - globalLayout.fBaseHeight) * globalLayout.fSpreadHeightEndHeightInverse, 0.0f, 1.0f);
	float fHeightFade = pow(fHeightT, globalLayout.fSpreadHeightPower) * globalLayout.fSpreadHeightMultiplier;
	float fHeightFactor = 1.0f - fHeightFade;
	fSpreadDistance *= fHeightFactor;

	// Test the uniform pre-fade radius so implicit-LOD reads stay in dynamically uniform control flow.
	if (bZeroSpreadDistance)
	{
		f4OutRed = SampleTent(redSampler, f2InTexcoord);
		f4OutGreen = SampleTent(greenSampler, f2InTexcoord);
		f4OutBlue = SampleTent(blueSampler, f2InTexcoord);
	}
	else
	{
		float fDirectionality = mix(globalLayout.fSpreadDirectionalityStart, globalLayout.fSpreadDirectionalityEnd, fT);
		float fDistanceFalloff = mix(globalLayout.fSpreadDistanceFalloffStart, globalLayout.fSpreadDistanceFalloffEnd, fT);

		// World-to-texcoord conversion: texcoord 0-1 covers the lighting area. The mapping's y scale carries the Y flip, so
		// its negation is the positive reciprocal extent.
		float fAspectRatioX = globalLayout.lightingAreaToUv.f4ScaleOffset.x;
		float fAspectRatioY = -globalLayout.lightingAreaToUv.f4ScaleOffset.y;

		f4OutRed = vec4(0.0f);
		f4OutGreen = vec4(0.0f);
		f4OutBlue = vec4(0.0f);

		// LightingUniforms.cpp precomputes the per-pass loop counts and tap weight-sum reciprocal across all rings.
		const SpreadPassNormalizationLayout passNormalization = globalLayout.pSpreadPassNormalizations[uiPassIndex];
		const uint32_t uiRingCount = passNormalization.uiRingCount;
		const uint32_t uiDirectionCountBase = passNormalization.uiDirectionCountBase;

		for (uint32_t j = 0; j < uiRingCount; ++j)
		{
			float fRingFalloff = 1.0f - fDistanceFalloff * (float(j + 1) / float(uiRingCount));

			const uint32_t uiDirectionCount = uiDirectionCountBase + j;
			const vec2 f2RingConstants = kRingConstants[clamp(uiDirectionCount, kuiMinRingDirectionCount, kuiMaxRingDirectionCount) - kuiMinRingDirectionCount];
			const float fCosStep = f2RingConstants.x;
			const float fSinStep = f2RingConstants.y;

			// Reset each ring to the pass's first tap direction to bound drift from incremental rotation.
			vec2 f2Direction = pushConstantsLayout.f4Pipeline.xy;
			for (uint32_t i = 0; i < uiDirectionCount; ++i)
			{
				// Ring distance: total reach = fSpreadDistance, more rings = denser sampling (not wider spread)
				vec2 f2Coord = f2InTexcoord + vec2(fAspectRatioX, fAspectRatioY) * (fSpreadDistance * (float(j + 1) / float(uiRingCount)) * f2Direction);

				vec2 f2WorldDirection = vec2(f2Direction.x, -f2Direction.y);
				// Each color's total re-enters the EWNS lobes by the tap's own direction, so a light spreads alike toward every angle.
				vec4 f4Lobes = fRingFalloff * LightingDepositDirectionEwns(-f2WorldDirection);
				f4OutRed += f4Lobes * PushedLight(texture(redSampler, f2Coord), f2WorldDirection, fDirectionality);
				f4OutGreen += f4Lobes * PushedLight(texture(greenSampler, f2Coord), f2WorldDirection, fDirectionality);
				f4OutBlue += f4Lobes * PushedLight(texture(blueSampler, f2Coord), f2WorldDirection, fDirectionality);

				// Advance to the next evenly-spaced direction by rotating f2Direction by one ring step.
				f2Direction = vec2(f2Direction.x * fCosStep - f2Direction.y * fSinStep,
				                   f2Direction.x * fSinStep + f2Direction.y * fCosStep);
			}
		}

		float fWeightSumInverse = passNormalization.fWeightSumInverse;
		f4OutRed *= fWeightSumInverse;
		f4OutGreen *= fWeightSumInverse;
		f4OutBlue *= fWeightSumInverse;
	}

	if (fPassIndex < 0.5f)
	{
		// One scale per color across its four lobes keeps the light's direction.
		vec3 f3Sum = vec3(dot(f4OutRed, vec4(1.0f)), dot(f4OutGreen, vec4(1.0f)), dot(f4OutBlue, vec4(1.0f)));
		float fStrongest = max(max(f3Sum.r, max(f3Sum.g, f3Sum.b)), kfEpsilon);
		vec3 f3Scale = pow(f3Sum / fStrongest, vec3(kfColorDeepenPower));
		f4OutRed *= f3Scale.r;
		f4OutGreen *= f3Scale.g;
		f4OutBlue *= f3Scale.b;
	}

	f4OutRed *= fHeightFactor;
	f4OutGreen *= fHeightFactor;
	f4OutBlue *= fHeightFactor;
}
