#include "Frame/IslandChainPlacement.h"
#include "Frame/IslandTerrain.h"
#include "NavBuild.h"
#include "NavBuildInternal.h"

namespace engine
{

#if defined(BT_SERVER)

// Proper intersections between non-adjacent edges indicate self-intersecting contours.
// Cross-placement overlap is allowed: BuildCellVisibilityGraph and runtime queries test every polygon
// in the shared cell-local frame. This O(edges^2) diagnostic is enabled by kbDebugNavigationCrossingCheck.
static void DebugCheckCrossingEdges([[maybe_unused]] const NavData& rNavigationData)
{
	if constexpr (kbDebugNavigationCrossingCheck)
	{
		int64_t iVertexCount = std::ssize(rNavigationData.vertices);
		int64_t iPolygonCount = std::ssize(rNavigationData.polygonOffsets);
		for (int64_t i = 0; i < iPolygonCount; ++i)
		{
			auto [iStartA, iEndA] = std::pair<int64_t, int64_t> {PolygonRange(rNavigationData.polygonOffsets, i, iVertexCount)};
			int64_t iCountA = iEndA - iStartA;

			for (int64_t j = 0; j < iCountA; ++j)
			{
				int64_t iA0 = iStartA + j;
				int64_t iA1 = iStartA + ((j + 1) % iCountA);
				XMFLOAT2 f2A0 = rNavigationData.vertices.at(static_cast<size_t>(iA0));
				XMFLOAT2 f2A1 = rNavigationData.vertices.at(static_cast<size_t>(iA1));

				for (int64_t k = i; k < iPolygonCount; ++k)
				{
					auto [iStartB, iEndB] = std::pair<int64_t, int64_t> {PolygonRange(rNavigationData.polygonOffsets, k, iVertexCount)};
					int64_t iCountB = iEndB - iStartB;

					int64_t iFirstEdgeB = (k == i) ? (j + 1) : 0;
					for (int64_t l = iFirstEdgeB; l < iCountB; ++l)
					{
						int64_t iB0 = iStartB + l;
						int64_t iB1 = iStartB + ((l + 1) % iCountB);
						XMFLOAT2 f2B0 = rNavigationData.vertices.at(static_cast<size_t>(iB0));
						XMFLOAT2 f2B1 = rNavigationData.vertices.at(static_cast<size_t>(iB1));

						if (SegmentsIntersect(f2A0, f2A1, f2B0, f2B1))
						{
							LOG(kNavData, kError, "[DEBUG-nav-crossing] NavData crossing polygon edges: polyA={} edgeA=({}->{}) ({} {})-({} {}) | polyB={} edgeB=({}->{}) ({} {})-({} {})", i, iA0, iA1, common::Wb(f2A0.x, 4), common::Wb(f2A0.y, 4), common::Wb(f2A1.x, 4), common::Wb(f2A1.y, 4), k, iB0, iB1, common::Wb(f2B0.x, 4), common::Wb(f2B0.y, 4), common::Wb(f2B1.x, 4), common::Wb(f2B1.y, 4));
							DEBUG_BREAK();
						}
					}
				}
			}
		}
	}
}

#endif // BT_SERVER

// Bounds, perimeter edges, and edge grid (CSR), which buckets each obstacle edge into every cell its AABB
// overlaps (conservative). Requires nonempty vertices and empty derived state. The gridEdges fill is
// cursor-driven, so its insertion order must be preserved verbatim — the rebuild is deterministic on
// both client and server, and the broad phase feeds A* steering CRC'd positions.
static void BuildNavigationEdgeGrid(NavData& rNavigationData)
{
	int64_t iVertexCount = std::ssize(rNavigationData.vertices);
	int64_t iPolygonCount = std::ssize(rNavigationData.polygonOffsets);

	// The vertex bounds define the edge-grid domain.
	float fMinX = std::numeric_limits<float>::max();
	float fMinY = std::numeric_limits<float>::max();
	float fMaxX = std::numeric_limits<float>::lowest();
	float fMaxY = std::numeric_limits<float>::lowest();
	for (const XMFLOAT2& rVertex : rNavigationData.vertices)
	{
		fMinX = std::min(fMinX, rVertex.x);
		fMinY = std::min(fMinY, rVertex.y);
		fMaxX = std::max(fMaxX, rVertex.x);
		fMaxY = std::max(fMaxY, rVertex.y);
	}
	rNavigationData.f2GridMinimum = {fMinX, fMinY};
	rNavigationData.f2GridMaximum = {fMaxX, fMaxY};

	rNavigationData.polygonMinimum.resize(static_cast<size_t>(iPolygonCount));
	rNavigationData.polygonMaximum.resize(static_cast<size_t>(iPolygonCount));
	rNavigationData.edgeA.reserve(static_cast<size_t>(iVertexCount));
	rNavigationData.edgeB.reserve(static_cast<size_t>(iVertexCount));
	for (int64_t i = 0; i < iPolygonCount; ++i)
	{
		auto [iStart, iEnd] = std::pair<int64_t, int64_t> {PolygonRange(rNavigationData.polygonOffsets, i, iVertexCount)};
		int64_t iCount = iEnd - iStart;

		float fPolygonMinX = std::numeric_limits<float>::max();
		float fPolygonMinY = std::numeric_limits<float>::max();
		float fPolygonMaxX = std::numeric_limits<float>::lowest();
		float fPolygonMaxY = std::numeric_limits<float>::lowest();
		for (int64_t j = 0; j < iCount; ++j)
		{
			const XMFLOAT2& rVertex = rNavigationData.vertices.at(static_cast<size_t>(iStart + j));
			fPolygonMinX = std::min(fPolygonMinX, rVertex.x);
			fPolygonMinY = std::min(fPolygonMinY, rVertex.y);
			fPolygonMaxX = std::max(fPolygonMaxX, rVertex.x);
			fPolygonMaxY = std::max(fPolygonMaxY, rVertex.y);

			rNavigationData.edgeA.push_back(iStart + j);
			rNavigationData.edgeB.push_back(iStart + ((j + 1) % iCount));
		}
		rNavigationData.polygonMinimum.at(static_cast<size_t>(i)) = {fPolygonMinX, fPolygonMinY};
		rNavigationData.polygonMaximum.at(static_cast<size_t>(i)) = {fPolygonMaxX, fPolygonMaxY};
	}

	int64_t iEdgeCount = std::ssize(rNavigationData.edgeA);
	int64_t iCellCount = kiNavZonesX * kiNavZonesY;

	auto EdgeCellRange = [&](int64_t iEdge, int64_t& riCellXMin, int64_t& riCellXMax, int64_t& riCellYMin, int64_t& riCellYMax)
	{
		const XMFLOAT2& rA = rNavigationData.vertices.at(static_cast<size_t>(rNavigationData.edgeA.at(static_cast<size_t>(iEdge))));
		const XMFLOAT2& rB = rNavigationData.vertices.at(static_cast<size_t>(rNavigationData.edgeB.at(static_cast<size_t>(iEdge))));
		riCellXMin = NavGridCell(std::min(rA.x, rB.x), fMinX, fMaxX, kiNavZonesX);
		riCellXMax = NavGridCell(std::max(rA.x, rB.x), fMinX, fMaxX, kiNavZonesX);
		riCellYMin = NavGridCell(std::min(rA.y, rB.y), fMinY, fMaxY, kiNavZonesY);
		riCellYMax = NavGridCell(std::max(rA.y, rB.y), fMinY, fMaxY, kiNavZonesY);
	};

	std::vector<int64_t> gridCounts(static_cast<size_t>(iCellCount), 0);
	for (int64_t i = 0; i < iEdgeCount; ++i)
	{
		int64_t iCellXMin = 0;
		int64_t iCellXMax = 0;
		int64_t iCellYMin = 0;
		int64_t iCellYMax = 0;
		EdgeCellRange(i, iCellXMin, iCellXMax, iCellYMin, iCellYMax);
		for (int64_t j = iCellYMin; j <= iCellYMax; ++j)
		{
			for (int64_t k = iCellXMin; k <= iCellXMax; ++k)
			{
				++gridCounts.at(static_cast<size_t>(j * kiNavZonesX + k));
			}
		}
	}

	rNavigationData.gridEdgeOffsets.resize(static_cast<size_t>(iCellCount) + 1);
	rNavigationData.gridEdgeOffsets.at(0) = 0;
	for (int64_t i = 0; i < iCellCount; ++i)
	{
		rNavigationData.gridEdgeOffsets.at(static_cast<size_t>(i) + 1) = static_cast<int32_t>(rNavigationData.gridEdgeOffsets.at(static_cast<size_t>(i)) + gridCounts.at(static_cast<size_t>(i)));
	}

	rNavigationData.gridEdges.resize(static_cast<size_t>(rNavigationData.gridEdgeOffsets.at(static_cast<size_t>(iCellCount))));
	std::vector<int64_t> gridCursor(rNavigationData.gridEdgeOffsets.begin(), rNavigationData.gridEdgeOffsets.end() - 1);
	for (int64_t i = 0; i < iEdgeCount; ++i)
	{
		int64_t iCellXMin = 0;
		int64_t iCellXMax = 0;
		int64_t iCellYMin = 0;
		int64_t iCellYMax = 0;
		EdgeCellRange(i, iCellXMin, iCellXMax, iCellYMin, iCellYMax);
		for (int64_t j = iCellYMin; j <= iCellYMax; ++j)
		{
			for (int64_t k = iCellXMin; k <= iCellXMax; ++k)
			{
				rNavigationData.gridEdges.at(static_cast<size_t>(gridCursor.at(static_cast<size_t>(j * kiNavZonesX + k))++)) = i;
			}
		}
	}
}

// Moves each vertex off its polygon, along the outward bisector of its two edges. The margin halves until twice
// it is clear, so a node stands at most half-way across a gap and closes no passage. Halving ends at the latest
// when the step is lost in rounding, because a segment without length is never blocked. Requires nonempty
// vertices and the grid bounds and edge CSR built by BuildNavigationEdgeGrid.
static void BuildNavigationNodes(NavData& rNavigationData)
{
	static constexpr float kfNodeMarginMeters = 0.25f;

	int64_t iVertexCount = std::ssize(rNavigationData.vertices);
	const XMFLOAT2* pVertices = rNavigationData.vertices.data();

	rNavigationData.nodes.resize(static_cast<size_t>(iVertexCount));
	for (int64_t i = 0; i < std::ssize(rNavigationData.polygonOffsets); ++i)
	{
		auto [iStart, iEnd] = std::pair<int64_t, int64_t>(PolygonRange(rNavigationData.polygonOffsets, i, iVertexCount));
		int64_t iCount = iEnd - iStart;

		for (int64_t j = 0; j < iCount; ++j)
		{
			int64_t iVertex = iStart + j;
			auto vecPrevious = XMLoadFloat2(&pVertices[iStart + (j + iCount - 1) % iCount]);
			auto vecVertex = XMLoadFloat2(&pVertices[iVertex]);
			auto vecNext = XMLoadFloat2(&pVertices[iStart + (j + 1) % iCount]);

			// Cell polygons wind clockwise, so the left of both edges, where XMVector2Orthogonal turns, is outside.
			auto vecArrivingDirection = XMVector2Normalize(XMVectorSubtract(vecVertex, vecPrevious));
			auto vecLeavingDirection = XMVector2Normalize(XMVectorSubtract(vecNext, vecVertex));
			auto vecOutwardDirection = XMVector2Normalize(XMVector2Orthogonal(XMVectorAdd(vecArrivingDirection, vecLeavingDirection)));

			auto PointOutward = [&](float fDistance) -> XMFLOAT2
			{
				XMFLOAT2A f2Point {};
				XMStoreFloat2A(&f2Point, XMVectorMultiplyAdd(XMVectorReplicate(fDistance), vecOutwardDirection, vecVertex));
				return f2Point;
			};

			float fMargin = kfNodeMarginMeters;
			while (SegmentBlockedByObstacle(pVertices[iVertex], PointOutward(2.0f * fMargin), pVertices, rNavigationData))
			{
				fMargin *= 0.5f;
			}
			rNavigationData.nodes.at(static_cast<size_t>(iVertex)) = PointOutward(fMargin);
		}
	}
}

// Per-vertex adjacency CSR: visibility edges, and each perimeter edge whose leg between the two nodes no polygon
// edge crosses, because a crossed one leads through a polygon. Each vertex's neighbor span is sorted by index so A*
// neighbor iteration is order-stable -> deterministic across builds. Requires nonempty vertices, the grid bounds
// and edge CSR built by BuildNavigationEdgeGrid, and the nodes built by BuildNavigationNodes.
static void BuildNavigationAdjacency(NavData& rNavigationData)
{
	int64_t iVertexCount = std::ssize(rNavigationData.vertices);

	int64_t iVisibilityEdgeCount = std::ssize(rNavigationData.visibilityEdgeA);
	std::vector<int64_t> adjacencyCounts(static_cast<size_t>(iVertexCount), 0);
	for (int64_t i = 0; i < iVisibilityEdgeCount; ++i)
	{
		++adjacencyCounts.at(static_cast<size_t>(rNavigationData.visibilityEdgeA.at(i)));
		++adjacencyCounts.at(static_cast<size_t>(rNavigationData.visibilityEdgeB.at(i)));
	}
	std::vector<int64_t> uncrossedEdges;
	uncrossedEdges.reserve(static_cast<size_t>(std::ssize(rNavigationData.edgeA)));
	for (int64_t i = 0; i < std::ssize(rNavigationData.edgeA); ++i)
	{
		int64_t iA = rNavigationData.edgeA.at(static_cast<size_t>(i));
		int64_t iB = rNavigationData.edgeB.at(static_cast<size_t>(i));
		if (SegmentBlockedByObstacle(rNavigationData.nodes.at(static_cast<size_t>(iA)), rNavigationData.nodes.at(static_cast<size_t>(iB)), rNavigationData.vertices.data(), rNavigationData))
		{
			continue;
		}
		uncrossedEdges.push_back(i);
		++adjacencyCounts.at(static_cast<size_t>(iA));
		++adjacencyCounts.at(static_cast<size_t>(iB));
	}

	rNavigationData.adjacencyOffsets.resize(static_cast<size_t>(iVertexCount) + 1);
	rNavigationData.adjacencyOffsets.at(0) = 0;
	for (int64_t i = 0; i < iVertexCount; ++i)
	{
		rNavigationData.adjacencyOffsets.at(static_cast<size_t>(i) + 1) = static_cast<int32_t>(rNavigationData.adjacencyOffsets.at(static_cast<size_t>(i)) + adjacencyCounts.at(static_cast<size_t>(i)));
	}
	rNavigationData.adjacencyNeighbors.resize(static_cast<size_t>(rNavigationData.adjacencyOffsets.at(static_cast<size_t>(iVertexCount))));
	std::vector<int64_t> adjacencyCursor(rNavigationData.adjacencyOffsets.begin(), rNavigationData.adjacencyOffsets.end() - 1);

	auto AddNeighbor = [&](int64_t iVertex, int64_t iNeighbor)
	{
		rNavigationData.adjacencyNeighbors.at(static_cast<size_t>(adjacencyCursor.at(static_cast<size_t>(iVertex))++)) = iNeighbor;
	};
	for (int64_t i = 0; i < iVisibilityEdgeCount; ++i)
	{
		int64_t iA = rNavigationData.visibilityEdgeA.at(i);
		int64_t iB = rNavigationData.visibilityEdgeB.at(i);
		AddNeighbor(iA, iB);
		AddNeighbor(iB, iA);
	}
	for (int64_t iEdge : uncrossedEdges)
	{
		int64_t iA = rNavigationData.edgeA.at(static_cast<size_t>(iEdge));
		int64_t iB = rNavigationData.edgeB.at(static_cast<size_t>(iEdge));
		AddNeighbor(iA, iB);
		AddNeighbor(iB, iA);
	}

	for (int64_t i = 0; i < iVertexCount; ++i)
	{
		int64_t iBegin = rNavigationData.adjacencyOffsets.at(static_cast<size_t>(i));
		int64_t iStop = rNavigationData.adjacencyOffsets.at(static_cast<size_t>(i) + 1);
		std::sort(rNavigationData.adjacencyNeighbors.begin() + iBegin, rNavigationData.adjacencyNeighbors.begin() + iStop);
	}
}

#if defined(BT_SERVER)

// Emit non-adjacent convex-vertex pairs only when SegmentBlockedByObstacle finds no crossing
// between their nodes and the midpoint of the nodes lies outside every polygon. Fixed pair order
// makes emission deterministic; the crossing predicate's boolean OR is order-independent. Requires
// nonempty vertices, the grid bounds and edge CSR built by BuildNavigationEdgeGrid, and the nodes
// built by BuildNavigationNodes.
static void BuildCellVisibilityGraph(NavData& rNavigationData)
{
	int64_t iVertexCount = std::ssize(rNavigationData.vertices);
	const XMFLOAT2* pVertices = rNavigationData.vertices.data();

	// Cache polygon membership and convexity in O(V) for O(1) lookup during pair enumeration.
	std::vector<int64_t> vertexPolygon(static_cast<size_t>(iVertexCount), 0);
	std::vector<int64_t> vertexLocal(static_cast<size_t>(iVertexCount), 0);
	std::vector<int64_t> vertexPolygonCount(static_cast<size_t>(iVertexCount), 0);
	std::vector<bool> vertexConvex(static_cast<size_t>(iVertexCount), false);
	for (int64_t i = 0; i < std::ssize(rNavigationData.polygonOffsets); ++i)
	{
		auto [iStart, iEnd] = std::pair<int64_t, int64_t> {PolygonRange(rNavigationData.polygonOffsets, i, iVertexCount)};
		int64_t iCount = iEnd - iStart;

		// BuildCellNavigationData mirrors Y; rotation preserves orientation, so the CCW template contours
		// asserted in NavBuild.cpp become clockwise in the cell frame. Use measured winding for the
		// convexity sign.
		bool bCounterClockwise = common::IsPolygonCcw(std::span<const XMFLOAT2>(&pVertices[iStart], static_cast<size_t>(iCount)));
		ASSERT(!bCounterClockwise);
		float fConvexSign = bCounterClockwise ? 1.0f : -1.0f;

		for (int64_t j = 0; j < iCount; ++j)
		{
			int64_t iVertex = iStart + j;
			vertexPolygon.at(static_cast<size_t>(iVertex)) = i;
			vertexLocal.at(static_cast<size_t>(iVertex)) = j;
			vertexPolygonCount.at(static_cast<size_t>(iVertex)) = iCount;

			const XMFLOAT2& rPrevious = pVertices[iStart + (j + iCount - 1) % iCount];
			const XMFLOAT2& rCurrent = pVertices[iVertex];
			const XMFLOAT2& rNext = pVertices[iStart + (j + 1) % iCount];
			float fCross = (rCurrent.x - rPrevious.x) * (rNext.y - rCurrent.y) - (rCurrent.y - rPrevious.y) * (rNext.x - rCurrent.x);
			vertexConvex.at(static_cast<size_t>(iVertex)) = (fCross * fConvexSign) > 0.0f;
		}
	}

	for (int64_t i = 0; i < iVertexCount; ++i)
	{
		// Shortest obstacle-avoiding paths bend at convex obstacle vertices.
		// BuildNavigationAdjacency supplies the uncrossed perimeter edges independently of visibility pruning.
		if (!vertexConvex.at(static_cast<size_t>(i)))
		{
			continue;
		}

		for (int64_t j = i + 1; j < iVertexCount; ++j)
		{
			if (!vertexConvex.at(static_cast<size_t>(j)))
			{
				continue;
			}

			// Adjacent pairs on one polygon are perimeter edges; BuildNavigationAdjacency supplies the uncrossed ones.
			if (vertexPolygon.at(static_cast<size_t>(i)) == vertexPolygon.at(static_cast<size_t>(j)))
			{
				int64_t iLocalI = vertexLocal.at(static_cast<size_t>(i));
				int64_t iLocalJ = vertexLocal.at(static_cast<size_t>(j));
				int64_t iCount = vertexPolygonCount.at(static_cast<size_t>(i));
				if (iLocalJ - iLocalI == 1 || (iLocalI == 0 && iLocalJ == iCount - 1))
				{
					continue;
				}
			}

			XMFLOAT2 f2A = rNavigationData.nodes.at(static_cast<size_t>(i));
			XMFLOAT2 f2B = rNavigationData.nodes.at(static_cast<size_t>(j));

			// Blocked test first: it early-exits on its first crossing edge, which is the common case.
			if (SegmentBlockedByObstacle(f2A, f2B, pVertices, rNavigationData))
			{
				continue;
			}

			// A segment lying wholly inside a polygon crosses no edge, so the blocked test alone misses it.
			XMFLOAT2 f2Midpoint {(f2A.x + f2B.x) * 0.5f, (f2A.y + f2B.y) * 0.5f};
			if (PointInAnyPolygon(f2Midpoint, pVertices, rNavigationData))
			{
				continue;
			}

			rNavigationData.visibilityEdgeA.push_back(static_cast<int32_t>(i));
			rNavigationData.visibilityEdgeB.push_back(static_cast<int32_t>(j));
		}
	}
}

std::vector<NavData> BuildCellNavigationData(const std::vector<IslandPlacement>& rPlacements)
{
	std::vector<NavData> navigationData(static_cast<size_t>(gpIslandTerrain->miNavigationGraphCount));
	for (const auto& [i, rGraphNavigationData] : std::views::enumerate(navigationData))
	{
		std::chrono::steady_clock::time_point startTimePoint = std::chrono::steady_clock::now();

		// Walk per-cell placements; each placement's template contour (UV-space) is rotated and offset by the
		// placement's cell-local center, so the whole graph lands in centered cell-local meters and no grid
		// coordinate enters it. Topology offsets are rebased per island.
		for (const IslandPlacement& rPlacement : rPlacements)
		{
			const IslandTemplate& rTemplate = gpIslandTerrain->mIslands.at(rPlacement.islandCrc);
			const NavContour& rContour = rTemplate.navContours.at(i);
			int64_t iVertexCount = std::ssize(rContour.vertices);
			if (iVertexCount == 0)
			{
				continue;
			}

			int64_t iVertexBase = std::ssize(rGraphNavigationData.vertices);

			common::SinCos rotation = common::DeterministicSinCos(rPlacement.fRotation);
			float fCosine = rotation.fCos;
			float fSine = rotation.fSin;
			float fFootprintX = rTemplate.fQuadFootprintX;
			float fFootprintY = rTemplate.fQuadFootprintY;

			// Before rotation, +U maps to +X and +V maps to -Y.
			for (const XMFLOAT2& rVertex : rContour.vertices)
			{
				float fU = rVertex.x;
				float fV = rVertex.y;

				float fLocalX = (fU - 0.5f) * fFootprintX;
				float fLocalY = (0.5f - fV) * fFootprintY;

				float fRotatedX = fLocalX * fCosine - fLocalY * fSine;
				float fRotatedY = fLocalX * fSine + fLocalY * fCosine;

				rGraphNavigationData.vertices.push_back({rPlacement.f2WorldPosition.x + fRotatedX, rPlacement.f2WorldPosition.y + fRotatedY});
			}

			for (int64_t iOffset : rContour.polygonOffsets)
			{
				rGraphNavigationData.polygonOffsets.push_back(static_cast<int32_t>(iVertexBase + iOffset));
			}
		}

		DebugCheckCrossingEdges(rGraphNavigationData);

		// The edge grid comes first because the three functions after it query SegmentBlockedByObstacle, which reads it;
		// the nodes come next because the other two test the legs between them; the adjacency comes last because it links
		// the visibility edges. An empty cell keeps its empty derived state, matching ReadNavigationData on the client.
		if (!rGraphNavigationData.vertices.empty())
		{
			BuildNavigationEdgeGrid(rGraphNavigationData);
			BuildNavigationNodes(rGraphNavigationData);
			BuildCellVisibilityGraph(rGraphNavigationData);
			BuildNavigationAdjacency(rGraphNavigationData);
		}

		LOG(kNavData, kInfo, "BuildCellNavigationData: graph={} placements={} vertices={} polygons={} visEdges={} elapsedUs={}", i, std::ssize(rPlacements), std::ssize(rGraphNavigationData.vertices), std::ssize(rGraphNavigationData.polygonOffsets), std::ssize(rGraphNavigationData.visibilityEdgeA), std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - startTimePoint).count());
	}

	return navigationData;
}

#endif // BT_SERVER

void BuildNavigationAcceleration(NavData& rNavigationData)
{
	rNavigationData.polygonMinimum.clear();
	rNavigationData.polygonMaximum.clear();
	rNavigationData.edgeA.clear();
	rNavigationData.edgeB.clear();
	rNavigationData.gridEdgeOffsets.clear();
	rNavigationData.gridEdges.clear();
	rNavigationData.nodes.clear();
	rNavigationData.adjacencyOffsets.clear();
	rNavigationData.adjacencyNeighbors.clear();
	rNavigationData.f2GridMinimum = {};
	rNavigationData.f2GridMaximum = {};

	if (rNavigationData.vertices.empty())
	{
		return;
	}

	BuildNavigationEdgeGrid(rNavigationData);
	BuildNavigationNodes(rNavigationData);
	BuildNavigationAdjacency(rNavigationData);
}

} // namespace engine
