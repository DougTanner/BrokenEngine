#include "ExportHitShape.h"

#include "ExportModel.h"
#include "FileManager.h"

constexpr std::wstring_view kSidecarExtension = L".model.json";

// Every tracked sidecar has its .MODEL beside it under the same stem.
static std::filesystem::path GetModelPath(const std::filesystem::path& rMetadataPath)
{
	std::wstring modelPath = rMetadataPath.native();
	modelPath.resize(modelPath.size() - kSidecarExtension.size());
	modelPath += L".MODEL";
	return modelPath;
}

// Twice the signed area of the triangle a, b, c: positive when c lies left of the line from a to b.
static double Cross(const Clipper2Lib::PointD& rA, const Clipper2Lib::PointD& rB, const Clipper2Lib::PointD& rC)
{
	return (rB.x - rA.x) * (rC.y - rA.y) - (rB.y - rA.y) * (rC.x - rA.x);
}

// Whether the closed segments a-b and c-d share any point, endpoint contact and collinear overlap included.
static bool SegmentsTouch(const Clipper2Lib::PointD& rA, const Clipper2Lib::PointD& rB, const Clipper2Lib::PointD& rC, const Clipper2Lib::PointD& rD)
{
	double fCrossC = Cross(rA, rB, rC);
	double fCrossD = Cross(rA, rB, rD);
	double fCrossA = Cross(rC, rD, rA);
	double fCrossB = Cross(rC, rD, rB);
	if (((fCrossC > 0.0 && fCrossD < 0.0) || (fCrossC < 0.0 && fCrossD > 0.0)) && ((fCrossA > 0.0 && fCrossB < 0.0) || (fCrossA < 0.0 && fCrossB > 0.0)))
	{
		return true;
	}
	// A point collinear with a segment touches it when it lies within the segment's bounding box.
	auto Within = [](const Clipper2Lib::PointD& rStart, const Clipper2Lib::PointD& rEnd, const Clipper2Lib::PointD& rPoint)
	{
		return std::min(rStart.x, rEnd.x) <= rPoint.x && rPoint.x <= std::max(rStart.x, rEnd.x) && std::min(rStart.y, rEnd.y) <= rPoint.y && rPoint.y <= std::max(rStart.y, rEnd.y);
	};
	return (fCrossC == 0.0 && Within(rA, rB, rC)) || (fCrossD == 0.0 && Within(rA, rB, rD)) || (fCrossA == 0.0 && Within(rC, rD, rA)) || (fCrossB == 0.0 && Within(rC, rD, rB));
}

constexpr int64_t kiClipperPrecision = 4;

// The union's tree holds each piece, a contour no other contour encloses, as a top-level child.
static void UnionTree(const Clipper2Lib::PathsD& rSubjects, const Clipper2Lib::PathsD& rClips, Clipper2Lib::PolyTreeD& rTree)
{
	Clipper2Lib::BooleanOp(Clipper2Lib::ClipType::Union, Clipper2Lib::FillRule::NonZero, rSubjects, rClips, rTree, static_cast<int>(kiClipperPrecision));
}

// Grows the union outward by fAmount and shrinks the result back by the same amount, which fills gaps narrower than
// twice the amount, then unites it with the union so no triangle trimmed by the shrinking falls outside. Returns the
// result's outer contour when it is one piece.
static std::optional<Clipper2Lib::PathD> JoinTrial(const Clipper2Lib::PathsD& rUnion, double fAmount)
{
	Clipper2Lib::PathsD grown = Clipper2Lib::InflatePaths(rUnion, fAmount, Clipper2Lib::JoinType::Round, Clipper2Lib::EndType::Polygon, 2.0, static_cast<int>(kiClipperPrecision));
	Clipper2Lib::PathsD shrunk = Clipper2Lib::InflatePaths(grown, -fAmount, Clipper2Lib::JoinType::Round, Clipper2Lib::EndType::Polygon, 2.0, static_cast<int>(kiClipperPrecision));
	Clipper2Lib::PolyTreeD tree;
	UnionTree(shrunk, rUnion, tree);
	return tree.Count() == 1 ? std::optional<Clipper2Lib::PathD>(tree.Child(0)->Polygon()) : std::nullopt;
}

