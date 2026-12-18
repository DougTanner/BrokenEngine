#pragma once

#include "BeachPass.h"

struct BeachStreamPolyline
{
	float fTopHalfWidthMeters = 0.0f;
	float fShoreHalfWidthMeters = 0.0f;
	float fTipHalfWidthMeters = 0.0f;
	float fTaperExponent = 0.0f;
	float fIntensity = 0.0f;
	float fStopDepthMeters = 0.0f;
	float fShoulderK = 0.0f;
	float fAsymmetry = 0.0f;
	float fApronHalfWidthMeters = 0.0f;
	float fApronIntensity = 0.0f;
	float fTotalLengthMeters = 0.0f;
	bool bFadeInlandEnd = false;
};

struct BeachStreamSegment
{
	float fX0 = 0.0f;
	float fY0 = 0.0f;
	float fX1 = 0.0f;
	float fY1 = 0.0f;
	float fArcStartMeters = 0.0f;
	float fArcEndMeters = 0.0f;
	float fMaxRadiusSquared = 0.0f;
	int64_t iPolylineIndex = 0;
};

struct BeachStreamField
{
	int64_t iColumns = 0;
	int64_t iRows = 0;
	std::vector<BeachStreamPolyline> polylines;
	std::vector<BeachStreamSegment> segments;
	std::vector<std::vector<int64_t>> cells;
};

// Detects coastal drainage mouths from the unscaled heightmap, BeachPass masks, and route flow mask, then traces
// braided-delta main channels and secondary sub-strands into a spatial lookup grid in raw leaf meters.
BeachStreamField BuildBeachStreamField(std::span<const float> unscaledHeightmap, const BeachPassMasks& rMasks, std::span<const float> flow, int64_t iWidth, int64_t iHeight, float fMetersPerTexel);

// Shades one colour pixel's RGB channels with soft upper-beach stream aprons and tapered braided channels from rField.
// Callers must ensure !rField.polylines.empty() before calling.
void ShadeBeachStreamPixel(const BeachStreamField& rField, float fPositionXMeters, float fPositionYMeters, float fRawHeight, float fColorWeight, float fBeachOrSeabed, std::span<float, 3> pixelColor);
