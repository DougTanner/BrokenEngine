#pragma once

#if defined(BT_CLIENT)

#include "Frame/FrameUtils.h"

namespace engine
{

struct FrameInterpolateBase;

// The presentation basis for a cell whose positions are shown against cameraCoordinate's cell. The offset is the
// center offset of the two cells' axial delta, so it is deterministic for a given pair of cells, and it is the only
// value a grid coordinate contributes to presentation. Collection render bodies read the one stamped on their
// interpolate copy; every other conversion point builds its own here. Nothing publishes one render-wide for a
// renderer to find.
inline RenderBasis MakeRenderBasis(GridCoord coordinate, GridCoord cameraCoordinate)
{
	RenderBasis basis {.coordinate = coordinate};
	XMStoreFloat2(&basis.f2Offset, CellCenterOffset(cameraCoordinate, coordinate));
	return basis;
}

// Camera (display-rate, client-only, continuous)
struct CameraInput
{
	XMFLOAT2 f2Move {};
	int64_t iScrollDelta = 0;
};

// Initial menu pose the derived camera hands to the generic base at construction.
struct CameraSetup
{
	XMVECTOR vecInitialPosition {};
};

class CameraBase;

// Closed target value produced by the derived camera's PullTarget and resolved by the generic update.
class CameraTarget
{
public:

	static CameraTarget Direct(FXMVECTOR vecPosition);
	// bTargetChanged is set on the host's first Tracked target after the host changes or drops the target it tracked;
	// the camera then jumps however close the target is.
	static CameraTarget Tracked(FXMVECTOR vecRawPosition, FXMVECTOR vecVisualOffset, bool bTargetChanged);
	static CameraTarget Extrapolate();

private:

	enum class Kind : uint8_t
	{
		kDirect,
		kTracked,
		kExtrapolate,
	};

	CameraTarget(Kind eKind, XMVECTOR vecPosition, XMVECTOR vecVisualOffset, bool bTargetChanged);

	Kind meKind {};
	XMVECTOR mVecPosition {};
	XMVECTOR mVecVisualOffset {};
	bool mbTargetChanged = false;

	friend class CameraBase;
};

class CameraBase : public common::Singleton<CameraBase>
{
public:

	static constexpr float kfDefaultSunAngle = 1.8f;
	// The zoom value is the framing: the eye distance from the look-at along the view axis that would show the current
	// view at this vertical field of view, in degrees. Every projection and field of view shows the same half-height
	// across the view-perpendicular plane through the look-at, framing * tan(kfFramingFieldOfView / 2); the eye is
	// derived from it.
	static constexpr float kfFramingFieldOfView = 25.0f;
	static constexpr float kfCameraFramingDefault = 300.0f;
	// Camera-height zoom-factor fade endpoint (2x default framing = fully zoomed out). Single-sources the water
	// (WaterUniforms) and lighting (LightingUniforms) LerpAtHeight calls -- both reference this constant.
	static constexpr float kfWaveFadeEndFraming = 2.0f * kfCameraFramingDefault;
	// Zoom-in floor.
	static constexpr float kfFramingMinimum = 80.0f;
	// Pivot of the visible-area LOD buckets, independent of the zoom-in floor: each LOD doubles the water quad size,
	// and PopulateGerstnerBand fades out waves shorter than a few quads, so the first boundary (4x this) must not fall
	// below the default Water Low and Medium Amplitude Fade End or those bands vanish at the switch instead of following the fade.
	static constexpr float kfLevelOfDetailFraming = 300.0f;
	// Zoom-out ceiling. NOT a texel reference: the shadow/lighting texel grids hold a constant on-screen pixel size at
	// any framing (the texels coarsen with zoom instead of cropping coverage), so this is purely the gameplay limit on
	// how far the camera can pull back.
	static constexpr float kfFramingMaximum = 800.0f;
	// Initial zoom-target on construction: a few wheel-clicks above the default for a comfortable opening frame with
	// zoom range either way. WHEEL_DELTA (120) * kfFramingPerWheelTick (0.1) = 12 units per click.
	static constexpr float kfCameraFramingInitial = kfCameraFramingDefault + 48.0f;

	XMMATRIX mMatView {};
	XMMATRIX mMatProjection {};

