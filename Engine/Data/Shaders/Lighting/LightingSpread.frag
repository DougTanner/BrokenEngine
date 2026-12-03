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

// Reconstructs the signed arrival direction from cos^2 EWNS lobes (R=East +X, G=West -X, B=North -Y, A=South +Y in texcoord space)
// and projects onto f2TapDirection, normalized by the discrete N-tap ring cosine sum so every N >= 4 sums to N / pi at all angles.
float DirectionalSpreadWeight(vec4 f4Lobe, vec2 f2TapDirection, float fDirectionality, float fRingPeriod, float fRingHalfPeriod, float fRingTargetOverSin)
{
	vec4 f4Clamped = max(f4Lobe, vec4(0.0f));
	float fSum = dot(f4Clamped, vec4(1.0f));
	if (fSum <= 0.0f)
	{
		return 0.0f;
	}

	vec4 f4Root = sqrt(f4Clamped);
	vec2 f2Vec = vec2(f4Root.x - f4Root.y, f4Root.w - f4Root.z);
	float fLen = length(f2Vec);
	float fCoherence = min(fLen / sqrt(fSum), 1.0f);

	float fDirectedAlign = 0.0f;
	if (fLen > 0.0f)
	{
		float fPhi = atan(f2Vec.y, f2Vec.x);
		float fDelta = mod(0.5f * kfPi - fPhi, fRingPeriod) - fRingHalfPeriod;
		fDirectedAlign = (max(dot(f2Vec, f2TapDirection), 0.0f) / fLen) * (fRingTargetOverSin / cos(fDelta));
	}

	float fAlign = mix(1.0f / kfPi, fDirectedAlign, fCoherence);
	return mix(1.0f, fAlign, fDirectionality);
}

const uint32_t kuiMinRingDirectionCount = 4u;
const uint32_t kuiMaxRingDirectionCount = 55u;

