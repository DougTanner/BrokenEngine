#include "BeachStreams.h"

constexpr float kfGridCellSizeMeters = 6.0f;
constexpr float kfInverseGridCellSize = 1.0f / kfGridCellSizeMeters;

enum class StreamTraceFlags : uint8_t
{
	kReconverge     = 0x01,
	kShortBackTrace = 0x02,
};
using StreamTraceFlags_t = common::Flags<StreamTraceFlags>;

struct BeachStreamPolylineHit
{
	int64_t iPolylineIndex = -1;
	float fDistanceSquared = 0.0f;
	float fSignedCrossMeters = 0.0f;
	float fArcMeters = 0.0f;
};

struct BeachStreamMouthCandidate
{
	float fX = 0.0f;
	float fY = 0.0f;
	float fShoreX = 0.0f;
	float fShoreY = 0.0f;
	float fFlow = 0.0f;
	float fProminence = 0.0f;
	float fValleyBreadth = 0.0f;
	float fBeachMeters = 0.0f;
	float fStrength = 0.0f;
	float pfRandom[6] {};
};

struct BeachStreamTraceParameters
{
	float fStartX = 0.0f;
	float fStartY = 0.0f;
	float fDownhillWeightBeach = 0.68f;
	float fDownhillWeightWater = 0.45f;
	float fMeanderAmplitude = 0.14f;
	float fMeanderWavelengthMeters = 8.0f;
	uint32_t uiMeanderSeed = 3'003ui32;
	float fStopDepthMeters = -1.6f;
	float fLateralBias = 0.0f;
	float fDivergeLengthMeters = 7.0f;
	StreamTraceFlags_t flags {};
};

struct BeachStreamTracedPolyline
{
	std::vector<XMFLOAT2> points;
	bool bInlandSaddleCapped = false;
};

// BeachPass.cpp's double-precision prefix-sum BoxBlurPass rounds after multiplication and alters mouth detection,
// so this running-sum blur rounds fRunning to float before multiplying by fInverseSpan.
static std::vector<float> BoxBlurField(std::span<const float> source, int64_t iWidth, int64_t iHeight, int64_t iRadius, int64_t iPasses)
{
	std::vector<float> current(source.begin(), source.end());
	std::vector<float> scratch(static_cast<size_t>(iWidth * iHeight), 0.0f);
	float fInverseSpan = 1.0f / static_cast<float>(2 * iRadius + 1);

	for (int64_t iPass = 0; iPass < iPasses; ++iPass)
	{
		for (int64_t iY = 0; iY < iHeight; ++iY)
		{
			const float* pfSourceRow = current.data() + iY * iWidth;
			float* pfDestinationRow = scratch.data() + iY * iWidth;
			double fRunning = 0.0;
			for (int64_t iOffset = -iRadius; iOffset <= iRadius; ++iOffset)
			{
				fRunning += pfSourceRow[std::clamp(iOffset, 0i64, iWidth - 1)];
			}
			for (int64_t iX = 0; iX < iWidth; ++iX)
			{
				pfDestinationRow[iX] = static_cast<float>(fRunning) * fInverseSpan;
				int64_t iRemoveX = std::clamp(iX - iRadius, 0i64, iWidth - 1);
				int64_t iAddX = std::clamp(iX + iRadius + 1, 0i64, iWidth - 1);
				fRunning += static_cast<double>(pfSourceRow[iAddX]) - static_cast<double>(pfSourceRow[iRemoveX]);
			}
		}

		for (int64_t iX = 0; iX < iWidth; ++iX)
		{
			double fRunning = 0.0;
			for (int64_t iOffset = -iRadius; iOffset <= iRadius; ++iOffset)
			{
				fRunning += scratch.at(static_cast<size_t>(std::clamp(iOffset, 0i64, iHeight - 1) * iWidth + iX));
			}
			for (int64_t iY = 0; iY < iHeight; ++iY)
			{
				current.at(static_cast<size_t>(iY * iWidth + iX)) = static_cast<float>(fRunning) * fInverseSpan;
				int64_t iRemoveY = std::clamp(iY - iRadius, 0i64, iHeight - 1);
				int64_t iAddY = std::clamp(iY + iRadius + 1, 0i64, iHeight - 1);
				fRunning += static_cast<double>(scratch.at(static_cast<size_t>(iAddY * iWidth + iX))) - static_cast<double>(scratch.at(static_cast<size_t>(iRemoveY * iWidth + iX)));
			}
		}
	}

	return current;
}

static float HashMouth01(float fX, float fY, uint32_t uiSalt)
{
	uint32_t uiX = static_cast<uint32_t>(std::floor(fX * 0.5f));
	uint32_t uiY = static_cast<uint32_t>(std::floor(fY * 0.5f));
	uint32_t uiHash = uiX * 374'761'393ui32 + uiY * 668'265'263ui32 + uiSalt * 2'147'483'647ui32;
	uiHash = (uiHash ^ (uiHash >> 13)) * 1'274'126'177ui32;
	uiHash ^= uiHash >> 16;
	return static_cast<float>(uiHash & 0x00FF'FFFFui32) / static_cast<float>(0x0100'0000ui32);
}

static float SoftUnion(float fFirst, float fSecond)
{
	return 1.0f - (1.0f - fFirst) * (1.0f - fSecond);
}

static XMFLOAT2 LerpDirection2D(float fFromX, float fFromY, float fToX, float fToY, float fPercent)
{
	XMVECTOR vecDirection = common::LerpDirection(XMVectorSet(fFromX, fFromY, 0.0f, 0.0f), XMVectorSet(fToX, fToY, 0.0f, 0.0f), fPercent);
	return XMFLOAT2 {XMVectorGetX(vecDirection), XMVectorGetY(vecDirection)};
}

static float ComputeMouthCandidateScore(const BeachStreamMouthCandidate& rCandidate)
{
	return rCandidate.fFlow + 0.45f * rCandidate.fProminence + 0.04f * rCandidate.fValleyBreadth;
}

static float EvaluateGaussianProfile(float fNormalizedDistance, float fShoulderK, float fCutoff)
{
	if (fNormalizedDistance >= fCutoff)
	{
		return 0.0f;
	}
	float fTail = std::exp(-fShoulderK * fCutoff * fCutoff);
	return std::max(0.0f, (std::exp(-fShoulderK * fNormalizedDistance * fNormalizedDistance) - fTail) / (1.0f - fTail));
}

static float EvaluateStreamHalfWidth(const BeachStreamPolyline& rPolyline, float fRawHeight)
{
	static constexpr float kfTopReferenceHeightMeters = 1.60f;
	if (rPolyline.fStopDepthMeters >= -0.05f)
	{
		float fSpan = kfTopReferenceHeightMeters - rPolyline.fStopDepthMeters;
		float fU = std::clamp((fRawHeight - rPolyline.fStopDepthMeters) / fSpan, 0.0f, 1.0f);
		float fFlare = std::pow(fU, rPolyline.fTaperExponent);
		return std::lerp(rPolyline.fTipHalfWidthMeters, rPolyline.fTopHalfWidthMeters, fFlare);
	}
	if (fRawHeight >= 0.0f)
	{
		float fU = std::clamp(fRawHeight / kfTopReferenceHeightMeters, 0.0f, 1.0f);
		float fFlare = std::pow(fU, rPolyline.fTaperExponent);
		return std::lerp(rPolyline.fShoreHalfWidthMeters, rPolyline.fTopHalfWidthMeters, fFlare);
	}
	float fDepthSpan = std::max(0.25f, -rPolyline.fStopDepthMeters);
	float fV = std::clamp(-fRawHeight / fDepthSpan, 0.0f, 1.0f);
	float fUnderwaterT = Smoothstep(0.0f, 1.0f, std::pow(fV, 0.78f));
	return std::lerp(rPolyline.fShoreHalfWidthMeters, rPolyline.fTipHalfWidthMeters, fUnderwaterT);
}

