#pragma once

#include "Frame/GridCoord.h"
#include "Frame/IslandChainPlacement.h"
#include "Frame/NavBuild.h"

namespace engine
{

class IslandTerrain;

#if defined(BT_CLIENT)
struct IslandRenderQuery
{
	float fCosine = 1.0f;
	float fSine = 0.0f;
	XMFLOAT2 f2WorldPosition {};
	float fFootprintX = 0.0f;
	float fFootprintY = 0.0f;
	const uint16_t* puiHeightmapHalf = nullptr;
	int64_t iHeightmapWidth = 0;
	int64_t iHeightmapHeight = 0;
};
#endif

enum class CellStaticDataFlags : uint8_t
{
	kNavigationDataBuilt = 1ui32 << 0,
	// Empty island lists are prepared without allocating a grid.
	kTerrainPrepared = 1ui32 << 1,
};

struct CellStaticData
{
	GridCoord coordinate {};
	std::vector<IslandPlacement> islands;
	// Derived from islands + per-template NavContours. Built lazily on the per-coord
	// frame-tick thread (server-only) and refreshed when the network resends staticData,
	// so it lives outside the persisted save format. mutable lets RunFrameTick fill it
	// through the const CellStaticData& it gets from ActiveFrameReference. One NavData per
	// baked graph, index-parallel with the server's NavigationGraphSpec entries; a client cell whose static
	// data has not arrived holds an empty vector.
	mutable std::vector<NavData> navigationData;

	// A completed navigation build can have no vertices (degenerate or underwater contours), so emptiness cannot
	// signal an unbuilt cell. BuildNavigationDataIfUnbuilt on the server and ClientSessionRuntime's navigation install
	// on the client set this flag; a cell a save reload creates starts with it clear. This flag is outside the CRC and
	// save format.
	mutable common::Flags<CellStaticDataFlags> flags;

	// Derived from placements and resident heightmaps, outside persistence and CRC. Live clients prepare it
	// before publication; the server builds it with the navigation data in BuildNavigationDataIfUnbuilt, and menu
	// ticks fill it through ActiveFrameReference's const static data.
	mutable std::vector<float> elevationGrid;

#if defined(BT_CLIENT)
	// Queries for GlobalElevation (ProjectToBaseHeight), index-parallel to islands.
	// Prepared alongside elevationGrid, avoiding per-island hash lookups and trigonometry. Menu placement edits
	// clear the cache for the next synchronous tick. Derived from shared templates and never serialized.
	mutable std::vector<IslandRenderQuery> islandRenderQueries;
#endif

#if defined(BT_SERVER)
	// Writes only this cell's own members, so per-cell frame-tick threads may call it in parallel.
	void BuildNavigationDataIfUnbuilt() const;
#endif

#if defined(BT_CLIENT)
	void BuildRenderPlacementCache(const IslandTerrain& rIslandTerrain) const;
#endif
};

// Network-only compact geometry and server-built visibility; ReadNavigationData rebuilds navigation acceleration.
void WriteNavigationData(std::ostream& rStream, const std::vector<NavData>& rNavigationData);
void ReadNavigationData(std::istream& rStream, std::vector<NavData>& rNavigationData);

// Single-flight background worker for per-cell static data (server navigation/elevation; client elevation/render queries).
class CellStaticDataPreparer
{
public:

	CellStaticDataPreparer() = default;
	~CellStaticDataPreparer();

	CellStaticDataPreparer(const CellStaticDataPreparer&) = delete;
	CellStaticDataPreparer& operator=(const CellStaticDataPreparer&) = delete;
	CellStaticDataPreparer(CellStaticDataPreparer&&) = delete;
	CellStaticDataPreparer& operator=(CellStaticDataPreparer&&) = delete;

	void Start(CellStaticData staticData);
	std::optional<CellStaticData> Poll();

	std::future<CellStaticData> mFuture;
#if defined(BT_SERVER)
	bool mbDiscardResult = false;
#endif
};

} // namespace engine
