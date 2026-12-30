#pragma once

#if defined(BT_CLIENT)

namespace game
{

struct FrameInterpolate;

} // namespace game

namespace engine
{

struct ModelShadowBounds
{
	XMFLOAT3A f3Minimum {};
	XMFLOAT3A f3Maximum {};
};

inline ModelShadowBounds ComputeModelShadowBounds(const EagerChunk& rModelChunk)
{
	const common::ModelOutline& rOutline = *reinterpret_cast<const common::ModelOutline*>(rModelChunk.pData + common::ModelHeader::OutlineOffset(rModelChunk.pHeader->iSize));
	ModelShadowBounds bounds
	{
		.f3Minimum = {rOutline.pf2HullVertices[0].x, rOutline.pf2HullVertices[0].y, rOutline.fMinimumZ},
		.f3Maximum = {rOutline.pf2HullVertices[0].x, rOutline.pf2HullVertices[0].y, rOutline.fMaximumZ},
	};
	for (int64_t i = 1; i < rOutline.iHullVertexCount; ++i)
	{
		bounds.f3Minimum.x = std::min(bounds.f3Minimum.x, rOutline.pf2HullVertices[i].x);
		bounds.f3Minimum.y = std::min(bounds.f3Minimum.y, rOutline.pf2HullVertices[i].y);
		bounds.f3Maximum.x = std::max(bounds.f3Maximum.x, rOutline.pf2HullVertices[i].x);
		bounds.f3Maximum.y = std::max(bounds.f3Maximum.y, rOutline.pf2HullVertices[i].y);
	}
	return bounds;
}

// Outline bounds already contain authored alignment; apply only the remaining instance transform.
inline XMFLOAT2 XM_CALLCONV ComputeModelShadowRange(const ModelShadowBounds& rBounds, FXMMATRIX matInstanceTransform, FXMVECTOR vecPosition)
{
	XMFLOAT2 f2Range {std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest()};
	for (uint64_t i = 0; i < 8; ++i)
	{
		XMVECTOR vecCorner = XMVectorSet((i & 1ui64) != 0 ? rBounds.f3Maximum.x : rBounds.f3Minimum.x, (i & 2ui64) != 0 ? rBounds.f3Maximum.y : rBounds.f3Minimum.y, (i & 4ui64) != 0 ? rBounds.f3Maximum.z : rBounds.f3Minimum.z, 1.0f);
		XMVECTOR vecLateral = XMVectorSubtract(XMVector3TransformCoord(vecCorner, matInstanceTransform), vecPosition);
		float fRelativeX = XMVectorGetX(vecLateral);
		f2Range.x = std::min(f2Range.x, fRelativeX);
		f2Range.y = std::max(f2Range.y, fRelativeX);
	}
	return f2Range;
}

// vecPosition is in the camera cell's frame. A null pAnimationData leaves the instance unskinned.
inline void XM_CALLCONV FillModelLayout(const ModelShadowBounds& rShadowBounds, FXMMATRIX matAlignment, CXMMATRIX matInstanceTransform, FXMVECTOR vecPosition, const AnimationData* pAnimationData, const SkinningReservation& rReservation, int64_t iInstance, std::chrono::duration<float> animationTime, shaders::ModelLayout& rModelLayout, float fFoam = 0.0f)
{
	XMMATRIX matTransform = matAlignment * matInstanceTransform;
	XMStoreFloat4(&rModelLayout.f4Position, vecPosition);
	rModelLayout.f2ShadowWorldXRange = {ComputeModelShadowRange(rShadowBounds, matInstanceTransform, vecPosition)};
	XMStoreFloat3x4(reinterpret_cast<XMFLOAT3X4*>(&rModelLayout.f3x4Transform[0]), matTransform);
	XMStoreFloat3x4(reinterpret_cast<XMFLOAT3X4*>(&rModelLayout.f3x4TransformNormal[0]), XMMatrixTranspose(XMMatrixInverse(nullptr, matTransform)));
	rModelLayout.f4ColorAdd = {0.0f, 0.0f, 0.0f, fFoam};
	rModelLayout.uiMeshDataBase = 0;

	if (pAnimationData != nullptr)
	{
		rModelLayout.uiMeshDataBase = static_cast<uint32_t>(pAnimationData->EvaluateInstance(rReservation, iInstance, animationTime.count()));
	}
}

struct WorldSizedTexelArea
{
	XMFLOAT4 f4Area {};
	float fWorldTexelX = 0.0f;
	float fFullWidth = 0.0f;
};

// The footprint is the framing's straight-down frustum at the reference angle, so field of view and projection never
// move it.
inline WorldSizedTexelArea XM_CALLCONV ComputeWorldSizedTexelArea(float fExtraArea, float fTexelFraming, float fTextureWidth, float fTextureHeight, float fAspect, FXMVECTOR vecCameraPosition)
{
	float fTangentHalfFieldOfView = std::tan(0.5f * XMConvertToRadians(game::kfFramingFieldOfView));
	float fWorldTexelX = (2.0f * fExtraArea * fAspect * fTangentHalfFieldOfView / fTextureWidth) * fTexelFraming;
	float fWorldTexelY = (2.0f * fExtraArea * fTangentHalfFieldOfView / fTextureHeight) * fTexelFraming;
	float fFullWidth = fTextureWidth * fWorldTexelX;
	float fFullHeight = fTextureHeight * fWorldTexelY;
	XMFLOAT4A f4CameraPosition {};
	XMStoreFloat4A(&f4CameraPosition, vecCameraPosition);
	int64_t iLeftTexel = static_cast<int64_t>(std::floor((f4CameraPosition.x - fFullWidth * 0.5f) / fWorldTexelX));
	int64_t iTopTexel = static_cast<int64_t>(std::floor((f4CameraPosition.y + fFullHeight * 0.5f) / fWorldTexelY));
	float fLeft = static_cast<float>(iLeftTexel) * fWorldTexelX;
	float fTop = static_cast<float>(iTopTexel) * fWorldTexelY;
	return WorldSizedTexelArea
	{
		.f4Area = {fLeft, fTop, fLeft + fFullWidth, fTop - fFullHeight},
		.fWorldTexelX = fWorldTexelX,
		.fFullWidth = fFullWidth,
	};
}

// Retained world rectangles (shadow, lighting, and water foam history, the held object-shadow area, and the smoke
// field's held area) are expressed in the camera cell's frame, so they follow the camera when it changes cell. The
// whole-cell shift applies at any step distance, so GPU history stays usable wherever the camera's view still overlaps
// it.
struct RetainedAreaBasis
{
	GridCoord coordinate {};

