#pragma once

// To tune these in the primary checkout, build and run DataPacker from Visual Studio in the Release configuration: a game
// build runs that same DataPacker.exe, and it writes its own built-in values back over the chunks of a Debug run.

// Morphological closing radius that bridges coves and lagoons without eroding islets or headlands, in raw meters before common::kfIslandScale.
inline constexpr float kfBeachCloseRadiusMeters = 6.0f;

// Separable smoothing radius applied to the closed land mask to round shoreline corners, in raw meters.
inline constexpr float kfBeachEnvelopeSmoothMeters = 3.5f;

// Seaward beach advance from the smoothed closed shoreline, in raw meters.
inline constexpr float kfBeachAdvanceMeters = 1.1f;

// Gentle sandy foreshore slope near sea level.
inline constexpr float kfBeachForeshoreSlope = 0.105f;

// Subaerial berm crest height above sea level, in raw meters.
inline constexpr float kfBeachBermHeightMeters = 0.55f;

// Gentle inland backshore slope behind the berm crest.
inline constexpr float kfBeachBackshoreSlope = 0.02f;

// Dean equilibrium shoreface profile scale offshore of the foreshore join.
inline constexpr float kfBeachDeanScale = 0.50f;

// Offshore distance from the advanced shoreline where the beach profile begins fading back to the source seabed, in raw meters.
inline constexpr float kfBeachOffshoreFadeStartMeters = 5.0f;

// Offshore distance from the advanced shoreline where the beach profile reaches zero weight, in raw meters.
inline constexpr float kfBeachOffshoreFadeEndMeters = 12.5f;

// Source elevation where deposit blending begins fading out into upland slopes, in raw meters.
inline constexpr float kfBeachHeightFadeStartMeters = 0.9f;

// Upper source elevation ceiling; texels at or above this height are never modified, in raw meters.
inline constexpr float kfBeachMaxHeightMeters = 2.0f;

// Peak submerged sandbar lift in sheltered bays, in raw meters.
inline constexpr float kfBeachSandbarHeightMeters = 0.10f;

// Offshore distance from the advanced shoreline to the submerged sandbar crest, in raw meters.
inline constexpr float kfBeachSandbarDistanceMeters = 7.0f;

struct BeachPassMasks
{
	std::vector<float> geometryWeight;
	std::vector<float> colorWeight;
};

// Cubic Hermite ramp from 0 to 1 over [fEdgeZero, fEdgeOne]; fEdgeZero may exceed fEdgeOne to reverse the ramp.
float Smoothstep(float fEdgeZero, float fEdgeOne, float fValue);

// Reshapes one leaf's heights, before common::kfIslandScale, using a deposit-first morphological-closing beach envelope,
// seaward advance, foreshore and tangent Dean shoreface profile, and subtle submerged sandbars. Texels at or above
// kfBeachMaxHeightMeters are untouched, raw land is never lowered, and raised seabed stays at or above
// common::kfSeaBottomMeters. The pass is single-threaded with fixed iteration counts so output bytes are reproducible.
BeachPassMasks ApplyBeachPass(std::span<float> elevation, int64_t iWidth, int64_t iHeight, float fMetersPerTexel);

// Signed Euclidean distance in meters to the interpolated elevation == 0 shoreline: positive offshore, zero at shoreline,
// negative inland, clamped to [common::kfShoreSdfMinInlandMeters, common::kfShoreSdfMaxMeters].
std::vector<float> ComputeSignedShoreDistance(std::span<const float> elevation, int64_t iWidth, int64_t iHeight, float fMetersPerTexel);

// Deterministic lowercase hex SHA-256 fingerprint over all kfBeach* tuning constants.
std::string GetBeachPassFingerprint();
