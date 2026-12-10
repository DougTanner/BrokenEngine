#pragma once

namespace engine
{

// Axial coordinates of a hexagonal cell: kCellDirections lists the q and r delta to each edge neighbour.
struct GridCoord
{
	int32_t iQ = 0;
	int32_t iR = 0;

	constexpr bool operator==(const GridCoord&) const = default;

	constexpr uint64_t ToKey() const
	{
		return (static_cast<uint64_t>(static_cast<uint32_t>(iQ)) << 32) |
		        static_cast<uint64_t>(static_cast<uint32_t>(iR));
	}

	static constexpr GridCoord FromKey(uint64_t uiKey)
	{
		return {.iQ = static_cast<int32_t>(uiKey >> 32), .iR = static_cast<int32_t>(uiKey)};
	}

	common::crc_t Crc() const
	{
		return common::Crc(ToKey());
	}

	void Write(std::ostream& rStream) const
	{
		common::Write(rStream, iQ);
		common::Write(rStream, iR);
	}

	void Read(std::istream& rStream)
	{
		common::Read(rStream, iQ);
		common::Read(rStream, iR);
	}
};

inline constexpr GridCoord kOriginCoordinate {.iQ = 0, .iR = 0};

inline constexpr common::HexDirections kCellDirections = common::MakeHexDirections(game::kfCellApothem);

// Half extents of the cell's bounding rectangle, which the collision and pusher grids span.
inline constexpr float kfCellHalfWidth = kCellDirections.f2HalfExtents.x;
inline constexpr float kfCellHalfHeight = kCellDirections.f2HalfExtents.y;

// Half extents of the elevation grid: the bounding rectangle grown by game::kfCellLandMarginMeters, how far past its
// hexagon a cell lists island hulls and keeps their elevation, so a query at the edge sees the land across it.
inline constexpr float kfElevationGridHalfWidth = kfCellHalfWidth + game::kfCellLandMarginMeters;
inline constexpr float kfElevationGridHalfHeight = kfCellHalfHeight + game::kfCellLandMarginMeters;

// Per-cell elevation grids hold game::kiElevationGridDimension squared floats spanning that rectangle.
// CellElevationSampler::Sample quantizes queries to these sample centers; IslandTerrain::BuildElevationGrid fills the
// grid.
inline constexpr float kfGridPitchX = 2.0f * kfElevationGridHalfWidth / static_cast<float>(game::kiElevationGridDimension);
inline constexpr float kfGridPitchY = 2.0f * kfElevationGridHalfHeight / static_cast<float>(game::kiElevationGridDimension);
inline constexpr float kfCellOriginX = -kfElevationGridHalfWidth;
inline constexpr float kfCellOriginY = -kfElevationGridHalfHeight;

inline constexpr bool IsInsideElevationGrid(float fGridX, float fGridY)
{
	return fGridX >= 0.0f && fGridX < static_cast<float>(game::kiElevationGridDimension) && fGridY >= 0.0f && fGridY < static_cast<float>(game::kiElevationGridDimension);
}

#if defined(BT_CLIENT)
// Client-only presentation basis: the cell a value's positions are local to, plus the offset from the camera
// cell's origin to that cell's origin. coordinate answers cross-cell queries such as GlobalElevation, which need
// the cell identity rather than the offset. The offset is the center offset of the two cells' axial delta, computed
// from the float lattice basis, so it is deterministic for a given pair of cells.
struct RenderBasis
{
	GridCoord coordinate {};
	XMFLOAT2 f2Offset {};
};

// Move a position that is local to rBasis.coordinate into the camera cell's frame. Height is untouched: the offset
// is planar.
inline XMVECTOR XM_CALLCONV Rebase(const RenderBasis& rBasis, FXMVECTOR vecLocalPosition)
{
	return XMVectorAdd(vecLocalPosition, XMVectorSet(rBasis.f2Offset.x, rBasis.f2Offset.y, 0.0f, 0.0f));
}
#endif

// Pre-mix coordinate.ToKey() into a 32-bit seed where both q and r bits influence the result.
// Required because ToKey() packs q into bits 32-63: a naive `static_cast<uint32_t>(key)` would
// drop q entirely. The 64-bit multiply spreads every input bit through the upper half of the
// product, and the distinct multiplier per use case decorrelates offset and rotation streams.
// RandomEngine's constructor then runs full splitmix64 on the 32-bit seed to produce its state.
inline constexpr uint32_t SeedFromGridCoordinate(GridCoord coordinate, uint64_t uiMultiplier)
{
	return static_cast<uint32_t>((coordinate.ToKey() * uiMultiplier) >> 32);
}

} // namespace engine

template<>
struct std::hash<engine::GridCoord>
{
	std::size_t operator()(const engine::GridCoord& rCoordinate) const noexcept
	{
		return std::hash<uint64_t> {}(rCoordinate.ToKey());
	}
};