	[[nodiscard]] XMFLOAT2 Advance(GridCoord cameraCoordinate)
	{
		XMFLOAT2 f2Offset = MakeRenderBasis(coordinate, cameraCoordinate).f2Offset;
		coordinate = cameraCoordinate;
		return f2Offset;
	}
};

inline void ShiftArea(XMFLOAT4& rf4Area, XMFLOAT2 f2Offset)
{
	rf4Area.x += f2Offset.x;
	rf4Area.z += f2Offset.x;
	rf4Area.y += f2Offset.y;
	rf4Area.w += f2Offset.y;
}

// Areas are x = left, y = top (max-Y), z = right, w = bottom (min-Y).
inline XMFLOAT4 ScaleAreaAboutCenter(const XMFLOAT4& rf4Area, float fScale)
{
	float fCenterX = 0.5f * (rf4Area.x + rf4Area.z);
	float fCenterY = 0.5f * (rf4Area.y + rf4Area.w);
	float fHalfWidth = 0.5f * (rf4Area.z - rf4Area.x) * fScale;
	float fHalfHeight = 0.5f * (rf4Area.y - rf4Area.w) * fScale;
	return {fCenterX - fHalfWidth, fCenterY + fHalfHeight, fCenterX + fHalfWidth, fCenterY - fHalfHeight};
}

inline void PopulateAreaToUv(shaders::AreaToUvLayout& rAreaToUv, const XMFLOAT4& rf4Area)
{
	float fWidthInverse = 1.0f / (rf4Area.z - rf4Area.x);
	float fHeightInverse = 1.0f / (rf4Area.y - rf4Area.w);
	rAreaToUv.f4ScaleOffset = {fWidthInverse, -fHeightInverse, -rf4Area.x * fWidthInverse, rf4Area.y * fHeightInverse};
}

// A teleport: the visible area's center lies outside the area a retained texture was last written for. Only a teleport
// forces an early refresh; a view edge that pans past the retained area samples outside it until the next scheduled one.
inline bool IsVisibleCenterOutsideArea(const XMFLOAT4& rf4VisibleArea, const XMFLOAT4& rf4RetainedArea)
{
	float fCenterX = 0.5f * (rf4VisibleArea.x + rf4VisibleArea.z);
	float fCenterY = 0.5f * (rf4VisibleArea.y + rf4VisibleArea.w);
	return fCenterX < rf4RetainedArea.x || fCenterX > rf4RetainedArea.z || fCenterY > rf4RetainedArea.y || fCenterY < rf4RetainedArea.w;
}

struct TemporalAreaLatch
{
	bool bInitialized = false;
	XMFLOAT4 f4CurrentArea {};
	XMFLOAT4 f4PreviousArea {};
	float fBlend = 1.0f;