	XMFLOAT2 mf2VisibleAreaQuadSize {};
	XMFLOAT4 mf4RenderVisibleArea {};
	XMFLOAT4 mf4LargeVisibleArea {};
	// The cell loaded area: the world framing's ground footprint (minX, maxY, maxX, minY), evaluated relative to
	// mOptionalSubscriptionCenter at its height when present, or empty otherwise.
	XMFLOAT4 mf4CellLoadedArea {std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::max()};
	XMFLOAT4 mf4PreviousCellLoadedArea {};
	bool mbPreviousCellLoadedAreaValid = false;
	std::optional<XMVECTOR> mOptionalSubscriptionCenter;

	enum class ObserverState : uint8_t
	{
		kFollowing,
		kObserving,
		kAwaitingReturn,
	};

	ObserverState meObserverState = ObserverState::kFollowing;
	XMVECTOR mVecObserverVelocity {};

	XMVECTOR mVecPosition {};
	XMVECTOR mVecEyePosition {};
	// The untilted eye at kfFramingFieldOfView, framing straight above the look-at whatever the tilt; the water eye
	// vector, reflected ray, and reflection Fresnel read it so they do not change with field of view, projection mode,
	// or tilt.
	XMVECTOR mVecWaterEyePosition {};
	XMVECTOR mVecToEyeNormal {};

	// gOrthographicProjection latched by CalculateMatricesAndVisibleArea; per-frame readers use this, never the wrapper.
	// Under orthographic projection the eye is a virtual eye at the default field of view and eye lines follow
	// mVecToEyeNormal.
	bool mbOrthographicProjection = false;

	// The cell every cached camera position, and every basis built for this render, is local to. Update follows the
	// rendered camera coord: on a step of any distance it shifts the cached positions so the flight stays continuous.
	GridCoord mBasisCoordinate {};

	float mfShake = 0.0f;
	int64_t miFrame = 0;

	XMVECTOR mVecVisualErrorOffset {};
	static constexpr float kfVisualErrorDecayRate = 15.0f;
	static constexpr float kfVisualErrorMaxDistance = 5.0f;
	static constexpr float kfVisualErrorMinDistance = 0.001f;

	// Visible-area LOD (read by renderer to pick which mesh-LOD region to draw). Equation:
	// floor(log4(framing / kfLevelOfDetailFraming)) clamped to BufferManager::kiVisibleAreaLodCount-1.
	// Higher LOD = fewer mesh quads (each dim halved per LOD; total quads /4 per LOD).
	int64_t miVisibleAreaLevelOfDetail = 0;

	CameraInput mCameraInput {};

	float mfTime = 0.0f;

	// The world framing: wheel-driven and saved, it sets audio and the cell loaded area. The view reads
	// RenderFraming().
	float mfCameraFraming = kfCameraFramingInitial;
	float mfCameraFramingTarget = kfCameraFramingInitial;
	XMVECTOR mVecLastKnownTargetPosition {};
	XMVECTOR mVecLastKnownTargetVelocity {};
	float mfLastKnownTargetTime = 0.0f;

	XMVECTOR mVecJumpOffset {};
	float mfJumpEndTime = 0.0f;

	float mfFramingStart = 0.0f;
	float mfFramingStartVelocity = 0.0f;
	float mfFramingStartTime = 0.0f;
	float mfFramingVelocity = 0.0f;
	bool mbZooming = false;

	// While the override is active, the view, the projection, mf4LargeVisibleArea, mf4RenderVisibleArea, and the render
	// zoom readers use mfOverrideFraming. While it is releasing, it eases to the live world framing and ends there.
	bool mbFramingOverride = false;
	bool mbFramingOverrideReleasing = false;
	float mfOverrideFraming = 0.0f;
	float mfOverrideStart = 0.0f;
	float mfOverrideStartTime = 0.0f;
	float mfOverrideBlendDuration = 0.0f;
	float mfOverrideTarget = 0.0f;

	// Framing reference that sizes the shadow texel grid. Expands immediately with outward zoom and contracts
	// at the shadow rate inward. 0 = uninitialized (snap directly to live framing times mfTexelCoverageRatio on first
	// frame).
	float mfShadowTexelFraming = 0.0f;

	// Framing reference that sizes the lighting texel grid. Expands immediately with outward zoom and contracts
	// at the independent lighting rate inward. 0 = uninitialized (snap directly to live framing times
	// mfTexelCoverageRatio on first frame).
	float mfLightingTexelFraming = 0.0f;

