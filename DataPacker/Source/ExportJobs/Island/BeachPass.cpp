#include "BeachPass.h"


struct BeachLeaf
{
	int64_t iWidth = 0;
	int64_t iHeight = 0;
	float fMetersPerTexel = 0.0f;
};

// One half-float step above the threshold: a texel at it could sink, since Terrain.vert compares an inexact LINEAR sample.
constexpr float kfHeightFloorMeters = common::kfUnderwaterMaskThresholdMeters + 1.0f / 512.0f;

constexpr float kfLandMeters = 0.1f;
constexpr float kfShelfBandMeters = 0.25f;
constexpr float kfGateStartMeters = 12.0f;
constexpr float kfGateEndMeters = 22.0f;
constexpr float kfPatchSoftness = 0.15f;

// fEdgeZero may exceed fEdgeOne, which reverses the ramp.
float Smoothstep(float fEdgeZero, float fEdgeOne, float fValue)
{
	float fT = std::clamp((fValue - fEdgeZero) / (fEdgeOne - fEdgeZero), 0.0f, 1.0f);
	return fT * fT * (3.0f - 2.0f * fT);
}

// Odd remap with slope 1 + kfGain at Z=0 and identity from kfBandMeters out; it stays monotone while kfGain is below 4.63.
static void ApplyHeightCurve(std::span<float> elevation)
{
	static constexpr float kfBandMeters = 1.0f;
	static constexpr float kfGain = 3.0f;

	for (float& rfHeight : elevation)
	{
		float fT = std::abs(rfHeight) / kfBandMeters;
		if (fT >= 1.0f)
		{
			continue;
		}

		float fRemaining = 1.0f - fT;
		float fRemainingSquared = fRemaining * fRemaining;
		rfHeight = std::copysign(kfBandMeters * (fT + kfGain * fT * fRemainingSquared * fRemainingSquared), rfHeight);
	}
}

// Exact Euclidean distance in meters from each texel to the nearest texel at or above kfLandMeters (Felzenszwalb-Huttenlocher).
static std::vector<float> DistancesToLand(std::span<const float> elevation, const BeachLeaf& rLeaf)
{
	// Finite, because the parabola intersection subtracts two of these.
	static constexpr double kfNoLand = 1.0e20;

	std::vector<double> squaredDistances(elevation.size());
	for (int64_t i = 0; i < std::ssize(squaredDistances); ++i)
	{
		squaredDistances.at(i) = elevation[i] >= kfLandMeters ? 0.0 : kfNoLand;
	}

	int64_t iLongestLine = std::max(rLeaf.iWidth, rLeaf.iHeight);
	std::vector<double> line(static_cast<size_t>(iLongestLine));
	std::vector<int64_t> roots(static_cast<size_t>(iLongestLine));
	std::vector<double> boundaries(static_cast<size_t>(iLongestLine) + 1);
	auto TransformLine = [&](int64_t iStart, int64_t iStride, int64_t iCount)
	{
		for (int64_t i = 0; i < iCount; ++i)
		{
			line.at(i) = squaredDistances.at(iStart + i * iStride);
		}

		auto Intersection = [&line](int64_t iRight, int64_t iLeft) -> double
		{
			double fRight = static_cast<double>(iRight);
			double fLeft = static_cast<double>(iLeft);
			return (line.at(iRight) + fRight * fRight - line.at(iLeft) - fLeft * fLeft) / (2.0 * (fRight - fLeft));
		};

		// Lower envelope of the parabolas rooted at each position; roots[k] wins from boundaries[k] to boundaries[k + 1].
		int64_t iEnvelope = 0;
		roots.at(0) = 0;
		boundaries.at(0) = -std::numeric_limits<double>::infinity();
		boundaries.at(1) = std::numeric_limits<double>::infinity();
		for (int64_t i = 1; i < iCount; ++i)
		{
			double fBoundary = Intersection(i, roots.at(iEnvelope));
			while (fBoundary <= boundaries.at(iEnvelope))
			{
				--iEnvelope;
				fBoundary = Intersection(i, roots.at(iEnvelope));
			}
			++iEnvelope;
			roots.at(iEnvelope) = i;
			boundaries.at(iEnvelope) = fBoundary;
			boundaries.at(iEnvelope + 1) = std::numeric_limits<double>::infinity();
		}

		iEnvelope = 0;
		for (int64_t i = 0; i < iCount; ++i)
		{
			while (boundaries.at(iEnvelope + 1) < static_cast<double>(i))
			{
				++iEnvelope;
			}
			int64_t iRoot = roots.at(iEnvelope);
			double fOffset = static_cast<double>(i - iRoot);
			squaredDistances.at(iStart + i * iStride) = fOffset * fOffset + line.at(iRoot);
		}
	};
	for (int64_t i = 0; i < rLeaf.iHeight; ++i)
	{
		TransformLine(i * rLeaf.iWidth, 1, rLeaf.iWidth);
	}
	for (int64_t i = 0; i < rLeaf.iWidth; ++i)
	{
		TransformLine(i, rLeaf.iWidth, rLeaf.iHeight);
	}

	std::vector<float> distances(static_cast<size_t>(std::ssize(squaredDistances)));
	for (int64_t i = 0; i < std::ssize(distances); ++i)
	{
		distances.at(i) = static_cast<float>(std::sqrt(squaredDistances.at(i))) * rLeaf.fMetersPerTexel;
	}
	return distances;
}

