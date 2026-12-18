#pragma once

struct BeachTuning
{
	// Morphological closing radius that bridges coves and lagoons without eroding islets or headlands, in raw meters before common::IslandScale.
	float fBeachCloseRadiusMeters = 6.0f;

	// Separable smoothing radius applied to the closed land mask to round shoreline corners, in raw meters.
	float fBeachEnvelopeSmoothMeters = 3.5f;

	// Seaward beach advance from the smoothed closed shoreline, in raw meters.
	float fBeachAdvanceMeters = 1.1f;

	// Gentle sandy foreshore slope near sea level.
	float fBeachForeshoreSlope = 0.105f;

	// Subaerial berm crest height above sea level, in raw meters.
	float fBeachBermHeightMeters = 0.55f;

	// Gentle inland backshore slope behind the berm crest.
	float fBeachBackshoreSlope = 0.02f;

	// Dean equilibrium shoreface profile scale offshore of the foreshore join.
	float fBeachDeanScale = 0.50f;

	// Offshore distance from the advanced shoreline where the beach profile begins fading back to the source seabed, in raw meters.
	float fBeachOffshoreFadeStartMeters = 5.0f;

	// Offshore distance from the advanced shoreline where the beach profile reaches zero weight, in raw meters.
	float fBeachOffshoreFadeEndMeters = 12.5f;

	// Source elevation where deposit blending begins fading out into upland slopes, in raw meters.
	float fBeachHeightFadeStartMeters = 0.9f;

	// Upper source elevation ceiling; texels at or above this height are never modified, in raw meters.
	float fBeachMaxHeightMeters = 2.0f;

	// Peak submerged sandbar lift in sheltered bays, in raw meters.
	float fBeachSandbarHeightMeters = 0.10f;

	// Offshore distance from the advanced shoreline to the submerged sandbar crest, in raw meters.
	float fBeachSandbarDistanceMeters = 7.0f;

	float fCoveEmbaymentRadiusMeters = 12.0f;
	float fBayEmbaymentRadiusMeters = 36.0f;
	float fEmbaymentHeadland = 0.35f;
	float fEmbaymentBay = 0.70f;
	float fEmbaymentAdvanceHeadland = 0.30f;
	float fEmbaymentAdvanceBay = 1.50f;
	float fEmbaymentOffshoreHeadland = 0.65f;
	float fEmbaymentOffshoreBay = 1.25f;

	float fAdvanceVariation = 0.50f;
	float fOffshoreVariation = 0.12f;
	float fSlopeVariation = 0.25f;
	float fBermVariation = 0.15f;

	float fForeshoreDropMeters = 0.5f;
	float fBackshoreRiseMeters = 0.4f;
	float fBackshoreCeilingRoundMeters = 0.25f;

	float fSandbarBayMin = 0.5f;
	float fSandbarHalfWidthMeters = 6.0f;
	float fSandbarMinDepthMeters = 0.25f;

	float fSmoothBlendRadiusMeters = 0.20f;
	float fEdgeFadeMarginMeters = 4.0f;
};

inline constexpr BeachTuning kBeachTuning {};

inline constexpr char kpcBeachColorTuningFile[] = "BeachColorTuning.json";

struct BeachColorTuning
{
	float fExposureFetchMeters = 0.0f;
	float fExposureLandFillMeters = 0.0f;
	float fExposureSmoothMeters = 0.0f;
	float fRunUpExposureMinimum = 0.0f;
	float fRunUpExposureMaximum = 0.0f;

	float fRunUpHeightMeters = 0.0f;
	float fStrandlineStrength = 0.0f;
	float fStrandlinePrimaryOffsetMeters = 0.0f;
	float fStrandlineSecondaryOffsetMeters = 0.0f;
	float fStrandlineWidthMeters = 0.0f;
	float fStrandlineSecondaryStrength = 0.0f;
	float fStrandlineBreakWavelengthMeters = 0.0f;
	float fStrandlineColorRed = 0.0f;
	float fStrandlineColorGreen = 0.0f;
	float fStrandlineColorBlue = 0.0f;

