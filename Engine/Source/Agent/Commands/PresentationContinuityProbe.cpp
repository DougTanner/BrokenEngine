#include "Pch.h"

#if defined(BT_CLIENT)

#include "Agent/Commands/PresentationContinuityProbe.h"

#include "Agent/AgentCommandsShared.h"

namespace engine
{

static nlohmann::json OriginJson(XMFLOAT2 f2Origin)
{
	return nlohmann::json::array({f2Origin.x, f2Origin.y});
}

static nlohmann::json AreaJson(const XMFLOAT4& rf4Area)
{
	return nlohmann::json::array({rf4Area.x, rf4Area.y, rf4Area.z, rf4Area.w});
}

static nlohmann::json RetainedAreaJson(const RetainedAreaReport& rReport)
{
	return nlohmann::json
	{
		{"currentArea", AreaJson(rReport.f4CurrentArea)},
		{"previousArea", AreaJson(rReport.f4PreviousArea)},
	};
}

static nlohmann::json LatticeJson(const LatticeReport& rReport)
{
	return nlohmann::json
	{
		{"exponent", rReport.iExponent},
		{"anchor", nlohmann::json::array({rReport.puiAnchor[0], rReport.puiAnchor[1]})},
		{"remainder", OriginJson(rReport.f2Remainder)},
	};
}

// presentation_continuity_probe: report what the last published render frame sent for water phase reduction, for each
// retained-history owner, and for each patch lattice, so the harness can observe continuity across a camera cell change.
void CommandPresentationContinuityProbe(const nlohmann::json& rParameters, nlohmann::json& rResult)
{
	if (!rParameters.empty())
	{
		throw std::runtime_error("presentation_continuity_probe requires empty params");
	}

	const PresentationContinuitySnapshot& rSnapshot = gPresentationContinuity;
	rResult["publishedFrames"] = rSnapshot.iPublishedFrames;
	rResult["basisCoord"] = AgentCoordinateJson(rSnapshot.cameraBasisCoordinate);
	rResult["water"] =
	{
		{"origin", OriginJson(rSnapshot.f2WaterOrigin)},
		{"reducedNoiseOrigins", nlohmann::json::array({OriginJson(rSnapshot.pf2ReducedNoiseOrigins[0]), OriginJson(rSnapshot.pf2ReducedNoiseOrigins[1])})},
		{"noiseFrequencies", nlohmann::json::array({rSnapshot.pfNoiseFrequencies[0], rSnapshot.pfNoiseFrequencies[1]})},
	};
	for (float fScale : rSnapshot.pfNormalScales)
	{
		rResult["water"]["normalScales"].push_back(fScale);
	}
	for (const XMFLOAT2& rf2Phase : rSnapshot.pf2NormalPhases)
	{
		rResult["water"]["normalPhases"].push_back(OriginJson(rf2Phase));
	}
	rResult["shadow"] = RetainedAreaJson(rSnapshot.shadow);
	rResult["objectShadowArea"] = AreaJson(rSnapshot.f4ObjectShadowArea);
	rResult["lighting"] = RetainedAreaJson(rSnapshot.lighting);
	rResult["smoke"] = RetainedAreaJson(rSnapshot.smoke);
	rResult["waterFoam"] = RetainedAreaJson(rSnapshot.waterFoam);
	rResult["lattices"] =
	{
		{"waterNormalOneOctaveOne", LatticeJson(rSnapshot.pWaterNormalLattices[0])},
		{"waterNormalTwoOctaveOne", LatticeJson(rSnapshot.pWaterNormalLattices[1])},
		{"waterNormalThreeOctaveOne", LatticeJson(rSnapshot.pWaterNormalLattices[2])},
		{"waterColorNoiseOne", LatticeJson(rSnapshot.pWaterColorNoiseLattices[0])},
		{"waterColorNoiseTwo", LatticeJson(rSnapshot.pWaterColorNoiseLattices[1])},
		{"foamColor", LatticeJson(rSnapshot.waterFoamTextureLattice)},
		{"foamBreakup", LatticeJson(rSnapshot.waterFoamBreakupLattice)},
	};
	rResult["beach"] =
	{
		{"wavePhases", nlohmann::json::array({rSnapshot.beach.pfWavePhases[0], rSnapshot.beach.pfWavePhases[1], rSnapshot.beach.pfWavePhases[2], rSnapshot.beach.pfWavePhases[3]})},
		{"setPhase", rSnapshot.beach.fSetPhase},
		{"highWaterSeconds", rSnapshot.beach.fHighWaterSeconds},
		{"lastDeltaSeconds", rSnapshot.beach.fLastDeltaSeconds},
		{"rewound", rSnapshot.beach.bRewound},
		{"waveRates", nlohmann::json::array({rSnapshot.beach.pfWaveRates[0], rSnapshot.beach.pfWaveRates[1], rSnapshot.beach.pfWaveRates[2], rSnapshot.beach.pfWaveRates[3]})},
		{"setRate", rSnapshot.beach.fSetRate},
		{"noiseOriginBase", nlohmann::json::array({rSnapshot.beach.piNoiseOriginBase[0], rSnapshot.beach.piNoiseOriginBase[1]})},
		{"noiseOriginFraction", OriginJson(rSnapshot.beach.f2NoiseOriginFraction)},
		{"reducedNoiseOrigin", OriginJson(rSnapshot.beach.f2ReducedNoiseOrigin)},
		{"noiseFrequency", rSnapshot.beach.fNoiseFrequency},
		{"noiseWrapPeriod", rSnapshot.beach.iNoiseWrapPeriod},
	};
}

} // namespace engine

#endif // defined(BT_CLIENT)