// Lowers the coast toward a linear foreshore that joins a Dean profile with equal slope, measured from the land line so
// the flat shelf's noise does not define the shore. It only lowers, so bays keep their deep water and steep coast barely changes.
static void ApplyDistanceProfile(std::span<float> elevation, const BeachLeaf& rLeaf, std::span<const float> distances)
{
	static constexpr float kfForeshoreSlope = 0.15f;
	static constexpr float kfForeshoreSlopeVariation = 0.4f;
	static constexpr float kfSlopePeriodXMeters = 73.0f;
	static constexpr float kfSlopePeriodYMeters = 127.0f;
	static constexpr float kfForeshoreDropMeters = 0.6f;
	static constexpr float kfDeanScale = 0.5f;
	static constexpr float kfSmoothRadiusMeters = 0.15f;
	static constexpr float kfSmoothRampMeters = 2.0f;
	static constexpr float kfBlendStartMeters = 25.0f;
	static constexpr float kfBlendEndMeters = 45.0f;

	for (int64_t i = 0; i < rLeaf.iHeight; ++i)
	{
		float fY = (0.5f * static_cast<float>(rLeaf.iHeight) - static_cast<float>(i) - 0.5f) * rLeaf.fMetersPerTexel;
		for (int64_t j = 0; j < rLeaf.iWidth; ++j)
		{
			float& rfHeight = elevation[i * rLeaf.iWidth + j];
			if (rfHeight < kfHeightFloorMeters)
			{
				continue;
			}

			// Land has a distance of zero, where the profile at radius zero would flatten it to kfLandMeters.
			if (rfHeight >= kfLandMeters)
			{
				continue;
			}

			float fDistance = distances[i * rLeaf.iWidth + j];
			if (fDistance >= kfBlendEndMeters)
			{
				continue;
			}

			float fX = (static_cast<float>(j) + 0.5f - 0.5f * static_cast<float>(rLeaf.iWidth)) * rLeaf.fMetersPerTexel;
			float fSlope = kfForeshoreSlope * (1.0f + kfForeshoreSlopeVariation * std::sin(XM_2PI * fX / kfSlopePeriodXMeters + 1.0f) * std::sin(XM_2PI * fY / kfSlopePeriodYMeters + 2.0f));
			float fJoinMeters = kfForeshoreDropMeters / fSlope;
			float fProfile = kfLandMeters - fSlope * fDistance;
			if (fDistance > fJoinMeters)
			{
				// With offset = xs^(1/3), the Dean curve's slope at distance xs equals fSlope, which makes the join tangent.
				float fDeanOffset = 2.0f * kfDeanScale / (3.0f * fSlope);
				float fDeanOrigin = fDeanOffset * fDeanOffset * fDeanOffset;
				fProfile = kfLandMeters - kfForeshoreDropMeters - kfDeanScale * (std::pow(fDistance - fJoinMeters + fDeanOrigin, 2.0f / 3.0f) - fDeanOffset * fDeanOffset);
			}
			fProfile = std::max(fProfile, kfHeightFloorMeters);

			// Non-land texels sit at least one texel from land, so the radius is never zero.
			float fRadius = kfSmoothRadiusMeters * std::min(fDistance / kfSmoothRampMeters, 1.0f);
			float fOverlap = std::max(fRadius - std::abs(rfHeight - fProfile), 0.0f) / fRadius;
			float fSmoothMinimum = std::min(rfHeight, fProfile) - 0.25f * fRadius * fOverlap * fOverlap;
			float fBlended = fSmoothMinimum + Smoothstep(kfBlendStartMeters, kfBlendEndMeters, fDistance) * (rfHeight - fSmoothMinimum);
			rfHeight = std::max(fBlended, kfHeightFloorMeters);
		}
	}
}

