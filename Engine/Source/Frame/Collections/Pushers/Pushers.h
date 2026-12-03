#pragma once

#include "Frame/Collections/Collection.h"
#include "Frame/GridCoord.h"

namespace game
{

struct Frame;

} // namespace game

namespace engine
{

struct CellStaticData;

inline constexpr int64_t kiMaxPushersPerZone = 512;
inline constexpr float kfPusherCoincidentCorrection = 0.001f;
inline constexpr float kfPusherAboveBaseHeightScale = 0.1f;
inline constexpr float kfPusherAboveBaseHeightRampMeters = 5.0f;

enum class PusherFlags : uint8_t
{
	kTypeNone     = 0x00,
	kTypeDefault  = 0x01,
	kTypeMines    = 0x02,
	kTypeObstacle = 0x04,
};
using PusherFlags_t = common::Flags<PusherFlags>;

// Limits the added push; an existing velocity above fMaxPushVelocity is not reduced.
// fImpulseScale scales the capped impulse so velocity headroom caps cannot hide the reduction.
[[nodiscard]] inline XMVECTOR XM_CALLCONV ApplyClampedPush(FXMVECTOR vecVelocity, FXMVECTOR vecPushDirection, float fPushStrength, float fMaxPushVelocity, float fImpulseScale = 1.0f)
{
	float fCurrentPushVelocity = XMVectorGetX(XMVector3Dot(vecVelocity, vecPushDirection));
	float fAllowedPush = std::max(fMaxPushVelocity - fCurrentPushVelocity, 0.0f);
	return XMVectorMultiplyAdd(XMVectorReplicate(std::min(fPushStrength, fAllowedPush) * fImpulseScale), vecPushDirection, vecVelocity);
}

[[nodiscard]] inline float PusherHeightAttenuation(float fHeight, float fBaseHeight, float fAboveBaseHeightScale = kfPusherAboveBaseHeightScale, float fRampMeters = kfPusherAboveBaseHeightRampMeters)
{
	ASSERT(fRampMeters > 0.0f);
	float fRampFraction = std::clamp((fHeight - fBaseHeight) / fRampMeters, 0.0f, 1.0f);
	return std::lerp(1.0f, fAboveBaseHeightScale, fRampFraction);
}

struct PushersInterpolate : public Collection<PushersInterpolate, CollectionFlags::kIdToIndex>
{
	// Bump on any SOA layout or push behavior change — feeds the Frame::kiVersion save/replay gate
	static constexpr int64_t kiVersion = 11;

	static void AllocateAndCopy(PushersInterpolate& rCurrent, const PushersInterpolate& rPrevious);

	static void Update(game::FrameInterpolate& __restrict rFrameInterpolate, const game::Frame& __restrict rPreviousFrame);

	struct SyncData
	{
		XMVECTOR vecPosition {};
		float fRadius = 0.0f;
		float fIntensity = 0.0f;
		uint8_t uiPower = 0;
		PusherFlags_t flags;
	};

	// Sync pusher state from owner collection
	static void XM_CALLCONV Sync(game::FrameInterpolate& rFrameInterpolate, id_t id, const SyncData& rData);

	// Zone system - builds spatial acceleration structure each frame over the cell's bounding rectangle
	static void SetupZones(const game::Frame& __restrict rFrame);

	// Query spherical falloff with horizontal force once per eligible peer in the query's XY zone (passing flag masks
	// and 3D radius check). Eligible peers near-coincident in XY add X separation to rfPositionCorrectionX, which the
	// caller initializes, instead of force.
	static XMVECTOR XM_CALLCONV ApplyPush(const game::FrameInterpolate& rFrameInterpolate, id_t selfPusher, float& rfPositionCorrectionX, PusherFlags_t includeFlags = PusherFlags::kTypeDefault, PusherFlags_t excludeFlags = PusherFlags::kTypeMines);

	XMVECTOR* __restrict pVecPositions = nullptr;
	float* __restrict pfRadii = nullptr;
	float* __restrict pfIntensities = nullptr;
	uint8_t* __restrict puiPowers = nullptr;
	PusherFlags_t* __restrict pFlags = nullptr;

	auto Members(this auto&& rSelf)
	{
		return std::tie(rSelf.pVecPositions, rSelf.pfRadii, rSelf.pfIntensities, rSelf.puiPowers, rSelf.pFlags);
	}

	bool LogDifferences(const PushersInterpolate& rOther) const;
};
using pusher_t = PushersInterpolate::id_t;

struct PushersPostRender : public Collection<PushersPostRender>
{
	// Bump on any SOA layout change — feeds the Frame::kiVersion save/replay gate
	static constexpr int64_t kiVersion = 2;

	static void Update(game::Frame& __restrict rFrame, const game::Frame& __restrict rPreviousFrame, const CellStaticData& rStaticData);

	static void Add(game::Frame& __restrict rFrame, pusher_t& rId);

	pusher_t* __restrict pIds = nullptr;
	LifecycleFlags_t* __restrict pLifecycleFlags = nullptr;
	auto Members(this auto&& rSelf)
	{
		return std::tie(rSelf.pIds, rSelf.pLifecycleFlags);
	}

	bool LogDifferences(const PushersPostRender& rOther) const;
};

extern template struct Collection<PushersInterpolate, CollectionFlags::kIdToIndex>;
extern template struct Collection<PushersPostRender>;

} // namespace engine
