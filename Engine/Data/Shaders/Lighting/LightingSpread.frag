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
layout (location = 3) out vec4 f4OutRedSpread;
layout (location = 4) out vec4 f4OutGreenSpread;
layout (location = 5) out vec4 f4OutBlueSpread;

// Reinhard compression preserves hue and EWNS lobe proportions using a rotationally invariant scalar EWNS energy. Zero strength leaves RGB unchanged, and zero RGB stays zero.
void CompressHuePreserving(inout vec4 f4Red, inout vec4 f4Green, inout vec4 f4Blue, float fCompress)
{
	// Equal EWNS lobe weights scale compression strength without per-lobe angular bias.
	float fAverageLobe = max(dot(f4Red + f4Green + f4Blue, vec4(0.3f)) * (1.0f / 3.0f), 0.0f);
	float fRatio = 1.0f / (1.0f + fAverageLobe * fCompress);
	f4Red *= fRatio;
	f4Green *= fRatio;
	f4Blue *= fRatio;
}

const uint32_t kuiMinRingDirectionCount = 4u;
const uint32_t kuiMaxRingDirectionCount = 55u;

// Precomputed per-ring (cosStep, sinStep, scaleEW, scaleNS) for kuiMinRingDirectionCount through kuiMaxRingDirectionCount.
const vec4 kRingConstants[52] = vec4[52](
	vec4(0.0f, 1.0f, 1.27323949f, 1.27323949f),
	vec4(0.309017003f, 0.95105654f, 0.98363167f, 1.03425157f),
	vec4(0.5f, 0.866025388f, 0.95492965f, 1.10265779f),
	vec4(0.623489797f, 0.781831503f, 0.991628587f, 1.01713014f),
	vec4(0.707106769f, 0.707106769f, 1.05478621f, 1.05478621f),
	vec4(0.766044438f, 0.642787635f, 0.994930744f, 1.01027918f),
	vec4(0.809017003f, 0.587785244f, 0.98363167f, 1.03425157f),
	vec4(0.841253519f, 0.540640831f, 0.99660486f, 1.0068531f),
	vec4(0.866025388f, 0.5f, 1.02349055f, 1.02349055f),
	vec4(0.885456026f, 0.46472317f, 0.997568429f, 1.00489521f),
	vec4(0.90096885f, 0.433883727f, 0.991628587f, 1.01713014f),
	vec4(0.91354543f, 0.406736642f, 0.998173296f, 1.00367153f),
	vec4(0.923879504f, 0.382683426f, 1.01305234f, 1.01305234f),
	vec4(0.932472229f, 0.361241668f, 0.998577654f, 1.00285566f),
	vec4(0.939692616f, 0.342020154f, 0.994930744f, 1.01027918f),
	vec4(0.945817232f, 0.324699461f, 0.998861253f, 1.00228453f),
	vec4(0.95105654f, 0.309017003f, 1.00830662f, 1.00830662f),
	vec4(0.955572784f, 0.294755161f, 0.999067783f, 1.0018692f),
	vec4(0.959492981f, 0.281732559f, 0.99660486f, 1.0068531f),
	vec4(0.962917268f, 0.269796759f, 0.999222815f, 1.00155771f),
	vec4(0.965925813f, 0.258819044f, 1.00575101f, 1.00575101f),
	vec4(0.968583167f, 0.24868989f, 0.999342144f, 1.00131798f),
	vec4(0.970941842f, 0.239315659f, 0.997568429f, 1.00489521f),
	vec4(0.973044872f, 0.230615869f, 0.999435961f, 1.00112975f),
	vec4(0.974927902f, 0.222520933f, 1.00421751f, 1.00421751f),
	vec4(0.976620555f, 0.21497044f, 0.999511063f, 1.00097907f),
	vec4(0.978147626f, 0.207911685f, 0.998173296f, 1.00367153f),
	vec4(0.979529917f, 0.20129852f, 0.999572158f, 1.00085676f),
	vec4(0.980785251f, 0.195090324f, 1.00322521f, 1.00322521f),
	vec4(0.981928706f, 0.189251244f, 0.999622405f, 1.00075591f),
	vec4(0.982973099f, 0.183749512f, 0.998577654f, 1.00285566f),
	vec4(0.983929574f, 0.178556889f, 0.999664307f, 1.00067198f),
	vec4(0.98480773f, 0.173648179f, 1.00254619f, 1.00254619f),
	vec4(0.985615909f, 0.169000819f, 0.999699652f, 1.00060117f),
	vec4(0.986361325f, 0.164594591f, 0.998861253f, 1.00228453f),
	vec4(0.987050235f, 0.160411283f, 0.999729633f, 1.00054109f),
	vec4(0.987688363f, 0.156434461f, 1.00206125f, 1.00206125f),
	vec4(0.988280416f, 0.152649283f, 0.999755383f, 1.00048959f),
	vec4(0.988830805f, 0.149042264f, 0.999067783f, 1.0018692f),
	vec4(0.989343345f, 0.145601168f, 0.999777615f, 1.00044501f),
	vec4(0.989821434f, 0.142314836f, 1.00170279f, 1.00170279f),
	vec4(0.990268052f, 0.139173105f, 0.999796927f, 1.00040638f),
	vec4(0.99068594f, 0.136166647f, 0.999222815f, 1.00155771f),
	vec4(0.991077483f, 0.133286953f, 0.999813855f, 1.00037253f),
	vec4(0.991444886f, 0.130526185f, 1.00143039f, 1.00143039f),
	vec4(0.991789997f, 0.127877161f, 0.999828756f, 1.00034273f),
	vec4(0.992114723f, 0.125333235f, 0.999342144f, 1.00131798f),
	vec4(0.992420495f, 0.122888289f, 0.999841928f, 1.00031638f),
	vec4(0.992708862f, 0.120536678f, 1.00121844f, 1.00121844f),
	vec4(0.992981076f, 0.118273169f, 0.999853611f, 1.0002929f),
	vec4(0.99323833f, 0.116092913f, 0.999435961f, 1.00112975f),
	vec4(0.993481755f, 0.11399141f, 0.999864042f, 1.00027204f)
);