	// The raw footprint's larger width or height ratio to the reference-angle framing dimensions, scaling the framing
	// both texel references track.
	float mfTexelCoverageRatio = 1.0f;
	// North shift of the tilted footprint's center from the look-at, added to the position the shadow and lighting
	// areas center on; exactly 0 at tilt 0.
	float mfTexelCenterOffsetNorth = 0.0f;

	explicit CameraBase(const CameraSetup& rCameraSetup);

	void SetObserverMode(bool bEnabled);
	void StepObserverPan(float fDeltaTime, std::span<const GridCoord> allowedCoordinates);
	void Update(const FrameInterpolateBase& rFrameInterpolate, float fDeltaTime, float fSunDeltaTime, bool bMainMenuFrame, const CameraTarget& rPulledTarget, std::optional<XMVECTOR> optionalSubscriptionCenter = std::nullopt);

	void ResetForSession();
	void DiscardTrackingCaches();
	void ClearCellLoadedArea();
	void RestoreFraming(float fFraming);
	// A call during the other's unfinished ease retraces it backward, keeping the framing and speed with the direction
	// reversed; otherwise the ease starts at rest from the current rendered framing.
	// Eases the rendered framing to fTarget over fBlendDuration seconds of camera time.
	void SetFramingOverride(float fTarget, float fBlendDuration);
	// Eases the rendered framing back to the world framing over fBlendDuration seconds of camera time, then ends the
	// override.
	void ReleaseFramingOverride(float fBlendDuration);

	float RenderFraming() const
	{
		return mbFramingOverride ? mfOverrideFraming : mfCameraFraming;
	}

	// Adds the error to the offset, or zeroes the offset when the sum is longer than kfVisualErrorMaxDistance. Returns
	// the sum's length either way.
	float XM_CALLCONV AddVisualErrorOffset(FXMVECTOR vecError);

	float mfSunAngle = 1.4f;
	// World-space model sun rotation, identity unless the host writes it.
	glm::quat mModelSunRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

	XMVECTOR XM_CALLCONV WorldToScreen(FXMVECTOR vecWorldPosition) const;

	inline bool XM_CALLCONV InVisibleArea(XMFLOAT4 f4VisibleArea, XMFLOAT4 f4Position, float fAdjustLeft = 0.0f, float fAdjustRight = 0.0f, float fAdjustTop = 0.0f, float fAdjustBottom = 0.0f)
	{
		return !(f4Position.x < f4VisibleArea.x - fAdjustLeft || f4Position.x > f4VisibleArea.z + fAdjustRight || f4Position.y > f4VisibleArea.y + fAdjustTop || f4Position.y < f4VisibleArea.w - fAdjustBottom);
	}

	inline bool XM_CALLCONV InVisibleArea(XMFLOAT4 f4VisibleArea, FXMVECTOR vecPosition, float fAdjustLeft = 0.0f, float fAdjustRight = 0.0f, float fAdjustTop = 0.0f, float fAdjustBottom = 0.0f)
	{
		XMFLOAT4A f4Position {};
		XMStoreFloat4A(&f4Position, vecPosition);
		return InVisibleArea(f4VisibleArea, f4Position, fAdjustLeft, fAdjustRight, fAdjustTop, fAdjustBottom);
	}

	// Whether a position local to coordinate's cell lies inside the render visible area scaled by
	// kfSpawnVisibleAreaScale; explosion spawns and AddControlled calls outside it spawn nothing.
	bool XM_CALLCONV InSpawnVisibleArea(GridCoord coordinate, FXMVECTOR vecLocalPosition);

protected:

	void CalculateMatricesAndVisibleArea();

private:

	void ShiftToRenderedCell(GridCoord cameraCoordinate);
	XMVECTOR ResolveTarget(const CameraTarget& rCameraTarget);
	void UpdatePosition(FXMVECTOR vecTargetPosition, bool bStartJump);
	void UpdateFraming();
	void UpdateFramingOverride();
	void RestartOverrideEase(bool bReversing, float fPreviousEnd, float fBlendDuration);

	XMFLOAT2 mf2LatchedQuadSize {};
	// Zero is below every real framing bucket, forcing the first update while keeping adjacent-bucket hysteresis arithmetic in range.
	int64_t miVisibleAreaZoomBucket = 0;
	uint32_t muiVisibleAreaLatchKey = 0;
};

inline CameraBase* gpCamera = nullptr;

} // namespace engine

#endif // BT_CLIENT