// A low-frequency field in -1..1, independent of the coast.
static std::vector<float> PatchField(const BeachLeaf& rLeaf)
{
	struct Wave
	{
		float fDirectionX = 0.0f;
		float fDirectionY = 0.0f;
		float fWavelengthMeters = 0.0f;
		float fPhase = 0.0f;
	};

	static constexpr Wave kpWaves[] =
	{
		{.fDirectionX = 0.6f, .fDirectionY = 0.8f, .fWavelengthMeters = 83.0f, .fPhase = 1.0f},
		{.fDirectionX = -0.8f, .fDirectionY = 0.6f, .fWavelengthMeters = 109.0f, .fPhase = 2.5f},
		{.fDirectionX = 0.96f, .fDirectionY = 0.28f, .fWavelengthMeters = 143.0f, .fPhase = 4.0f},
	};

	std::vector<float> field(static_cast<size_t>(rLeaf.iWidth * rLeaf.iHeight));
	for (int64_t i = 0; i < rLeaf.iHeight; ++i)
	{
		float fY = (0.5f * static_cast<float>(rLeaf.iHeight) - static_cast<float>(i) - 0.5f) * rLeaf.fMetersPerTexel;
		for (int64_t j = 0; j < rLeaf.iWidth; ++j)
		{
			float fX = (static_cast<float>(j) + 0.5f - 0.5f * static_cast<float>(rLeaf.iWidth)) * rLeaf.fMetersPerTexel;
			float fField = 0.0f;
			for (const Wave& rWave : kpWaves)
			{
				fField += std::sin(XM_2PI * (rWave.fDirectionX * fX + rWave.fDirectionY * fY) / rWave.fWavelengthMeters + rWave.fPhase);
			}
			field.at(i * rLeaf.iWidth + j) = fField / static_cast<float>(std::ssize(kpWaves));
		}
	}
	return field;
}

// The mean weight over the shelf rises monotonically with the edge, so a fixed bisection is deterministic.
static float SolveBarFieldEdge(std::span<const float> shelfField)
{
	static constexpr int64_t kiBisectionCount = 24;

	auto MeanWeight = [&shelfField](float fEdge) -> double
	{
		double fSum = 0.0;
		for (float fField : shelfField)
		{
			fSum += Smoothstep(fEdge + kfPatchSoftness, fEdge - kfPatchSoftness, fField);
		}
		return fSum / static_cast<double>(std::ssize(shelfField));
	};

	double fTargetWeight = static_cast<double>(kfBeachBarCoveragePercent) / 100.0;
	float fLow = -1.0f - kfPatchSoftness;
	float fHigh = 1.0f + kfPatchSoftness;
	for (int64_t i = 0; i < kiBisectionCount; ++i)
	{
		float fMiddle = 0.5f * (fLow + fHigh);
		if (MeanWeight(fMiddle) < fTargetWeight)
		{
			fLow = fMiddle;
		}
		else
		{
			fHigh = fMiddle;
		}
	}
	return 0.5f * (fLow + fHigh);
}