static float EvaluateStreamDepthFade(const BeachStreamPolyline& rPolyline, float fRawHeight)
{
	float fFadeSpan = rPolyline.fStopDepthMeters < -0.30f ? std::max(0.32f, -rPolyline.fStopDepthMeters * 0.48f) : 0.42f;
	return Smoothstep(rPolyline.fStopDepthMeters, rPolyline.fStopDepthMeters + fFadeSpan, fRawHeight);
}

static float EvaluateStreamEndpointFade(const BeachStreamPolyline& rPolyline, float fArcMeters)
{
	float fSeawardFade = Smoothstep(0.0f, 2.0f, rPolyline.fTotalLengthMeters - fArcMeters);
	if (rPolyline.bFadeInlandEnd)
	{
		return fSeawardFade * Smoothstep(0.0f, 2.5f, fArcMeters);
	}
	return fSeawardFade;
}

static void AddPolyline(BeachStreamField& rField, const BeachStreamPolyline& rPolyline, std::span<const XMFLOAT2> pointsMeters, std::span<const float> unscaledHeightmap, int64_t iWidth, int64_t iHeight, float fMetersPerTexel, float fExtraRadiusScale, float fApronPadMultiplier)
{
	if (std::ssize(pointsMeters) < 2)
	{
		return;
	}
	float fInverseMetersPerTexel = 1.0f / fMetersPerTexel;
	float fTotalLength = 0.0f;
	for (int64_t i = 0; i + 1 < std::ssize(pointsMeters); ++i)
	{
		float fDeltaX = pointsMeters[i + 1].x - pointsMeters[i].x;
		float fDeltaY = pointsMeters[i + 1].y - pointsMeters[i].y;
		fTotalLength += std::sqrt(fDeltaX * fDeltaX + fDeltaY * fDeltaY);
	}
	if (fTotalLength < 0.5f)
	{
		return;
	}

	BeachStreamPolyline polyline = rPolyline;
	polyline.fTotalLengthMeters = fTotalLength;
	int64_t iPolylineIndex = std::ssize(rField.polylines);
	rField.polylines.push_back(polyline);

	rField.segments.reserve(static_cast<size_t>(std::ssize(rField.segments) + std::ssize(pointsMeters) - 1));
	float fArc = 0.0f;
	for (int64_t i = 0; i + 1 < std::ssize(pointsMeters); ++i)
	{
		float fX0 = pointsMeters[i].x;
		float fY0 = pointsMeters[i].y;
		float fX1 = pointsMeters[i + 1].x;
		float fY1 = pointsMeters[i + 1].y;
		float fSegmentLength = std::sqrt((fX1 - fX0) * (fX1 - fX0) + (fY1 - fY0) * (fY1 - fY0));

		float fHeight0 = SampleFieldBilinear(unscaledHeightmap, iWidth, iHeight, fX0 * fInverseMetersPerTexel, fY0 * fInverseMetersPerTexel);
		float fHeight1 = SampleFieldBilinear(unscaledHeightmap, iWidth, iHeight, fX1 * fInverseMetersPerTexel, fY1 * fInverseMetersPerTexel);
		float fSegmentMaxHeight = std::max(fHeight0, fHeight1) + 0.30f;
		float fSegmentHalfWidthMeters = EvaluateStreamHalfWidth(polyline, fSegmentMaxHeight);
		float fSegmentPadMeters = fSegmentHalfWidthMeters * (1.0f + std::abs(polyline.fAsymmetry)) * fExtraRadiusScale + 0.55f;
		if (polyline.fApronHalfWidthMeters > 0.0f && fSegmentMaxHeight > -0.35f)
		{
			fSegmentPadMeters = std::max(fSegmentPadMeters, polyline.fApronHalfWidthMeters * fApronPadMultiplier + 0.55f);
		}

		BeachStreamSegment segment
		{
			.fX0 = fX0,
			.fY0 = fY0,
			.fX1 = fX1,
			.fY1 = fY1,
			.fArcStartMeters = fArc,
			.fArcEndMeters = fArc + fSegmentLength,
			.fMaxRadiusSquared = fSegmentPadMeters * fSegmentPadMeters,
			.iPolylineIndex = iPolylineIndex,
		};
		fArc += fSegmentLength;
		int64_t iSegmentIndex = std::ssize(rField.segments);
		rField.segments.push_back(segment);

		float fMinX = std::min(fX0, fX1) - fSegmentPadMeters;
		float fMaxX = std::max(fX0, fX1) + fSegmentPadMeters;
		float fMinY = std::min(fY0, fY1) - fSegmentPadMeters;
		float fMaxY = std::max(fY0, fY1) + fSegmentPadMeters;
		int64_t iColumnStart = std::clamp(static_cast<int64_t>(std::floor(fMinX * kfInverseGridCellSize)), 0i64, rField.iColumns - 1);
		int64_t iColumnEnd = std::clamp(static_cast<int64_t>(std::floor(fMaxX * kfInverseGridCellSize)), 0i64, rField.iColumns - 1);
		int64_t iRowStart = std::clamp(static_cast<int64_t>(std::floor(fMinY * kfInverseGridCellSize)), 0i64, rField.iRows - 1);
		int64_t iRowEnd = std::clamp(static_cast<int64_t>(std::floor(fMaxY * kfInverseGridCellSize)), 0i64, rField.iRows - 1);
		for (int64_t iRow = iRowStart; iRow <= iRowEnd; ++iRow)
		{
			for (int64_t iColumn = iColumnStart; iColumn <= iColumnEnd; ++iColumn)
			{
				rField.cells.at(static_cast<size_t>(iRow * rField.iColumns + iColumn)).push_back(iSegmentIndex);
			}
		}
	}
}

