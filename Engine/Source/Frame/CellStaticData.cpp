#include "CellStaticData.h"

#include "Frame/IslandTerrain.h"

namespace engine
{

static void WriteCompactInteger(std::ostream& rStream, int64_t iValue)
{
	ASSERT(iValue >= 0 && iValue <= INT32_MAX);
	uint32_t uiValue = static_cast<uint32_t>(iValue);
	do
	{
		uint8_t uiByte = static_cast<uint8_t>(uiValue & 0x7Fui32);
		uiValue >>= 7;
		if (uiValue != 0)
		{
			uiByte |= 0x80ui32;
		}
		common::Write(rStream, uiByte);
	}
	while (uiValue != 0);
}

static int64_t ReadCompactInteger(std::istream& rStream)
{
	uint32_t uiValue = 0;
	int64_t iShift = 0;
	uint8_t uiByte = 0;
	do
	{
		uiByte = 0;
		common::Read(rStream, uiByte);
		ASSERT(iShift != 28 || uiByte <= 0x07ui32);
		uiValue |= static_cast<uint32_t>(uiByte & 0x7Fui32) << iShift;
		iShift += 7;
	}
	while ((uiByte & 0x80ui32) != 0);
	return uiValue;
}

void WriteNavigationData(std::ostream& rStream, const std::vector<NavData>& rNavigationData)
{
	common::Write(rStream, static_cast<int32_t>(std::ssize(rNavigationData)));
	for (const NavData& rNavData : rNavigationData)
	{
		common::Write(rStream, static_cast<int32_t>(std::ssize(rNavData.vertices)));
		for (const XMFLOAT2& rVertex : rNavData.vertices)
		{
			common::Write(rStream, rVertex);
		}
		common::Write(rStream, static_cast<int32_t>(std::ssize(rNavData.polygonOffsets)));
		int64_t iPreviousOffset = 0;
		for (int32_t iOffset : rNavData.polygonOffsets)
		{
			WriteCompactInteger(rStream, iOffset - iPreviousOffset);
			iPreviousOffset = iOffset;
		}
		int64_t iEdgeCount = std::ssize(rNavData.visibilityEdgeA);
		ASSERT(iEdgeCount == std::ssize(rNavData.visibilityEdgeB));
		common::Write(rStream, static_cast<int32_t>(iEdgeCount));
		int64_t iEdge = 0;
		for (int64_t iSource = 0; iSource < std::ssize(rNavData.vertices); ++iSource)
		{
			int64_t iStart = iEdge;
			while (iEdge < iEdgeCount && rNavData.visibilityEdgeA.at(iEdge) == iSource)
			{
				++iEdge;
			}
			WriteCompactInteger(rStream, iEdge - iStart);
			int64_t iPreviousTarget = 0;
			for (int64_t i = iStart; i < iEdge; ++i)
			{
				int64_t iTarget = rNavData.visibilityEdgeB.at(i);
				WriteCompactInteger(rStream, iTarget - iPreviousTarget);
				iPreviousTarget = iTarget;
			}
		}
		ASSERT(iEdge == iEdgeCount);
	}
}

void ReadNavigationData(std::istream& rStream, std::vector<NavData>& rNavigationData)
{
	int32_t iGraphCount = 0;
	common::Read(rStream, iGraphCount);
	rNavigationData.resize(iGraphCount);
	for (NavData& rNavData : rNavigationData)
	{
		int32_t iVertexCount = 0;
		common::Read(rStream, iVertexCount);
		rNavData.vertices.resize(iVertexCount);
		for (XMFLOAT2& rVertex : rNavData.vertices)
		{
			common::Read(rStream, rVertex);
		}
		int32_t iPolygonCount = 0;
		common::Read(rStream, iPolygonCount);
		rNavData.polygonOffsets.resize(iPolygonCount);
		int64_t iOffset = 0;
		for (int32_t& riOffset : rNavData.polygonOffsets)
		{
			iOffset += ReadCompactInteger(rStream);
			riOffset = static_cast<int32_t>(iOffset);
		}
		int32_t iEdgeCount = 0;
		common::Read(rStream, iEdgeCount);
		rNavData.visibilityEdgeA.resize(iEdgeCount);
		rNavData.visibilityEdgeB.resize(iEdgeCount);
		int64_t iEdge = 0;
		for (int64_t iSource = 0; iSource < iVertexCount; ++iSource)
		{
			int64_t iSourceEdgeCount = ReadCompactInteger(rStream);
			int64_t iTarget = 0;
			for (int64_t i = 0; i < iSourceEdgeCount; ++i)
			{
				iTarget += ReadCompactInteger(rStream);
				rNavData.visibilityEdgeA.at(iEdge) = static_cast<int32_t>(iSource);
				rNavData.visibilityEdgeB.at(iEdge) = static_cast<int32_t>(iTarget);
				++iEdge;
			}
		}
		BuildNavigationAcceleration(rNavData);
	}
}

#if defined(BT_SERVER)
void CellStaticData::BuildNavigationDataIfUnbuilt() const
{
	if (flags & CellStaticDataFlags::kNavigationDataBuilt)
	{
		return;
	}

	// Heap: one-time build per cell grows the per-graph navigationData vector and each graph's vertex, polygon, and
	// visibility-edge vectors in proportion to the cell's islands, and sizes the fixed-dimension elevation grid
	// when the cell has islands
	ScopedSuppressAllocationTracking suppress;
	navigationData = BuildCellNavigationData(islands);
	if (!islands.empty())
	{
		gpIslandTerrain->BuildElevationGrid(islands, elevationGrid);
	}
	flags.Set(CellStaticDataFlags::kNavigationDataBuilt);
}
#endif

#if defined(BT_CLIENT)
void CellStaticData::BuildRenderPlacementCache(const IslandTerrain& rIslandTerrain) const
{
	islandRenderQueries.resize(static_cast<size_t>(std::ssize(islands)));
	for (int64_t i = 0; i < std::ssize(islands); ++i)
	{
		const IslandPlacement& rPlacement = islands.at(i);
		const IslandTemplate& rTemplate = rIslandTerrain.mIslands.at(rPlacement.islandCrc);
		IslandRenderQuery& rQuery = islandRenderQueries.at(i);

		// Negated rotation matches GlobalElevation's world-to-local convention and BlendPlacementIntoGrid.
		// The uncached render path uses library trigonometry, so its results can differ slightly from this cache.
		common::SinCos rotation = common::DeterministicSinCos(-rPlacement.fRotation);
		rQuery.fCosine = rotation.fCos;
		rQuery.fSine = rotation.fSin;
		rQuery.f2WorldPosition = rPlacement.f2WorldPosition;
		rQuery.fFootprintX = rTemplate.fQuadFootprintX;
		rQuery.fFootprintY = rTemplate.fQuadFootprintY;
		rQuery.puiHeightmapHalf = rTemplate.puiHeightmapHalf;
		rQuery.iHeightmapWidth = rTemplate.iHeightmapWidth;
		rQuery.iHeightmapHeight = rTemplate.iHeightmapHeight;
	}
}
#endif

CellStaticDataPreparer::~CellStaticDataPreparer()
{
	if (mFuture.valid())
	{
		mFuture.wait();
	}
}

void CellStaticDataPreparer::Start(CellStaticData staticData)
{
	ASSERT(!mFuture.valid());
#if defined(BT_SERVER)
	mbDiscardResult = false;
#endif
	// Heap: async state and the complete owned static-data record outlive this main-thread call.
	ScopedSuppressAllocationTracking suppress;
	mFuture = std::async(std::launch::async, common::ThreadLocal::Entry([staticData = std::move(staticData)]() mutable
	{
		if (!SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL))
		{
			throw std::runtime_error("Cell static data preparation thread priority failed");
		}
		// Heap: derived static-data vectors belong exclusively to the returned record.
		ScopedSuppressAllocationTracking suppressBuild;
#if defined(BT_SERVER)
		staticData.BuildNavigationDataIfUnbuilt();
#elif defined(BT_CLIENT)
		if (!staticData.islands.empty())
		{
			gpIslandTerrain->BuildElevationGrid(staticData.islands, staticData.elevationGrid);
		}
		staticData.BuildRenderPlacementCache(*gpIslandTerrain);
		staticData.flags.Set(CellStaticDataFlags::kTerrainPrepared);
#endif
		return std::move(staticData);
	}, common::kiMinWorkbufferSize));
}

std::optional<CellStaticData> CellStaticDataPreparer::Poll()
{
	if (!mFuture.valid())
	{
		return std::nullopt;
	}
	if (mFuture.wait_for(0s) != std::future_status::ready)
	{
		return std::nullopt;
	}
#if defined(BT_SERVER)
	if (mbDiscardResult)
	{
		mFuture = {};
		return std::nullopt;
	}
#endif
	return mFuture.get();
}

} // namespace engine