void main()
{
	// Per-pass interpolation: t=0 at pass 0 (Start values), t=1 at last pass (End values)
	float fPassIndex = pushConstantsLayout.f4Pipeline.z;
	const uint32_t uiPassIndex = uint32_t(fPassIndex);
	float fT = fPassIndex / max(globalLayout.fSpreadPassCount - 1.0f, 1.0f);

	// Interpolate spread parameters between Start and End
	float fSpreadDistance = mix(globalLayout.fSpreadDistanceStart, globalLayout.fSpreadDistanceEnd, fT);
	const bool bZeroSpreadDistance = fSpreadDistance == 0.0f;
	float fDecay = mix(globalLayout.fSpreadDecayStart, globalLayout.fSpreadDecayEnd, fT);
	float fAccumulationDecay = mix(globalLayout.fSpreadAccumulationDecayStart, globalLayout.fSpreadAccumulationDecayEnd, fT);
	float fOutputCompress = mix(globalLayout.fSpreadOutputCompressStart, globalLayout.fSpreadOutputCompressEnd, fT);

	// Height fade: attenuate spread above base height.
	vec2 f2WorldPos = VisibleAreaToWorld(f2InTexcoord, globalLayout.f4LightingArea);
	vec2 f2ElevTexcoord = WorldToVisibleArea(vec3(f2WorldPos, 0.0f), globalLayout.visibleAreaToUv);

	float fElevation = texture(elevationSampler, f2ElevTexcoord).x;
	float fHeightT = clamp((fElevation - globalLayout.fBaseHeight) * globalLayout.fSpreadHeightEndHeightInverse, 0.0f, 1.0f);
	float fHeightFade = pow(fHeightT, globalLayout.fSpreadHeightPower) * globalLayout.fSpreadHeightMultiplier;
	fSpreadDistance *= 1.0f - fHeightFade;
	fDecay *= 1.0f - fHeightFade;

	// Test the uniform pre-fade radius so implicit-LOD reads stay in dynamically uniform control flow.
	if (bZeroSpreadDistance)
	{
		// Identical zero-radius taps normalize to identity for lit colors and zero for empty colors.
		f4OutRed = texture(redSampler, f2InTexcoord);
		f4OutGreen = texture(greenSampler, f2InTexcoord);
		f4OutBlue = texture(blueSampler, f2InTexcoord);

		if (fPassIndex < 0.5f)
		{
			CompressHuePreserving(f4OutRed, f4OutGreen, f4OutBlue, globalLayout.fLightingDepositCompress);
		}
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

		// LightingUniforms.cpp precomputes the per-pass loop counts and directional weight-sum reciprocal across all rings.
		const SpreadPassNormalizationLayout passNormalization = globalLayout.pSpreadPassNormalizations[uiPassIndex];
		const uint32_t uiRingCount = passNormalization.uiRingCount;
		const uint32_t uiDirectionCountBase = passNormalization.uiDirectionCountBase;

		for (uint32_t j = 0; j < uiRingCount; ++j)
		{
			float fRingFalloff = 1.0f - fDistanceFalloff * (float(j + 1) / float(uiRingCount));

			const uint32_t uiDirectionCount = uiDirectionCountBase + j;
			const vec4 f4RingConstants = kRingConstants[clamp(uiDirectionCount, kuiMinRingDirectionCount, kuiMaxRingDirectionCount) - kuiMinRingDirectionCount];
			const float fCosStep = f4RingConstants.x;
			const float fSinStep = f4RingConstants.y;
			const vec4 f4RingScale = f4RingConstants.zzww;

			// Reset each ring to the positive-X unit vector to bound drift from incremental rotation.
			vec2 f2Direction = vec2(1.0f, 0.0f);
			for (uint32_t i = 0; i < uiDirectionCount; ++i)
			{
				// Ring distance: total reach = fSpreadDistance, more rings = denser sampling (not wider spread)
				vec2 f2Coord = f2InTexcoord + vec2(fAspectRatioX, fAspectRatioY) * (fSpreadDistance * (float(j + 1) / float(uiRingCount)) * f2Direction);

				vec4 f4Red = texture(redSampler, f2Coord);
				vec4 f4Green = texture(greenSampler, f2Coord);
				vec4 f4Blue = texture(blueSampler, f2Coord);

				// Pass 0 compresses deposit samples before directional weighting.
				if (fPassIndex < 0.5f)
				{
					CompressHuePreserving(f4Red, f4Green, f4Blue, globalLayout.fLightingDepositCompress);
				}

				// Weight each EWNS lobe (+x, -x, -y, +y in texcoord space) along f2Direction so each lobe sums to N / pi per ring.
				vec4 f4DirectedAlign = max(vec4(f2Direction.x, -f2Direction.x, -f2Direction.y, f2Direction.y), vec4(0.0f)) * f4RingScale;
				vec4 f4SpreadWeight = mix(vec4(1.0f), f4DirectedAlign, fDirectionality) * fRingFalloff;
				f4OutRed += f4Red * f4SpreadWeight;
				f4OutGreen += f4Green * f4SpreadWeight;
				f4OutBlue += f4Blue * f4SpreadWeight;

				// Advance to the next evenly-spaced direction by rotating f2Direction by one ring step.
				f2Direction = vec2(f2Direction.x * fCosStep - f2Direction.y * fSinStep,
				                   f2Direction.x * fSinStep + f2Direction.y * fCosStep);
			}
		}

		float fWeightSumInverse = passNormalization.f2WeightSumInverse.x;
		f4OutRed *= fWeightSumInverse;
		f4OutGreen *= fWeightSumInverse;
		f4OutBlue *= fWeightSumInverse;
	}

	f4OutRed *= fDecay;
	f4OutGreen *= fDecay;
	f4OutBlue *= fDecay;

	// Per-pass output Reinhard compression across scalar EWNS energy; identity when fOutputCompress == 0.
	CompressHuePreserving(f4OutRed, f4OutGreen, f4OutBlue, fOutputCompress);

	// Spread-only outputs: pre-accumulation snapshot, weighted by the per-pass curve, read by LightCombine
	float fCurveWeight = globalLayout.pfCombineCurvePoints[uiPassIndex];
	f4OutRedSpread = f4OutRed * fCurveWeight;
	f4OutGreenSpread = f4OutGreen * fCurveWeight;
	f4OutBlueSpread = f4OutBlue * fCurveWeight;

	// Accumulate: add source pixel value to carry forward through passes (skip first pass — deposit already sampled)
	if (fPassIndex > 0.0f)
	{
		f4OutRed += fAccumulationDecay * texture(redSampler, f2InTexcoord);
		f4OutGreen += fAccumulationDecay * texture(greenSampler, f2InTexcoord);
		f4OutBlue += fAccumulationDecay * texture(blueSampler, f2InTexcoord);
	}
}
