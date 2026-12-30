#pragma once

#if defined(BT_CLIENT)

namespace engine
{

struct HoveredCell
{
	GridCoord coordinate {};
	ImVec2 vScreenCenter {};
};

// Full-screen map overlay: an opaque background, each shown cell's islands as top-down pictures from the font atlas, and
// the world's cell hexagons, projected through the live camera, all at the map opacity.
class MapScreen
{
public:

	void Render();

	// The drawing steps of RenderMap, in this order: a later cell's outline or island picture would cover a dot or label
	// drawn before it.
	// Draws the background and every shown cell, and returns the cell under the mouse; optionalUnhoverable is never hovered.
	std::optional<HoveredCell> RenderCells(std::optional<GridCoord> optionalUnhoverable = std::nullopt);
	// rColor's alpha is replaced by the map opacity.
	void RenderDot(GridCoord coordinate, XMFLOAT2 f2Position, const ImVec4& rColor);
	void RenderHoverLabel(const HoveredCell& rHoveredCell);

	// One font-atlas rect per island template, indexed by IslandTemplate::iTemplateArrayIndex; added on the first open.
	std::vector<ImFontAtlasRectId> mThumbnailRectIds;

	// Client-generated placements of each shown cell while the map opacity is above zero. Held in std::optional so
	// the implicit constructor allocates nothing: a default-constructed std::unordered_map allocates.
	std::optional<std::unordered_map<GridCoord, std::vector<IslandPlacement>>> mOptionalCellPlacements;
};

} // namespace engine

#endif // defined(BT_CLIENT)