// The outer contour of the model's top-down triangles and the uncovered strip parts: the largest path of their union
// when that union is one piece, so holes drop out. Several pieces are first joined by the smallest JoinTrial amount
// found, within kfJoinStepMeters, that leaves one piece, and the silhouette is that piece's outer contour. Reads
// whichever index vector ReadModelFile filled; the other is empty. Empty when the model has no triangle; nullopt when
// no amount up to the union's bounding-box diagonal joins the pieces.
static std::optional<Clipper2Lib::PathD> BuildSilhouette(std::span<const XMFLOAT2> points, std::span<const uint16_t> indices16, std::span<const uint32_t> indices32)
{
	// One step at kiClipperPrecision.
	static constexpr double kfJoinStepMeters = 0.0001;
	// A whole thin triangle kiClipperPrecision's rounding can flatten or Clipper2's small-triangle filter can drop, and a
	// narrow tip the rounding cuts off that reaches beyond covered, each lie within two steps of their triangle's longest
	// edge, so a strip kfStripHalfWidthMeters around that edge covers them even after InflatePaths rounds the edge's ends
	// and the strip's corners to whole steps, and survives the rounding. Such a tip is under one step wide where it leaves
	// the union, so its vertex angle is a few degrees; the vertex opposite the longest edge has the largest angle, at
	// least 60 degrees, so the tip's vertex ends the longest edge and the tip hugs that edge.
	static constexpr double kfStripHalfWidthMeters = 0.0003;

	auto IndexedPoint = [&](int64_t i) -> XMFLOAT2
	{
		return points[indices16.empty() ? indices32[i] : indices16[i]];
	};

	int64_t iIndexCount = std::ssize(indices16) + std::ssize(indices32);
	Clipper2Lib::PathsD triangles;
	triangles.reserve(static_cast<size_t>(iIndexCount / 3));
	// The longest edge of every triangle, which a strip surrounds.
	Clipper2Lib::PathsD stripEdges;
	stripEdges.reserve(static_cast<size_t>(iIndexCount / 3));
	for (int64_t i = 0; i + 2 < iIndexCount; i += 3)
	{
		XMFLOAT2 f2A = IndexedPoint(i);
		XMFLOAT2 f2B = IndexedPoint(i + 1);
		XMFLOAT2 f2C = IndexedPoint(i + 2);
		Clipper2Lib::PathD triangle {Clipper2Lib::PointD(f2A.x, f2A.y), Clipper2Lib::PointD(f2B.x, f2B.y), Clipper2Lib::PointD(f2C.x, f2C.y)};
		double fCross = Cross(triangle.at(0), triangle.at(1), triangle.at(2));

		int64_t iLongest = 0;
		double fLongest = 0.0;
		for (int64_t iEdge = 0; iEdge < 3; ++iEdge)
		{
			const Clipper2Lib::PointD& rStart = triangle.at(static_cast<size_t>(iEdge));
			const Clipper2Lib::PointD& rEnd = triangle.at(static_cast<size_t>((iEdge + 1) % 3));
			double fLength = std::hypot(rEnd.x - rStart.x, rEnd.y - rStart.y);
			if (fLength > fLongest)
			{
				iLongest = iEdge;
				fLongest = fLength;
			}
		}
		const Clipper2Lib::PointD& rStart = triangle.at(static_cast<size_t>(iLongest));
		const Clipper2Lib::PointD& rEnd = triangle.at(static_cast<size_t>((iLongest + 1) % 3));
		stripEdges.push_back({rStart, rEnd});
		if (fCross == 0.0)
		{
			continue;
		}
		// Mixed directions would cancel under the nonzero fill where triangles overlap.
		if (fCross < 0.0)
		{
			std::swap(triangle.at(1), triangle.at(2));
		}
		triangles.push_back(std::move(triangle));
	}

	Clipper2Lib::PathsD unioned = Clipper2Lib::Union(triangles, Clipper2Lib::FillRule::NonZero, static_cast<int>(kiClipperPrecision));
	if (!stripEdges.empty())
	{
		Clipper2Lib::PathsD strips = Clipper2Lib::InflatePaths(stripEdges, kfStripHalfWidthMeters, Clipper2Lib::JoinType::Square, Clipper2Lib::EndType::Square, 2.0, static_cast<int>(kiClipperPrecision));
		// Only strip parts more than twice the half width outside the union join it, so the strip of a triangle the union
		// kept adds nothing, and a part the union lost within twice the half width of it may sit up to that far outside
		// the silhouette.
		Clipper2Lib::PathsD covered = Clipper2Lib::InflatePaths(unioned, 2.0 * kfStripHalfWidthMeters, Clipper2Lib::JoinType::Round, Clipper2Lib::EndType::Polygon, 2.0, static_cast<int>(kiClipperPrecision));
		Clipper2Lib::PathsD uncovered = Clipper2Lib::Difference(strips, covered, Clipper2Lib::FillRule::NonZero, static_cast<int>(kiClipperPrecision));
		if (!uncovered.empty())
		{
			// The join starts from the union, so a narrow tip the union cut off cannot reconnect to the rest of the union
			// through a crossing rounded to zero width and leave a contour with a doubled zero-width edge.
			triangles = unioned;
			triangles.append_range(uncovered);
			unioned = Clipper2Lib::Union(triangles, Clipper2Lib::FillRule::NonZero, static_cast<int>(kiClipperPrecision));
		}
	}
	Clipper2Lib::PolyTreeD pieces;
	UnionTree(triangles, {}, pieces);
	if (pieces.Count() <= 1)
	{
		// Holes have negative area, so the largest area is always an outer contour, which is counter-clockwise.
		auto it = std::ranges::max_element(unioned, {}, [](const Clipper2Lib::PathD& rPath)
		{
			return Clipper2Lib::Area(rPath);
		});
		return it == unioned.end() ? Clipper2Lib::PathD() : *it;
	}

	// Doubles the amount, the last trial at the diagonal itself, until a trial leaves one piece, then halves the interval
	// between the largest amount that left several and the smallest that left one.
	Clipper2Lib::RectD bounds = Clipper2Lib::GetBounds(unioned);
	double fDiagonal = std::hypot(bounds.Width(), bounds.Height());
	double fSeparateAmount = 0.0;
	double fJoinedAmount = kfJoinStepMeters;
	std::optional<Clipper2Lib::PathD> optionalJoined = JoinTrial(unioned, fJoinedAmount);
	while (!optionalJoined)
	{
		if (fJoinedAmount >= fDiagonal)
		{
			return std::nullopt;
		}
		fSeparateAmount = fJoinedAmount;
		fJoinedAmount = std::min(2.0 * fJoinedAmount, fDiagonal);
		optionalJoined = JoinTrial(unioned, fJoinedAmount);
	}
	while (fJoinedAmount - fSeparateAmount > kfJoinStepMeters)
	{
		double fAmount = 0.5 * (fSeparateAmount + fJoinedAmount);
		std::optional<Clipper2Lib::PathD> optionalTrial = JoinTrial(unioned, fAmount);
		if (optionalTrial)
		{
			fJoinedAmount = fAmount;
			optionalJoined = std::move(optionalTrial);
		}
		else
		{
			fSeparateAmount = fAmount;
		}
	}
	return optionalJoined;
}