	float Update(const XMFLOAT4& rf4CurrentArea, bool& rbReset, float fRequestedBlend)
	{
		if (rbReset)
		{
			rbReset = false;
			bInitialized = false;
		}

		float fResolvedBlend = fRequestedBlend;
		if (!bInitialized)
		{
			f4CurrentArea = rf4CurrentArea;
			f4PreviousArea = rf4CurrentArea;
			bInitialized = true;
			fResolvedBlend = 1.0f;
		}
		else
		{
			f4PreviousArea = f4CurrentArea;
			f4CurrentArea = rf4CurrentArea;
		}

		fBlend = fResolvedBlend;
		return fBlend;
	}
};

// What the last published frame actually sent, for the read-only presentation_continuity_probe agent command; nothing
// in rendering reads it back. Every field is written on the client main loop thread inside RenderFrameGlobal, each by
// its own owner: ShadowUniforms.cpp writes shadow and f4ObjectShadowArea, LightingUniforms.cpp writes lighting,
// SmokeUniforms.cpp writes smoke, WaterFoamUniforms.cpp writes waterFoam, and WaterUniforms.cpp writes the camera
// basis, the water origins, pfNoiseFrequencies, pfNormalScales, pf2NormalPhases, beach, the water lattices, and —
// because it is populated last — iPublishedFrames, so the counter advances only for a frame whose whole snapshot is
// complete.
struct RetainedAreaReport
{
	XMFLOAT4 f4CurrentArea {};
	XMFLOAT4 f4PreviousArea {};
};

// The varying part of a published shaders::PatchLatticeLayout; its seed follows from the read and iExponent, and the
// shared inverse basis is constant.
struct LatticeReport
{
	int32_t iExponent = 0;
	uint32_t puiAnchor[2] {};
	XMFLOAT2 f2Remainder {};
};

struct BeachContinuityReport
{
	double pfWavePhases[4] {}; // One per beach component, in WaterLayout::f4WaterBeachWavePhases order
	double fSetPhase = 0.0;
	double fHighWaterSeconds = 0.0;
	double fLastDeltaSeconds = 0.0;
	bool bRewound = false;
	double pfWaveRates[4] {};
	double fSetRate = 0.0;
	int32_t piNoiseOriginBase[2] {};
	XMFLOAT2 f2NoiseOriginFraction {};
	XMFLOAT2 f2ReducedNoiseOrigin {};
	float fNoiseFrequency = 0.0f;
	int32_t iNoiseWrapPeriod = shaders::kiWaterBeachNoiseWrapPeriod;
};

struct PresentationContinuitySnapshot
{
	int64_t iPublishedFrames = 0;
	GridCoord cameraBasisCoordinate {};
	XMFLOAT2 f2WaterOrigin {};
	XMFLOAT2 pf2ReducedNoiseOrigins[std::extent_v<decltype(shaders::WaterLayout::pWaterColorNoisePatchLattices)>] {}; // Color noise octaves One, Two
	float pfNoiseFrequencies[std::extent_v<decltype(shaders::WaterLayout::pWaterColorNoisePatchLattices)>] {};
	float pfNormalScales[std::extent_v<decltype(shaders::WaterLayout::pfWaterNormalScales)>] {}; // In WaterLayout order
	XMFLOAT2 pf2NormalPhases[std::extent_v<decltype(shaders::WaterLayout::pf2WaterNormalPhases)>] {};
	RetainedAreaReport shadow {};
	XMFLOAT4 f4ObjectShadowArea {};
	RetainedAreaReport lighting {};
	RetainedAreaReport smoke {};
	RetainedAreaReport waterFoam {};
	LatticeReport pWaterNormalLattices[std::extent_v<decltype(shaders::WaterLayout::pWaterNormalPatchLattices)>] {}; // In WaterLayout order
	LatticeReport pWaterColorNoiseLattices[std::extent_v<decltype(shaders::WaterLayout::pWaterColorNoisePatchLattices)>] {};
	LatticeReport waterFoamTextureLattice {}; // The two foam lattices refresh only while retained foam is active; hold otherwise
	LatticeReport waterFoamBreakupLattice {};
	BeachContinuityReport beach {};
};

inline PresentationContinuitySnapshot gPresentationContinuity {};

// Writes rLattice for a texture read repeating fFrequency times per meter, giving patches about one repeat across:
// 2^k lattice steps per axial cell step, k the nearest whole exponent to log2(|basis q| * fFrequency) within the
// supported range, or 0 for zero frequency, anchored at the camera cell. Returns what it wrote, without the seed.
LatticeReport PopulatePatchLattice(shaders::PatchLatticeLayout& rLattice, double fFrequency, uint32_t uiSeed);

float ComputeNightEnvelope(float fSunAngle, float fRiseStart, float fRiseEnd, float fSetStart, float fSetEnd);
float MoonAmount(float fSunAngle);
float NoonPercent(float fSunAngle);

void RenderFrameGlobal(int64_t iCommandBuffer, std::chrono::duration<double> currentTime);
void RenderFrameMain(int64_t iCommandBuffer, std::span<const game::FrameInterpolate> renderInterpolates, const std::vector<GridCoord>& rActiveCoordinates, GridCoord cameraCoordinate, std::chrono::duration<double> currentTime);

inline bool gbShadowTemporalReset = false; // Set by CreateShadowTextures; re-arms the PopulateShadowArea first-frame guard so a recreate doesn't blend stale history for one frame

// Forces the next object-shadow refresh whenever the blurred texture is undefined or stale.
inline bool gbObjectShadowsReset = true;
// Whether the object-shadow raster and blur run this frame. Global decides it; Main's
// WriteModelPipelineIndirectBuffers reads it to zero the ModelShadow draws on a skipped frame.
inline bool gbObjectShadowsRefreshFrame = false;

// Set by RenderTargetTextures::ClearLightingTextures on creation and disable; re-arms the PopulateLightingParameters
// first-frame guard so lighting does not blend stale history for one frame.
inline bool gbLightingTemporalReset = false;
// Enables indirect draws and dispatches for lighting refresh. PopulateLightingParameters writes it once per frame in
// Global; lighting deposit collections and RenderLightingSpreadIndirect read it in Main.
inline bool gbLightingRefreshFrame = false;
// Smallest side of an area or point light's deposit. PopulateLightingParameters writes it once per frame in Global; those
// light collections read it in Main.
inline float gfMinimumLightingDepositMeters = 0.0f;
void RenderLightingGlobal(int64_t iCommandBuffer);
void RenderLightingMain(int64_t iCommandBuffer);
void RenderWaterMain(int64_t iCommandBuffer, std::chrono::duration<double> currentTime);
void ClearWaterMain(int64_t iCommandBuffer);
void RenderLightingSpreadIndirect(int64_t iCommandBuffer);

inline bool gbWaterFoamReset = true; // Re-armed when the retained foam textures are created.
inline bool gbWaterFftSpectrumDirty = true; // Re-armed when the FFT textures are created so H0 regenerates before first active use.
// Set only by the pin_graphics agent command; holds for the rest of the launch. PopulateWaterReducedUv (water scroll
// and foam strength), RenderInterpolation::UpdateRenderInterpolation (interpolation fraction and sun), and
// GameBase::Render (elapsed time) substitute their fixed values every frame while it is set.
inline bool gbGraphicsPinned = false;
inline constexpr double kfWaveTwoPi = 2.0 * 3.14159265358979323846;
// Pausing, negative clock correction, or pinning graphics can drop mTickRemainderNanoseconds
// (up to kiMaximumAccumulatorTicks) without rewinding the simulation clock.
inline constexpr std::chrono::duration<double> kWaterFoamRewindThreshold(static_cast<double>(game::kiMaximumAccumulatorTicks + 1) * static_cast<double>(kfDeltaTime));

struct HighWaterClockStep
{
	double fDeltaSeconds = 0.0;
	bool bRewound = false;
};

// Monotonic high-water-mark delta helper shared by normal scrolling + beach phases and FFT medium waves.
// Bounded sub-tick backsteps (<= kWaterFoamRewindThreshold) hold without snaps or recovery double-counting;
// true rewinds (> kWaterFoamRewindThreshold) rebase the high-water mark with zero delta on the rewind frame.
inline HighWaterClockStep AdvanceHighWaterClock(bool& rbInitialized, std::chrono::duration<double>& rHighWaterElapsedTime, std::chrono::duration<double> elapsedTime)
{
	if (!rbInitialized)
	{
		rbInitialized = true;
		rHighWaterElapsedTime = elapsedTime;
		return {.fDeltaSeconds = elapsedTime.count(), .bRewound = false};
	}

	if ((rHighWaterElapsedTime - elapsedTime) > kWaterFoamRewindThreshold)
	{
		rHighWaterElapsedTime = elapsedTime;
		return {.fDeltaSeconds = 0.0, .bRewound = true};
	}

	if (elapsedTime > rHighWaterElapsedTime)
	{
		double fDeltaSeconds = (elapsedTime - rHighWaterElapsedTime).count();
		rHighWaterElapsedTime = elapsedTime;
		return {.fDeltaSeconds = fDeltaSeconds, .bRewound = false};
	}

	return {.fDeltaSeconds = 0.0, .bRewound = false};
}

// Recorded foam and FFT commands and published uniforms must follow these predicates.
bool WaterFoamActive();
int64_t WaterFftActiveCascadeCount();
float WaterMediumAmplitudeFade(float fCameraFraming);
void AdvanceWaterFftTime(std::chrono::duration<double> elapsedTime);
void AdvanceWaterBeachTime(std::chrono::duration<double> elapsedTime);
void WriteZeroWaterFftDispatches(int64_t iCommandBuffer);
void PopulateWaterFft(int64_t iCommandBuffer, shaders::MainLayout& rMainLayout, double fWaveCameraX, double fWaveCameraY, float fMediumAmplitudeScale, float fQuadSize);

// GameBase publishes gameplay pause before Global so render publishers share one client-only decision.
inline bool gbGameplayPaused = false;

inline bool gbSmokeClear = true;

void RenderSmokeGlobal(int64_t iCommandBuffer);

inline int64_t giWindTextureIndex = 0; // 0 = write TextureOne, 1 = write TextureTwo
inline int64_t giWaterFoamTextureIndex = 0; // 0 = write TextureOne, 1 = write TextureTwo

void RenderWindGlobal(int64_t iCommandBuffer);

void XM_CALLCONV PopulateShadowParameters(int64_t iCommandBuffer, shaders::GlobalLayout& rGlobalLayout, float fSunAngle, float fDayPercent, float fNoonPercent, FXMVECTOR vecSunMoonNormal, FXMVECTOR vecAmbientColor);
void PopulateWaterParameters(int64_t iCommandBuffer, shaders::GlobalLayout& rGlobalLayout, float fSunAngle, float fDayPercent, std::chrono::duration<double> elapsedTime);

} // namespace engine

#endif // defined(BT_CLIENT)
