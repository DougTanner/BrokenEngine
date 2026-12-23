#include "Frame.h"

#include "Frame/NavQuery.h"

#include "Frame/Collections/Ships/ShipBehaviours.h"
#include "Frame/Collections/Ships/ShipHitboxes.h"
#include "Frame/Collections/Ships/ShipQueries.h"
#include "Frame/Collections/Ships/ShipStatusChanges.h"
#include "Frame/FrameCollections.h"
#include "Frame/TerrainUtils.h"
#include "Profile/ProfileRows.h"

namespace game
{

static float AdmitSpawnTimer(float fSpawnTimer)
{
	if (!std::isfinite(fSpawnTimer) || fSpawnTimer >= kfShipSpawnInterval)
	{
		throw std::ios_base::failure("FrameInterpolate fSpawnTimer");
	}
	return fSpawnTimer;
}

// Requires uiNextUuid already read.
static void AdmitMirrorFleetUuids(const FramePostRender& rPostRender)
{
	if (rPostRender.uiMirrorFleet0FirstUuid > rPostRender.uiMirrorFleet0EndUuid || rPostRender.uiMirrorFleet0EndUuid > rPostRender.uiNextUuid || rPostRender.uiMirrorFleet1FirstUuid > rPostRender.uiMirrorFleet1EndUuid || rPostRender.uiMirrorFleet1EndUuid > rPostRender.uiNextUuid)
	{
		throw std::ios_base::failure("FramePostRender mirror fleet uuids");
	}
}

// Living ships stay inside their cell while dying ships may drift out before removal. Omnis and Battleships stay at
// their controller's effective flight height, while Fighters may rise above it over terrain. A living ship keeps the
// destroyed time its type's Spawn sets; any other value can draw it shrunk or not at all.
static void ValidateShipKinematics(const Frame& rFrame)
{
	ForEachShipType(rFrame, [](ShipType eType, const auto& rShipInterpolate, const auto& rShipPostRender)
	{
		for (int64_t i = 0; i < rShipInterpolate.iCount; ++i)
		{
			XMVECTOR vecPosition = rShipInterpolate.pVecPositions[i];
			bool bDying = rShipPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kDying;
			if (!bDying && !engine::IsInsideCell(vecPosition))
			{
				throw std::ios_base::failure("Frame ship position");
			}
			float fHeight = XMVectorGetZ(vecPosition);
			float fEffectiveHeight = EffectiveShipFlightHeight(eType, rShipPostRender.pController[i]);
			if (eType == ShipType::kFighter)
			{
				if (fHeight < fEffectiveHeight)
				{
					throw std::ios_base::failure("Frame ship height");
				}
			}
			else if (fHeight != fEffectiveHeight)
			{
				throw std::ios_base::failure("Frame ship height");
			}
			std::chrono::duration<float> livingDestroyedTime = eType == ShipType::kOmni ? std::chrono::duration<float>::zero() : std::chrono::duration<float>(-1.0f);
			if (!bDying && rShipInterpolate.pDestroyedTimes[i] != livingDestroyedTime)
			{
				throw std::ios_base::failure("Frame ship destroyed time");
			}
		}
	});
}

// Requires the Pushers id map already rebuilt from the read ids; that rebuild rejects id 0, so the map lookup also
// rejects a living ship's zero handle. Released pushers must be compacted before the frame is persisted.
static void ValidatePushers(const Frame& rFrame)
{
	const FrameInterpolate& rInterpolate = rFrame.interpolate;
	const engine::PushersInterpolate& rPushers = rInterpolate.pushers;
	int64_t iOwnerCount = 0;
	ForEachShipType(rFrame, [&]([[maybe_unused]] ShipType eType, const auto& rShipInterpolate, const auto& rShipPostRender)
	{
		for (int64_t i = 0; i < rShipInterpolate.iCount; ++i)
		{
			if (!(rShipPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kDying))
			{
				++iOwnerCount;
			}
		}
	});
	if (rPushers.iCount != iOwnerCount)
	{
		throw std::ios_base::failure("Frame pusher owners");
	}
	const engine::PushersPostRender& rPushersPostRender = rFrame.postRender.pushers;
	for (int64_t i = 0; i < rPushersPostRender.iCount; ++i)
	{
		if (std::to_underlying(rPushersPostRender.pLifecycleFlags[i].meFlags) != 0)
		{
			throw std::ios_base::failure("Frame pusher owners");
		}
		XMVECTOR vecPosition = rPushers.pVecPositions[i];
		if (!std::isfinite(XMVectorGetX(vecPosition)) || !std::isfinite(XMVectorGetY(vecPosition)))
		{
			throw std::ios_base::failure("Frame pusher position");
		}
		if (!std::isfinite(rPushers.pfRadii[i]))
		{
			throw std::ios_base::failure("Frame pusher radius");
		}
	}

	auto seenAllocation = common::gpThreadLocal->mWorkbuffer.PushBuffer<bool*>(rPushers.iCount * static_cast<int64_t>(sizeof(bool)));
	bool* pbSeen = seenAllocation.mpData;
	std::fill_n(pbSeen, rPushers.iCount, false);
	ForEachShipType(rFrame, [&]([[maybe_unused]] ShipType eType, const auto& rShipInterpolate, const auto& rShipPostRender)
	{
		for (int64_t i = 0; i < rShipInterpolate.iCount; ++i)
		{
			engine::pusher_t pusher = rShipInterpolate.pPushers[i];
			if (rShipPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kDying)
			{
				if (pusher.uuid.iValue != 0)
				{
					throw std::ios_base::failure("Frame pusher owners");
				}
				continue;
			}
			auto it = rPushers.idToIndexMap.find(pusher);
			if (it == rPushers.idToIndexMap.end() || pbSeen[it->second])
			{
				throw std::ios_base::failure("Frame pusher owners");
			}
			pbSeen[it->second] = true;
		}
	});
}

// Dying missiles stay frozen at their entity or terrain contact position inside the padded elevation grid; flying
// missile height returns by position stepping while propulsion remains horizontal. Missile velocity and acceleration
// stay bounded so squared-speed and velocity integration math remain finite. A dying missile never rests at a zero
// destroyed time, because the Destroy phase removes it in the tick its countdown reaches zero; a time that is NaN,
// positive infinity, or too large for one tick to change would keep it in its cell for good.
static void ValidateProjectileKinematics(const Frame& rFrame)
{
	const BlastersInterpolate& rBlastersInterpolate = *rFrame.interpolate.pBlasters;
	const BlastersPostRender& rBlastersPostRender = *rFrame.postRender.pBlasters;
	for (int64_t i = 0; i < rBlastersInterpolate.iCount; ++i)
	{
		XMVECTOR vecPosition = rBlastersInterpolate.pVecPositions[i];
		if (!common::IsValidVector<true>(vecPosition) || !engine::IsInsideCell(vecPosition))
		{
			throw std::ios_base::failure("Frame blaster position");
		}
		if (!common::IsValidVector<false>(rBlastersPostRender.pVecVelocities[i]))
		{
			throw std::ios_base::failure("Frame blaster velocity");
		}
	}

	const MissilesInterpolate& rMissilesInterpolate = *rFrame.interpolate.pMissiles;
	const MissilesPostRender& rMissilesPostRender = *rFrame.postRender.pMissiles;
	for (int64_t i = 0; i < rMissilesInterpolate.iCount; ++i)
	{
		XMVECTOR vecPosition = rMissilesInterpolate.pVecPositions[i];
		bool bDying = rMissilesPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kDying;
		if (!common::IsValidVector<true>(vecPosition))
		{
			throw std::ios_base::failure("Frame missile position");
		}
		if (bDying)
		{
			float fGridX = (XMVectorGetX(vecPosition) - engine::kfCellOriginX) / engine::kfGridPitchX;
			float fGridY = (XMVectorGetY(vecPosition) - engine::kfCellOriginY) / engine::kfGridPitchY;
			if (!engine::IsInsideElevationGrid(fGridX, fGridY))
			{
				throw std::ios_base::failure("Frame missile position");
			}
		}
		else if (!engine::IsInsideCell(vecPosition))
		{
			throw std::ios_base::failure("Frame missile position");
		}

		XMVECTOR vecVelocity = rMissilesPostRender.pVecVelocities[i];
		if (!common::IsValidVector<false>(vecVelocity) || !std::isfinite(4.0f * XMVectorGetX(XMVector3LengthSq(vecVelocity))))
		{
			throw std::ios_base::failure("Frame missile velocity");
		}
		if (!bDying && !(rMissilesPostRender.pFlags[i] & MissileFlags::kFalling) && XMVectorGetZ(vecVelocity) != 0.0f)
		{
			throw std::ios_base::failure("Frame flying missile vertical velocity");
		}
		float fAcceleration = rMissilesPostRender.pfAccelerations[i];
		if (!std::isfinite(4.0f * fAcceleration * fAcceleration))
		{
			throw std::ios_base::failure("Frame missile acceleration");
		}
		XMVECTOR vecDestination = rMissilesPostRender.pVecDestinations[i];
		if (!XMVector4Equal(vecDestination, XMVectorZero()) && !common::IsValidVector<true>(vecDestination))
		{
			throw std::ios_base::failure("Frame missile destination");
		}
		XMVECTOR vecTargetOffset = rMissilesPostRender.pVecTargetOffsets[i];
		if (!common::IsValidVector<false>(vecTargetOffset) || XMVectorGetZ(vecTargetOffset) != 0.0f || !std::isfinite(4.0f * XMVectorGetX(XMVector2LengthSq(vecTargetOffset))))
		{
			throw std::ios_base::failure("Frame missile target offset");
		}
		std::chrono::duration<float> destroyedTime = rMissilesInterpolate.pDestroyedTimes[i];
		bool bDestroyedTimeValid = bDying ? (destroyedTime.count() > 0.0f && destroyedTime.count() <= kMissileDestroyTime.count()) : destroyedTime == std::chrono::duration<float>(-1.0f);
		if (!bDestroyedTimeValid)
		{
			throw std::ios_base::failure("Frame missile destroyed time");
		}
	}
}

// The Destroy phase removes every kTransfer row in the tick that set it, so a stream holding one is corrupt; a
// read row would enter the next Transfer phase from inside its cell, which has no exit direction.
static void ValidateNoTransferRows(const Frame& rFrame)
{
	auto ValidateCollection = [](const auto& rPostRender)
	{
		for (int64_t i = 0; i < rPostRender.iCount; ++i)
		{
			if (rPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kTransfer)
			{
				throw std::ios_base::failure("Frame transfer flag");
			}
		}
	};
	std::apply([&](const auto&... rPostRender)
	{
		(ValidateCollection(rPostRender), ...);
	}, GameServerPostRenderCollections(rFrame.postRender));
}

// Bump this base on any change that shifts computed frame CRCs without bumping a collection's own kiVersion
// — notably the CRC mixing algorithm/constants in Common/Crc.h. This gate is the only thing distinguishing
// "data desynced" from "checksum algorithm changed"; skipping the bump makes straddling replays false-desync.
const int64_t Frame::kiVersion = 197i64 + engine::kiFrameBaseVersion + engine::SumVersions(GameServerInterpolateTypes {}) + engine::SumVersions(GameServerPostRenderTypes {});

FrameInterpolate::FrameInterpolate()
: pBlasters(std::make_unique<BlastersInterpolate>())
, pMissiles(std::make_unique<MissilesInterpolate>())
, pFighters(std::make_unique<FightersInterpolate>())
, pOmnis(std::make_unique<OmnisInterpolate>())
, pBattleships(std::make_unique<BattleshipsInterpolate>())
#if defined(BT_CLIENT)
, pWrecks(std::make_unique<WrecksInterpolate>())
#endif
{
}

FrameInterpolate::~FrameInterpolate() = default;
FrameInterpolate::FrameInterpolate(FrameInterpolate&&) noexcept = default;
FrameInterpolate& FrameInterpolate::operator=(FrameInterpolate&&) noexcept = default;

FramePostRender::FramePostRender()
: pBlasters(std::make_unique<BlastersPostRender>())
, pMissiles(std::make_unique<MissilesPostRender>())
, pFighters(std::make_unique<FightersPostRender>())
, pOmnis(std::make_unique<OmnisPostRender>())
, pBattleships(std::make_unique<BattleshipsPostRender>())
#if defined(BT_CLIENT)
, pWrecks(std::make_unique<WrecksPostRender>())
#endif
{
}

FramePostRender::~FramePostRender() = default;
FramePostRender::FramePostRender(FramePostRender&&) noexcept = default;
FramePostRender& FramePostRender::operator=(FramePostRender&&) noexcept = default;

Frame::Frame() = default;
Frame::~Frame() = default;
Frame::Frame(Frame&&) noexcept = default;
Frame& Frame::operator=(Frame&&) noexcept = default;

// Most of the phase functions, Crcs, LogDifferences, Write, Read, and ServerRead in this file only forward to the
// engine ForEach and collection helpers over the game's collection tuples and frame-wide values, which is
// game-agnostic: a future project may want that forwarding moved into shared engine code, depending on its
// requirements. The CRC fold order and the Write/Read byte order must stay identical if it moves.
void FrameInterpolate::Register()
{
	engine::ForEachRegister(GameInterpolateTypes {});
}

#if defined(BT_CLIENT)
void FrameInterpolate::GraphicsResources()
{
	engine::ForEachGraphicsResources(engine::InterpolateTypes {});
	engine::ForEachGraphicsResources(GameInterpolateTypes {});
}
#endif // BT_CLIENT

void FrameInterpolate::AllocateAndCopy(FrameInterpolate& __restrict rCurrent, const FrameInterpolate& __restrict rPrevious)
{
	engine::ScopedCpuProfile scopedCpuProfile(game::kCpuTimerInterpolateAllocateAndCopy);

	FrameInterpolateBase::AllocateAndCopy(rCurrent, rPrevious);

	engine::AllocateAndCopyCollections(GameInterpolateCollections(rCurrent), GameInterpolateCollections(rPrevious), std::make_integer_sequence<int64_t, static_cast<int64_t>(std::tuple_size_v<decltype(GameInterpolateCollections(rCurrent))>)> {});
}

void FrameInterpolate::Update(FrameInterpolate& __restrict rCurrent, const Frame& __restrict rPreviousFrame, float fDeltaTime, const engine::CellStaticData& rStaticData)
{
	engine::ScopedCpuProfile scopedCpuProfile(game::kCpuTimerInterpolateUpdate);

	const FrameInterpolate& rPrevious = rPreviousFrame.interpolate;

	FrameInterpolateBase::Update(rCurrent, rPreviousFrame, fDeltaTime);

	rCurrent.fSpawnTimer = rPrevious.fSpawnTimer + fDeltaTime;

	engine::ForEachInterpolateUpdate(GameInterpolateTypes {}, rCurrent, rPreviousFrame, rStaticData);
}

void FramePostRender::AllocateAndCopy(FramePostRender& __restrict rCurrent, const FramePostRender& __restrict rPrevious)
{
	engine::ScopedCpuProfile scopedCpuProfile(game::kCpuTimerPostRenderAllocateAndCopy);

	engine::FramePostRenderBase::AllocateAndCopy(rCurrent, rPrevious);

	engine::AllocateAndCopyCollections(GamePostRenderCollections(rCurrent), GamePostRenderCollections(rPrevious), std::make_integer_sequence<int64_t, static_cast<int64_t>(std::tuple_size_v<decltype(GamePostRenderCollections(rCurrent))>)> {});
}

void FramePostRender::Update(Frame& __restrict rFrame, const Frame& __restrict rPreviousFrame, const FrameInput& __restrict rFrameInput, const engine::CellStaticData& rStaticData)
{
	engine::ScopedCpuProfile scopedCpuProfile(game::kCpuTimerPostRenderUpdate);

	FramePostRenderBase::Update(rFrame, rPreviousFrame, rFrameInput, rStaticData);

	rFrame.postRender.randomAlignment = rPreviousFrame.postRender.randomAlignment;
	rFrame.postRender.fleetAlignment = rPreviousFrame.postRender.fleetAlignment;
	rFrame.postRender.uiMirrorFleet0FirstUuid = rPreviousFrame.postRender.uiMirrorFleet0FirstUuid;
	rFrame.postRender.uiMirrorFleet0EndUuid = rPreviousFrame.postRender.uiMirrorFleet0EndUuid;
	rFrame.postRender.uiMirrorFleet1FirstUuid = rPreviousFrame.postRender.uiMirrorFleet1FirstUuid;
	rFrame.postRender.uiMirrorFleet1EndUuid = rPreviousFrame.postRender.uiMirrorFleet1EndUuid;

	engine::ForEachPostRenderUpdate(GamePostRenderTypes {}, rFrame, rPreviousFrame, rStaticData);

	ApplyUpdateStatusChanges(rFrame, rFrameInput, rStaticData);
}

void FramePostRender::Transfer([[maybe_unused]] Frame& __restrict rFrame, [[maybe_unused]] const engine::CellStaticData& rStaticData)
{
	engine::ForEachPostRenderTransfer(GamePostRenderTypes {}, rFrame, rStaticData);
}

void FramePostRender::Destroy([[maybe_unused]] Frame& __restrict rFrame, [[maybe_unused]] const engine::CellStaticData& rStaticData)
{
	engine::ScopedCpuProfile scopedCpuProfile(game::kCpuTimerPostRenderDestroy);

	engine::ForEachPostRenderDestroy(GamePostRenderTypes {}, rFrame, rStaticData);

	engine::CompactCollections(rFrame, std::tuple_cat(rFrame.interpolate.Collections(), GameInterpolateCollections(rFrame.interpolate)), std::tuple_cat(rFrame.postRender.Collections(), GamePostRenderCollections(rFrame.postRender)));
}

// The uuid MakeUuid mints from counter value uiCounter, leaving uiNextUuid unchanged.
static int64_t CounterUuid(FramePostRender& rPostRender, uint64_t uiCounter)
{
	return rPostRender.MakeUuid(uiCounter);
}

// A wave is iShipCount ships of one type, spaced by that type's radius, anchored where the most of its ships fit and
// among those nearest kfPreferredFleetDistance from the reference fleet ship, which it faces.
static void SpawnRandomShipWave(Frame& __restrict rFrame, const engine::CellStaticData& rStaticData, ShipType eWaveType, int64_t iShipCount, FXMVECTOR vecFleetPosition)
{
	static constexpr int64_t kiGridDimension = 20;
	static constexpr float kfMinimumFleetDistance = 120.0f;
	static constexpr float kfPreferredFleetDistance = 300.0f;

	// Every id the cell minted earlier is lower, so a row at or above this one was placed by this wave.
	int64_t iWaveFirstUuid = CounterUuid(rFrame.postRender, rFrame.postRender.uiNextUuid);
	float fWaveHeight = kfBaseHeightMeters;
	// Random-spawn ships never escort.
	int64_t iWaveTier = ShipNavigationTier(eWaveType, false);
	const engine::NavData& rWaveNavData = NavigationTierData(rStaticData, iWaveTier);
	float fWaveRadius = ClearanceTierRadius(iWaveTier);
	float fChevronStagger = fWaveRadius * 2.0f;
	float fShipSideSpacing = fWaveRadius * 3.0f;

	// Reject positions outside the cell, inside the wave tier's navigation polygons, closer than kfMinimumFleetDistance
	// in XY to any living fleet ship, or closer in XY than the wave's side spacing plus the row's tier radius to any
	// living random-spawn ship placed before the wave.
	auto IsSpawnPositionValid = [&](FXMVECTOR vecPosition) -> bool
	{
		if (!engine::IsInsideCell(vecPosition))
		{
			return false;
		}
		if (engine::NavQueryPointBlocked(vecPosition, rWaveNavData))
		{
			return false;
		}
		bool bNearShip = false;
		ForEachShipType(rFrame, [&](ShipType eType, const auto& rShipInterpolate, const auto& rShipPostRender)
		{
			for (int64_t j = 0; j < rShipPostRender.iCount && !bNearShip; ++j)
			{
				if (rShipPostRender.pLifecycleFlags[j] & engine::LifecycleFlags::kDying)
				{
					continue;
				}
				XMVECTOR vecDelta = XMVectorSubtract(vecPosition, rShipInterpolate.pVecPositions[j]);
				float fDistanceSquared = XMVectorGetX(XMVector2LengthSq(vecDelta));
				if (rShipPostRender.pController[j] == ShipController::kFleet)
				{
					bNearShip = fDistanceSquared < kfMinimumFleetDistance * kfMinimumFleetDistance;
				}
				else if (rShipInterpolate.pRegistryIds[j].uuid.iValue < iWaveFirstUuid)
				{
					float fClearance = fShipSideSpacing + ClearanceTierRadius(ShipNavigationTier(eType, false));
					bNearShip = fDistanceSquared < fClearance * fClearance;
				}
			}
		});
		return !bNearShip;
	};

	// The grid spans the cell's bounding rectangle; IsSpawnPositionValid rejects the corners outside the hexagon.
	float fAreaMinimumX = -engine::kfCellHalfWidth;
	float fAreaMinimumY = -engine::kfCellHalfHeight;
	float fPitchX = (2.0f * engine::kfCellHalfWidth) / static_cast<float>(kiGridDimension);
	float fPitchY = (2.0f * engine::kfCellHalfHeight) / static_cast<float>(kiGridDimension);

	// Step 1: rasterize cell into a validity grid sampled at cell centers
	bool pbValidGrid[kiGridDimension * kiGridDimension] {};
	for (int64_t i = 0; i < kiGridDimension; ++i)
	{
		for (int64_t j = 0; j < kiGridDimension; ++j)
		{
			auto vecGridCell = XMVectorSet(fAreaMinimumX + (static_cast<float>(j) + 0.5f) * fPitchX, fAreaMinimumY + (static_cast<float>(i) + 0.5f) * fPitchY, fWaveHeight, 1.0f);
			pbValidGrid[i * kiGridDimension + j] = IsSpawnPositionValid(vecGridCell);
		}
	}

	// Step 2: chevron template — anchor at front, ships fan back-and-side in local frame (forward = +x)
	float fCenterOffset = static_cast<float>(iShipCount - 1) * 0.5f;
	XMFLOAT2 pf2LocalOffsets[kiMaximumFleetSize] {};
	for (int64_t i = 0; i < iShipCount; ++i)
	{
		float fOffset = static_cast<float>(i) - fCenterOffset;
		pf2LocalOffsets[i].x = -std::abs(fOffset) * fChevronStagger;
		pf2LocalOffsets[i].y = fOffset * fShipSideSpacing;
	}

	// Step 3: score every grid cell as a candidate anchor; keep the best-scoring one.
	int64_t iBestScore = 0;
	float fBestDistanceError = 0.0f;
	int64_t iBestAnchorIndex = -1;
	float fBestFacingCosine = 1.0f;
	float fBestFacingSine = 0.0f;
	for (int64_t i = 0; i < kiGridDimension; ++i)
	{
		for (int64_t j = 0; j < kiGridDimension; ++j)
		{
			float fAnchorX = fAreaMinimumX + (static_cast<float>(j) + 0.5f) * fPitchX;
			float fAnchorY = fAreaMinimumY + (static_cast<float>(i) + 0.5f) * fPitchY;

			// Facing direction: anchor -> reference fleet ship (XY only)
			float fToFleetX = XMVectorGetX(vecFleetPosition) - fAnchorX;
			float fToFleetY = XMVectorGetY(vecFleetPosition) - fAnchorY;
			float fDistance = std::sqrt(fToFleetX * fToFleetX + fToFleetY * fToFleetY);
			if (fDistance < kfMinimumFleetDistance)
			{
				continue;
			}
			float fFacingCosine = fToFleetX / fDistance;
			float fFacingSine = fToFleetY / fDistance;

			// Score: count chevron ships landing on valid grid cells
			int64_t iScore = 0;
			for (int64_t k = 0; k < iShipCount; ++k)
			{
				float fLocalForward = pf2LocalOffsets[k].x;
				float fLocalSide = pf2LocalOffsets[k].y;
				float fWorldX = fAnchorX + fFacingCosine * fLocalForward - fFacingSine * fLocalSide;
				float fWorldY = fAnchorY + fFacingSine * fLocalForward + fFacingCosine * fLocalSide;
				int64_t iShipGridX = static_cast<int64_t>(std::floor((fWorldX - fAreaMinimumX) / fPitchX));
				int64_t iShipGridY = static_cast<int64_t>(std::floor((fWorldY - fAreaMinimumY) / fPitchY));
				if (iShipGridX < 0 || iShipGridX >= kiGridDimension || iShipGridY < 0 || iShipGridY >= kiGridDimension)
				{
					continue;
				}
				if (pbValidGrid[iShipGridY * kiGridDimension + iShipGridX])
				{
					++iScore;
				}
			}
			if (iScore == 0)
			{
				continue;
			}

			float fDistanceError = std::abs(fDistance - kfPreferredFleetDistance);
			if (iScore > iBestScore || (iScore == iBestScore && fDistanceError < fBestDistanceError))
			{
				iBestScore = iScore;
				fBestDistanceError = fDistanceError;
				iBestAnchorIndex = i * kiGridDimension + j;
				fBestFacingCosine = fFacingCosine;
				fBestFacingSine = fFacingSine;
			}
		}
	}
	if (iBestAnchorIndex < 0)
	{
		return;
	}

	// Step 4: place ships at the chosen anchor (subset fallback — skip ships whose exact position fails the precise validity check)
	int64_t iBestGridX = iBestAnchorIndex % kiGridDimension;
	int64_t iBestGridY = iBestAnchorIndex / kiGridDimension;
	float fBestAnchorX = fAreaMinimumX + (static_cast<float>(iBestGridX) + 0.5f) * fPitchX;
	float fBestAnchorY = fAreaMinimumY + (static_cast<float>(iBestGridY) + 0.5f) * fPitchY;
	for (int64_t i = 0; i < iShipCount; ++i)
	{
		float fLocalForward = pf2LocalOffsets[i].x;
		float fLocalSide = pf2LocalOffsets[i].y;
		float fWorldX = fBestAnchorX + fBestFacingCosine * fLocalForward - fBestFacingSine * fLocalSide;
		float fWorldY = fBestAnchorY + fBestFacingSine * fLocalForward + fBestFacingCosine * fLocalSide;
		auto vecSpawnPosition = XMVectorSet(fWorldX, fWorldY, fWaveHeight, 1.0f);
		if (!IsSpawnPositionValid(vecSpawnPosition))
		{
			continue;
		}

		// Flattened because the reference fleet ship may sit at another height; the validity check keeps its horizontal part nonzero.
		auto vecDirectionToFleet = XMVector3Normalize(XMVectorSetZ(XMVectorSubtract(vecFleetPosition, vecSpawnPosition), 0.0f));
		// A coin toss per placed ship, drawn before its Spawn draws, picks the Fighters and Omnis that target the enemy
		// flagship; Battleships chase it whatever the toss.
		ShipOrders_t orders {};
		orders.Set(ShipOrders::kTargetFlagship, common::Random(1i64, rFrame.postRender.randomEngine) == 1);
		ForEachShipType(rFrame, [&](ShipType eType, [[maybe_unused]] const auto& rShipInterpolate, [[maybe_unused]] const auto& rShipPostRender)
		{
			if (eType != eWaveType)
			{
				return;
			}
			std::remove_cvref_t<decltype(rShipPostRender)>::Spawn(rFrame,
			{
				.vecPosition = vecSpawnPosition,
				.vecDirection = vecDirectionToFleet,
				.alignment = rFrame.postRender.randomAlignment,
				.eController = ShipController::kRandomSpawn,
				.orders = orders,
			});
		});
	}
}

// A cell's random-spawn ships form two mirror fleets, each one ship per non-dying fleet ship in the cell of that ship's
// type, at most kiMaximumFleetSize per type. A fleet is the rows whose registry ids lie in its FramePostRender uuid
// range; a fleet with no non-dying row there respawns whole, one wave per type, and is never refilled before then.
static void SpawnRandomShipGroup(Frame& __restrict rFrame, const engine::CellStaticData& rStaticData)
{
	struct MirrorFleet
	{
		uint64_t& ruiFirstUuid;
		uint64_t& ruiEndUuid;
		int64_t iFirstUuid = 0;
		int64_t iEndUuid = 0;
		bool bAlive = false;
	};
	FramePostRender& rPostRender = rFrame.postRender;
	std::array<MirrorFleet, 2> mirrorFleets {{{.ruiFirstUuid = rPostRender.uiMirrorFleet0FirstUuid, .ruiEndUuid = rPostRender.uiMirrorFleet0EndUuid}, {.ruiFirstUuid = rPostRender.uiMirrorFleet1FirstUuid, .ruiEndUuid = rPostRender.uiMirrorFleet1EndUuid}}};
	for (MirrorFleet& rFleet : mirrorFleets)
	{
		rFleet.iFirstUuid = CounterUuid(rPostRender, rFleet.ruiFirstUuid);
		rFleet.iEndUuid = CounterUuid(rPostRender, rFleet.ruiEndUuid);
	}

	// Count non-exploding fleet ships per type and mark each mirror fleet holding a non-exploding row; the reference
	// fleet ship is the first fleet ship's flagship when it is in the cell, else that first fleet ship
	std::array<int64_t, std::to_underlying(ShipType::kCount)> fleetCounts {};
	auto vecFleetPosition = XMVectorZero();
	engine::GlobalId flagshipGlobalId {};
	bool bFoundFleetShip = false;
	ForEachShipType(rFrame, [&](ShipType eType, const auto& rShipInterpolate, const auto& rShipPostRender)
	{
		for (int64_t i = 0; i < rShipPostRender.iCount; ++i)
		{
			if (rShipPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kDying)
			{
				continue;
			}
			if (rShipPostRender.pController[i] != ShipController::kFleet)
			{
				int64_t iRegistryUuid = rShipInterpolate.pRegistryIds[i].uuid.iValue;
				for (MirrorFleet& rFleet : mirrorFleets)
				{
					if (iRegistryUuid >= rFleet.iFirstUuid && iRegistryUuid < rFleet.iEndUuid)
					{
						rFleet.bAlive = true;
					}
				}
				continue;
			}
			if (!bFoundFleetShip)
			{
				vecFleetPosition = rShipInterpolate.pVecPositions[i];
				flagshipGlobalId = rShipPostRender.pFlagshipGlobalIds[i];
				bFoundFleetShip = true;
			}
			++fleetCounts[std::to_underlying(eType)];
		}
	});
	if (!bFoundFleetShip)
	{
		return;
	}
	std::optional<ShipLocator> optionalFlagship = FindShipByGlobalId(rFrame, flagshipGlobalId);
	if (optionalFlagship)
	{
		vecFleetPosition = ShipPosition(rFrame.interpolate, *optionalFlagship);
	}

	for (MirrorFleet& rFleet : mirrorFleets)
	{
		if (rFleet.bAlive)
		{
			continue;
		}
		rFleet.ruiFirstUuid = rPostRender.uiNextUuid;
		for (int64_t i = 0; i < std::to_underlying(ShipType::kCount); ++i)
		{
			int64_t iShipCount = std::min(fleetCounts[i], kiMaximumFleetSize);
			if (iShipCount > 0)
			{
				SpawnRandomShipWave(rFrame, rStaticData, static_cast<ShipType>(i), iShipCount, vecFleetPosition);
			}
		}
		rFleet.ruiEndUuid = rPostRender.uiNextUuid;
	}
}

void FramePostRender::Spawn([[maybe_unused]] Frame& __restrict rFrame, [[maybe_unused]] const FrameInput& __restrict rFrameInput, [[maybe_unused]] const engine::CellStaticData& rStaticData)
{
	engine::ScopedCpuProfile scopedCpuProfile(game::kCpuTimerPostRenderSpawn);

	engine::ForEachPostRenderSpawn(GamePostRenderTypes {}, rFrame, rStaticData);

	FrameInterpolate& rInterpolate = rFrame.interpolate;

	// Each interval is one mirror-fleet spawn attempt; invalid positions are skipped.
	while (rInterpolate.fSpawnTimer >= kfShipSpawnInterval)
	{
		rInterpolate.fSpawnTimer -= kfShipSpawnInterval;
		SpawnRandomShipGroup(rFrame, rStaticData);
	}
}

void FramePostRender::PreCollision([[maybe_unused]] Frame& __restrict rFrame, [[maybe_unused]] const Frame& __restrict rPreviousFrame, [[maybe_unused]] const engine::CellStaticData& rStaticData)
{
	engine::ScopedCpuProfile scopedCpuProfile(game::kCpuTimerPostRenderPreCollision);

	engine::ForEachPostRenderPreCollision(GamePostRenderTypes {}, rFrame, rPreviousFrame, rStaticData);
}

void FramePostRender::PostCollision([[maybe_unused]] Frame& __restrict rFrame, [[maybe_unused]] const Frame& __restrict rPreviousFrame, [[maybe_unused]] const engine::CellStaticData& rStaticData)
{
	engine::ScopedCpuProfile scopedCpuProfile(game::kCpuTimerPostRenderPostCollision);

	engine::ForEachPostRenderPostCollision(GamePostRenderTypes {}, rFrame, rPreviousFrame, rStaticData);
}

void FramePostRender::AreaDamage([[maybe_unused]] Frame& __restrict rFrame, [[maybe_unused]] const Frame& __restrict rPreviousFrame, [[maybe_unused]] const engine::CellStaticData& rStaticData)
{
	engine::ScopedCpuProfile scopedCpuProfile(game::kCpuTimerPostRenderAreaDamage);

	engine::ForEachPostRenderAreaDamage(GamePostRenderTypes {}, rFrame, rPreviousFrame, rStaticData);
}

std::array<engine::RegistryOwnershipLayer, std::to_underlying(ShipType::kCount)> Frame::OwnershipLayers(const Frame& rFrame)
{
	std::array<engine::RegistryOwnershipLayer, std::to_underlying(ShipType::kCount)> layers {};
	ForEachShipType(rFrame, [&](ShipType eType, [[maybe_unused]] const auto& rShipInterpolate, const auto& rShipPostRender)
	{
		layers[std::to_underlying(eType)] =
		{
			.pGlobalIds = rShipPostRender.pGlobalIds,
			.pClientGuids = rShipPostRender.pClientGuids,
			.iCount = rShipPostRender.iCount,
		};
	});
	return layers;
}

int64_t Frame::OwnedEntityCount(const Frame& rFrame)
{
	int64_t iCount = 0;
	ForEachShipType(rFrame, [&]([[maybe_unused]] ShipType eType, [[maybe_unused]] const auto& rShipInterpolate, const auto& rShipPostRender)
	{
		iCount += std::ranges::count(std::span<const ShipController>(rShipPostRender.pController, static_cast<size_t>(rShipPostRender.iCount)), ShipController::kFleet);
	});
	return iCount;
}

#if defined(BT_CLIENT)
void FrameInterpolate::BeginRender(int64_t iCommandBuffer, std::span<const game::FrameInterpolate> renderInterpolates)
{
	engine::ForEachBeginRender(GameInterpolateTypes {}, iCommandBuffer, renderInterpolates);

	if constexpr (!kbProfiling)
	{
		return;
	}

	// Population counters: one sum over the cells this transaction renders, published once so a render with no
	// renderable cell reads zero.
	int64_t iTotalOmnis = 0;
	int64_t iTotalBlasters = 0;
	int64_t iTotalMissiles = 0;
	int64_t iTotalFighters = 0;
	int64_t iTotalBattleships = 0;
	for (const FrameInterpolate& rFrameInterpolate : renderInterpolates)
	{
		iTotalOmnis += rFrameInterpolate.pOmnis->iCount;
		iTotalBlasters += rFrameInterpolate.pBlasters->iCount;
		iTotalMissiles += rFrameInterpolate.pMissiles->iCount;
		iTotalFighters += rFrameInterpolate.pFighters->iCount;
		iTotalBattleships += rFrameInterpolate.pBattleships->iCount;
	}
	gpProfileManager->GetCpuCounter(kCpuCounterOmnis).iCount = iTotalOmnis;
	gpProfileManager->GetCpuCounter(kCpuCounterBlasters).iCount = iTotalBlasters;
	gpProfileManager->GetCpuCounter(kCpuCounterMissiles).iCount = iTotalMissiles;
	gpProfileManager->GetCpuCounter(kCpuCounterFighters).iCount = iTotalFighters;
	gpProfileManager->GetCpuCounter(kCpuCounterBattleships).iCount = iTotalBattleships;
}

void FrameInterpolate::Render(const FrameInterpolate& __restrict rFrameInterpolate, int64_t iCommandBuffer)
{
	engine::ScopedCpuProfile scopedCpuProfile(kCpuTimerRender);

	engine::ForEachInterpolateRender(GameInterpolateTypes {}, rFrameInterpolate, iCommandBuffer);
}

void FrameInterpolate::EndRender(int64_t iCommandBuffer)
{
	engine::ForEachEndRender(GameInterpolateTypes {}, iCommandBuffer);
}

void FrameInterpolate::UpdateWorldHidden(std::span<const game::FrameInterpolate> renderInterpolates)
{
	engine::ForEachRequestTextures(GameInterpolateTypes {}, renderInterpolates);
}

#endif // BT_CLIENT

common::crc_t FrameInterpolate::Crcs(const FrameInterpolate& rCurrent)
{
	common::crc_t uiSharedCrc = static_cast<const engine::FrameInterpolateBase&>(rCurrent).Crcs();

	uiSharedCrc = (uiSharedCrc ^ common::Crc(rCurrent.fSpawnTimer)) * common::kCrcMultiplier;

	uiSharedCrc = engine::CollectionsCrc(uiSharedCrc, GameServerInterpolateCollections(rCurrent));

	return uiSharedCrc;
}

bool FrameInterpolate::LogDifferences(const FrameInterpolate& rOther) const
{
	common::ScopedLogDifferenceContext context("FrameInterpolate");
	bool bEqual = true;
	bEqual &= static_cast<const engine::FrameInterpolateBase&>(*this).LogDifferences(static_cast<const engine::FrameInterpolateBase&>(rOther));
	bEqual &= common::LogDifference<"fSpawnTimer">(fSpawnTimer, rOther.fSpawnTimer);
	bEqual &= engine::LogDifferencesCollections(GameServerInterpolateCollections(*this), GameServerInterpolateCollections(rOther), std::make_integer_sequence<int64_t, static_cast<int64_t>(std::tuple_size_v<decltype(GameServerInterpolateCollections(*this))>)> {});
	return bEqual;
}

void FrameInterpolate::Write(std::ostream& rStream) const
{
	static_cast<const engine::FrameInterpolateBase&>(*this).Write(rStream);

	engine::FrameValuesWrite(rStream, *this, Values());

	engine::CollectionsWrite(rStream, GameInterpolateCollections(*this));
}

void FrameInterpolate::Read(std::istream& rStream)
{
	static_cast<engine::FrameInterpolateBase&>(*this).Read(rStream);

	engine::FrameValuesRead<false>(rStream, *this, Values());
	fSpawnTimer = AdmitSpawnTimer(fSpawnTimer);

	engine::CollectionsRead(rStream, GameInterpolateCollections(*this));
}

void FrameInterpolate::ServerRead(std::istream& rStream)
{
	static_cast<engine::FrameInterpolateBase&>(*this).ServerRead(rStream);

	engine::FrameValuesRead<true>(rStream, *this, Values());

	engine::SharedCollectionsRead(rStream, GameServerInterpolateCollections(*this));
}

common::crc_t FramePostRender::Crcs(const FramePostRender& rCurrent)
{
	common::crc_t uiSharedCrc = static_cast<const engine::FramePostRenderBase&>(rCurrent).Crcs();

	uiSharedCrc = (uiSharedCrc ^ common::Crc(rCurrent.randomAlignment)) * common::kCrcMultiplier;
	uiSharedCrc = (uiSharedCrc ^ common::Crc(rCurrent.fleetAlignment)) * common::kCrcMultiplier;
	uiSharedCrc = (uiSharedCrc ^ common::Crc(rCurrent.uiMirrorFleet0FirstUuid)) * common::kCrcMultiplier;
	uiSharedCrc = (uiSharedCrc ^ common::Crc(rCurrent.uiMirrorFleet0EndUuid)) * common::kCrcMultiplier;
	uiSharedCrc = (uiSharedCrc ^ common::Crc(rCurrent.uiMirrorFleet1FirstUuid)) * common::kCrcMultiplier;
	uiSharedCrc = (uiSharedCrc ^ common::Crc(rCurrent.uiMirrorFleet1EndUuid)) * common::kCrcMultiplier;

	uiSharedCrc = engine::CollectionsCrc(uiSharedCrc, GameServerPostRenderCollections(rCurrent));

	return uiSharedCrc;
}

bool FramePostRender::LogDifferences(const FramePostRender& rOther) const
{
	common::ScopedLogDifferenceContext context("FramePostRender");
	bool bEqual = true;
	bEqual &= static_cast<const engine::FramePostRenderBase&>(*this).LogDifferences(static_cast<const engine::FramePostRenderBase&>(rOther));
	bEqual &= common::LogDifference<"randomAlignment">(randomAlignment, rOther.randomAlignment);
	bEqual &= common::LogDifference<"fleetAlignment">(fleetAlignment, rOther.fleetAlignment);
	bEqual &= common::LogDifference<"uiMirrorFleet0FirstUuid">(uiMirrorFleet0FirstUuid, rOther.uiMirrorFleet0FirstUuid);
	bEqual &= common::LogDifference<"uiMirrorFleet0EndUuid">(uiMirrorFleet0EndUuid, rOther.uiMirrorFleet0EndUuid);
	bEqual &= common::LogDifference<"uiMirrorFleet1FirstUuid">(uiMirrorFleet1FirstUuid, rOther.uiMirrorFleet1FirstUuid);
	bEqual &= common::LogDifference<"uiMirrorFleet1EndUuid">(uiMirrorFleet1EndUuid, rOther.uiMirrorFleet1EndUuid);
	bEqual &= engine::LogDifferencesCollections(GameServerPostRenderCollections(*this), GameServerPostRenderCollections(rOther), std::make_integer_sequence<int64_t, static_cast<int64_t>(std::tuple_size_v<decltype(GameServerPostRenderCollections(*this))>)> {});
	return bEqual;
}

void FramePostRender::Write(std::ostream& rStream) const
{
	static_cast<const engine::FramePostRenderBase&>(*this).Write(rStream);

	engine::FrameValuesWrite(rStream, *this, Values());

	engine::CollectionsWrite(rStream, GamePostRenderCollections(*this));
}

void FramePostRender::Read(std::istream& rStream)
{
	static_cast<engine::FramePostRenderBase&>(*this).Read(rStream);

	engine::FrameValuesRead<false>(rStream, *this, Values());
	AdmitMirrorFleetUuids(*this);

	engine::CollectionsRead(rStream, GamePostRenderCollections(*this));
}

void FramePostRender::ServerRead(std::istream& rStream)
{
	static_cast<engine::FramePostRenderBase&>(*this).ServerRead(rStream);

	engine::FrameValuesRead<true>(rStream, *this, Values());

	engine::SharedCollectionsRead(rStream, GameServerPostRenderCollections(*this));
}

common::crc_t Frame::Crc() const
{
	common::crc_t uiCrc = FrameInterpolate::Crcs(interpolate);
	uiCrc = (uiCrc ^ FramePostRender::Crcs(postRender)) * common::kCrcMultiplier;
	return uiCrc;
}

bool Frame::LogDifferences(const Frame& rOther) const
{
	bool bEqual = true;
	bEqual &= interpolate.LogDifferences(rOther.interpolate);
	bEqual &= postRender.LogDifferences(rOther.postRender);
	return bEqual;
}

void Frame::ServerRead(std::istream& rStream)
{
	interpolate.ServerRead(rStream);
	postRender.ServerRead(rStream);

	engine::ValidateBaseServerCollectionPairs(interpolate, postRender);
	engine::ValidateCollectionPairs(GameServerInterpolateCollections(interpolate), GameServerPostRenderCollections(postRender));
}

std::ostream& operator<<(std::ostream& rStream, const Frame& rCurrent)
{
	rCurrent.interpolate.Write(rStream);
	rCurrent.postRender.Write(rStream);
	return rStream;
}

std::istream& operator>>(std::istream& rStream, Frame& rCurrent)
{
	Frame loadedFrame;
	loadedFrame.interpolate.Read(rStream);
	loadedFrame.postRender.Read(rStream);
	if (!rStream.good())
	{
		throw std::ios_base::failure("Frame stream");
	}

	engine::ValidateBaseCollectionPairs(loadedFrame.interpolate, loadedFrame.postRender);
	engine::ValidateCollectionPairs(GameInterpolateCollections(loadedFrame.interpolate), GamePostRenderCollections(loadedFrame.postRender));
	ValidateShipKinematics(loadedFrame);
	ValidatePushers(loadedFrame);
	ValidateProjectileKinematics(loadedFrame);
	ValidateNoTransferRows(loadedFrame);
	rCurrent = std::move(loadedFrame);
	return rStream;
}

} // namespace game
