#include "BeachPass.h"

#include "FileManager.h"


struct BeachLeaf
{
	int64_t iWidth = 0;
	int64_t iHeight = 0;
	float fMetersPerTexel = 0.0f;
};

struct BeachColorTuningField
{
	const char* pcKey = nullptr;
	float BeachColorTuning::* pMember = nullptr;
	float fMinimum = 0.0f;
	float fMaximum = 0.0f;
};

constexpr BeachColorTuningField kpBeachColorTuningFields[] =
{
	{.pcKey = "exposureFetchMeters", .pMember = &BeachColorTuning::fExposureFetchMeters, .fMinimum = 1.0e-3f, .fMaximum = 10'000.0f},
	{.pcKey = "exposureLandFillMeters", .pMember = &BeachColorTuning::fExposureLandFillMeters, .fMinimum = 1.0e-3f, .fMaximum = 10'000.0f},
	{.pcKey = "exposureSmoothMeters", .pMember = &BeachColorTuning::fExposureSmoothMeters, .fMinimum = 1.0e-3f, .fMaximum = 10'000.0f},
	{.pcKey = "runUpExposureMinimum", .pMember = &BeachColorTuning::fRunUpExposureMinimum, .fMinimum = 0.0f, .fMaximum = 100.0f},
	{.pcKey = "runUpExposureMaximum", .pMember = &BeachColorTuning::fRunUpExposureMaximum, .fMinimum = 0.0f, .fMaximum = 100.0f},

	{.pcKey = "runUpHeightMeters", .pMember = &BeachColorTuning::fRunUpHeightMeters, .fMinimum = 0.0f, .fMaximum = 1'000.0f},
	{.pcKey = "strandlineStrength", .pMember = &BeachColorTuning::fStrandlineStrength, .fMinimum = 0.0f, .fMaximum = 1.0f},
	{.pcKey = "strandlinePrimaryOffsetMeters", .pMember = &BeachColorTuning::fStrandlinePrimaryOffsetMeters, .fMinimum = -10'000.0f, .fMaximum = 10'000.0f},
	{.pcKey = "strandlineSecondaryOffsetMeters", .pMember = &BeachColorTuning::fStrandlineSecondaryOffsetMeters, .fMinimum = -10'000.0f, .fMaximum = 10'000.0f},
	{.pcKey = "strandlineWidthMeters", .pMember = &BeachColorTuning::fStrandlineWidthMeters, .fMinimum = 1.0e-3f, .fMaximum = 10'000.0f},
	{.pcKey = "strandlineSecondaryStrength", .pMember = &BeachColorTuning::fStrandlineSecondaryStrength, .fMinimum = 0.0f, .fMaximum = 10.0f},
	{.pcKey = "strandlineBreakWavelengthMeters", .pMember = &BeachColorTuning::fStrandlineBreakWavelengthMeters, .fMinimum = 1.0e-3f, .fMaximum = 100'000.0f},
	{.pcKey = "strandlineColorRed", .pMember = &BeachColorTuning::fStrandlineColorRed, .fMinimum = 0.0f, .fMaximum = 255.0f},
	{.pcKey = "strandlineColorGreen", .pMember = &BeachColorTuning::fStrandlineColorGreen, .fMinimum = 0.0f, .fMaximum = 255.0f},
	{.pcKey = "strandlineColorBlue", .pMember = &BeachColorTuning::fStrandlineColorBlue, .fMinimum = 0.0f, .fMaximum = 255.0f},

	{.pcKey = "dampReach", .pMember = &BeachColorTuning::fDampReach, .fMinimum = 0.0f, .fMaximum = 100.0f},
	{.pcKey = "dampDarken", .pMember = &BeachColorTuning::fDampDarken, .fMinimum = 0.0f, .fMaximum = 1.0f},
	{.pcKey = "dampEdgeNoiseAmplitude", .pMember = &BeachColorTuning::fDampEdgeNoiseAmplitude, .fMinimum = 0.0f, .fMaximum = 100.0f},
	{.pcKey = "dampEdgeSoftnessMeters", .pMember = &BeachColorTuning::fDampEdgeSoftnessMeters, .fMinimum = 1.0e-3f, .fMaximum = 10'000.0f},
	{.pcKey = "dampEdgeNoiseWavelengthMeters", .pMember = &BeachColorTuning::fDampEdgeNoiseWavelengthMeters, .fMinimum = 1.0e-3f, .fMaximum = 100'000.0f},
	{.pcKey = "dampNoiseWavelengthMeters", .pMember = &BeachColorTuning::fDampNoiseWavelengthMeters, .fMinimum = 1.0e-3f, .fMaximum = 100'000.0f},

	{.pcKey = "duneInlandStartMeters", .pMember = &BeachColorTuning::fDuneInlandStartMeters, .fMinimum = -10'000.0f, .fMaximum = 10'000.0f},
	{.pcKey = "duneInlandFullMeters", .pMember = &BeachColorTuning::fDuneInlandFullMeters, .fMinimum = -10'000.0f, .fMaximum = 10'000.0f},
	{.pcKey = "duneStrength", .pMember = &BeachColorTuning::fDuneStrength, .fMinimum = 0.0f, .fMaximum = 1.0f},
	{.pcKey = "duneClumpWavelengthMeters", .pMember = &BeachColorTuning::fDuneClumpWavelengthMeters, .fMinimum = 1.0e-3f, .fMaximum = 100'000.0f},
	{.pcKey = "duneSpeckleWavelengthMeters", .pMember = &BeachColorTuning::fDuneSpeckleWavelengthMeters, .fMinimum = 1.0e-3f, .fMaximum = 100'000.0f},
	{.pcKey = "dunePatchWavelengthMeters", .pMember = &BeachColorTuning::fDunePatchWavelengthMeters, .fMinimum = 1.0e-3f, .fMaximum = 100'000.0f},
};

// BeachNoise's fBM rarely leaves +-0.5, so kfNoiseGain stretches it toward the -1..1 range the colour layers expect.
constexpr float kfNoiseGain = 2.0f;
constexpr int64_t kiExposureCellTexels = 4;
constexpr int64_t kiExposureRayCount = 24;

static_assert(kBeachTuning.fBeachCloseRadiusMeters >= 0.0f);
static_assert(kBeachTuning.fBeachEnvelopeSmoothMeters >= 0.0f);
static_assert(kBeachTuning.fBeachAdvanceMeters >= 0.0f);
static_assert(kBeachTuning.fBeachForeshoreSlope > 0.0f);
static_assert(kBeachTuning.fBeachBermHeightMeters > 0.0f);
static_assert(kBeachTuning.fBeachBackshoreSlope > 0.0f);
static_assert(kBeachTuning.fBeachDeanScale > 0.0f);
static_assert(kBeachTuning.fBeachOffshoreFadeStartMeters >= 0.0f);
static_assert(kBeachTuning.fBeachOffshoreFadeEndMeters > kBeachTuning.fBeachOffshoreFadeStartMeters);
static_assert(kBeachTuning.fBeachHeightFadeStartMeters > kBeachTuning.fBackshoreCeilingRoundMeters);
static_assert(kBeachTuning.fBeachMaxHeightMeters > kBeachTuning.fBeachHeightFadeStartMeters);
static_assert(kBeachTuning.fBeachMaxHeightMeters > kBeachTuning.fBeachBermHeightMeters * (1.0f + kBeachTuning.fBermVariation));
static_assert(kBeachTuning.fBeachBermHeightMeters * (1.0f - kBeachTuning.fBermVariation) > kBeachTuning.fBackshoreCeilingRoundMeters);
static_assert(kBeachTuning.fBeachSandbarHeightMeters >= 0.0f);
static_assert(kBeachTuning.fBeachSandbarDistanceMeters > 0.0f);

static std::vector<float> ComputeSignedShoreDistanceRange(std::span<const float> elevation, int64_t iWidth, int64_t iHeight, float fMetersPerTexel, float fMinInlandMeters, float fMaxOffshoreMeters);

std::filesystem::path GetBeachColorTuningPath()
{
	return gpFileManager->mpInputDirectories[0] / "Islands" / kpcBeachColorTuningFile;
}

// Trust boundary: BeachColorTuning.json is an authored file. Throws std::runtime_error naming the file, key,
// value, and bound on the first invalid entry.
BeachColorTuning ReadBeachColorTuning(const std::filesystem::path& rTuningFile)
{
	if (!std::filesystem::is_regular_file(rTuningFile))
	{
		throw std::runtime_error(std::format("\"{}\" is missing", rTuningFile));
	}
	std::vector<std::byte> bytes;
	try
	{
		bytes = common::ReadEntireFile(rTuningFile);
	}
	catch (const std::exception& rException)
	{
		throw std::runtime_error(std::format("\"{}\" could not be read: {}", rTuningFile, common::Utf8ToWide(rException.what())));
	}
	// nlohmann::json's iterator-range parse stops at a raw NUL byte under default JSON_STRICT_NUL_HANDLING.
	if (std::ranges::contains(bytes, std::byte {0}))
	{
		throw std::runtime_error(std::format("\"{}\" is not valid JSON (embedded NUL byte)", rTuningFile));
	}
	const char* pcText = reinterpret_cast<const char*>(bytes.data());
	nlohmann::json parsed = nlohmann::json::parse(pcText, pcText + std::ssize(bytes), nullptr, false);
	if (parsed.is_discarded())
	{
		throw std::runtime_error(std::format("\"{}\" is not valid JSON", rTuningFile));
	}
	if (!parsed.is_object())
	{
		throw std::runtime_error(std::format("\"{}\" must be a JSON object", rTuningFile));
	}

	BeachColorTuning tuning {};
	for (const BeachColorTuningField& rField : kpBeachColorTuningFields)
	{
		auto it = parsed.find(rField.pcKey);
		if (it == parsed.end())
		{
			throw std::runtime_error(std::format("\"{}\" is missing \"{}\"", rTuningFile, rField.pcKey));
		}
		const nlohmann::json& rValue = *it;
		if (!rValue.is_number())
		{
			throw std::runtime_error(std::format("\"{}\" \"{}\" is {}; it must be a number in [{}, {}]", rTuningFile, rField.pcKey, rValue.dump(), rField.fMinimum, rField.fMaximum));
		}
		double fRead = rValue.get<double>();
		if (!std::isfinite(fRead) || std::abs(fRead) > std::numeric_limits<float>::max())
		{
			throw std::runtime_error(std::format("\"{}\" \"{}\" is {}; it must fit in a finite float in [{}, {}]", rTuningFile, rField.pcKey, fRead, rField.fMinimum, rField.fMaximum));
		}
		float fValue = static_cast<float>(fRead);
		if (fValue == 0.0f)
		{
			fValue = 0.0f;
		}
		if (fValue < rField.fMinimum || fValue > rField.fMaximum)
		{
			throw std::runtime_error(std::format("\"{}\" \"{}\" is {}; it must be in [{}, {}]", rTuningFile, rField.pcKey, fValue, rField.fMinimum, rField.fMaximum));
		}
		tuning.*rField.pMember = fValue;
	}

	if (parsed.size() != std::size(kpBeachColorTuningFields))
	{
		for ([[maybe_unused]] const auto& [rKey, rValue] : parsed.items())
		{
			bool bKnown = std::ranges::any_of(kpBeachColorTuningFields, [&rKey](const BeachColorTuningField& rField)
			{
				return rKey == rField.pcKey;
			});
			if (!bKnown)
			{
				throw std::runtime_error(std::format("\"{}\" has unexpected key \"{}\"", rTuningFile, rKey));
			}
		}
	}

	if (tuning.fDuneInlandStartMeters >= tuning.fDuneInlandFullMeters)
	{
		throw std::runtime_error(std::format("\"{}\" \"duneInlandStartMeters\" is {}; it must be less than \"duneInlandFullMeters\" ({})", rTuningFile, tuning.fDuneInlandStartMeters, tuning.fDuneInlandFullMeters));
	}

	float fMaximumRunUp = (tuning.fRunUpHeightMeters / kBeachTuning.fBeachForeshoreSlope) * std::max(tuning.fRunUpExposureMinimum, tuning.fRunUpExposureMaximum);
	// ComputeWaveExposure can round slightly above 1.0f, and round-to-nearest-even collapses fEdge +- softness at even significands when softness <= half the ULP.
	float fMaximumEdge = fMaximumRunUp * (tuning.fDampReach + tuning.fDampEdgeNoiseAmplitude) * (1.0f + 16.0f * std::numeric_limits<float>::epsilon());
	float fHalfMaximumEdgeSpacing = 0.5f * (std::nextafter(fMaximumEdge, std::numeric_limits<float>::infinity()) - fMaximumEdge);
	if (tuning.fDampEdgeSoftnessMeters <= fHalfMaximumEdgeSpacing)
	{
		throw std::runtime_error(std::format("\"{}\" \"dampEdgeSoftnessMeters\" is {}; it must be greater than {} to keep damp ramp edges distinct up to {}", rTuningFile, tuning.fDampEdgeSoftnessMeters, fHalfMaximumEdgeSpacing, fMaximumEdge));
	}

	return tuning;
}

std::string GetBeachColorTuningFingerprint()
{
	std::filesystem::path tuningFile = GetBeachColorTuningPath();
	gpFileManager->mpInputFingerprintCache->Pin(tuningFile);
	BeachColorTuning tuning = ReadBeachColorTuning(tuningFile);
	nlohmann::json canonical;
	for (const BeachColorTuningField& rField : kpBeachColorTuningFields)
	{
		canonical[rField.pcKey] = tuning.*rField.pMember;
	}
	std::string canonicalText = canonical.dump();
	common::Sha256Hasher hasher;
	hasher.Update(std::as_writable_bytes(std::span(canonicalText)));
	return FinishFingerprint(hasher);
}

// fEdgeZero may exceed fEdgeOne, which reverses the ramp.
float Smoothstep(float fEdgeZero, float fEdgeOne, float fValue)
{
	float fT = std::clamp((fValue - fEdgeZero) / (fEdgeOne - fEdgeZero), 0.0f, 1.0f);
	return fT * fT * (3.0f - 2.0f * fT);
}

static float LatticeValue(int64_t iX, int64_t iY, uint32_t uiSeed)
{
	uint32_t uiHash = static_cast<uint32_t>(iX) * 0x8da6b343 ^ static_cast<uint32_t>(iY) * 0xd8163841 ^ uiSeed * 0xcb1ab31f;
	uiHash = (uiHash ^ (uiHash >> 16)) * 0x7feb352dui32;
	uiHash = (uiHash ^ (uiHash >> 15)) * 0x846ca68b;
	uiHash ^= uiHash >> 16;
	return static_cast<float>(uiHash >> 8) * (2.0f / 16'777'215.0f) - 1.0f;
}

static float ValueNoise(float fX, float fY, uint32_t uiSeed)
{
	float fFloorX = std::floor(fX);
	float fFloorY = std::floor(fY);
	int64_t iX = static_cast<int64_t>(fFloorX);
	int64_t iY = static_cast<int64_t>(fFloorY);
	float fFractionX = fX - fFloorX;
	float fFractionY = fY - fFloorY;
	float fFadeX = fFractionX * fFractionX * fFractionX * (fFractionX * (fFractionX * 6.0f - 15.0f) + 10.0f);
	float fFadeY = fFractionY * fFractionY * fFractionY * (fFractionY * (fFractionY * 6.0f - 15.0f) + 10.0f);
	float fTop = std::lerp(LatticeValue(iX, iY, uiSeed), LatticeValue(iX + 1, iY, uiSeed), fFadeX);
	float fBottom = std::lerp(LatticeValue(iX, iY + 1, uiSeed), LatticeValue(iX + 1, iY + 1, uiSeed), fFadeX);
	return std::lerp(fTop, fBottom, fFadeY);
}

float BeachNoise(float fXMeters, float fYMeters, float fWavelengthMeters, uint32_t uiSeed)
{
	float fX = fXMeters / fWavelengthMeters;
	float fY = fYMeters / fWavelengthMeters;
	float fSum = 0.0f;
	float fAmplitude = 1.0f;
	float fTotalAmplitude = 0.0f;
	for (int64_t iOctave = 0; iOctave < 4; ++iOctave)
	{
		fSum += fAmplitude * ValueNoise(fX, fY, uiSeed + static_cast<uint32_t>(iOctave));
		fTotalAmplitude += fAmplitude;
		fAmplitude *= 0.5f;
		fX *= 2.0f;
		fY *= 2.0f;
	}
	return fSum / fTotalAmplitude;
}

static float SmoothMin(float fFirst, float fSecond, float fRadius)
{
	float fOverlap = std::max(fRadius - std::abs(fFirst - fSecond), 0.0f) / fRadius;
	return std::min(fFirst, fSecond) - 0.25f * fRadius * fOverlap * fOverlap;
}

static float SmoothMax(float fFirst, float fSecond, float fRadius)
{
	float fOverlap = std::max(fRadius - std::abs(fFirst - fSecond), 0.0f) / fRadius;
	return std::max(fFirst, fSecond) + 0.25f * fRadius * fOverlap * fOverlap;
}

// Lower envelope of unit-curvature parabolas (Felzenszwalb-Huttenlocher 1D squared Euclidean distance transform).
static void DistanceTransform1D(std::span<const double> input, std::span<double> output, std::span<int64_t> parabolaIndices, std::span<double> envelopeBoundaries)
{
	int64_t iCount = std::ssize(input);
	int64_t iEnvelopeTop = -1;

	for (int64_t iSample = 0; iSample < iCount; ++iSample)
	{
		double fInputSample = input[iSample];
		if (!std::isfinite(fInputSample))
		{
			continue;
		}
		if (iEnvelopeTop < 0)
		{
			iEnvelopeTop = 0;
			parabolaIndices[0] = iSample;
			envelopeBoundaries[0] = -std::numeric_limits<double>::infinity();
			envelopeBoundaries[1] = std::numeric_limits<double>::infinity();
			continue;
		}

		double fSample = static_cast<double>(iSample);
		int64_t iParabola = parabolaIndices[iEnvelopeTop];
		double fParabola = static_cast<double>(iParabola);
		double fIntersection = ((fInputSample + fSample * fSample) - (input[iParabola] + fParabola * fParabola)) / (2.0 * (fSample - fParabola));
		while (fIntersection <= envelopeBoundaries[iEnvelopeTop])
		{
			--iEnvelopeTop;
			iParabola = parabolaIndices[iEnvelopeTop];
			fParabola = static_cast<double>(iParabola);
			fIntersection = ((fInputSample + fSample * fSample) - (input[iParabola] + fParabola * fParabola)) / (2.0 * (fSample - fParabola));
		}

		++iEnvelopeTop;
		parabolaIndices[iEnvelopeTop] = iSample;
		envelopeBoundaries[iEnvelopeTop] = fIntersection;
		envelopeBoundaries[iEnvelopeTop + 1] = std::numeric_limits<double>::infinity();
	}

	if (iEnvelopeTop < 0)
	{
		std::ranges::fill(output, std::numeric_limits<double>::infinity());
		return;
	}

	int64_t iEnvelope = 0;
	for (int64_t iSample = 0; iSample < iCount; ++iSample)
	{
		double fSample = static_cast<double>(iSample);
		while (envelopeBoundaries[iEnvelope + 1] < fSample)
		{
			++iEnvelope;
		}
		int64_t iParabola = parabolaIndices[iEnvelope];
		double fDelta = fSample - static_cast<double>(iParabola);
		output[iSample] = fDelta * fDelta + input[iParabola];
	}
}

// Exact 2D squared Euclidean distance in texels^2 to texels equal to uiTargetValue.
// When bBorderIsTarget is true, an implicit border of target texels surrounds the grid outside [0, iWidth) x [0, iHeight).
static std::vector<double> ComputeSquaredEuclideanDistance(std::span<const uint8_t> mask, int64_t iWidth, int64_t iHeight, uint8_t uiTargetValue, bool bBorderIsTarget)
{
	int64_t iBorderPadding = bBorderIsTarget ? 1 : 0;
	int64_t iMaxLineLength = std::max(iWidth, iHeight) + 2 * iBorderPadding;
	std::vector<double> lineInput(static_cast<size_t>(iMaxLineLength));
	std::vector<double> lineOutput(static_cast<size_t>(iMaxLineLength));
	std::vector<int64_t> parabolaIndices(static_cast<size_t>(iMaxLineLength));
	std::vector<double> envelopeBoundaries(static_cast<size_t>(iMaxLineLength) + 1);

	std::vector<double> horizontal(static_cast<size_t>(iWidth * iHeight));
	int64_t iRowLength = iWidth + 2 * iBorderPadding;
	std::span<double> rowInput(lineInput.data(), static_cast<size_t>(iRowLength));
	std::span<double> rowOutput(lineOutput.data(), static_cast<size_t>(iRowLength));
	std::span<int64_t> rowParabolas(parabolaIndices.data(), static_cast<size_t>(iRowLength));
	std::span<double> rowBoundaries(envelopeBoundaries.data(), static_cast<size_t>(iRowLength) + 1);

	for (int64_t iY = 0; iY < iHeight; ++iY)
	{
		if (bBorderIsTarget)
		{
			rowInput[0] = 0.0;
			rowInput[iWidth + 1] = 0.0;
		}
		int64_t iRowStart = iY * iWidth;
		for (int64_t iX = 0; iX < iWidth; ++iX)
		{
			rowInput[iX + iBorderPadding] = mask[iRowStart + iX] == uiTargetValue ? 0.0 : std::numeric_limits<double>::infinity();
		}
		DistanceTransform1D(rowInput, rowOutput, rowParabolas, rowBoundaries);
		for (int64_t iX = 0; iX < iWidth; ++iX)
		{
			horizontal.at(iRowStart + iX) = rowOutput[iX + iBorderPadding];
		}
	}

	std::vector<double> distanceSquared(static_cast<size_t>(iWidth * iHeight));
	int64_t iColumnLength = iHeight + 2 * iBorderPadding;
	std::span<double> columnInput(lineInput.data(), static_cast<size_t>(iColumnLength));
	std::span<double> columnOutput(lineOutput.data(), static_cast<size_t>(iColumnLength));
	std::span<int64_t> columnParabolas(parabolaIndices.data(), static_cast<size_t>(iColumnLength));
	std::span<double> columnBoundaries(envelopeBoundaries.data(), static_cast<size_t>(iColumnLength) + 1);

	for (int64_t iX = 0; iX < iWidth; ++iX)
	{
		if (bBorderIsTarget)
		{
			columnInput[0] = 0.0;
			columnInput[iHeight + 1] = 0.0;
		}
		for (int64_t iY = 0; iY < iHeight; ++iY)
		{
			columnInput[iY + iBorderPadding] = horizontal.at(iY * iWidth + iX);
		}
		DistanceTransform1D(columnInput, columnOutput, columnParabolas, columnBoundaries);
		for (int64_t iY = 0; iY < iHeight; ++iY)
		{
			distanceSquared.at(iY * iWidth + iX) = columnOutput[iY + iBorderPadding];
		}
	}

	return distanceSquared;
}

// Morphological closing (Euclidean dilate then erode) of the binary land mask, padded with water outside the crop
// so closing never bridges off the leaf border, unioned with raw land so border erosion never removes existing land.
static std::vector<float> MorphologicalClose(std::span<const uint8_t> landMask, const BeachLeaf& rLeaf, float fRadiusMeters)
{
	std::vector<float> closed(landMask.size());
	double fRadiusTexels = static_cast<double>(fRadiusMeters) / static_cast<double>(rLeaf.fMetersPerTexel);
	double fRadiusSquared = fRadiusTexels * fRadiusTexels;

	std::vector<double> dilatedDistanceSquared = ComputeSquaredEuclideanDistance(landMask, rLeaf.iWidth, rLeaf.iHeight, 1, false);
	std::vector<uint8_t> dilated(landMask.size());
	for (int64_t i = 0; i < std::ssize(landMask); ++i)
	{
		dilated.at(i) = dilatedDistanceSquared.at(i) <= fRadiusSquared ? 1 : 0;
	}

	std::vector<double> erodedDistanceSquared = ComputeSquaredEuclideanDistance(dilated, rLeaf.iWidth, rLeaf.iHeight, 0, true);
	for (int64_t i = 0; i < std::ssize(landMask); ++i)
	{
		bool bClosedLand = landMask[i] != 0 || erodedDistanceSquared.at(i) > fRadiusSquared;
		closed.at(i) = bClosedLand ? 1.0f : 0.0f;
	}
	return closed;
}

// Single-pass edge-clamped separable box blur using double prefix sums so long rows do not accumulate drift.
// source and destination may alias because the horizontal pass writes only scratch and the vertical pass reads only scratch.
static void BoxBlurPass(std::span<const float> source, std::span<float> scratch, std::span<float> destination, int64_t iWidth, int64_t iHeight, int64_t iRadius)
{
	int64_t iLongestLine = std::max(iWidth, iHeight);
	std::vector<double> prefix(static_cast<size_t>(iLongestLine) + 1);
	double fInverseWindow = 1.0 / static_cast<double>(2 * iRadius + 1);

	for (int64_t iY = 0; iY < iHeight; ++iY)
	{
		int64_t iRowStart = iY * iWidth;
		prefix.at(0) = 0.0;
		for (int64_t iX = 0; iX < iWidth; ++iX)
		{
			prefix.at(iX + 1) = prefix.at(iX) + static_cast<double>(source[iRowStart + iX]);
		}
		double fLeftEdge = static_cast<double>(source[iRowStart]);
		double fRightEdge = static_cast<double>(source[iRowStart + iWidth - 1]);
		for (int64_t iX = 0; iX < iWidth; ++iX)
		{
			int64_t iLeft = iX - iRadius;
			int64_t iRight = iX + iRadius;
			int64_t iClampedLeft = std::max(iLeft, 0i64);
			int64_t iClampedRight = std::min(iRight, iWidth - 1);
			double fSum = prefix.at(iClampedRight + 1) - prefix.at(iClampedLeft);
			if (iLeft < 0)
			{
				fSum += static_cast<double>(-iLeft) * fLeftEdge;
			}
			if (iRight >= iWidth)
			{
				fSum += static_cast<double>(iRight - (iWidth - 1)) * fRightEdge;
			}
			scratch[iRowStart + iX] = static_cast<float>(fSum * fInverseWindow);
		}
	}

	for (int64_t iX = 0; iX < iWidth; ++iX)
	{
		prefix.at(0) = 0.0;
		for (int64_t iY = 0; iY < iHeight; ++iY)
		{
			prefix.at(iY + 1) = prefix.at(iY) + static_cast<double>(scratch[iY * iWidth + iX]);
		}
		double fTopEdge = static_cast<double>(scratch[iX]);
		double fBottomEdge = static_cast<double>(scratch[(iHeight - 1) * iWidth + iX]);
		for (int64_t iY = 0; iY < iHeight; ++iY)
		{
			int64_t iTop = iY - iRadius;
			int64_t iBottom = iY + iRadius;
			int64_t iClampedTop = std::max(iTop, 0i64);
			int64_t iClampedBottom = std::min(iBottom, iHeight - 1);
			double fSum = prefix.at(iClampedBottom + 1) - prefix.at(iClampedTop);
			if (iTop < 0)
			{
				fSum += static_cast<double>(-iTop) * fTopEdge;
			}
			if (iBottom >= iHeight)
			{
				fSum += static_cast<double>(iBottom - (iHeight - 1)) * fBottomEdge;
			}
			destination[iY * iWidth + iX] = static_cast<float>(fSum * fInverseWindow);
		}
	}
}

static std::vector<float> SmoothField(std::span<const float> source, const BeachLeaf& rLeaf, float fRadiusMeters)
{
	// Two box passes convolve to a tent kernel whose variance doubles, so scale the per-pass radius by 1/sqrt(2).
	int64_t iPassRadius = std::max(static_cast<int64_t>(std::lround(fRadiusMeters / (std::numbers::sqrt2_v<float> * rLeaf.fMetersPerTexel))), 1i64);
	std::vector<float> scratch(source.size());
	std::vector<float> smoothed(source.size());
	BoxBlurPass(source, scratch, smoothed, rLeaf.iWidth, rLeaf.iHeight, iPassRadius);
	BoxBlurPass(smoothed, scratch, smoothed, rLeaf.iWidth, rLeaf.iHeight, iPassRadius);
	return smoothed;
}

static std::vector<float> ComputeEmbayment(std::span<const float> landMask, const BeachLeaf& rLeaf)
{
	std::vector<float> coveMask = SmoothField(landMask, rLeaf, kBeachTuning.fCoveEmbaymentRadiusMeters);
	std::vector<float> bayMask = SmoothField(landMask, rLeaf, kBeachTuning.fBayEmbaymentRadiusMeters);
	for (int64_t i = 0; i < std::ssize(coveMask); ++i)
	{
		coveMask.at(i) = 0.5f * (coveMask.at(i) + bayMask.at(i));
	}
	return coveMask;
}

// A low-to-medium-frequency field in -1..1, independent of the coast.
static std::vector<float> PatchField(const BeachLeaf& rLeaf)
{
	struct Wave
	{
		float fDirectionX = 0.0f;
		float fDirectionY = 0.0f;
		float fWavelengthMeters = 0.0f;
		float fPhase = 0.0f;
		float fWeight = 0.0f;
	};

	static constexpr Wave kpWaves[] =
	{
		{.fDirectionX = 0.6f, .fDirectionY = 0.8f, .fWavelengthMeters = 83.0f, .fPhase = 1.0f, .fWeight = 1.0f},
		{.fDirectionX = -0.8f, .fDirectionY = 0.6f, .fWavelengthMeters = 109.0f, .fPhase = 2.5f, .fWeight = 1.0f},
		{.fDirectionX = 0.96f, .fDirectionY = 0.28f, .fWavelengthMeters = 143.0f, .fPhase = 4.0f, .fWeight = 1.0f},
		{.fDirectionX = 0.28f, .fDirectionY = -0.96f, .fWavelengthMeters = 41.0f, .fPhase = 0.7f, .fWeight = 0.4f},
		{.fDirectionX = 0.980581f, .fDirectionY = -0.196116f, .fWavelengthMeters = 59.0f, .fPhase = 3.3f, .fWeight = 0.4f},
		{.fDirectionX = -0.35f, .fDirectionY = 0.936750f, .fWavelengthMeters = 23.0f, .fPhase = 5.1f, .fWeight = 0.35f},
	};

	float fTotalWeight = 0.0f;
	for (const Wave& rWave : kpWaves)
	{
		fTotalWeight += rWave.fWeight;
	}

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
				fField += rWave.fWeight * std::sin(XM_2PI * (rWave.fDirectionX * fX + rWave.fDirectionY * fY) / rWave.fWavelengthMeters + rWave.fPhase);
			}
			field.at(i * rLeaf.iWidth + j) = fField / fTotalWeight;
		}
	}
	return field;
}

static float EvaluateBeachProfile(float fEffectiveDistance, float fForeshoreSlope, float fDeanScale, float fBermHeight)
{
	if (fEffectiveDistance > 0.0f)
	{
		float fJoinMeters = kBeachTuning.fForeshoreDropMeters / fForeshoreSlope;
		if (fEffectiveDistance <= fJoinMeters)
		{
			return -fForeshoreSlope * fEffectiveDistance;
		}
		// Setting fDeanOrigin = fDeanOffset^3 matches the Dean curve's slope at fJoinMeters to -fForeshoreSlope, making the join C1 tangent.
		float fDeanOffset = 2.0f * fDeanScale / (3.0f * fForeshoreSlope);
		float fDeanOrigin = fDeanOffset * fDeanOffset * fDeanOffset;
		return -kBeachTuning.fForeshoreDropMeters - fDeanScale * (std::pow(fEffectiveDistance - fJoinMeters + fDeanOrigin, 2.0f / 3.0f) - fDeanOffset * fDeanOffset);
	}

	float fInlandDistance = -fEffectiveDistance;
	float fCrestDistance = fBermHeight / fForeshoreSlope;
	// Keeping fBackshoreSlope well below fForeshoreSlope ensures the crest rounding radius stays strictly inside the berm so Z=0 keeps exact slope fForeshoreSlope.
	float fBackshoreSlope = std::min(kBeachTuning.fBeachBackshoreSlope, 0.4f * fForeshoreSlope);
	float fForeshore = fForeshoreSlope * fInlandDistance;
	float fBackshore = fBermHeight + fBackshoreSlope * (fInlandDistance - fCrestDistance);
	float fRoundedBerm = SmoothMin(fForeshore, fBackshore, 0.35f * fBermHeight);
	float fBackshoreCeiling = std::min(fBermHeight + kBeachTuning.fBackshoreRiseMeters, kBeachTuning.fBeachHeightFadeStartMeters);
	return SmoothMin(fRoundedBerm, fBackshoreCeiling, kBeachTuning.fBackshoreCeilingRoundMeters);
}

static float EvaluateSandbarLift(float fSignedDistance, float fBayFactor, float fNoise)
{
	if (fSignedDistance <= 0.0f)
	{
		return 0.0f;
	}
	if (fBayFactor <= kBeachTuning.fSandbarBayMin)
	{
		return 0.0f;
	}
	float fBarCenter = kBeachTuning.fBeachSandbarDistanceMeters * (1.0f + 0.15f * fNoise);
	float fOffset = (fSignedDistance - fBarCenter) / kBeachTuning.fSandbarHalfWidthMeters;
	if (std::abs(fOffset) >= 1.0f)
	{
		return 0.0f;
	}
	float fShape = 1.0f - fOffset * fOffset;
	float fBayWeight = Smoothstep(kBeachTuning.fSandbarBayMin, 1.0f, fBayFactor);
	float fPatchWeight = Smoothstep(-0.3f, 0.5f, fNoise);
	return kBeachTuning.fBeachSandbarHeightMeters * fBayWeight * fPatchWeight * fShape * fShape;
}

static float LeafMetersX(const BeachLeaf& rLeaf, int64_t iX)
{
	return (static_cast<float>(iX) + 0.5f - 0.5f * static_cast<float>(rLeaf.iWidth)) * rLeaf.fMetersPerTexel;
}

static float LeafMetersY(const BeachLeaf& rLeaf, int64_t iY)
{
	return (0.5f * static_cast<float>(rLeaf.iHeight) - static_cast<float>(iY) - 0.5f) * rLeaf.fMetersPerTexel;
}

float Noise(float fXMeters, float fYMeters, float fWavelengthMeters, uint32_t uiSeed)
{
	return std::clamp(kfNoiseGain * BeachNoise(fXMeters, fYMeters, fWavelengthMeters, uiSeed), -1.0f, 1.0f);
}

float WarpedNoise(float fXMeters, float fYMeters, float fWarpWavelengthMeters, float fWarpMeters, float fWavelengthMeters, uint32_t uiSeed)
{
	float fWarpX = fWarpMeters * Noise(fXMeters, fYMeters, fWarpWavelengthMeters, uiSeed + 100ui32);
	float fWarpY = fWarpMeters * Noise(fXMeters, fYMeters, fWarpWavelengthMeters, uiSeed + 200ui32);
	return Noise(fXMeters + fWarpX, fYMeters + fWarpY, fWavelengthMeters, uiSeed);
}

float SampleFieldBilinear(std::span<const float> field, int64_t iWidth, int64_t iHeight, float fSampleX, float fSampleY)
{
	float fClampedX = std::clamp(fSampleX, 0.0f, static_cast<float>(iWidth - 1));
	float fClampedY = std::clamp(fSampleY, 0.0f, static_cast<float>(iHeight - 1));
	int64_t iX0 = static_cast<int64_t>(fClampedX);
	int64_t iY0 = static_cast<int64_t>(fClampedY);
	int64_t iX1 = std::min(iX0 + 1, iWidth - 1);
	int64_t iY1 = std::min(iY0 + 1, iHeight - 1);
	float fFractionX = fClampedX - static_cast<float>(iX0);
	float fFractionY = fClampedY - static_cast<float>(iY0);

	float fTop = std::lerp(field[iY0 * iWidth + iX0], field[iY0 * iWidth + iX1], fFractionX);
	float fBottom = std::lerp(field[iY1 * iWidth + iX0], field[iY1 * iWidth + iX1], fFractionX);
	return std::lerp(fTop, fBottom, fFractionY);
}

// Fetch-weighted openness to a south-west swell, 0 sheltered to 1 exposed. Rays run on a coarse grid of the closed land
// mask; land texels take the exposure of nearby water so the whole beach band reads the coast it faces.
static std::vector<float> ComputeWaveExposure(std::span<const float> closedMask, const BeachLeaf& rLeaf, const BeachColorTuning& rColorTuning)
{
	int64_t iCoarseWidth = (rLeaf.iWidth + kiExposureCellTexels - 1) / kiExposureCellTexels;
	int64_t iCoarseHeight = (rLeaf.iHeight + kiExposureCellTexels - 1) / kiExposureCellTexels;
	BeachLeaf coarseLeaf {.iWidth = iCoarseWidth, .iHeight = iCoarseHeight, .fMetersPerTexel = rLeaf.fMetersPerTexel * static_cast<float>(kiExposureCellTexels)};
	int64_t iCoarseCount = iCoarseWidth * iCoarseHeight;

	std::vector<uint8_t> coarseLand(static_cast<size_t>(iCoarseCount));
	for (int64_t iCoarseY = 0; iCoarseY < iCoarseHeight; ++iCoarseY)
	{
		for (int64_t iCoarseX = 0; iCoarseX < iCoarseWidth; ++iCoarseX)
		{
			float fLand = 0.0f;
			int64_t iSamples = 0;
			for (int64_t iY = iCoarseY * kiExposureCellTexels; iY < std::min((iCoarseY + 1) * kiExposureCellTexels, rLeaf.iHeight); ++iY)
			{
				for (int64_t iX = iCoarseX * kiExposureCellTexels; iX < std::min((iCoarseX + 1) * kiExposureCellTexels, rLeaf.iWidth); ++iX)
				{
					fLand += closedMask[iY * rLeaf.iWidth + iX];
					++iSamples;
				}
			}
			coarseLand.at(iCoarseY * iCoarseWidth + iCoarseX) = fLand >= 0.5f * static_cast<float>(iSamples) ? 1 : 0;
		}
	}

	// Rows grow southward, so the south-west source direction is (-1, +1) in texel space.
	struct Ray
	{
		float fDirectionX = 0.0f;
		float fDirectionY = 0.0f;
		float fWeight = 0.0f;
	};
	std::array<Ray, kiExposureRayCount> rays {};
	float fSourceAngle = std::atan2(1.0f, -1.0f);
	float fTotalWeight = 0.0f;
	for (int64_t iRay = 0; iRay < kiExposureRayCount; ++iRay)
	{
		float fOffset = -XM_PIDIV2 + XM_PI * (static_cast<float>(iRay) + 0.5f) / static_cast<float>(kiExposureRayCount);
		float fCosine = std::cos(fOffset);
		rays.at(iRay) = {.fDirectionX = std::cos(fSourceAngle + fOffset), .fDirectionY = std::sin(fSourceAngle + fOffset), .fWeight = fCosine * fCosine};
		fTotalWeight += fCosine * fCosine;
	}
	int64_t iMaximumSteps = std::max(static_cast<int64_t>(std::lround(rColorTuning.fExposureFetchMeters / coarseLeaf.fMetersPerTexel)), 1i64);

	std::vector<float> coarseExposure(static_cast<size_t>(iCoarseCount), 0.0f);
	std::vector<float> coarseWater(static_cast<size_t>(iCoarseCount), 0.0f);
	for (int64_t iCoarseY = 0; iCoarseY < iCoarseHeight; ++iCoarseY)
	{
		for (int64_t iCoarseX = 0; iCoarseX < iCoarseWidth; ++iCoarseX)
		{
			int64_t iCell = iCoarseY * iCoarseWidth + iCoarseX;
			if (coarseLand.at(iCell) != 0)
			{
				continue;
			}
			float fExposure = 0.0f;
			for (const Ray& rRay : rays)
			{
				int64_t iFetchSteps = iMaximumSteps;
				for (int64_t iStep = 1; iStep < iMaximumSteps; ++iStep)
				{
					int64_t iSampleX = static_cast<int64_t>(std::floor(static_cast<float>(iCoarseX) + rRay.fDirectionX * static_cast<float>(iStep) + 0.5f));
					int64_t iSampleY = static_cast<int64_t>(std::floor(static_cast<float>(iCoarseY) + rRay.fDirectionY * static_cast<float>(iStep) + 0.5f));
					// Leaving the leaf counts as open water.
					if (iSampleX < 0 || iSampleX >= iCoarseWidth || iSampleY < 0 || iSampleY >= iCoarseHeight)
					{
						break;
					}
					if (coarseLand.at(iSampleY * iCoarseWidth + iSampleX) != 0)
					{
						iFetchSteps = iStep;
						break;
					}
				}
				fExposure += rRay.fWeight * static_cast<float>(iFetchSteps) / static_cast<float>(iMaximumSteps);
			}
			coarseExposure.at(iCell) = fExposure / fTotalWeight;
			coarseWater.at(iCell) = 1.0f;
		}
	}

	std::vector<float> spreadExposure = SmoothField(coarseExposure, coarseLeaf, rColorTuning.fExposureLandFillMeters);
	std::vector<float> spreadWater = SmoothField(coarseWater, coarseLeaf, rColorTuning.fExposureLandFillMeters);
	for (int64_t iCell = 0; iCell < iCoarseCount; ++iCell)
	{
		if (coarseLand.at(iCell) != 0)
		{
			coarseExposure.at(iCell) = spreadWater.at(iCell) > 0.01f ? spreadExposure.at(iCell) / spreadWater.at(iCell) : 0.5f;
		}
	}

	std::vector<float> exposure(static_cast<size_t>(rLeaf.iWidth * rLeaf.iHeight));
	float fInverseCell = 1.0f / static_cast<float>(kiExposureCellTexels);
	for (int64_t iY = 0; iY < rLeaf.iHeight; ++iY)
	{
		float fCoarseY = (static_cast<float>(iY) + 0.5f) * fInverseCell - 0.5f;
		for (int64_t iX = 0; iX < rLeaf.iWidth; ++iX)
		{
			float fCoarseX = (static_cast<float>(iX) + 0.5f) * fInverseCell - 0.5f;
			exposure.at(iY * rLeaf.iWidth + iX) = SampleFieldBilinear(coarseExposure, iCoarseWidth, iCoarseHeight, fCoarseX, fCoarseY);
		}
	}
	return SmoothField(exposure, rLeaf, rColorTuning.fExposureSmoothMeters);
}

BeachPassMasks ApplyBeachPass(std::span<float> elevation, int64_t iWidth, int64_t iHeight, float fMetersPerTexel, bool bEncodeTextures, const BeachColorTuning& rColorTuning)
{
	BeachLeaf leaf {.iWidth = iWidth, .iHeight = iHeight, .fMetersPerTexel = fMetersPerTexel};

	BeachPassMasks masks;
	masks.geometryWeight.resize(static_cast<size_t>(iWidth * iHeight), 0.0f);
	masks.colorWeight.resize(static_cast<size_t>(iWidth * iHeight), 0.0f);

	std::vector<float> source(elevation.begin(), elevation.end());
	std::vector<uint8_t> landMask(static_cast<size_t>(std::ssize(source)));
	for (int64_t i = 0; i < std::ssize(source); ++i)
	{
		landMask.at(i) = source.at(i) >= 0.0f ? 1 : 0;
	}

	std::vector<float> closedMask = MorphologicalClose(landMask, leaf, kBeachTuning.fBeachCloseRadiusMeters);
	std::vector<float> envelopeField = SmoothField(closedMask, leaf, kBeachTuning.fBeachEnvelopeSmoothMeters);

	bool bHasEnvelopeLand = false;
	bool bHasEnvelopeWater = false;
	for (int64_t i = 0; i < std::ssize(envelopeField); ++i)
	{
		float fValue = envelopeField.at(i) - 0.5f;
		// Keep raw land strictly inside the envelope so smoothing never erodes narrow headlands or tiny islets.
		if (source.at(i) > 0.0f && fValue <= 0.0f)
		{
			fValue = std::min(source.at(i), 0.5f);
		}
		envelopeField.at(i) = fValue;
		if (fValue >= 0.0f)
		{
			bHasEnvelopeLand = true;
		}
		else
		{
			bHasEnvelopeWater = true;
		}
	}

	if (!bHasEnvelopeLand || !bHasEnvelopeWater)
	{
		return masks;
	}

	float fMaxAdvanceMeters = kBeachTuning.fBeachAdvanceMeters * kBeachTuning.fEmbaymentAdvanceBay * (1.0f + kBeachTuning.fAdvanceVariation);
	float fMaxBermHeight = kBeachTuning.fBeachBermHeightMeters * (1.0f + kBeachTuning.fBermVariation);
	float fMinForeshoreSlope = kBeachTuning.fBeachForeshoreSlope * (1.0f - kBeachTuning.fSlopeVariation);
	float fMinBackshoreSlope = std::min(kBeachTuning.fBeachBackshoreSlope, 0.4f * fMinForeshoreSlope);
	float fMaxInlandDistanceMeters = fMaxBermHeight / fMinForeshoreSlope + (kBeachTuning.fBackshoreRiseMeters + kBeachTuning.fBackshoreCeilingRoundMeters) / fMinBackshoreSlope + fMaxAdvanceMeters;
	float fMaxOffshoreDistanceMeters = fMaxAdvanceMeters + kBeachTuning.fBeachOffshoreFadeEndMeters * kBeachTuning.fEmbaymentOffshoreBay * (1.0f + kBeachTuning.fOffshoreVariation);

	std::vector<float> shoreDistances = ComputeSignedShoreDistanceRange(envelopeField, iWidth, iHeight, fMetersPerTexel, -fMaxInlandDistanceMeters, fMaxOffshoreDistanceMeters);
	std::vector<float> embayment = ComputeEmbayment(closedMask, leaf);
	std::vector<float> noise = PatchField(leaf);
	if (bEncodeTextures)
	{
		masks.shoreDistance = shoreDistances;
		masks.exposure = ComputeWaveExposure(closedMask, leaf, rColorTuning);
		masks.duneWeight.resize(static_cast<size_t>(std::ssize(source)), 0.0f);
	}

	for (int64_t iY = 0; iY < iHeight; ++iY)
	{
		int64_t iRowStart = iY * iWidth;
		int64_t iVerticalEdgeTexels = std::min(iY, iHeight - 1 - iY);
		for (int64_t iX = 0; iX < iWidth; ++iX)
		{
			int64_t i = iRowStart + iX;
			float fSourceHeight = source.at(i);
			if (fSourceHeight >= kBeachTuning.fBeachMaxHeightMeters)
			{
				continue;
			}

			float fNoise = noise.at(i);
			float fBayFactor = Smoothstep(kBeachTuning.fEmbaymentHeadland, kBeachTuning.fEmbaymentBay, embayment.at(i));
			float fEmbaymentAdvanceScale = std::lerp(kBeachTuning.fEmbaymentAdvanceHeadland, kBeachTuning.fEmbaymentAdvanceBay, fBayFactor);
			float fAdvance = kBeachTuning.fBeachAdvanceMeters * fEmbaymentAdvanceScale * (1.0f + kBeachTuning.fAdvanceVariation * fNoise);
			float fEffectiveDistance = shoreDistances.at(i) - fAdvance;
			if (bEncodeTextures)
			{
				masks.shoreDistance.at(i) = fEffectiveDistance;
			}
			float fOffshoreScale = std::lerp(kBeachTuning.fEmbaymentOffshoreHeadland, kBeachTuning.fEmbaymentOffshoreBay, fBayFactor) * (1.0f + kBeachTuning.fOffshoreVariation * fNoise);
			float fOffshoreFadeStart = kBeachTuning.fBeachOffshoreFadeStartMeters * fOffshoreScale;
			float fOffshoreFadeEnd = kBeachTuning.fBeachOffshoreFadeEndMeters * fOffshoreScale;
			if (fEffectiveDistance >= fOffshoreFadeEnd)
			{
				continue;
			}

			int64_t iEdgeTexels = std::min(iVerticalEdgeTexels, std::min(iX, iWidth - 1 - iX));
			float fEdgeFade = Smoothstep(0.0f, kBeachTuning.fEdgeFadeMarginMeters, static_cast<float>(iEdgeTexels) * fMetersPerTexel);
			if (fEdgeFade <= 0.0f)
			{
				continue;
			}

			float fOffshoreFade = fEffectiveDistance > 0.0f ? Smoothstep(fOffshoreFadeEnd, fOffshoreFadeStart, fEffectiveDistance) : 1.0f;
			float fHeightFade = Smoothstep(kBeachTuning.fBeachMaxHeightMeters, kBeachTuning.fBeachHeightFadeStartMeters, fSourceHeight);
			float fWeight = fOffshoreFade * fHeightFade * fEdgeFade;
			if (fWeight <= 0.0f)
			{
				continue;
			}

			float fForeshoreSlope = kBeachTuning.fBeachForeshoreSlope * (1.0f + kBeachTuning.fSlopeVariation * fNoise);
			float fBermHeight = kBeachTuning.fBeachBermHeightMeters * (1.0f + kBeachTuning.fBermVariation * fNoise);
			float fProfile = EvaluateBeachProfile(fEffectiveDistance, fForeshoreSlope, kBeachTuning.fBeachDeanScale, fBermHeight);

			float fTargetHeight = SmoothMax(fSourceHeight, fProfile, kBeachTuning.fSmoothBlendRadiusMeters);
			float fResult = std::lerp(fSourceHeight, fTargetHeight, fWeight);

			float fSandbarLift = EvaluateSandbarLift(fEffectiveDistance, fBayFactor, fNoise);
			if (fSandbarLift > 0.0f && fResult < -kBeachTuning.fSandbarMinDepthMeters)
			{
				fResult = std::min(fResult + fSandbarLift * fWeight, -kBeachTuning.fSandbarMinDepthMeters);
			}

			elevation[i] = std::max(fResult, common::kfSeaBottomMeters);

			float fDepositMeters = std::max(0.0f, elevation[i] - fSourceHeight);
			float fDepositFactor = Smoothstep(0.02f, 0.25f, fDepositMeters);
			if (fSourceHeight < 0.0f)
			{
				float fNearShoreSand = Smoothstep(4.0f, 0.5f, fEffectiveDistance) * Smoothstep(-0.8f, -0.05f, fSourceHeight) * fEdgeFade;
				masks.geometryWeight.at(i) = std::clamp(std::max(fDepositFactor, fNearShoreSand), 0.0f, 1.0f);
				masks.colorWeight.at(i) = 0.0f;
			}
			else
			{
				float fShoreBlend = Smoothstep(kBeachTuning.fBeachHeightFadeStartMeters, 0.0f, fSourceHeight) * fOffshoreFade * fEdgeFade;
				masks.geometryWeight.at(i) = std::clamp(std::max(fDepositFactor, fShoreBlend * 0.85f), 0.0f, 1.0f);
				masks.colorWeight.at(i) = std::clamp(std::max(fDepositFactor, fShoreBlend), 0.0f, 1.0f);
			}
			if (bEncodeTextures && fSourceHeight >= 0.0f)
			{
				// Back-beach clumps hand the texel back to Gaea's own colour and vegetation.
				float fColorWeight = masks.colorWeight.at(i);
				float fBack = Smoothstep(0.05f, 0.25f, fColorWeight) * Smoothstep(0.95f, 0.6f, fColorWeight) * Smoothstep(-rColorTuning.fDuneInlandStartMeters, -rColorTuning.fDuneInlandFullMeters, fEffectiveDistance);
				float fXMeters = LeafMetersX(leaf, iX);
				float fYMeters = LeafMetersY(leaf, iY);
				float fClumps = Smoothstep(0.0f, 0.4f, Noise(fXMeters, fYMeters, rColorTuning.fDuneClumpWavelengthMeters, 51ui32)) * Smoothstep(-0.3f, 0.3f, Noise(fXMeters, fYMeters, rColorTuning.fDuneSpeckleWavelengthMeters, 52ui32));
				float fPatch = Smoothstep(-0.5f, 0.1f, Noise(fXMeters, fYMeters, rColorTuning.fDunePatchWavelengthMeters, 53ui32));
				float fDune = rColorTuning.fDuneStrength * fBack * fClumps * fPatch;
				masks.duneWeight.at(i) = fDune;
				masks.colorWeight.at(i) = fColorWeight * (1.0f - fDune);
			}
		}
	}

	return masks;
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

static std::vector<float> ComputeSignedShoreDistanceRange(std::span<const float> elevation, int64_t iWidth, int64_t iHeight, float fMetersPerTexel, float fMinInlandMeters, float fMaxOffshoreMeters)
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
	double fMaxOffshoreTexels = static_cast<double>(fMaxOffshoreMeters) / fTexelSizeMeters;
	double fMaxInlandTexels = std::abs(static_cast<double>(fMinInlandMeters)) / fTexelSizeMeters;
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
				signedDistances.at(iIndex) = bInland ? fMinInlandMeters : fMaxOffshoreMeters;
				continue;
			}

			double fDistanceMeters = std::sqrt(fSquaredDistance) * fTexelSizeMeters;
			double fSignedMeters = bInland ? -fDistanceMeters : fDistanceMeters;
			signedDistances.at(iIndex) = static_cast<float>(fSignedMeters);
		}
	}
	return signedDistances;
}

std::vector<float> ComputeSignedShoreDistance(std::span<const float> elevation, int64_t iWidth, int64_t iHeight, float fMetersPerTexel)
{
	return ComputeSignedShoreDistanceRange(elevation, iWidth, iHeight, fMetersPerTexel, common::kfShoreSdfMinInlandMeters, common::kfShoreSdfMaxMeters);
}
