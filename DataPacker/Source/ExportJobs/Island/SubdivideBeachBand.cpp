#include "SubdivideBeachBand.h"


// BeachSubdivider keeps references to the caller's path, mesh, and cap counter, which must outlive Run;
// edgeMidpoints is internal.
struct BeachSubdivider
{
	BeachSubdivider(const std::filesystem::path& rMesherGltfFile, std::vector<float>& rMeshPositions, std::vector<uint32_t>& rMeshIndices, const SubdivisionConfig& rConfig, int64_t& riDepthCapHits)
		: rMesherGltfFile(rMesherGltfFile)
		, rMeshPositions(rMeshPositions)
		, rMeshIndices(rMeshIndices)
		, fBandMinimumZ(rConfig.fBandMinimumMeters)
		, fBandMaximumZ(rConfig.fBandMaximumMeters)
		, fMaximumEdge(rConfig.fMaximumEdgeMeters)
		, iMaximumDepth(rConfig.iMaximumDepth)
		, riDepthCapHits(riDepthCapHits)
	{
	}

	void Run();
	void SplitInBand(int64_t iTriangle, int64_t iA, int64_t iB, int64_t iC);
	void AbsorbMidpoints(int64_t iA, int64_t iB, int64_t iC, int64_t iMidpointAB, int64_t iMidpointBC, int64_t iMidpointCA, int64_t iExistingMidpoints);

	uint64_t EdgeKey(int64_t iA, int64_t iB) const
	{
		uint32_t uiMinimum = static_cast<uint32_t>(std::min(iA, iB));
		uint32_t uiMaximum = static_cast<uint32_t>(std::max(iA, iB));
		return (static_cast<uint64_t>(uiMinimum) << 32) | static_cast<uint64_t>(uiMaximum);
	}

	float VertexX(int64_t iV) const
	{
		return rMeshPositions.at(static_cast<size_t>(iV * 3 + 0));
	}
	float VertexY(int64_t iV) const
	{
		return rMeshPositions.at(static_cast<size_t>(iV * 3 + 1));
	}
	float VertexZ(int64_t iV) const
	{
		return rMeshPositions.at(static_cast<size_t>(iV * 3 + 2));
	}

	bool IsBandEligible(int64_t iA, int64_t iB, int64_t iC) const
	{
		float fMinimumZ = std::min({VertexZ(iA), VertexZ(iB), VertexZ(iC)});
		float fMaximumZ = std::max({VertexZ(iA), VertexZ(iB), VertexZ(iC)});
		return fMinimumZ <= fBandMaximumZ && fMaximumZ >= fBandMinimumZ;
	}

	float LongestEdgeXY(int64_t iA, int64_t iB, int64_t iC) const
	{
		auto LengthSquared = [this](int64_t iU, int64_t iV) -> float
		{
			float fDeltaX = VertexX(iV) - VertexX(iU);
			float fDeltaY = VertexY(iV) - VertexY(iU);
			return fDeltaX * fDeltaX + fDeltaY * fDeltaY;
		};
		float fMaximumSquared = std::max({LengthSquared(iA, iB), LengthSquared(iB, iC), LengthSquared(iC, iA)});
		return std::sqrt(fMaximumSquared);
	}

	int64_t AddVertex(float fX, float fY, float fZ)
	{
		int64_t iNewIndex = std::ssize(rMeshPositions) / 3;
		rMeshPositions.insert(rMeshPositions.end(), {fX, fY, fZ});
		return iNewIndex;
	}

	int64_t GetOrCreateMidpoint(int64_t iA, int64_t iB)
	{
		uint64_t uiKey = EdgeKey(iA, iB);
		auto it = edgeMidpoints.find(uiKey);
		if (it != edgeMidpoints.end())
		{
			return it->second;
		}
		float fMidpointX = 0.5f * (VertexX(iA) + VertexX(iB));
		float fMidpointY = 0.5f * (VertexY(iA) + VertexY(iB));
		float fMidpointZ = 0.5f * (VertexZ(iA) + VertexZ(iB));
		int64_t iMidpoint = AddVertex(fMidpointX, fMidpointY, fMidpointZ);
		edgeMidpoints.emplace(uiKey, iMidpoint);
		return iMidpoint;
	}