// Removal first on an equal area and corner, so the enumerator order is the tie rule.
enum class OutwardStepKind
{
	kRemove,
	kCollapse,
};

struct OutwardStep
{
	double fArea = 0.0;
	int64_t iCorner = 0;
	OutwardStepKind eKind = OutwardStepKind::kRemove;
	// The corner's version when the step was queued; a step queued before the corner's last requeue is stale.
	int64_t iVersion = 0;
	// The point a collapse moves the corner to.
	Clipper2Lib::PointD point {0.0, 0.0};
};

struct OutwardStepAfter
{
	bool operator()(const OutwardStep& rFirst, const OutwardStep& rSecond) const
	{
		return std::tie(rFirst.fArea, rFirst.iCorner, rFirst.eKind) > std::tie(rSecond.fArea, rSecond.iCorner, rSecond.eKind);
	}
};

using OutwardStepQueue = std::priority_queue<OutwardStep, std::vector<OutwardStep>, OutwardStepAfter>;

// A polygon as a doubly linked ring over its original corner indices, so removed corners leave the others' indices
// unchanged.
struct OutwardRing
{
	std::vector<Clipper2Lib::PointD> points;
	std::vector<int64_t> previous;
	std::vector<int64_t> next;
	std::vector<int64_t> versions;
	std::vector<bool> removed;
	int64_t iCount = 0;
};