void ApplyBeachPass(std::span<float> elevation, int64_t iWidth, int64_t iHeight, float fMetersPerTexel)
{
	BeachLeaf leaf {.iWidth = iWidth, .iHeight = iHeight, .fMetersPerTexel = fMetersPerTexel};

	std::vector<float> source(elevation.begin(), elevation.end());
	std::vector<float> curve = source;
	ApplyHeightCurve(curve);
	std::vector<float> distances = DistancesToLand(source, leaf);
	std::vector<float> field = PatchField(leaf);

	// The profile removes the shelf, and the curve then steepens what remains around Z=0.
	ApplyDistanceProfile(elevation, leaf, distances);
	ApplyHeightCurve(elevation);

	std::vector<float> shelfField;
	for (int64_t i = 0; i < std::ssize(source); ++i)
	{
		float fHeight = source.at(i);
		if (std::abs(fHeight) <= kfShelfBandMeters && distances.at(i) >= kfGateEndMeters)
		{
			shelfField.push_back(field.at(i));
		}
	}

	// Bars only lower source heights, so a leaf with no shallows has none to keep.
	if (shelfField.empty())
	{
		return;
	}

	float fFieldEdge = SolveBarFieldEdge(shelfField);
	for (int64_t i = 0; i < std::ssize(source); ++i)
	{
		float fBar = std::min(source.at(i), std::max(curve.at(i) - kfBeachBarDepthMeters, kfHeightFloorMeters));
		float fWeight = Smoothstep(kfGateStartMeters, kfGateEndMeters, distances.at(i)) * Smoothstep(fFieldEdge + kfPatchSoftness, fFieldEdge - kfPatchSoftness, field.at(i));
		elevation[i] = std::lerp(elevation[i], fBar, fWeight);
	}
}

struct ShorelineSegment
{
	double fStartX = 0.0;
	double fStartY = 0.0;
	double fEndX = 0.0;
	double fEndY = 0.0;
};

struct ShoreBoundingVolumeNode
{
	double fMinX = 0.0;
	double fMinY = 0.0;
	double fMaxX = 0.0;
	double fMaxY = 0.0;
	// Internal node (iCount == 0): left child is nodeIndex + 1, right child is iFirst.
	// Leaf node (iCount > 0): segments[iFirst .. iFirst + iCount - 1].
	int64_t iFirst = 0;
	int64_t iCount = 0;
};