	int64_t LookupMidpoint(int64_t iA, int64_t iB) const
	{
		auto it = edgeMidpoints.find(EdgeKey(iA, iB));
		return it != edgeMidpoints.end() ? it->second : UINT32_MAX;
	}

	void AppendTriangle(int64_t iA, int64_t iB, int64_t iC)
	{
		rMeshIndices.insert(rMeshIndices.end(), {static_cast<uint32_t>(iA), static_cast<uint32_t>(iB), static_cast<uint32_t>(iC)});
	}

	const std::filesystem::path& rMesherGltfFile;
	std::vector<float>& rMeshPositions;
	std::vector<uint32_t>& rMeshIndices;
	float fBandMinimumZ = 0.0f;
	float fBandMaximumZ = 0.0f;
	float fMaximumEdge = 0.0f;
	int64_t iMaximumDepth = 0;
	int64_t& riDepthCapHits;

	std::unordered_map<uint64_t, int64_t> edgeMidpoints;
};

void BeachSubdivider::Run()
{
	// SplitInBand appends its children, so the triangles of one depth are one unbroken run of rMeshIndices.
	int64_t iDepthBegin = 0;
	for (int64_t i = 0; i < iMaximumDepth; ++i)
	{
		int64_t iDepthEnd = std::ssize(rMeshIndices) / 3;
		for (int64_t j = iDepthBegin; j < iDepthEnd; ++j)
		{
			int64_t iA = rMeshIndices.at(static_cast<size_t>(j * 3 + 0));
			int64_t iB = rMeshIndices.at(static_cast<size_t>(j * 3 + 1));
			int64_t iC = rMeshIndices.at(static_cast<size_t>(j * 3 + 2));
			if (IsBandEligible(iA, iB, iC) && LongestEdgeXY(iA, iB, iC) > fMaximumEdge)
			{
				SplitInBand(j, iA, iB, iC);
			}
		}
		iDepthBegin = iDepthEnd;
	}
	riDepthCapHits += std::ssize(rMeshIndices) / 3 - iDepthBegin;

	// One pass is enough: every midpoint exists by now, and AbsorbMidpoints appends its children to the end of the
	// list being walked.
	std::unordered_map<uint64_t, int64_t> edgeTriangleCounts;
	std::vector<uint32_t> compactedIndices;
	compactedIndices.reserve(static_cast<size_t>(std::ssize(rMeshIndices)));
	for (int64_t i = 0; i < std::ssize(rMeshIndices); i += 3)
	{
		// UINT32_MAX marks dead triangles.
		if (rMeshIndices.at(static_cast<size_t>(i)) == UINT32_MAX)
		{
			continue;
		}

		int64_t piCorners[3] =
		{
			rMeshIndices.at(static_cast<size_t>(i + 0)),
			rMeshIndices.at(static_cast<size_t>(i + 1)),
			rMeshIndices.at(static_cast<size_t>(i + 2)),
		};
		int64_t iMidpointAB = LookupMidpoint(piCorners[0], piCorners[1]);
		int64_t iMidpointBC = LookupMidpoint(piCorners[1], piCorners[2]);
		int64_t iMidpointCA = LookupMidpoint(piCorners[2], piCorners[0]);
		int64_t iExistingMidpoints = (iMidpointAB != UINT32_MAX ? 1 : 0) + (iMidpointBC != UINT32_MAX ? 1 : 0) + (iMidpointCA != UINT32_MAX ? 1 : 0);
		if (iExistingMidpoints > 0)
		{
			AbsorbMidpoints(piCorners[0], piCorners[1], piCorners[2], iMidpointAB, iMidpointBC, iMidpointCA, iExistingMidpoints);
			continue;
		}

		// A third triangle on one edge is bad Mesher output.
		for (int64_t j = 0; j < 3; ++j)
		{
			int64_t iU = piCorners[j];
			int64_t iV = piCorners[(j + 1) % 3];
			int64_t& riTriangleCount = edgeTriangleCounts.try_emplace(EdgeKey(iU, iV), 0).first->second;
			++riTriangleCount;
			if (riTriangleCount > 2)
			{
				throw std::runtime_error(std::format("Mesh file \"{}\" has more than two triangles on the edge from ({}, {}) to ({}, {}).", rMesherGltfFile, VertexX(iU), VertexY(iU), VertexX(iV), VertexY(iV)));
			}
		}
		compactedIndices.insert(compactedIndices.end(), {static_cast<uint32_t>(piCorners[0]), static_cast<uint32_t>(piCorners[1]), static_cast<uint32_t>(piCorners[2])});
	}
	rMeshIndices = std::move(compactedIndices);
}