// Queues the corner's removal and collapse steps, superseding the ones it already has queued.
static void QueueOutwardSteps(OutwardRing& rRing, int64_t iCorner, OutwardStepQueue& rQueue)
{
	int64_t iVersion = ++rRing.versions.at(static_cast<size_t>(iCorner));
	int64_t iNext = rRing.next.at(static_cast<size_t>(iCorner));
	const Clipper2Lib::PointD& rU = rRing.points.at(static_cast<size_t>(rRing.previous.at(static_cast<size_t>(iCorner))));
	const Clipper2Lib::PointD& rV = rRing.points.at(static_cast<size_t>(iCorner));
	const Clipper2Lib::PointD& rW = rRing.points.at(static_cast<size_t>(iNext));
	const Clipper2Lib::PointD& rW2 = rRing.points.at(static_cast<size_t>(rRing.next.at(static_cast<size_t>(iNext))));

	double fCross = Cross(rU, rV, rW);
	if (fCross <= 0.0)
	{
		rQueue.push({.fArea = -0.5 * fCross, .iCorner = iCorner, .eKind = OutwardStepKind::kRemove, .iVersion = iVersion});
	}

	// P = v + t (v - u) = w + s (w - w2), with t and s positive.
	double fDirectionVX = rV.x - rU.x;
	double fDirectionVY = rV.y - rU.y;
	double fDirectionWX = rW.x - rW2.x;
	double fDirectionWY = rW.y - rW2.y;
	double fDenominator = fDirectionVX * fDirectionWY - fDirectionVY * fDirectionWX;
	if (fDenominator == 0.0)
	{
		return;
	}
	double fDeltaX = rW.x - rV.x;
	double fDeltaY = rW.y - rV.y;
	double fAlongV = (fDeltaX * fDirectionWY - fDeltaY * fDirectionWX) / fDenominator;
	double fAlongW = (fDeltaX * fDirectionVY - fDeltaY * fDirectionVX) / fDenominator;
	if (fAlongV <= 0.0 || fAlongW <= 0.0)
	{
		return;
	}
	Clipper2Lib::PointD point(rV.x + fAlongV * fDirectionVX, rV.y + fAlongV * fDirectionVY);
	double fOutside = Cross(rV, rW, point);
	if (fOutside < 0.0)
	{
		rQueue.push({.fArea = -0.5 * fOutside, .iCorner = iCorner, .eKind = OutwardStepKind::kCollapse, .iVersion = iVersion, .point = point});
	}
}

// Whether segment a-b touches or crosses a ring edge with neither end at one of the skipped corners.
static bool TouchesRing(const OutwardRing& rRing, const Clipper2Lib::PointD& rA, const Clipper2Lib::PointD& rB, std::initializer_list<int64_t> skippedCorners, int64_t iStart)
{
	int64_t iCorner = iStart;
	do
	{
		int64_t iNext = rRing.next.at(static_cast<size_t>(iCorner));
		if (!std::ranges::contains(skippedCorners, iCorner) && !std::ranges::contains(skippedCorners, iNext) && SegmentsTouch(rA, rB, rRing.points.at(static_cast<size_t>(iCorner)), rRing.points.at(static_cast<size_t>(iNext))))
		{
			return true;
		}
		iCorner = iNext;
	}
	while (iCorner != iStart);
	return false;
}