static std::vector<ShorelineSegment> ExtractShorelineSegments(std::span<const float> elevation, int64_t iWidth, int64_t iHeight)
{
	std::vector<ShorelineSegment> segments;
	auto CrossingFraction = [](float fHeightA, float fHeightB) -> double
	{
		double fAbsoluteA = std::abs(static_cast<double>(fHeightA));
		double fAbsoluteB = std::abs(static_cast<double>(fHeightB));
		return fAbsoluteA / (fAbsoluteA + fAbsoluteB);
	};
	auto OppositeSigns = [](float fHeightA, float fHeightB) -> bool
	{
		return (fHeightA > 0.0f && fHeightB < 0.0f) || (fHeightA < 0.0f && fHeightB > 0.0f);
	};

	for (int64_t iY = 0; iY + 1 < iHeight; ++iY)
	{
		int64_t iRow0 = iY * iWidth;
		int64_t iRow1 = iRow0 + iWidth;
		double fY = static_cast<double>(iY);
		for (int64_t iX = 0; iX + 1 < iWidth; ++iX)
		{
			float fHeight00 = elevation[iRow0 + iX];
			float fHeight10 = elevation[iRow0 + iX + 1];
			float fHeight11 = elevation[iRow1 + iX + 1];
			float fHeight01 = elevation[iRow1 + iX];

			bool bZero00 = fHeight00 == 0.0f;
			bool bZero10 = fHeight10 == 0.0f;
			bool bZero11 = fHeight11 == 0.0f;
			bool bZero01 = fHeight01 == 0.0f;
			uint32_t uiZeroMask = (bZero00 ? 1ui32 : 0ui32) | (bZero10 ? 2ui32 : 0ui32) | (bZero11 ? 4ui32 : 0ui32) | (bZero01 ? 8ui32 : 0ui32);

			uint32_t uiMask = 0;
			if (uiZeroMask == 0)
			{
				uiMask = (fHeight00 > 0.0f ? 1ui32 : 0ui32) | (fHeight10 > 0.0f ? 2ui32 : 0ui32) | (fHeight11 > 0.0f ? 4ui32 : 0ui32) | (fHeight01 > 0.0f ? 8ui32 : 0ui32);
				if (uiMask == 0 || uiMask == 15)
				{
					continue;
				}
			}

			double fX = static_cast<double>(iX);
			auto Top = [&]() -> std::pair<double, double>
			{
				return {fX + CrossingFraction(fHeight00, fHeight10), fY};
			};
			auto Right = [&]() -> std::pair<double, double>
			{
				return {fX + 1.0, fY + CrossingFraction(fHeight10, fHeight11)};
			};
			auto Bottom = [&]() -> std::pair<double, double>
			{
				return {fX + CrossingFraction(fHeight01, fHeight11), fY + 1.0};
			};
			auto Left = [&]() -> std::pair<double, double>
			{
				return {fX, fY + CrossingFraction(fHeight00, fHeight01)};
			};
			auto Emit = [&segments](std::pair<double, double> pointA, std::pair<double, double> pointB)
			{
				segments.push_back({.fStartX = pointA.first, .fStartY = pointA.second, .fEndX = pointB.first, .fEndY = pointB.second});
			};

			if (uiZeroMask != 0)
			{
				std::pair<double, double> point00(fX, fY);
				std::pair<double, double> point10(fX + 1.0, fY);
				std::pair<double, double> point11(fX + 1.0, fY + 1.0);
				std::pair<double, double> point01(fX, fY + 1.0);

				if (bZero00 && bZero10)
				{
					Emit(point00, point10);
				}
				if (bZero10 && bZero11)
				{
					Emit(point10, point11);
				}
				if (bZero01 && bZero11)
				{
					Emit(point01, point11);
				}
				if (bZero00 && bZero01)
				{
					Emit(point00, point01);
				}

				int64_t iZeroCount = std::popcount(uiZeroMask);
				if (iZeroCount >= 3)
				{
					continue;
				}

				if (iZeroCount == 2)
				{
					if (bZero00 && bZero10)
					{
						if (OppositeSigns(fHeight01, fHeight11))
						{
							double fCrossX = fX + CrossingFraction(fHeight01, fHeight11);
							Emit({fCrossX, fY}, {fCrossX, fY + 1.0});
						}
					}
					else if (bZero01 && bZero11)
					{
						if (OppositeSigns(fHeight00, fHeight10))
						{
							double fCrossX = fX + CrossingFraction(fHeight00, fHeight10);
							Emit({fCrossX, fY}, {fCrossX, fY + 1.0});
						}
					}
					else if (bZero00 && bZero01)
					{
						if (OppositeSigns(fHeight10, fHeight11))
						{
							double fCrossY = fY + CrossingFraction(fHeight10, fHeight11);
							Emit({fX, fCrossY}, {fX + 1.0, fCrossY});
						}
					}
					else if (bZero10 && bZero11)
					{
						if (OppositeSigns(fHeight00, fHeight01))
						{
							double fCrossY = fY + CrossingFraction(fHeight00, fHeight01);
							Emit({fX, fCrossY}, {fX + 1.0, fCrossY});
						}
					}
					else if (bZero00 && bZero11)
					{
						if (OppositeSigns(fHeight10, fHeight01))
						{
							Emit(point00, point11);
						}
						else
						{
							Emit(point00, point00);
							Emit(point11, point11);
						}
					}
					else
					{
						if (OppositeSigns(fHeight00, fHeight11))
						{
							Emit(point10, point01);
						}
						else
						{
							Emit(point10, point10);
							Emit(point01, point01);
						}
					}
					continue;
				}

				auto EmitSingleZeroCorner = [&](std::pair<double, double> zeroPoint, uint32_t uiCrossingMask, auto&& rCrossPointA, auto&& rCrossPointB)
				{
					switch (uiCrossingMask)
					{
						case 3:
							Emit(zeroPoint, zeroPoint);
							Emit(rCrossPointA(), rCrossPointB());
							break;
						case 1:
							Emit(zeroPoint, rCrossPointA());
							break;
						case 2:
							Emit(zeroPoint, rCrossPointB());
							break;
						default:
							Emit(zeroPoint, zeroPoint);
							break;
					}
				};

				if (bZero00)
				{
					uint32_t uiCrossingMask = (OppositeSigns(fHeight10, fHeight11) ? 1ui32 : 0ui32) | (OppositeSigns(fHeight01, fHeight11) ? 2ui32 : 0ui32);
					EmitSingleZeroCorner(point00, uiCrossingMask, Right, Bottom);
				}
				else if (bZero10)
				{
					uint32_t uiCrossingMask = (OppositeSigns(fHeight00, fHeight01) ? 1ui32 : 0ui32) | (OppositeSigns(fHeight01, fHeight11) ? 2ui32 : 0ui32);
					EmitSingleZeroCorner(point10, uiCrossingMask, Left, Bottom);
				}
				else if (bZero11)
				{
					uint32_t uiCrossingMask = (OppositeSigns(fHeight00, fHeight10) ? 1ui32 : 0ui32) | (OppositeSigns(fHeight00, fHeight01) ? 2ui32 : 0ui32);
					EmitSingleZeroCorner(point11, uiCrossingMask, Top, Left);
				}
				else
				{
					uint32_t uiCrossingMask = (OppositeSigns(fHeight00, fHeight10) ? 1ui32 : 0ui32) | (OppositeSigns(fHeight10, fHeight11) ? 2ui32 : 0ui32);
					EmitSingleZeroCorner(point01, uiCrossingMask, Top, Right);
				}
				continue;
			}

			switch (uiMask)
			{
				case 1:
				case 14:
					Emit(Top(), Left());
					break;
				case 2:
				case 13:
					Emit(Top(), Right());
					break;
				case 3:
				case 12:
					Emit(Left(), Right());
					break;
				case 4:
				case 11:
					Emit(Right(), Bottom());
					break;
				case 5:
				case 10:
				{
					// Sign of the bilinear saddle numerator matches both masks because flipping land/water
					// also flips the saddle denominator.
					double fSaddle = static_cast<double>(fHeight00) * static_cast<double>(fHeight11) - static_cast<double>(fHeight10) * static_cast<double>(fHeight01);
					if (fSaddle > 0.0)
					{
						Emit(Top(), Right());
						Emit(Left(), Bottom());
					}
					else if (fSaddle < 0.0)
					{
						Emit(Top(), Left());
						Emit(Right(), Bottom());
					}
					else
					{
						Emit(Top(), Bottom());
						Emit(Left(), Right());
					}
					break;
				}
				case 6:
				case 9:
					Emit(Top(), Bottom());
					break;
				case 7:
				case 8:
					Emit(Left(), Bottom());
					break;
			}
		}
	}

	return segments;
}

