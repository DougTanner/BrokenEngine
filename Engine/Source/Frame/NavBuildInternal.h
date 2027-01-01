#pragma once

// Private geometry predicates shared by NavBuild (contour building), NavCellData
// (BuildCellNavigationData, BuildNavigationAcceleration), and NavQuery (runtime visibility and A*
// queries). Definitions stay in their owning translation units; NavBuild.h and NavQuery.h are the public API. One
// shared crossing test and one shared boundary rule prevent build/query disagreement that routes
// paths through obstacles.

namespace engine
{

struct NavData;

template<typename T>
inline std::pair<int64_t, int64_t> PolygonRange(const std::vector<T>& rPolygonOffsets, int64_t iPolygonIndex, int64_t iVertexTotal)
{
	int64_t iStart = rPolygonOffsets.at(static_cast<size_t>(iPolygonIndex));
	int64_t iEnd = (iPolygonIndex + 1 < std::ssize(rPolygonOffsets)) ? rPolygonOffsets.at(static_cast<size_t>(iPolygonIndex + 1)) : iVertexTotal;
	return {iStart, iEnd};
}

// Returns true if segments (A1,A2) and (B1,B2) properly intersect (interior crossing only, not
// endpoint touching), up to double-precision rounding. Defined in NavBuild.cpp.
bool SegmentsIntersect(XMFLOAT2 f2A1, XMFLOAT2 f2A2, XMFLOAT2 f2B1, XMFLOAT2 f2B2);

// Grid-DDA broad phase over the NavData edge CSR, defined in NavQuery.cpp.
// NavCellData.cpp shares this predicate so the visibility edges, the perimeter edges, and runtime queries agree on edge
// crossings.
bool SegmentBlockedByObstacle(XMFLOAT2 f2A, XMFLOAT2 f2B, const XMFLOAT2* pVertices, const NavData& rNavData);

// Is the point inside any obstacle polygon other than iIgnoredPolygon, an index into polygonOffsets, or -1 to ignore
// none? Per-polygon AABB broad phase over common::PointInPolygon. Defined in NavQuery.cpp; shared with
// BuildCellVisibilityGraph.
bool PointInAnyPolygon(XMFLOAT2 f2Point, const XMFLOAT2* pVertices, const NavData& rNavData, int64_t iIgnoredPolygon = -1);

} // namespace engine