// Reduces a counter-clockwise ring to iCornerCount corners by steps that each add area outside it. For a corner v with
// neighbours u and w, and w2 after w, a removal drops v when u, v, w do not turn left, adding triangle u v w; a collapse
// replaces v and w by the point P where line u-v, extended past v, meets line w2-w, extended past w, when P lies right
// of v to w, adding triangle v P w. Each step applies the candidate adding the least area, the lower corner then
// removal first on a tie, and skips one whose new edges would touch or cross a ring edge sharing no corner with them.
// Returns false when no valid step remains above iCornerCount corners.
static bool ReduceOutward(Clipper2Lib::PathD& rPath, int64_t iCornerCount)
{
	int64_t iPathCount = std::ssize(rPath);
	OutwardRing ring {.points = rPath, .previous = std::vector<int64_t>(static_cast<size_t>(iPathCount)), .next = std::vector<int64_t>(static_cast<size_t>(iPathCount)), .versions = std::vector<int64_t>(static_cast<size_t>(iPathCount)), .removed = std::vector<bool>(static_cast<size_t>(iPathCount)), .iCount = iPathCount};
	for (int64_t i = 0; i < iPathCount; ++i)
	{
		ring.previous.at(static_cast<size_t>(i)) = (i + iPathCount - 1) % iPathCount;
		ring.next.at(static_cast<size_t>(i)) = (i + 1) % iPathCount;
	}
	OutwardStepQueue queue;
	for (int64_t i = 0; i < iPathCount; ++i)
	{
		QueueOutwardSteps(ring, i, queue);
	}

	// Steps skipped since the ring last changed; each change can make them valid again, so they return to the queue.
	std::vector<OutwardStep> skippedSteps;
	int64_t iFirstCorner = 0;
	while (ring.iCount > iCornerCount)
	{
		if (queue.empty())
		{
			return false;
		}
		OutwardStep step = queue.top();
		queue.pop();
		int64_t iV = step.iCorner;
		if (ring.removed.at(static_cast<size_t>(iV)) || step.iVersion != ring.versions.at(static_cast<size_t>(iV)))
		{
			continue;
		}
		int64_t iU = ring.previous.at(static_cast<size_t>(iV));
		int64_t iW = ring.next.at(static_cast<size_t>(iV));
		if (step.eKind == OutwardStepKind::kRemove)
		{
			if (TouchesRing(ring, ring.points.at(static_cast<size_t>(iU)), ring.points.at(static_cast<size_t>(iW)), {iU, iV, iW}, iU))
			{
				skippedSteps.push_back(step);
				continue;
			}
			ring.next.at(static_cast<size_t>(iU)) = iW;
			ring.previous.at(static_cast<size_t>(iW)) = iU;
			ring.removed.at(static_cast<size_t>(iV)) = true;
			--ring.iCount;
			for (int64_t iCorner : {ring.previous.at(static_cast<size_t>(iU)), iU, iW})
			{
				QueueOutwardSteps(ring, iCorner, queue);
			}
		}
		else
		{
			int64_t iW2 = ring.next.at(static_cast<size_t>(iW));
			if (TouchesRing(ring, ring.points.at(static_cast<size_t>(iU)), step.point, {iU, iV, iW}, iU) || TouchesRing(ring, step.point, ring.points.at(static_cast<size_t>(iW2)), {iV, iW, iW2}, iU))
			{
				skippedSteps.push_back(step);
				continue;
			}
			ring.points.at(static_cast<size_t>(iV)) = step.point;
			ring.next.at(static_cast<size_t>(iV)) = iW2;
			ring.previous.at(static_cast<size_t>(iW2)) = iV;
			ring.removed.at(static_cast<size_t>(iW)) = true;
			--ring.iCount;
			for (int64_t iCorner : {ring.previous.at(static_cast<size_t>(iU)), iU, iV, iW2})
			{
				QueueOutwardSteps(ring, iCorner, queue);
			}
		}
		iFirstCorner = iU;
		for (const OutwardStep& rStep : skippedSteps)
		{
			queue.push(rStep);
		}
		skippedSteps.clear();
	}

	rPath.clear();
	int64_t iCorner = iFirstCorner;
	do
	{
		rPath.push_back(ring.points.at(static_cast<size_t>(iCorner)));
		iCorner = ring.next.at(static_cast<size_t>(iCorner));
	}
	while (iCorner != iFirstCorner);
	return true;
}