void BeachSubdivider::SplitInBand(int64_t iTriangle, int64_t iA, int64_t iB, int64_t iC)
{
	int64_t iMidpointAB = GetOrCreateMidpoint(iA, iB);
	int64_t iMidpointBC = GetOrCreateMidpoint(iB, iC);
	int64_t iMidpointCA = GetOrCreateMidpoint(iC, iA);

	rMeshIndices.at(static_cast<size_t>(iTriangle * 3)) = UINT32_MAX;

	AppendTriangle(iA, iMidpointAB, iMidpointCA);
	AppendTriangle(iMidpointAB, iB, iMidpointBC);
	AppendTriangle(iMidpointCA, iMidpointBC, iC);
	AppendTriangle(iMidpointAB, iMidpointBC, iMidpointCA);
}

void BeachSubdivider::AbsorbMidpoints(int64_t iA, int64_t iB, int64_t iC, int64_t iMidpointAB, int64_t iMidpointBC, int64_t iMidpointCA, int64_t iExistingMidpoints)
{
	// Existing midpoints add no new T-junctions to adjacent triangles.
	if (iExistingMidpoints == 1)
	{
		if (iMidpointAB != UINT32_MAX)
		{
			AppendTriangle(iA, iMidpointAB, iC);
			AppendTriangle(iMidpointAB, iB, iC);
		}
		else if (iMidpointBC != UINT32_MAX)
		{
			AppendTriangle(iA, iB, iMidpointBC);
			AppendTriangle(iA, iMidpointBC, iC);
		}
		else
		{
			AppendTriangle(iA, iB, iMidpointCA);
			AppendTriangle(iB, iC, iMidpointCA);
		}
	}
	else if (iExistingMidpoints == 2)
	{
		if (iMidpointAB != UINT32_MAX && iMidpointBC != UINT32_MAX)
		{
			// Midpoints on A-B and B-C. Corner B is between them.
			AppendTriangle(iMidpointAB, iB, iMidpointBC);
			AppendTriangle(iA, iMidpointAB, iMidpointBC);
			AppendTriangle(iA, iMidpointBC, iC);
		}
		else if (iMidpointBC != UINT32_MAX && iMidpointCA != UINT32_MAX)
		{
			// Midpoints on B-C and C-A. Corner C is between them.
			AppendTriangle(iMidpointBC, iC, iMidpointCA);
			AppendTriangle(iB, iMidpointBC, iMidpointCA);
			AppendTriangle(iA, iB, iMidpointCA);
		}
		else
		{
			// Midpoints on A-B and C-A. Corner A is between them.
			AppendTriangle(iA, iMidpointAB, iMidpointCA);
			AppendTriangle(iMidpointAB, iB, iMidpointCA);
			AppendTriangle(iMidpointCA, iB, iC);
		}
	}
	else
	{
		AppendTriangle(iA, iMidpointAB, iMidpointCA);
		AppendTriangle(iMidpointAB, iB, iMidpointBC);
		AppendTriangle(iMidpointCA, iMidpointBC, iC);
		AppendTriangle(iMidpointAB, iMidpointBC, iMidpointCA);
	}
}


void SubdivideBeachBand(const std::filesystem::path& rMesherGltfFile, std::vector<float>& rMeshPositions, std::vector<uint32_t>& rMeshIndices, const SubdivisionConfig& rConfig, int64_t& riDepthCapHits)
{
	BeachSubdivider subdivider(rMesherGltfFile, rMeshPositions, rMeshIndices, rConfig, riDepthCapHits);
	subdivider.Run();
}