static void BuildShoreBoundingVolumeNode(std::vector<ShoreBoundingVolumeNode>& rNodes, std::span<ShorelineSegment> segments, int64_t iStart, int64_t iCount)
{
	static constexpr int64_t kiMaxLeafSegments = 8;

	double fMinX = std::numeric_limits<double>::infinity();
	double fMinY = std::numeric_limits<double>::infinity();
	double fMaxX = -std::numeric_limits<double>::infinity();
	double fMaxY = -std::numeric_limits<double>::infinity();
	double fCentroidMinX = std::numeric_limits<double>::infinity();
	double fCentroidMinY = std::numeric_limits<double>::infinity();
	double fCentroidMaxX = -std::numeric_limits<double>::infinity();
	double fCentroidMaxY = -std::numeric_limits<double>::infinity();

	for (int64_t i = iStart; i < iStart + iCount; ++i)
	{
		const ShorelineSegment& rSegment = segments[i];
		fMinX = std::min({fMinX, rSegment.fStartX, rSegment.fEndX});
		fMinY = std::min({fMinY, rSegment.fStartY, rSegment.fEndY});
		fMaxX = std::max({fMaxX, rSegment.fStartX, rSegment.fEndX});
		fMaxY = std::max({fMaxY, rSegment.fStartY, rSegment.fEndY});
		double fCentroidX = rSegment.fStartX + rSegment.fEndX;
		double fCentroidY = rSegment.fStartY + rSegment.fEndY;
		fCentroidMinX = std::min(fCentroidMinX, fCentroidX);
		fCentroidMinY = std::min(fCentroidMinY, fCentroidY);
		fCentroidMaxX = std::max(fCentroidMaxX, fCentroidX);
		fCentroidMaxY = std::max(fCentroidMaxY, fCentroidY);
	}

	int64_t iNode = std::ssize(rNodes);
	rNodes.push_back({.fMinX = fMinX, .fMinY = fMinY, .fMaxX = fMaxX, .fMaxY = fMaxY, .iFirst = iStart, .iCount = iCount});
	if (iCount <= kiMaxLeafSegments)
	{
		return;
	}

	int64_t iMiddle = iStart + iCount / 2;
	bool bSplitX = (fCentroidMaxX - fCentroidMinX) >= (fCentroidMaxY - fCentroidMinY);
	std::nth_element(segments.begin() + iStart, segments.begin() + iMiddle, segments.begin() + iStart + iCount, [bSplitX](const ShorelineSegment& rLeft, const ShorelineSegment& rRight)
	{
		if (bSplitX)
		{
			return (rLeft.fStartX + rLeft.fEndX) < (rRight.fStartX + rRight.fEndX);
		}
		return (rLeft.fStartY + rLeft.fEndY) < (rRight.fStartY + rRight.fEndY);
	});

	BuildShoreBoundingVolumeNode(rNodes, segments, iStart, iMiddle - iStart);
	int64_t iRightChild = std::ssize(rNodes);
	rNodes.at(iNode).iFirst = iRightChild;
	rNodes.at(iNode).iCount = 0;
	BuildShoreBoundingVolumeNode(rNodes, segments, iMiddle, iStart + iCount - iMiddle);
}