// Fills targetPoints with area-weighted uniform samples of the triangles with positive top-down area, reading whichever
// index vector ReadModelFile filled. Per point one draw picks the first triangle whose cumulative area lies strictly
// above the draw's share of the total, so a zero-area triangle is never picked, and two draws place a uniform point in
// it. Returns false when no triangle has positive area.
static bool SampleTargetPoints(std::span<const XMFLOAT2> points, std::span<const uint16_t> indices16, std::span<const uint32_t> indices32, common::RandomEngine& rRandomEngine, std::span<XMFLOAT2> targetPoints)
{
	auto IndexedPoint = [&](int64_t i) -> Clipper2Lib::PointD
	{
		XMFLOAT2 f2Point = points[indices16.empty() ? indices32[i] : indices16[i]];
		return Clipper2Lib::PointD(f2Point.x, f2Point.y);
	};

	int64_t iIndexCount = std::ssize(indices16) + std::ssize(indices32);
	// The first index of each triangle with positive area, and the running sum of those triangles' doubled areas.
	std::vector<int64_t> triangleStarts;
	std::vector<double> cumulativeAreas;
	triangleStarts.reserve(static_cast<size_t>(iIndexCount / 3));
	cumulativeAreas.reserve(static_cast<size_t>(iIndexCount / 3));
	double fTotalArea = 0.0;
	for (int64_t i = 0; i + 2 < iIndexCount; i += 3)
	{
		double fDoubledArea = std::abs(Cross(IndexedPoint(i), IndexedPoint(i + 1), IndexedPoint(i + 2)));
		if (fDoubledArea == 0.0)
		{
			continue;
		}
		fTotalArea += fDoubledArea;
		triangleStarts.push_back(i);
		cumulativeAreas.push_back(fTotalArea);
	}
	if (triangleStarts.empty())
	{
		return false;
	}

	for (XMFLOAT2& rf2Point : targetPoints)
	{
		// The draw is below 1, so the product stays below the last cumulative area and the search always finds one.
		double fDraw = static_cast<double>(common::RandomUnitFloat(rRandomEngine)) * fTotalArea;
		int64_t iStart = triangleStarts.at(static_cast<size_t>(std::ranges::upper_bound(cumulativeAreas, fDraw) - cumulativeAreas.begin()));
		Clipper2Lib::PointD pointA = IndexedPoint(iStart);
		Clipper2Lib::PointD pointB = IndexedPoint(iStart + 1);
		Clipper2Lib::PointD pointC = IndexedPoint(iStart + 2);
		double fU = static_cast<double>(common::RandomUnitFloat(rRandomEngine));
		double fV = static_cast<double>(common::RandomUnitFloat(rRandomEngine));
		// A point past the diagonal of the parallelogram the two edges span reflects back into the triangle.
		if (fU + fV > 1.0)
		{
			fU = 1.0 - fU;
			fV = 1.0 - fV;
		}
		rf2Point = XMFLOAT2(static_cast<float>(pointA.x + fU * (pointB.x - pointA.x) + fV * (pointC.x - pointA.x)), static_cast<float>(pointA.y + fU * (pointB.y - pointA.y) + fV * (pointC.y - pointA.y)));
	}
	return true;
}

// Whether two edges of the polygon that share no corner touch or cross.
static bool PolygonTouchesItself(std::span<const XMFLOAT2> polygon)
{
	int64_t iCount = std::ssize(polygon);
	auto Corner = [&](int64_t i)
	{
		XMFLOAT2 f2Corner = polygon[static_cast<size_t>(i % iCount)];
		return Clipper2Lib::PointD(f2Corner.x, f2Corner.y);
	};
	for (int64_t i = 0; i < iCount; ++i)
	{
		for (int64_t j = i + 2; j < iCount; ++j)
		{
			if ((i != 0 || j != iCount - 1) && SegmentsTouch(Corner(i), Corner(i + 1), Corner(j), Corner(j + 1)))
			{
				return true;
			}
		}
	}
	return false;
}


std::optional<common::ChunkFlags_t> ExportHitShape::Handles(const std::filesystem::directory_entry& rDirectoryEntry)
{
	return rDirectoryEntry.is_regular_file() && rDirectoryEntry.path().filename().native().ends_with(kSidecarExtension) ? std::optional<common::ChunkFlags_t>(common::ChunkFlags::kHitShape) : std::nullopt;
}