static int64_t QueryStreams(const BeachStreamField& rField, float fPositionXMeters, float fPositionYMeters, std::span<BeachStreamPolylineHit, 8> outHits)
{
	int64_t iColumn = std::clamp(static_cast<int64_t>(std::floor(fPositionXMeters * kfInverseGridCellSize)), 0i64, rField.iColumns - 1);
	int64_t iRow = std::clamp(static_cast<int64_t>(std::floor(fPositionYMeters * kfInverseGridCellSize)), 0i64, rField.iRows - 1);
	const std::vector<int64_t>& rSegmentIndices = rField.cells.at(static_cast<size_t>(iRow * rField.iColumns + iColumn));
	if (rSegmentIndices.empty())
	{
		return 0;
	}

	int64_t iHitCount = 0;
	for (int64_t iSegmentIndex : rSegmentIndices)
	{
		const BeachStreamSegment& rSegment = rField.segments.at(static_cast<size_t>(iSegmentIndex));
		float fDeltaX = rSegment.fX1 - rSegment.fX0;
		float fDeltaY = rSegment.fY1 - rSegment.fY0;
		float fLengthSquared = fDeltaX * fDeltaX + fDeltaY * fDeltaY;
		float fT = 0.0f;
		if (fLengthSquared > 1.0e-8f)
		{
			fT = std::clamp(((fPositionXMeters - rSegment.fX0) * fDeltaX + (fPositionYMeters - rSegment.fY0) * fDeltaY) / fLengthSquared, 0.0f, 1.0f);
		}
		float fNearX = rSegment.fX0 + fT * fDeltaX;
		float fNearY = rSegment.fY0 + fT * fDeltaY;
		float fOffsetX = fPositionXMeters - fNearX;
		float fOffsetY = fPositionYMeters - fNearY;
		float fDistanceSquared = fOffsetX * fOffsetX + fOffsetY * fOffsetY;
		if (fDistanceSquared >= rSegment.fMaxRadiusSquared)
		{
			continue;
		}

		float fSignedCrossMeters = 0.0f;
		if (fLengthSquared > 1.0e-8f)
		{
			fSignedCrossMeters = ((fPositionXMeters - rSegment.fX0) * (-fDeltaY) + (fPositionYMeters - rSegment.fY0) * fDeltaX) / std::sqrt(fLengthSquared);
		}
		float fArcMeters = std::lerp(rSegment.fArcStartMeters, rSegment.fArcEndMeters, fT);

		int64_t iSlot = -1;
		for (int64_t i = 0; i < iHitCount; ++i)
		{
			if (outHits[i].iPolylineIndex == rSegment.iPolylineIndex)
			{
				iSlot = i;
				break;
			}
		}
		if (iSlot >= 0)
		{
			if (fDistanceSquared < outHits[iSlot].fDistanceSquared)
			{
				outHits[iSlot].fDistanceSquared = fDistanceSquared;
				outHits[iSlot].fSignedCrossMeters = fSignedCrossMeters;
				outHits[iSlot].fArcMeters = fArcMeters;
			}
		}
		else if (iHitCount < std::ssize(outHits))
		{
			outHits[iHitCount] = BeachStreamPolylineHit
			{
				.iPolylineIndex = rSegment.iPolylineIndex,
				.fDistanceSquared = fDistanceSquared,
				.fSignedCrossMeters = fSignedCrossMeters,
				.fArcMeters = fArcMeters,
			};
			++iHitCount;
		}
		else
		{
			int64_t iWorst = 0;
			for (int64_t i = 1; i < std::ssize(outHits); ++i)
			{
				if (outHits[i].fDistanceSquared > outHits[iWorst].fDistanceSquared)
				{
					iWorst = i;
				}
			}
			if (fDistanceSquared < outHits[iWorst].fDistanceSquared)
			{
				outHits[iWorst] = BeachStreamPolylineHit
				{
					.iPolylineIndex = rSegment.iPolylineIndex,
					.fDistanceSquared = fDistanceSquared,
					.fSignedCrossMeters = fSignedCrossMeters,
					.fArcMeters = fArcMeters,
				};
			}
		}
	}
	return iHitCount;
}