	float fDampReach = 0.0f;
	float fDampDarken = 0.0f;
	float fDampEdgeNoiseAmplitude = 0.0f;
	float fDampEdgeSoftnessMeters = 0.0f;
	float fDampEdgeNoiseWavelengthMeters = 0.0f;
	float fDampNoiseWavelengthMeters = 0.0f;

	float fDuneInlandStartMeters = 0.0f;
	float fDuneInlandFullMeters = 0.0f;
	float fDuneStrength = 0.0f;
	float fDuneClumpWavelengthMeters = 0.0f;
	float fDuneSpeckleWavelengthMeters = 0.0f;
	float fDunePatchWavelengthMeters = 0.0f;
};

std::filesystem::path GetBeachColorTuningPath();
BeachColorTuning ReadBeachColorTuning(const std::filesystem::path& rTuningFile);
std::string GetBeachColorTuningFingerprint();

struct BeachPassMasks
{
	std::vector<float> geometryWeight;
	std::vector<float> colorWeight;
	// The three fields below are filled only when ApplyBeachPass runs with bEncodeTextures and does not return early, and
	// are empty otherwise. shoreDistance is raw meters, positive offshore, from the advanced shoreline where the beach
	// profile ran.
	std::vector<float> shoreDistance;
	// 0 sheltered to 1 exposed to the south-west swell.
	std::vector<float> exposure;
	// Back-beach dune clumps already removed from colorWeight, 0..1.
	std::vector<float> duneWeight;
};

// Cubic Hermite ramp from 0 to 1 over [fEdgeZero, fEdgeOne]; fEdgeZero may exceed fEdgeOne to reverse the ramp.
float Smoothstep(float fEdgeZero, float fEdgeOne, float fValue);

// Four-octave value-noise fBM in [-1, 1] over leaf-centered meters (+Y north), hashed from an integer lattice.
float BeachNoise(float fXMeters, float fYMeters, float fWavelengthMeters, uint32_t uiSeed);

// BeachNoise stretched toward the full [-1, 1] range.
float Noise(float fXMeters, float fYMeters, float fWavelengthMeters, uint32_t uiSeed);

// Noise sampled through a Noise domain warp of fWarpMeters amplitude.
float WarpedNoise(float fXMeters, float fYMeters, float fWarpWavelengthMeters, float fWarpMeters, float fWavelengthMeters, uint32_t uiSeed);

// Bilinear sample of a row-major field at texel coordinates, clamped to the field's edges.
float SampleFieldBilinear(std::span<const float> field, int64_t iWidth, int64_t iHeight, float fSampleX, float fSampleY);

// Reshapes one leaf's heights, before common::IslandScale, using a morphological-closing beach envelope,
// seaward advance, foreshore and tangent Dean shoreface profile, and subtle submerged sandbars. Texels at or above
// kBeachTuning.fBeachMaxHeightMeters are untouched, raw land is never lowered, and raised seabed stays at or above
// common::kfSeaBottomMeters. The pass is single-threaded with fixed iteration counts so output bytes are reproducible.
// bEncodeTextures also fills shoreDistance, exposure, and duneWeight, which no height reads.
BeachPassMasks ApplyBeachPass(std::span<float> elevation, int64_t iWidth, int64_t iHeight, float fMetersPerTexel, bool bEncodeTextures, const BeachColorTuning& rColorTuning);

// Signed Euclidean distance in meters to the interpolated elevation == 0 shoreline: positive offshore, zero at shoreline,
// negative inland, clamped to [common::kfShoreSdfMinInlandMeters, common::kfShoreSdfMaxMeters].
std::vector<float> ComputeSignedShoreDistance(std::span<const float> elevation, int64_t iWidth, int64_t iHeight, float fMetersPerTexel);