// Precomputed per-ring (cosStep, sinStep, halfPeriod, targetOverSin) for kuiMinRingDirectionCount through kuiMaxRingDirectionCount.
const vec4 kRingConstants[52] = vec4[52](
	vec4(0.0f, 1.0f, 0.785398185f, 0.900316358f),
	vec4(0.309017003f, 0.95105654f, 0.314159274f, 0.98363167f),
	vec4(0.5f, 0.866025388f, 0.52359879f, 0.954929709f),
	vec4(0.623489797f, 0.781831503f, 0.224399477f, 0.991628587f),
	vec4(0.707106769f, 0.707106769f, 0.392699093f, 0.974495411f),
	vec4(0.766044438f, 0.642787635f, 0.17453292f, 0.994930744f),
	vec4(0.809017003f, 0.587785244f, 0.314159274f, 0.98363167f),
	vec4(0.841253519f, 0.540640831f, 0.142799661f, 0.9966048f),
	vec4(0.866025388f, 0.5f, 0.261799395f, 0.98861593f),
	vec4(0.885456026f, 0.46472317f, 0.120830484f, 0.997568429f),
	vec4(0.90096885f, 0.433883727f, 0.224399477f, 0.991628587f),
	vec4(0.91354543f, 0.406736642f, 0.104719758f, 0.998173296f),
	vec4(0.923879504f, 0.382683426f, 0.196349546f, 0.993586898f),
	vec4(0.932472229f, 0.361241668f, 0.0923997834f, 0.998577654f),
	vec4(0.939692616f, 0.342020154f, 0.17453292f, 0.994930744f),
	vec4(0.945817232f, 0.324699461f, 0.08267349f, 0.998861253f),
	vec4(0.95105654f, 0.309017003f, 0.157079637f, 0.995892763f),
	vec4(0.955572784f, 0.294755161f, 0.0747998282f, 0.999067783f),
	vec4(0.959492981f, 0.281732559f, 0.142799661f, 0.9966048f),
	vec4(0.962917268f, 0.269796759f, 0.0682954937f, 0.999222815f),
	vec4(0.965925813f, 0.258819044f, 0.130899698f, 0.997146666f),
	vec4(0.968583167f, 0.24868989f, 0.0628318563f, 0.999342203f),
	vec4(0.970941842f, 0.239315659f, 0.120830484f, 0.997568429f),
	vec4(0.973044872f, 0.230615869f, 0.0581776425f, 0.999436021f),
	vec4(0.974927902f, 0.222520933f, 0.112199739f, 0.997903228f),
	vec4(0.976620555f, 0.21497044f, 0.0541653894f, 0.999511063f),
	vec4(0.978147626f, 0.207911685f, 0.104719758f, 0.998173296f),
	vec4(0.979529917f, 0.20129852f, 0.050670851f, 0.999572158f),
	vec4(0.980785251f, 0.195090324f, 0.0981747732f, 0.99839443f),
	vec4(0.981928706f, 0.189251244f, 0.0475998893f, 0.999622405f),
	vec4(0.982973099f, 0.183749512f, 0.0923997834f, 0.998577654f),
	vec4(0.983929574f, 0.178556889f, 0.0448798947f, 0.999664307f),
	vec4(0.98480773f, 0.173648179f, 0.0872664601f, 0.998731196f),
	vec4(0.985615909f, 0.169000819f, 0.0424539559f, 0.999699652f),
	vec4(0.986361325f, 0.164594591f, 0.08267349f, 0.998861253f),
	vec4(0.987050235f, 0.160411283f, 0.0402768292f, 0.999729633f),
	vec4(0.987688363f, 0.156434461f, 0.0785398185f, 0.998972237f),
	vec4(0.988280416f, 0.152649283f, 0.0383121073f, 0.999755442f),
	vec4(0.988830805f, 0.149042264f, 0.0747998282f, 0.999067783f),
	vec4(0.989343345f, 0.145601168f, 0.0365301482f, 0.999777615f),
	vec4(0.989821434f, 0.142314836f, 0.0713998303f, 0.999150515f),
	vec4(0.990268052f, 0.139173105f, 0.0349065848f, 0.999796927f),
	vec4(0.99068594f, 0.136166647f, 0.0682954937f, 0.999222815f),
	vec4(0.991077483f, 0.133286953f, 0.0334211998f, 0.999813914f),
	vec4(0.991444886f, 0.130526185f, 0.0654498488f, 0.999286234f),
	vec4(0.991789997f, 0.127877161f, 0.0320570692f, 0.999828756f),
	vec4(0.992114723f, 0.125333235f, 0.0628318563f, 0.999342203f),
	vec4(0.992420495f, 0.122888289f, 0.0307999272f, 0.999841869f),
	vec4(0.992708862f, 0.120536678f, 0.0604152419f, 0.999391735f),
	vec4(0.992981076f, 0.118273169f, 0.0296376664f, 0.999853611f),
	vec4(0.99323833f, 0.116092913f, 0.0581776425f, 0.999436021f),
	vec4(0.993481755f, 0.11399141f, 0.0285599325f, 0.999864042f)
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

		// The CPU precomputes per-pass loop counts and the common DirectionalSpreadWeight ring weight-sum reciprocal.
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
			const float fRingHalfPeriod = f4RingConstants.z;
			const float fRingPeriod = 2.0f * fRingHalfPeriod;
			const float fRingTargetOverSin = f4RingConstants.w;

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

				f4OutRed += f4Red * (DirectionalSpreadWeight(f4Red, f2Direction, fDirectionality, fRingPeriod, fRingHalfPeriod, fRingTargetOverSin) * fRingFalloff);
				f4OutGreen += f4Green * (DirectionalSpreadWeight(f4Green, f2Direction, fDirectionality, fRingPeriod, fRingHalfPeriod, fRingTargetOverSin) * fRingFalloff);
				f4OutBlue += f4Blue * (DirectionalSpreadWeight(f4Blue, f2Direction, fDirectionality, fRingPeriod, fRingHalfPeriod, fRingTargetOverSin) * fRingFalloff);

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