static std::vector<BeachStreamMouthCandidate> SelectSparseStreamMouths(std::span<const BeachStreamMouthCandidate> sortedCandidates, float fMetersPerTexel, float fMinSpacingMeters, float fSelectMinFlow, float fNearShoreMaxFlow, int64_t iMaxSeeds)
{
	std::vector<BeachStreamMouthCandidate> selected;
	selected.reserve(static_cast<size_t>(iMaxSeeds));
	float fMinSpacingTexelsSquared = (fMinSpacingMeters / fMetersPerTexel) * (fMinSpacingMeters / fMetersPerTexel);
	float fShoreSpacingTexelsSquared = (0.62f * fMinSpacingMeters / fMetersPerTexel) * (0.62f * fMinSpacingMeters / fMetersPerTexel);

	for (const BeachStreamMouthCandidate& rCandidate : sortedCandidates)
	{
		bool bTooClose = std::ranges::any_of(selected, [&](const BeachStreamMouthCandidate& rKeep)
		{
			float fDeltaX = rCandidate.fX - rKeep.fX;
			float fDeltaY = rCandidate.fY - rKeep.fY;
			if (fDeltaX * fDeltaX + fDeltaY * fDeltaY < fMinSpacingTexelsSquared)
			{
				return true;
			}
			float fShoreDeltaX = rCandidate.fShoreX - rKeep.fShoreX;
			float fShoreDeltaY = rCandidate.fShoreY - rKeep.fShoreY;
			return fShoreDeltaX * fShoreDeltaX + fShoreDeltaY * fShoreDeltaY < fShoreSpacingTexelsSquared;
		});
		if (bTooClose)
		{
			continue;
		}
		selected.push_back(rCandidate);
		if (std::ssize(selected) >= iMaxSeeds)
		{
			break;
		}
	}

	if (!selected.empty())
	{
		float fSelectedMaxFlow = selected.front().fFlow;
		for (const BeachStreamMouthCandidate& rItem : selected)
		{
			fSelectedMaxFlow = std::max(fSelectedMaxFlow, rItem.fFlow);
		}
		float fReferenceMinFlow = fSelectMinFlow;
		float fReferenceMaxFlow = std::max(fSelectedMaxFlow, fNearShoreMaxFlow * 0.92f);
		float fDenominator = std::max(fReferenceMaxFlow - fReferenceMinFlow, 0.025f);
		for (BeachStreamMouthCandidate& rItem : selected)
		{
			float fLinear = std::clamp((rItem.fFlow - fReferenceMinFlow) / fDenominator, 0.0f, 1.0f);
			float fCombined = std::clamp(0.72f * fLinear + 0.16f * rItem.fValleyBreadth + 0.12f * Smoothstep(0.01f, 0.08f, rItem.fProminence), 0.0f, 1.0f);
			rItem.fStrength = std::clamp(0.16f + 0.84f * std::pow(fCombined, 0.88f), 0.16f, 1.0f);
			for (int64_t i = 0; i < 6; ++i)
			{
				rItem.pfRandom[i] = HashMouth01(rItem.fX, rItem.fY, 1'701ui32 + static_cast<uint32_t>(i) * 97ui32);
			}
		}
	}
	return selected;
}

static BeachStreamTracedPolyline TraceStreamPolyline(const BeachStreamTraceParameters& rParameters, std::span<const float> unscaledHeightmap, std::span<const float> smoothedHeight, std::span<const float> shoreNormalX, std::span<const float> shoreNormalY, int64_t iWidth, int64_t iHeight, float fMetersPerTexel)
{
	BeachStreamTracedPolyline result {};
	float fInverseMetersPerTexel = 1.0f / fMetersPerTexel;
	static constexpr float kfStepMeters = 0.24f;
	float fStepTexels = kfStepMeters * fInverseMetersPerTexel;
	static constexpr float kfUplandTargetHeight = kBeachTuning.fBeachMaxHeightMeters + 0.65f;

	// Trace inland from the mouth past the beach ceiling so the wide upper apron blends into vegetation.
	std::vector<XMFLOAT2> backPoints;
	float fStartHeight = SampleFieldBilinear(unscaledHeightmap, iWidth, iHeight, rParameters.fStartX, rParameters.fStartY);
	bool bReachedUpland = fStartHeight >= kBeachTuning.fBeachMaxHeightMeters;
	if (fStartHeight < kfUplandTargetHeight)
	{
		float fPointX = rParameters.fStartX;
		float fPointY = rParameters.fStartY;
		float fMaxHeight = fStartHeight;
		float fDirectionX = -SampleFieldBilinear(shoreNormalX, iWidth, iHeight, fPointX, fPointY);
		float fDirectionY = -SampleFieldBilinear(shoreNormalY, iWidth, iHeight, fPointX, fPointY);
		float fDirectionLength = std::sqrt(fDirectionX * fDirectionX + fDirectionY * fDirectionY);
		if (fDirectionLength > 1.0e-4f)
		{
			fDirectionX /= fDirectionLength;
			fDirectionY /= fDirectionLength;
			float fMaxBackDistanceMeters = (rParameters.flags & StreamTraceFlags::kShortBackTrace) ? 5.5f : 22.0f;
			int64_t iMaxBackSteps = static_cast<int64_t>(fMaxBackDistanceMeters / kfStepMeters);
			backPoints.reserve(static_cast<size_t>(iMaxBackSteps));
			for (int64_t iStep = 0; iStep < iMaxBackSteps; ++iStep)
			{
				if (fPointX < 2.0f || fPointX >= static_cast<float>(iWidth - 3) || fPointY < 2.0f || fPointY >= static_cast<float>(iHeight - 3))
				{
					break;
				}
				float fHeight = SampleFieldBilinear(unscaledHeightmap, iWidth, iHeight, fPointX, fPointY);
				if (fHeight >= kBeachTuning.fBeachMaxHeightMeters)
				{
					bReachedUpland = true;
				}
				if (fHeight >= kfUplandTargetHeight)
				{
					backPoints.push_back(XMFLOAT2 {fPointX * fMetersPerTexel, fPointY * fMetersPerTexel});
					break;
				}
				if (fHeight < fMaxHeight - 0.14f)
				{
					// Crossed a narrow peninsula saddle crest; stop before entering the opposite shore.
					break;
				}
				fMaxHeight = std::max(fMaxHeight, fHeight);
				if (iStep > 0)
				{
					backPoints.push_back(XMFLOAT2 {fPointX * fMetersPerTexel, fPointY * fMetersPerTexel});
				}

				float fShoreX = -SampleFieldBilinear(shoreNormalX, iWidth, iHeight, fPointX, fPointY);
				float fShoreY = -SampleFieldBilinear(shoreNormalY, iWidth, iHeight, fPointX, fPointY);
				float fShoreLength = std::sqrt(fShoreX * fShoreX + fShoreY * fShoreY);
				if (fShoreLength > 0.2f)
				{
					fShoreX /= fShoreLength;
					fShoreY /= fShoreLength;
				}
				else
				{
					fShoreX = fDirectionX;
					fShoreY = fDirectionY;
				}

				float fUphillX = SampleFieldBilinear(smoothedHeight, iWidth, iHeight, fPointX + 1.0f, fPointY) - SampleFieldBilinear(smoothedHeight, iWidth, iHeight, fPointX - 1.0f, fPointY);
				float fUphillY = SampleFieldBilinear(smoothedHeight, iWidth, iHeight, fPointX, fPointY + 1.0f) - SampleFieldBilinear(smoothedHeight, iWidth, iHeight, fPointX, fPointY - 1.0f);
				float fUphillLength = std::sqrt(fUphillX * fUphillX + fUphillY * fUphillY);
				XMFLOAT2 f2Target {};
				if (fUphillLength > 1.0e-4f)
				{
					fUphillX /= fUphillLength;
					fUphillY /= fUphillLength;
					float fWeight = 0.50f * rParameters.fDownhillWeightBeach;
					f2Target = LerpDirection2D(fShoreX, fShoreY, fUphillX, fUphillY, fWeight);
				}
				else
				{
					// Float normalization is not idempotent; normalize the shore fallback to keep the baked trace bit-exact.
					f2Target = LerpDirection2D(fShoreX, fShoreY, fShoreX, fShoreY, 0.0f);
				}
				XMFLOAT2 f2Direction = LerpDirection2D(fDirectionX, fDirectionY, f2Target.x, f2Target.y, 0.28f);
				fDirectionX = f2Direction.x;
				fDirectionY = f2Direction.y;
				fPointX += fDirectionX * fStepTexels;
				fPointY += fDirectionY * fStepTexels;
			}
		}
	}
	result.bInlandSaddleCapped = !bReachedUpland;

	result.points.reserve(static_cast<size_t>(std::ssize(backPoints) + 380));
	for (int64_t i = std::ssize(backPoints) - 1; i >= 0; --i)
	{
		result.points.push_back(backPoints.at(static_cast<size_t>(i)));
	}

	// Trace seaward past fStopDepthMeters so the depth fade finishes before the polyline terminates.
	float fPointX = rParameters.fStartX;
	float fPointY = rParameters.fStartY;
	float fDirectionX = SampleFieldBilinear(shoreNormalX, iWidth, iHeight, fPointX, fPointY);
	float fDirectionY = SampleFieldBilinear(shoreNormalY, iWidth, iHeight, fPointX, fPointY);
	float fDirectionLength = std::sqrt(fDirectionX * fDirectionX + fDirectionY * fDirectionY);
	if (fDirectionLength < 1.0e-4f)
	{
		return result;
	}
	fDirectionX /= fDirectionLength;
	fDirectionY /= fDirectionLength;

	float fTraceStopHeight = rParameters.fStopDepthMeters - 0.22f;
	static constexpr int64_t kiMaxForwardSteps = static_cast<int64_t>(90.0f / kfStepMeters);
	for (int64_t iStep = 0; iStep < kiMaxForwardSteps; ++iStep)
	{
		if (fPointX < 2.0f || fPointX >= static_cast<float>(iWidth - 3) || fPointY < 2.0f || fPointY >= static_cast<float>(iHeight - 3))
		{
			break;
		}
		float fHeight = SampleFieldBilinear(unscaledHeightmap, iWidth, iHeight, fPointX, fPointY);
		if (fHeight <= kfUplandTargetHeight + 0.15f)
		{
			result.points.push_back(XMFLOAT2 {fPointX * fMetersPerTexel, fPointY * fMetersPerTexel});
		}
		if (fHeight <= fTraceStopHeight)
		{
			break;
		}

		float fShoreX = SampleFieldBilinear(shoreNormalX, iWidth, iHeight, fPointX, fPointY);
		float fShoreY = SampleFieldBilinear(shoreNormalY, iWidth, iHeight, fPointX, fPointY);
		float fShoreLength = std::sqrt(fShoreX * fShoreX + fShoreY * fShoreY);
		if (fShoreLength > 0.2f)
		{
			fShoreX /= fShoreLength;
			fShoreY /= fShoreLength;
		}
		else
		{
			fShoreX = fDirectionX;
			fShoreY = fDirectionY;
		}

		float fDownhillWeight = fHeight >= 0.0f ? rParameters.fDownhillWeightBeach : rParameters.fDownhillWeightWater;
		float fTargetX = fShoreX;
		float fTargetY = fShoreY;
		float fGradientX = SampleFieldBilinear(smoothedHeight, iWidth, iHeight, fPointX + 1.0f, fPointY) - SampleFieldBilinear(smoothedHeight, iWidth, iHeight, fPointX - 1.0f, fPointY);
		float fGradientY = SampleFieldBilinear(smoothedHeight, iWidth, iHeight, fPointX, fPointY + 1.0f) - SampleFieldBilinear(smoothedHeight, iWidth, iHeight, fPointX, fPointY - 1.0f);
		float fDownhillX = -fGradientX;
		float fDownhillY = -fGradientY;
		float fDownhillLength = std::sqrt(fDownhillX * fDownhillX + fDownhillY * fDownhillY);
		if (fDownhillLength > 1.0e-4f)
		{
			fDownhillX /= fDownhillLength;
			fDownhillY /= fDownhillLength;
			fTargetX = fDownhillWeight * fDownhillX + (1.0f - fDownhillWeight) * fShoreX;
			fTargetY = fDownhillWeight * fDownhillY + (1.0f - fDownhillWeight) * fShoreY;
		}

		float fXMeters = (fPointX + 0.5f - 0.5f * static_cast<float>(iWidth)) * fMetersPerTexel;
		float fYMeters = (0.5f * static_cast<float>(iHeight) - fPointY - 0.5f) * fMetersPerTexel;
		float fMeander = rParameters.fMeanderAmplitude * BeachNoise(fXMeters, fYMeters, rParameters.fMeanderWavelengthMeters, rParameters.uiMeanderSeed);
		fTargetX += -fShoreY * fMeander;
		fTargetY += fShoreX * fMeander;

		if (rParameters.fLateralBias != 0.0f)
		{
			float fForwardMeters = static_cast<float>(iStep) * kfStepMeters;
			float fBias = 0.0f;
			if (fForwardMeters < rParameters.fDivergeLengthMeters)
			{
				float fPhase = std::sin(XM_PI * fForwardMeters / rParameters.fDivergeLengthMeters);
				fBias = rParameters.fLateralBias * fPhase;
			}
			else if (rParameters.flags & StreamTraceFlags::kReconverge)
			{
				float fReturnWeight = Smoothstep(rParameters.fDivergeLengthMeters, rParameters.fDivergeLengthMeters + 3.5f, fForwardMeters) * Smoothstep(rParameters.fDivergeLengthMeters + 16.0f, rParameters.fDivergeLengthMeters + 7.5f, fForwardMeters);
				fBias = -rParameters.fLateralBias * 0.58f * fReturnWeight;
			}
			fTargetX += -fShoreY * fBias;
			fTargetY += fShoreX * fBias;
		}

		float fTargetLength = std::sqrt(fTargetX * fTargetX + fTargetY * fTargetY);
		if (fTargetLength > 1.0e-4f)
		{
			fTargetX /= fTargetLength;
			fTargetY /= fTargetLength;
		}
		else
		{
			fTargetX = fShoreX;
			fTargetY = fShoreY;
		}

		// Keep seaward progress monotonic so channels cannot stall in beach hollows or sandbars.
		if (fTargetX * fShoreX + fTargetY * fShoreY < 0.28f)
		{
			XMFLOAT2 f2BlendedTarget = LerpDirection2D(fShoreX, fShoreY, fTargetX, fTargetY, 0.35f);
			fTargetX = f2BlendedTarget.x;
			fTargetY = f2BlendedTarget.y;
		}

		XMFLOAT2 f2Direction = LerpDirection2D(fDirectionX, fDirectionY, fTargetX, fTargetY, 0.32f);
		fDirectionX = f2Direction.x;
		fDirectionY = f2Direction.y;

		fPointX += fDirectionX * fStepTexels;
		fPointY += fDirectionY * fStepTexels;
	}
	return result;
}

BeachStreamField BuildBeachStreamField(std::span<const float> unscaledHeightmap, const BeachPassMasks& rMasks, std::span<const float> flow, int64_t iWidth, int64_t iHeight, float fMetersPerTexel)
{
	if (rMasks.shoreDistance.empty())
	{
		return BeachStreamField {};
	}

	ASSERT(iWidth > 0 && iHeight > 0);
	ASSERT(fMetersPerTexel > 0.0f);
	int64_t iPixelCount = iWidth * iHeight;
	ASSERT(std::ssize(unscaledHeightmap) == iPixelCount);
	ASSERT(std::ssize(rMasks.shoreDistance) == iPixelCount);
	ASSERT(std::ssize(rMasks.colorWeight) == iPixelCount);
	ASSERT(std::ssize(flow) == iPixelCount);

	std::vector<float> smoothedFlow = BoxBlurField(flow, iWidth, iHeight, 3, 2);
	std::vector<float> smoothedShore = BoxBlurField(rMasks.shoreDistance, iWidth, iHeight, 15, 3);
	std::vector<float> smoothedHeight = BoxBlurField(unscaledHeightmap, iWidth, iHeight, 5, 2);

	float fNearShoreMaxFlow = 0.0f;
	for (int64_t i = 0; i < iPixelCount; ++i)
	{
		float fFlowValue = smoothedFlow.at(static_cast<size_t>(i));
		float fHeight = unscaledHeightmap[i];
		float fShoreDistance = smoothedShore.at(static_cast<size_t>(i));
		if (fShoreDistance >= -42.0f && fShoreDistance <= 1.0f && fHeight >= 0.20f && fHeight <= 3.50f && fFlowValue > 0.02f)
		{
			fNearShoreMaxFlow = std::max(fNearShoreMaxFlow, fFlowValue);
		}
	}

	static constexpr float kfMinSelectionFlow = 0.140f;
	if (fNearShoreMaxFlow < kfMinSelectionFlow)
	{
		return BeachStreamField {};
	}
	float fSelectMinFlow = std::max(kfMinSelectionFlow, fNearShoreMaxFlow * 0.43f);

	std::vector<float> shoreNormalX(static_cast<size_t>(iPixelCount), 0.0f);
	std::vector<float> shoreNormalY(static_cast<size_t>(iPixelCount), 0.0f);
	for (int64_t iY = 0; iY < iHeight; ++iY)
	{
		int64_t iY0 = std::max(iY - 1, 0i64);
		int64_t iY1 = std::min(iY + 1, iHeight - 1);
		for (int64_t iX = 0; iX < iWidth; ++iX)
		{
			int64_t iX0 = std::max(iX - 1, 0i64);
			int64_t iX1 = std::min(iX + 1, iWidth - 1);
			float fGradientX = smoothedShore.at(static_cast<size_t>(iY * iWidth + iX1)) - smoothedShore.at(static_cast<size_t>(iY * iWidth + iX0));
			float fGradientY = smoothedShore.at(static_cast<size_t>(iY1 * iWidth + iX)) - smoothedShore.at(static_cast<size_t>(iY0 * iWidth + iX));
			float fLength = std::sqrt(fGradientX * fGradientX + fGradientY * fGradientY);
			if (fLength > 1.0e-5f)
			{
				shoreNormalX.at(static_cast<size_t>(iY * iWidth + iX)) = fGradientX / fLength;
				shoreNormalY.at(static_cast<size_t>(iY * iWidth + iX)) = fGradientY / fLength;
			}
		}
	}

	float fInverseMetersPerTexel = 1.0f / fMetersPerTexel;
	std::vector<BeachStreamMouthCandidate> candidates;
	candidates.reserve(4'096);
	for (int64_t iY = 4; iY + 4 < iHeight; ++iY)
	{
		int64_t iRow = iY * iWidth;
		for (int64_t iX = 4; iX + 4 < iWidth; ++iX)
		{
			float fShoreDistance = smoothedShore.at(static_cast<size_t>(iRow + iX));
			if (fShoreDistance < -42.0f || fShoreDistance > -1.2f)
			{
				continue;
			}
			float fHeight = unscaledHeightmap[iRow + iX];
			if (fHeight < 0.42f || fHeight > 2.85f)
			{
				continue;
			}
			float fFlowValue = smoothedFlow.at(static_cast<size_t>(iRow + iX));
			if (fFlowValue < fSelectMinFlow)
			{
				continue;
			}
			float fNormalX = shoreNormalX.at(static_cast<size_t>(iRow + iX));
			float fNormalY = shoreNormalY.at(static_cast<size_t>(iRow + iX));
			if (fNormalX == 0.0f && fNormalY == 0.0f)
			{
				continue;
			}

			float fTangentX = -fNormalY;
			float fTangentY = fNormalX;
			float fFloatX = static_cast<float>(iX);
			float fFloatY = static_cast<float>(iY);
			float fPlusOne = SampleFieldBilinear(smoothedFlow, iWidth, iHeight, fFloatX + fTangentX, fFloatY + fTangentY);
			float fMinusOne = SampleFieldBilinear(smoothedFlow, iWidth, iHeight, fFloatX - fTangentX, fFloatY - fTangentY);
			float fPlusThree = SampleFieldBilinear(smoothedFlow, iWidth, iHeight, fFloatX + 3.0f * fTangentX, fFloatY + 3.0f * fTangentY);
			float fMinusThree = SampleFieldBilinear(smoothedFlow, iWidth, iHeight, fFloatX - 3.0f * fTangentX, fFloatY - 3.0f * fTangentY);
			if (!(fFlowValue >= fPlusOne && fFlowValue >= fMinusOne && (fFlowValue > fPlusOne || fFlowValue > fMinusOne) && fFlowValue >= fPlusThree && fFlowValue >= fMinusThree))
			{
				continue;
			}

			float fFlankDistanceTexels = 4.0f * fInverseMetersPerTexel;
			float fFlankAverage = 0.5f * (SampleFieldBilinear(smoothedFlow, iWidth, iHeight, fFloatX + fTangentX * fFlankDistanceTexels, fFloatY + fTangentY * fFlankDistanceTexels) + SampleFieldBilinear(smoothedFlow, iWidth, iHeight, fFloatX - fTangentX * fFlankDistanceTexels, fFloatY - fTangentY * fFlankDistanceTexels));
			float fProminence = fFlowValue - fFlankAverage;
			if (fProminence < 0.006f)
			{
				continue;
			}

			float fBreadthSum = 0.0f;
			for (float fOffsetMeters : {-8.0f, -6.0f, -4.0f, -2.0f, 2.0f, 4.0f, 6.0f, 8.0f})
			{
				float fOffsetTexels = fOffsetMeters * fInverseMetersPerTexel;
				float fSample = SampleFieldBilinear(smoothedFlow, iWidth, iHeight, fFloatX + fTangentX * fOffsetTexels, fFloatY + fTangentY * fOffsetTexels);
				fBreadthSum += Smoothstep(fFlowValue * 0.48f, fFlowValue * 0.88f, fSample);
			}
			float fValleyBreadth = fBreadthSum * 0.125f;

			// Probe seaward along the shore normal to require a sandy beach crossing that reaches the ocean.
			float fProbeX = fFloatX;
			float fProbeY = fFloatY;
			static constexpr float kfProbeStepMeters = 0.50f;
			float fProbeStepTexels = kfProbeStepMeters * fInverseMetersPerTexel;
			float fBeachMeters = 0.0f;
			bool bReachedWater = false;
			float fShoreX = fFloatX;
			float fShoreY = fFloatY;
			for (int64_t iStep = 0; iStep < 100; ++iStep)
			{
				if (fProbeX < 2.0f || fProbeX >= static_cast<float>(iWidth - 3) || fProbeY < 2.0f || fProbeY >= static_cast<float>(iHeight - 3))
				{
					break;
				}
				float fCurrentHeight = SampleFieldBilinear(unscaledHeightmap, iWidth, iHeight, fProbeX, fProbeY);
				if (SampleFieldBilinear(rMasks.colorWeight, iWidth, iHeight, fProbeX, fProbeY) > 0.25f)
				{
					fBeachMeters += kfProbeStepMeters;
				}
				if (!bReachedWater && fCurrentHeight <= 0.0f)
				{
					bReachedWater = true;
					fShoreX = fProbeX;
					fShoreY = fProbeY;
				}
				if (fCurrentHeight <= -0.35f)
				{
					break;
				}
				float fCurrentNormalX = SampleFieldBilinear(shoreNormalX, iWidth, iHeight, fProbeX, fProbeY);
				float fCurrentNormalY = SampleFieldBilinear(shoreNormalY, iWidth, iHeight, fProbeX, fProbeY);
				float fLength = std::sqrt(fCurrentNormalX * fCurrentNormalX + fCurrentNormalY * fCurrentNormalY);
				if (fLength < 0.2f)
				{
					break;
				}
				fProbeX += (fCurrentNormalX / fLength) * fProbeStepTexels;
				fProbeY += (fCurrentNormalY / fLength) * fProbeStepTexels;
			}
			if (!bReachedWater)
			{
				continue;
			}

			if (fBeachMeters < 1.8f)
			{
				continue;
			}

			candidates.push_back(BeachStreamMouthCandidate
			{
				.fX = fFloatX,
				.fY = fFloatY,
				.fShoreX = fShoreX,
				.fShoreY = fShoreY,
				.fFlow = fFlowValue,
				.fProminence = fProminence,
				.fValleyBreadth = fValleyBreadth,
				.fBeachMeters = fBeachMeters,
				.fStrength = 0.0f,
			});
		}
	}

	std::ranges::sort(candidates, [](const BeachStreamMouthCandidate& rFirst, const BeachStreamMouthCandidate& rSecond)
	{
		float fFirstScore = ComputeMouthCandidateScore(rFirst);
		float fSecondScore = ComputeMouthCandidateScore(rSecond);
		if (fFirstScore != fSecondScore)
		{
			return fFirstScore > fSecondScore;
		}
		if (rFirst.fFlow != rSecond.fFlow)
		{
			return rFirst.fFlow > rSecond.fFlow;
		}
		if (rFirst.fY != rSecond.fY)
		{
			return rFirst.fY < rSecond.fY;
		}
		return rFirst.fX < rSecond.fX;
	});

	std::vector<BeachStreamMouthCandidate> seeds = SelectSparseStreamMouths(candidates, fMetersPerTexel, 10.0f, fSelectMinFlow, fNearShoreMaxFlow, 28);
	if (seeds.empty())
	{
		return BeachStreamField {};
	}

	float fWorldWidthMeters = static_cast<float>(iWidth) * fMetersPerTexel;
	float fWorldHeightMeters = static_cast<float>(iHeight) * fMetersPerTexel;
	BeachStreamField field {};
	field.iColumns = static_cast<int64_t>(std::ceil(fWorldWidthMeters * kfInverseGridCellSize));
	field.iRows = static_cast<int64_t>(std::ceil(fWorldHeightMeters * kfInverseGridCellSize));
	field.cells.assign(static_cast<size_t>(field.iColumns * field.iRows), {});
	field.polylines.reserve(static_cast<size_t>(std::ssize(seeds) * 3));

	for (const BeachStreamMouthCandidate& rSeed : seeds)
	{
		float fStrength = rSeed.fStrength;
		float fBeachSpanFactor = Smoothstep(4.0f, 18.0f, rSeed.fBeachMeters);
		float fMainTopHalfWidth = std::lerp(1.65f, 3.60f, std::clamp(0.55f * fStrength + 0.25f * rSeed.fValleyBreadth + 0.20f * rSeed.pfRandom[0], 0.0f, 1.0f));
		float fApronHalfWidth = std::lerp(2.40f, 5.50f, std::clamp(0.45f * fStrength + 0.35f * rSeed.fValleyBreadth + 0.20f * fBeachSpanFactor, 0.0f, 1.0f));
		float fShoreHalfWidth = std::lerp(0.20f, 0.42f, std::clamp(0.65f * fStrength + 0.35f * rSeed.pfRandom[1], 0.0f, 1.0f));
		float fTipHalfWidth = std::lerp(0.08f, 0.16f, std::clamp(0.60f * fStrength + 0.40f * rSeed.pfRandom[2], 0.0f, 1.0f));
		float fStopDepth = -std::lerp(0.45f, 2.20f, std::clamp(0.70f * fStrength + 0.30f * rSeed.pfRandom[4], 0.0f, 1.0f));
		float fMainIntensity = std::lerp(0.24f, 0.43f, std::clamp(0.70f * fStrength + 0.30f * rSeed.pfRandom[5], 0.0f, 1.0f));
		float fApronIntensity = std::lerp(0.14f, 0.27f, std::clamp(0.60f * fStrength + 0.40f * rSeed.fValleyBreadth, 0.0f, 1.0f));

		BeachStreamTraceParameters mainTrace
		{
			.fStartX = rSeed.fX,
			.fStartY = rSeed.fY,
			.fDownhillWeightBeach = std::lerp(0.56f, 0.76f, rSeed.pfRandom[1]),
			.fDownhillWeightWater = std::lerp(0.38f, 0.56f, rSeed.pfRandom[4]),
			.fMeanderAmplitude = std::lerp(0.09f, 0.22f, rSeed.pfRandom[0]),
			.fMeanderWavelengthMeters = std::lerp(6.0f, 10.5f, rSeed.pfRandom[3]),
			.uiMeanderSeed = 4'101ui32 + static_cast<uint32_t>(rSeed.pfRandom[5] * 997.0f),
			.fStopDepthMeters = fStopDepth,
		};
		BeachStreamTracedPolyline mainTraced = TraceStreamPolyline(mainTrace, unscaledHeightmap, smoothedHeight, shoreNormalX, shoreNormalY, iWidth, iHeight, fMetersPerTexel);
		BeachStreamPolyline mainPolyline
		{
			.fTopHalfWidthMeters = fMainTopHalfWidth,
			.fShoreHalfWidthMeters = fShoreHalfWidth,
			.fTipHalfWidthMeters = fTipHalfWidth,
			.fTaperExponent = std::lerp(1.30f, 2.15f, rSeed.pfRandom[3]),
			.fIntensity = fMainIntensity,
			.fStopDepthMeters = fStopDepth,
			.fShoulderK = std::lerp(1.05f, 1.35f, rSeed.pfRandom[1]),
			.fAsymmetry = (rSeed.pfRandom[2] - 0.5f) * 0.36f,
			.fApronHalfWidthMeters = fApronHalfWidth,
			.fApronIntensity = fApronIntensity,
			.bFadeInlandEnd = mainTraced.bInlandSaddleCapped,
		};
		AddPolyline(field, mainPolyline, mainTraced.points, unscaledHeightmap, iWidth, iHeight, fMetersPerTexel, 2.30f, 2.25f);

		int64_t iBraidCount = 0;
		if (fStrength >= 0.66f)
		{
			iBraidCount = 2;
		}
		else if (fStrength >= 0.40f)
		{
			iBraidCount = 1;
		}
		float fNormalX0 = SampleFieldBilinear(shoreNormalX, iWidth, iHeight, rSeed.fX, rSeed.fY);
		float fNormalY0 = SampleFieldBilinear(shoreNormalY, iWidth, iHeight, rSeed.fX, rSeed.fY);
		float fNormalLength0 = std::sqrt(fNormalX0 * fNormalX0 + fNormalY0 * fNormalY0);
		if (fNormalLength0 > 0.2f && iBraidCount > 0)
		{
			float fTangentX0 = -fNormalY0 / fNormalLength0;
			float fTangentY0 = fNormalX0 / fNormalLength0;
			float fFirstSide = rSeed.pfRandom[0] >= 0.5f ? 1.0f : -1.0f;
			for (int64_t iBraid = 0; iBraid < iBraidCount; ++iBraid)
			{
				float fSide = iBraid == 0 ? fFirstSide : -fFirstSide;
				float fRandom0 = HashMouth01(rSeed.fX, rSeed.fY, 5'201ui32 + static_cast<uint32_t>(iBraid) * 131ui32);
				float fRandom1 = HashMouth01(rSeed.fX, rSeed.fY, 5'417ui32 + static_cast<uint32_t>(iBraid) * 131ui32);
				float fRandom2 = HashMouth01(rSeed.fX, rSeed.fY, 5'639ui32 + static_cast<uint32_t>(iBraid) * 131ui32);
				float fStartOffsetMeters = fSide * std::lerp(0.55f, 1.35f, fRandom0) * std::lerp(0.75f, 1.15f, fStrength);
				float fStartX = std::clamp(rSeed.fX + fTangentX0 * (fStartOffsetMeters * fInverseMetersPerTexel), 3.0f, static_cast<float>(iWidth - 4));
				float fStartY = std::clamp(rSeed.fY + fTangentY0 * (fStartOffsetMeters * fInverseMetersPerTexel), 3.0f, static_cast<float>(iHeight - 4));
				float fBraidStopHeight = std::lerp(0.22f, -0.36f, std::clamp(0.50f * fStrength + 0.50f * fRandom1, 0.0f, 1.0f));
				StreamTraceFlags_t braidFlags(StreamTraceFlags::kShortBackTrace);
				if (fRandom2 >= 0.45f)
				{
					braidFlags.Set(StreamTraceFlags::kReconverge);
				}

				BeachStreamTraceParameters braidTrace
				{
					.fStartX = fStartX,
					.fStartY = fStartY,
					.fDownhillWeightBeach = std::lerp(0.50f, 0.72f, fRandom1),
					.fDownhillWeightWater = 0.35f,
					.fMeanderAmplitude = std::lerp(0.10f, 0.22f, fRandom2),
					.fMeanderWavelengthMeters = std::lerp(5.5f, 9.5f, fRandom0),
					.uiMeanderSeed = 4'701ui32 + static_cast<uint32_t>(iBraid * 313 + static_cast<int64_t>(fRandom1 * 700.0f)),
					.fStopDepthMeters = fBraidStopHeight,
					.fLateralBias = fSide * std::lerp(0.28f, 0.48f, fRandom0),
					.fDivergeLengthMeters = std::lerp(4.5f, 9.0f, fRandom1),
					.flags = braidFlags,
				};
				BeachStreamTracedPolyline braidTraced = TraceStreamPolyline(braidTrace, unscaledHeightmap, smoothedHeight, shoreNormalX, shoreNormalY, iWidth, iHeight, fMetersPerTexel);
				BeachStreamPolyline braidPolyline
				{
					.fTopHalfWidthMeters = fMainTopHalfWidth * std::lerp(0.46f, 0.68f, fRandom0),
					.fShoreHalfWidthMeters = fShoreHalfWidth * std::lerp(0.48f, 0.70f, fRandom1),
					.fTipHalfWidthMeters = std::lerp(0.08f, 0.14f, fRandom2),
					.fTaperExponent = std::lerp(1.35f, 2.10f, fRandom2),
					.fIntensity = fMainIntensity * std::lerp(0.44f, 0.66f, fRandom1),
					.fStopDepthMeters = fBraidStopHeight,
					.fShoulderK = std::lerp(1.10f, 1.40f, fRandom0),
					.fAsymmetry = -fSide * std::lerp(0.08f, 0.22f, fRandom2),
					.bFadeInlandEnd = true,
				};
				AddPolyline(field, braidPolyline, braidTraced.points, unscaledHeightmap, iWidth, iHeight, fMetersPerTexel, 2.25f, 0.0f);
			}
		}
	}

	return field;
}

void ShadeBeachStreamPixel(const BeachStreamField& rField, float fPositionXMeters, float fPositionYMeters, float fRawHeight, float fColorWeight, float fBeachOrSeabed, std::span<float, 3> pixelColor)
{
	// Warm damp-sand tints (R >= G > B keeps sand warm instead of grey) and cooler underwater tones.
	static constexpr float kpfApronScale[3] = {0.64f, 0.62f, 0.58f};
	static constexpr float kpfBeachScale[3] = {0.59f, 0.57f, 0.53f};
	static constexpr float kpfWaterScale[3] = {0.47f, 0.50f, 0.54f};

	ASSERT(!rField.polylines.empty());

	float fUplandFade = Smoothstep(kBeachTuning.fBeachMaxHeightMeters - 0.03f, 0.72f, fRawHeight);
	if (fUplandFade <= 0.0f)
	{
		return;
	}
	float fGrassTransition = std::lerp(Smoothstep(0.0f, 0.68f, fColorWeight), 1.0f, Smoothstep(0.35f, -0.05f, fRawHeight));
	float fStreamPresence = std::max(fBeachOrSeabed, Smoothstep(0.15f, -0.05f, fRawHeight)) * fGrassTransition;
	if (fStreamPresence <= 0.0f)
	{
		return;
	}

	BeachStreamPolylineHit pHits[8] {};
	int64_t iHitCount = QueryStreams(rField, fPositionXMeters, fPositionYMeters, pHits);
	if (iHitCount == 0)
	{
		return;
	}

	float fWaterContrastBlend = Smoothstep(0.15f, -0.45f, fRawHeight);
	float fMouthSoften = std::lerp(1.0f, 0.76f, Smoothstep(0.55f, 1.65f, fRawHeight));
	float fChannelCombined = 0.0f;
	float fApronCombined = 0.0f;
	float fApronHeightFade = Smoothstep(0.04f, 0.80f, fRawHeight);
	for (int64_t iHit = 0; iHit < iHitCount; ++iHit)
	{
		const BeachStreamPolyline& rPolyline = rField.polylines.at(static_cast<size_t>(pHits[iHit].iPolylineIndex));
		float fDistanceMeters = std::sqrt(pHits[iHit].fDistanceSquared);
		float fEndpointFade = EvaluateStreamEndpointFade(rPolyline, pHits[iHit].fArcMeters);

		if (rPolyline.fApronHalfWidthMeters > 0.0f && fApronHeightFade > 0.0f)
		{
			float fApronHalfWidth = std::lerp(rPolyline.fApronHalfWidthMeters * 0.55f, rPolyline.fApronHalfWidthMeters, Smoothstep(0.20f, 1.45f, fRawHeight));
			float fApronProfile = EvaluateGaussianProfile(fDistanceMeters / fApronHalfWidth, 0.90f, 2.20f);
			if (fApronProfile > 0.0f)
			{
				fApronCombined = SoftUnion(fApronCombined, rPolyline.fApronIntensity * fApronProfile * fApronHeightFade * fEndpointFade);
			}
		}

		float fDepthFade = EvaluateStreamDepthFade(rPolyline, fRawHeight);
		if (fDepthFade <= 0.0f)
		{
			continue;
		}
		float fBaseHalfWidth = EvaluateStreamHalfWidth(rPolyline, fRawHeight);
		float fAsymmetryFactor = 1.0f + rPolyline.fAsymmetry * (pHits[iHit].fSignedCrossMeters / (std::abs(pHits[iHit].fSignedCrossMeters) + std::max(fBaseHalfWidth, 0.22f)));
		float fHalfWidth = std::max(0.075f, fBaseHalfWidth * fAsymmetryFactor);
		float fGaussianK = std::lerp(rPolyline.fShoulderK, 1.50f, fWaterContrastBlend);
		float fProfile = EvaluateGaussianProfile(fDistanceMeters / fHalfWidth, fGaussianK, 2.20f);
		if (fProfile > 0.0f)
		{
			float fContribution = rPolyline.fIntensity * fProfile * fDepthFade * fEndpointFade * fMouthSoften;
			fChannelCombined = SoftUnion(fChannelCombined, fContribution);
		}
	}

	float fApron = std::min(fApronCombined, 0.28f) * fUplandFade * fStreamPresence * Smoothstep(0.0f, 0.55f, fColorWeight);
	float fChannel = std::min(fChannelCombined, 0.45f) * fUplandFade * fStreamPresence;
	float fApronOnly = fApron * (1.0f - fChannel * 0.80f);
	if (fApronOnly > 0.0f || fChannel > 0.0f)
	{
		for (int64_t iChannel = 0; iChannel < 3; ++iChannel)
		{
			float fChannelScale = std::lerp(kpfBeachScale[iChannel], kpfWaterScale[iChannel], fWaterContrastBlend);
			float fCombinedScale = std::lerp(1.0f, kpfApronScale[iChannel], fApronOnly) * std::lerp(1.0f, fChannelScale, fChannel);
			pixelColor[iChannel] *= fCombinedScale;
		}
	}
}