static double PointToSegmentSquaredDistance(double fPointX, double fPointY, const ShorelineSegment& rSegment)
{
	double fSegmentDeltaX = rSegment.fEndX - rSegment.fStartX;
	double fSegmentDeltaY = rSegment.fEndY - rSegment.fStartY;
	double fPointOffsetX = fPointX - rSegment.fStartX;
	double fPointOffsetY = fPointY - rSegment.fStartY;
	double fLengthSquared = fSegmentDeltaX * fSegmentDeltaX + fSegmentDeltaY * fSegmentDeltaY;
	if (fLengthSquared == 0.0)
	{
		return fPointOffsetX * fPointOffsetX + fPointOffsetY * fPointOffsetY;
	}

	double fT = std::clamp((fPointOffsetX * fSegmentDeltaX + fPointOffsetY * fSegmentDeltaY) / fLengthSquared, 0.0, 1.0);
	double fDeltaX = fPointOffsetX - fT * fSegmentDeltaX;
	double fDeltaY = fPointOffsetY - fT * fSegmentDeltaY;
	return fDeltaX * fDeltaX + fDeltaY * fDeltaY;
}

static double AabbSquaredDistance(double fPointX, double fPointY, const ShoreBoundingVolumeNode& rNode)
{
	double fDeltaX = 0.0;
	if (fPointX < rNode.fMinX)
	{
		fDeltaX = rNode.fMinX - fPointX;
	}
	else if (fPointX > rNode.fMaxX)
	{
		fDeltaX = fPointX - rNode.fMaxX;
	}

	double fDeltaY = 0.0;
	if (fPointY < rNode.fMinY)
	{
		fDeltaY = rNode.fMinY - fPointY;
	}
	else if (fPointY > rNode.fMaxY)
	{
		fDeltaY = fPointY - rNode.fMaxY;
	}

	return fDeltaX * fDeltaX + fDeltaY * fDeltaY;
}

