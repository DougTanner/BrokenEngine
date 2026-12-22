layout (set = 1, binding = 1) readonly buffer occupancyBuffer
{
	uint occupancy[];
};

// Active tile list: [VkDispatchIndirectCommand (3 uint32s)] [packed tile indices...]
layout (set = 1, binding = 2) buffer activeTileBuffer
{
	uint uiDispatchX;
	uint uiDispatchY;
	uint uiDispatchZ;
	uint activeTiles[];
};

layout (scalar, set = 1, binding = 3) buffer ownOccupancyBuffer
{
	uint ownOccupancy[];
};

// Appends the output tile when its own bit is set or any input tile in the Chebyshev neighborhood of the center is
// occupied. The own bit marks stale output storage that must be rewritten; clearing it lets the spread re-mark only
// nonzero output.
void SmokeOccupancyDilate(uint uiTileIndex, int iCenterX, int iCenterY, uint uiTilesX, uint uiTilesY)
{
	uint uiOwnBit = 1u << (uiTileIndex & 31);
	bool bActive = (atomicAnd(ownOccupancy[uiTileIndex >> 5], ~uiOwnBit) & uiOwnBit) != 0;
	// Each neighbor row's grid-clamped [x - r, x + r] span is one contiguous run of row-major occupancy bits, so it is
	// tested with word masks. Its at most 2r + 1 bits span at most 2 words only while r <= 16. A center that
	// SmokeOccupancyDilateRemap.comp maps far enough outside the grid leaves an empty span.
	const int iRadius = 2;
	int iMinX = max(iCenterX - iRadius, 0);
	int iMaxX = min(iCenterX + iRadius, int(uiTilesX) - 1);
	int iMinY = max(iCenterY - iRadius, 0);
	int iMaxY = min(iCenterY + iRadius, int(uiTilesY) - 1);
	for (int iNy = iMinY; iNy <= iMaxY && iMinX <= iMaxX && !bActive; ++iNy)
	{
		uint uiRowStart = uint(iNy) * uiTilesX;
		uint uiLo = uiRowStart + uint(iMinX);
		uint uiHi = uiRowStart + uint(iMaxX);
		uint uiLoMask = ~0u << (uiLo & 31u);
		uint uiHiMask = ~0u >> (31u - (uiHi & 31u));
		if ((uiLo >> 5) == (uiHi >> 5))
			bActive = (occupancy[uiLo >> 5] & uiLoMask & uiHiMask) != 0;
		else
			bActive = ((occupancy[uiLo >> 5] & uiLoMask) | (occupancy[uiHi >> 5] & uiHiMask)) != 0;
	}

	if (bActive)
	{
		uint uiSlot = atomicAdd(uiDispatchX, 1u);
		activeTiles[uiSlot] = uiTileIndex;
	}
}