std::string ExportHitShape::GetInputFingerprint() const
{
	std::filesystem::path modelPath = GetModelPath(mInputPath);
	std::string fingerprint = ExportModel::InputFingerprint(modelPath);
	// The content key ExportJob::CaptureInputFingerprint derives from a fingerprint.
	std::string contentKey = std::format("{:016x}", common::Crc(fingerprint));
	auto it = ExportModel::sContentKeys.find(modelPath.native());
	if (it == ExportModel::sContentKeys.end() || it->second != contentKey)
	{
		throw std::runtime_error(std::format("\"{}\" differs from the inputs its model \"{}\" was packed from in this run", mInputPath, modelPath));
	}
	return fingerprint;
}

// Every model bakes its target points from a stream seeded by the job's path CRC, so identical inputs bake identical
// bytes. A count N model's hit shape is its top-down silhouette when that has at most N corners, and otherwise the
// silhouette grown outward by ReduceOutward's steps until N corners remain. Every step adds area outside the ring and
// none lets it cross itself, so the hit shape contains the whole silhouette and may extend past the hull.
void ExportHitShape::Export()
{
	gpFileManager->mpInputFingerprintCache->RequirePinned(mInputPath);
	nlohmann::json metadataJson = common::ReadModelMetadataJson(mInputPath);
	common::ModelMetadata metadata = common::ReadModelMetadata(metadataJson, mInputPath);
	int64_t iCornerCount = common::ReadModelHitboxCornerCount(metadataJson, mInputPath);

	std::filesystem::path modelPath = GetModelPath(mInputPath);
	gpFileManager->mpInputFingerprintCache->RequirePinned(modelPath);
	common::ModelHeader modelHeader {};
	ExportModel::SetAlignment(modelHeader, metadata);
	ExportModel::ModelFile modelFile = ExportModel::ReadModelFile(modelPath);
	ExportModel::AlignedPositions alignedPositions = ExportModel::AlignPositions(modelFile.vertices, modelHeader);

	common::ModelHitShape hitShape {};
	common::RandomEngine randomEngine(mCrc);
	if (!SampleTargetPoints(alignedPositions.topDown, modelFile.indices16, modelFile.indices32, randomEngine, hitShape.pf2TargetPoints))
	{
		throw std::runtime_error(std::format("\"{}\" model has no top-down triangle with area", mInputPath));
	}

	// A sphere bakes no vertices.
	if (iCornerCount != 0)
	{
		std::optional<Clipper2Lib::PathD> optionalSilhouette = BuildSilhouette(alignedPositions.topDown, modelFile.indices16, modelFile.indices32);
		if (!optionalSilhouette)
		{
			throw std::runtime_error(std::format("\"{}\" model's top-down pieces do not join into one silhouette", mInputPath));
		}
		Clipper2Lib::PathD& rRing = *optionalSilhouette;
		if (rRing.empty())
		{
			throw std::runtime_error(std::format("\"{}\" model has no top-down triangle with area", mInputPath));
		}
		if (!ReduceOutward(rRing, iCornerCount))
		{
			throw std::runtime_error(std::format("\"{}\" silhouette cannot grow outward to {} corners without crossing itself", mInputPath, iCornerCount));
		}
		std::vector<XMFLOAT2> polygon;
		polygon.reserve(static_cast<size_t>(std::ssize(rRing)));
		for (const Clipper2Lib::PointD& rPoint : rRing)
		{
			polygon.emplace_back(static_cast<float>(rPoint.x), static_cast<float>(rPoint.y));
		}
		if (PolygonTouchesItself(polygon))
		{
			throw std::runtime_error(std::format("\"{}\" hit shape crosses or touches itself", mInputPath));
		}
		if (!common::IsPolygonCcw(polygon))
		{
			throw std::runtime_error(std::format("\"{}\" hit shape is not counter-clockwise", mInputPath));
		}
		std::ranges::copy(polygon, hitShape.pf2Vertices);
		hitShape.iVertexCount = static_cast<int32_t>(std::ssize(polygon));
	}

	[[maybe_unused]] auto [pHeader, dataSpan] = AllocateHeaderAndData(static_cast<int64_t>(sizeof(common::ModelHitShape)));
	std::memcpy(dataSpan.data(), &hitShape, sizeof(hitShape));
}