static double QueryNearestSquaredDistance(double fPointX, double fPointY, double fMaxSquaredDistance, std::span<const ShoreBoundingVolumeNode> nodes, std::span<const ShorelineSegment> segments, int64_t& riCachedSegment)
{
	if (nodes.empty())
	{
		return fMaxSquaredDistance;
	}

	double fBestSquaredDistance = fMaxSquaredDistance;
	if (riCachedSegment >= 0)
	{
		double fCachedSquaredDistance = PointToSegmentSquaredDistance(fPointX, fPointY, segments[riCachedSegment]);
		if (fCachedSquaredDistance < fBestSquaredDistance)
		{
			fBestSquaredDistance = fCachedSquaredDistance;
		}
	}

	if (AabbSquaredDistance(fPointX, fPointY, nodes[0]) >= fBestSquaredDistance)
	{
		return fBestSquaredDistance;
	}

	std::array<int64_t, 64> stack {};
	int64_t iStackCount = 0;
	stack.at(iStackCount++) = 0;

	while (iStackCount > 0)
	{
		int64_t iNodeIndex = stack.at(--iStackCount);
		const ShoreBoundingVolumeNode& rNode = nodes[iNodeIndex];
		if (AabbSquaredDistance(fPointX, fPointY, rNode) >= fBestSquaredDistance)
		{
			continue;
		}

		if (rNode.iCount > 0)
		{
			for (int64_t i = rNode.iFirst; i < rNode.iFirst + rNode.iCount; ++i)
			{
				double fDistanceSquared = PointToSegmentSquaredDistance(fPointX, fPointY, segments[i]);
				if (fDistanceSquared < fBestSquaredDistance)
				{
					fBestSquaredDistance = fDistanceSquared;
					riCachedSegment = i;
				}
			}
			continue;
		}

		int64_t iLeft = iNodeIndex + 1;
		int64_t iRight = rNode.iFirst;
		double fLeftSquaredDistance = AabbSquaredDistance(fPointX, fPointY, nodes[iLeft]);
		double fRightSquaredDistance = AabbSquaredDistance(fPointX, fPointY, nodes[iRight]);
		if (fLeftSquaredDistance < fRightSquaredDistance)
		{
			if (fRightSquaredDistance < fBestSquaredDistance)
			{
				stack.at(iStackCount++) = iRight;
			}
			if (fLeftSquaredDistance < fBestSquaredDistance)
			{
				stack.at(iStackCount++) = iLeft;
			}
		}
		else
		{
			if (fLeftSquaredDistance < fBestSquaredDistance)
			{
				stack.at(iStackCount++) = iLeft;
			}
			if (fRightSquaredDistance < fBestSquaredDistance)
			{
				stack.at(iStackCount++) = iRight;
			}
		}
	}

	return fBestSquaredDistance;
}

std::vector<float> ComputeSignedShoreDistance(std::span<const float> elevation, int64_t iWidth, int64_t iHeight, float fMetersPerTexel)
{
	ASSERT(iWidth >= 2 && iHeight >= 2);
	std::vector<ShorelineSegment> segments = ExtractShorelineSegments(elevation, iWidth, iHeight);
	std::vector<ShoreBoundingVolumeNode> nodes;
	if (!segments.empty())
	{
		nodes.reserve(static_cast<size_t>(std::ssize(segments)));
		BuildShoreBoundingVolumeNode(nodes, segments, 0, std::ssize(segments));
	}

	double fTexelSizeMeters = static_cast<double>(fMetersPerTexel);
	double fMaxOffshoreTexels = static_cast<double>(common::kfShoreSdfMaxMeters) / fTexelSizeMeters;
	double fMaxInlandTexels = std::abs(static_cast<double>(common::kfShoreSdfMinInlandMeters)) / fTexelSizeMeters;
	double fMaxOffshoreSquared = fMaxOffshoreTexels * fMaxOffshoreTexels;
	double fMaxInlandSquared = fMaxInlandTexels * fMaxInlandTexels;

	std::vector<float> signedDistances(elevation.size());
	int64_t iRowStartCachedSegment = -1;
	for (int64_t iY = 0; iY < iHeight; ++iY)
	{
		int64_t iRowStart = iY * iWidth;
		double fPointY = static_cast<double>(iY);
		int64_t iCachedSegment = iRowStartCachedSegment;
		for (int64_t iX = 0; iX < iWidth; ++iX)
		{
			int64_t iIndex = iRowStart + iX;
			float fHeight = elevation[iIndex];
			if (fHeight == 0.0f)
			{
				signedDistances.at(iIndex) = 0.0f;
				continue;
			}

			bool bInland = fHeight > 0.0f;
			double fMaxSquared = bInland ? fMaxInlandSquared : fMaxOffshoreSquared;
			double fSquaredDistance = QueryNearestSquaredDistance(static_cast<double>(iX), fPointY, fMaxSquared, nodes, segments, iCachedSegment);
			if (iX == 0)
			{
				iRowStartCachedSegment = iCachedSegment;
			}

			if (fSquaredDistance >= fMaxSquared)
			{
				signedDistances.at(iIndex) = bInland ? common::kfShoreSdfMinInlandMeters : common::kfShoreSdfMaxMeters;
				continue;
			}

			double fDistanceMeters = std::sqrt(fSquaredDistance) * fTexelSizeMeters;
			double fSignedMeters = bInland ? -fDistanceMeters : fDistanceMeters;
			signedDistances.at(iIndex) = static_cast<float>(fSignedMeters);
		}
	}
	return signedDistances;
}
