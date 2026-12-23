#include "Missiles.h"

#include "Frame/Collections/Collection.h"
#include "Frame/CellStaticData.h"

#include "Frame/Collections/Battleships/Battleships.h"
#include "Frame/Collections/Ships/ShipBehaviours.h"
#include "Frame/Collections/Ships/ShipQueries.h"
#include "Frame/HealthDamage.h"
#include "Frame/TerrainUtils.h"


namespace game
{

using enum MissileFlags;

// Collision storage is thread-local because frame ticks run in parallel.
static thread_local int64_t siCollisionLayerIndex = 0;

constexpr float kfAccelerationAtMaximumDeltaAngle = 0.9f;
constexpr float kfVelocityDecay = 1.0f;
constexpr float kfVelocityToDirection = 16.0f;
constexpr std::chrono::duration<float> kJitterIntervalRandom = std::chrono::duration<float>(0.0025f);
constexpr float kfDirectionJitterRandom = 0.06f;
constexpr float kfDeltaAngleJitterRandom = 0.5f;
constexpr float kfDeltaAngleJitterRandomWithTarget = 1.0f;
constexpr float kfDeltaRotationChange = 0.925f;
constexpr float kfDeltaRotationDecay = 8.0f;
constexpr float kfDeltaRotationTowardsTarget = 10.0f;
constexpr float kfDeltaRotationTowardsStored = 3.0f;
constexpr int64_t kiMissileNavigationInterval = 30;
constexpr float kfMissileNavigationClearance = NavigationClearanceMeters(kiFiringClearanceTier);
constexpr float kfMissileNavigationArrivalDistanceSquared = kfMissileNavigationClearance * kfMissileNavigationClearance;

#if defined(BT_CLIENT)
// Defined in Missiles.cpp, where ClientInitialize also calls it.
void XM_CALLCONV SynchronizeMissile(FrameInterpolate& rFrameInterpolate, engine::area_lights_t uiAreaLight, engine::smoke_trails_t uiSmokeTrail, engine::sound_t uiSound, FXMVECTOR vecPosition, FXMVECTOR vecDirection, FXMVECTOR vecVelocity, GXMVECTOR vecPreviousPosition, MissileFlags_t flags, engine::LifecycleFlags_t lifecycleFlags, float fPitch);
void XM_CALLCONV SynchronizeMissileTrail(FrameInterpolate& rFrameInterpolate, engine::smoke_trails_t uiSmokeTrail, FXMVECTOR vecPosition);
#endif

void MissilesInterpolate::Update([[maybe_unused]] FrameInterpolate& __restrict rCurrentFrameInterpolate, [[maybe_unused]] const Frame& __restrict rPreviousFrame, [[maybe_unused]] const engine::CellStaticData& rStaticData)
{
	MissilesInterpolate& rCurrent = *rCurrentFrameInterpolate.pMissiles;
	const MissilesInterpolate& rPrevious = *rPreviousFrame.interpolate.pMissiles;
	const MissilesPostRender& rPreviousPostRender = *rPreviousFrame.postRender.pMissiles;
	std::chrono::duration<float> deltaTime(rCurrentFrameInterpolate.fDeltaTime);

	for (int64_t i = 0; i < rCurrent.iCount; ++i)
	{
		XMVECTOR vecPreviousPosition = rPrevious.pVecPositions[i];
		XMVECTOR vecPosition = vecPreviousPosition;
		XMVECTOR vecDirection = rPrevious.pVecDirections[i];
		std::chrono::duration<float> destroyedTime = rPrevious.pDestroyedTimes[i];
		MissileFlags_t flags = rPreviousPostRender.pFlags[i];
		engine::LifecycleFlags_t lifecycleFlags = rPreviousPostRender.pLifecycleFlags[i];

		if (!(lifecycleFlags & engine::LifecycleFlags::kDying)) [[likely]]
		{
			vecPosition = XMVectorMultiplyAdd(XMVectorReplicate(deltaTime.count()), rPreviousPostRender.pVecVelocities[i], vecPosition);
			// Positions must always have W=1.0 — prevents W-lane drift via MultiplyAdd.
			vecPosition = XMVectorSetW(vecPosition, 1.0f);

			if (!(flags & kFalling))
			{
				vecPosition = XMVectorSetZ(vecPosition, StepHeightTowards(XMVectorGetZ(vecPosition), kfBaseHeightMeters, kfBattleshipClimbRate * deltaTime.count()));

				// PostRender::Update already applies the rotation delay percentage.
				vecDirection = common::RotateDirectionAboutZ(vecDirection, deltaTime.count() * rPreviousPostRender.pfDeltaRotations[i]);
			}
		}

		if (destroyedTime > std::chrono::duration<float>::zero())
		{
			destroyedTime = std::max(destroyedTime - deltaTime, std::chrono::duration<float>::zero());
		}

		rCurrent.pVecPositions[i] = vecPosition;
		rCurrent.pVecDirections[i] = vecDirection;
		rCurrent.pDestroyedTimes[i] = destroyedTime;

		// Sync owned objects (IDs copied in AllocateAndCopy)
#if defined(BT_CLIENT)
		SynchronizeMissile(rCurrentFrameInterpolate, rCurrent.puiAreaLights[i], rCurrent.puiSmokeTrails[i], rPreviousPostRender.puiSounds[i], vecPosition, vecDirection, rPreviousPostRender.pVecVelocities[i], vecPreviousPosition, flags, lifecycleFlags, rPreviousPostRender.pfPitches[i]);
#endif // BT_CLIENT
	}
}

void MissilesPostRender::Update([[maybe_unused]] Frame& __restrict rFrame, [[maybe_unused]] const Frame& __restrict rPreviousFrame, [[maybe_unused]] const engine::CellStaticData& rStaticData)
{
	MissilesPostRender& __restrict rCurrent = *rFrame.postRender.pMissiles;
	const MissilesInterpolate& rCurrentInterpolate = *rFrame.interpolate.pMissiles;
	const MissilesPostRender& rPrevious = *rPreviousFrame.postRender.pMissiles;
	std::chrono::duration<float> deltaTime(rFrame.interpolate.fDeltaTime);
	std::optional<NavRectangleBoard> optionalNavRectangleBoard;

	for (int64_t i = 0; i < rCurrent.iCount; ++i)
	{
		// Load dynamic fields (static fields copied via memcpy in AllocateAndCopy)
		XMVECTOR vecVelocity = rPrevious.pVecVelocities[i];
		engine::registry_id_t uiTarget = rPrevious.puiRegistryTargets[i];
		std::chrono::duration<float> missileTime = rPrevious.pTimes[i] + deltaTime;
		float fDeltaRotation = rPrevious.pfDeltaRotations[i];
		std::chrono::duration<float> deltaRotationDelay = rPrevious.pDeltaRotationDelays[i];
		std::chrono::duration<float> nextJitter = rPrevious.pNextJitter[i];
		XMVECTOR vecStoredDirection = rPrevious.pVecStoredDirections[i];
		XMVECTOR vecDestination = rPrevious.pVecDestinations[i];
		XMVECTOR vecTargetOffset = rPrevious.pVecTargetOffsets[i];

		if (!(rCurrent.pLifecycleFlags[i] & engine::LifecycleFlags::kDying) && !(rCurrent.pFlags[i] & kFalling) && missileTime < kMissileLifetime) [[likely]]
		{
			nextJitter -= deltaTime;

			vecVelocity = XMVectorMultiply(XMVectorReplicate(1.0f - deltaTime.count() * kfVelocityDecay), vecVelocity);

			float fDeltaAnglePercent = std::abs(fDeltaRotation) / rCurrent.pfDeltaRotationMaximum[i];
			fDeltaAnglePercent = std::clamp(fDeltaAnglePercent, 0.0f, 1.0f);
			float fAdjustedAcceleration = (1.0f - fDeltaAnglePercent) * rCurrent.pfAccelerations[i] + fDeltaAnglePercent * kfAccelerationAtMaximumDeltaAngle * rCurrent.pfAccelerations[i];
			vecVelocity = XMVectorMultiplyAdd(XMVectorReplicate(deltaTime.count() * fAdjustedAcceleration), rCurrentInterpolate.pVecDirections[i], vecVelocity);

			float fVelocityToDirectionPercent = 1.0f - deltaTime.count() * kfVelocityToDirection;
			vecVelocity = XMVectorMultiply(XMVector3Length(vecVelocity), common::LerpDirection(rCurrentInterpolate.pVecDirections[i], XMVector3Normalize(vecVelocity), fVelocityToDirectionPercent));

			fDeltaRotation = (1.0f - deltaTime.count() * kfDeltaRotationDecay) * fDeltaRotation;

			if (nextJitter < std::chrono::duration<float>::zero())
			{
				nextJitter = std::chrono::duration<float>(common::Random<kJitterIntervalRandom.count()>(rFrame.postRender.randomEngine));

				int64_t iRandom = common::Random(2i64, rFrame.postRender.randomEngine);
				float fDeltaAnglePercentExtra = 1.0f + 3.0f * fDeltaAnglePercent;
				float fDeltaAngleJitter = !(uiTarget.uuid.iValue != 0) ? kfDeltaAngleJitterRandom : kfDeltaAngleJitterRandomWithTarget;
				if (iRandom == 0)
				{
					vecVelocity = XMVector3RotateSafe(vecVelocity, XMQuaternionRotationRollPitchYaw(0.0f, 0.0f, fDeltaAnglePercentExtra * (-kfDirectionJitterRandom + common::Random(2.0f * kfDirectionJitterRandom, rFrame.postRender.randomEngine))));
					if constexpr (kbDebugBreak)
					{
						common::ValidateVector<false>(vecVelocity);
					}
				}
				if (iRandom == 1)
				{
					fDeltaRotation += fDeltaAnglePercentExtra * (-fDeltaAngleJitter + fDeltaAngleJitter * common::Random<2.0f>(rFrame.postRender.randomEngine));
				}
			}

			// Keep the target only while its ship row is past arrival grace; a target that died, transferred, or is still in
			// arrival grace drops the handle.
			XMVECTOR vecTargetPreviousPosition = XMVectorZero();
			XMVECTOR vecTargetPreviousDirection = XMVectorZero();
			bool bRetained = false;
			if ((uiTarget.uuid.iValue != 0))
			{
				// A targeted missile keeps its stored direction current, so losing the target, the crossing included,
				// leaves it flying on along the heading it had.
				vecStoredDirection = rCurrentInterpolate.pVecDirections[i];
				bRetained = FindShipByRegistryId(rPreviousFrame, uiTarget, vecTargetPreviousPosition, vecTargetPreviousDirection);
				if (!bRetained)
				{
					uiTarget = {};
					vecTargetOffset = XMVectorZero();
				}
			}

			// Retained targets navigate around terrain and large blocking ships, every other missile along its stored
			// direction.
			XMVECTOR vecWantedDirection = vecStoredDirection;
			float fTurnRate = kfDeltaRotationTowardsStored;
			if (bRetained)
			{
				XMVECTOR vecPosition = rCurrentInterpolate.pVecPositions[i];
				bool bHasCachedDestination = !XMVector4Equal(vecDestination, XMVectorZero());
				bool bArrivedAtDestination = bHasCachedDestination && XMVectorGetX(XMVector2LengthSq(XMVectorSubtract(vecDestination, vecPosition))) <= kfMissileNavigationArrivalDistanceSquared;
				if (((rFrame.interpolate.iTick + i) % kiMissileNavigationInterval) == 0 || bArrivedAtDestination)
				{
					if (HasShipLineOfSight(rPreviousFrame, rStaticData, kiFiringClearanceTier, vecPosition, vecTargetPreviousPosition))
					{
						vecDestination = XMVectorZero();
					}
					else
					{
						if (!optionalNavRectangleBoard)
						{
							optionalNavRectangleBoard.emplace(rPreviousFrame, kfMissileNavigationClearance);
						}
						vecDestination = NextRouteWaypoint(rStaticData, kiFiringClearanceTier, vecPosition, vecTargetPreviousPosition, *optionalNavRectangleBoard);
					}
				}

				XMVECTOR vecTargetAimPosition = RotateByHeading(vecTargetPreviousDirection, vecTargetOffset, vecTargetPreviousPosition);
				XMVECTOR vecSteeringTarget = !XMVector4Equal(vecDestination, XMVectorZero()) ? vecDestination : vecTargetAimPosition;
				AimAiDirection(XMVectorSubtract(vecSteeringTarget, vecPosition), vecWantedDirection);
				fTurnRate = kfDeltaRotationTowardsTarget;
			}
			else
			{
				vecDestination = XMVectorZero();
				vecTargetOffset = XMVectorZero();
			}

			deltaRotationDelay -= deltaTime;

			float fDirectionCrossZ = XMVectorGetZ(XMVector3Cross(rCurrentInterpolate.pVecDirections[i], vecWantedDirection));
			float fWantedDeltaRotation = fDirectionCrossZ > 0.0f ? fTurnRate : -fTurnRate;

			float fDelayPercent = std::clamp(1.0f - deltaRotationDelay / kMissileDeltaRotationDelay, 0.0f, 1.0f);
			fWantedDeltaRotation *= fDelayPercent;

			fDeltaRotation = kfDeltaRotationChange * fDeltaRotation + (1.0f - kfDeltaRotationChange) * fWantedDeltaRotation;

			fDeltaRotation = common::ClampMagnitude(fDeltaRotation, rCurrent.pfDeltaRotationMaximum[i]);

			vecVelocity = XMVectorSetZ(vecVelocity, 0.0f);
		}
		else if (rCurrent.pFlags[i] & kFalling)
		{
			vecVelocity = XMVectorSetZ(vecVelocity, XMVectorGetZ(vecVelocity) - kfMissileGravity * deltaTime.count());
		}

		// Save dynamic fields (static fields copied via memcpy in AllocateAndCopy)
		if constexpr (kbDebugBreak)
		{
			common::ValidateVector<false>(vecVelocity);
		}
		rCurrent.pVecVelocities[i] = vecVelocity;
		rCurrent.pVecStoredDirections[i] = vecStoredDirection;
		rCurrent.puiRegistryTargets[i] = uiTarget;
		rCurrent.pTimes[i] = missileTime;
		rCurrent.pDeltaRotationDelays[i] = deltaRotationDelay;
		rCurrent.pfDeltaRotations[i] = fDeltaRotation;
		rCurrent.pNextJitter[i] = nextJitter;
		rCurrent.pVecDestinations[i] = vecDestination;
		rCurrent.pVecTargetOffsets[i] = vecTargetOffset;

		if (!(rCurrent.pLifecycleFlags[i] & engine::LifecycleFlags::kDying) && !(rCurrent.pFlags[i] & kFalling) && missileTime.count() >= kMissileLifetime.count())
		{
			rCurrent.puiRegistryTargets[i] = {};
			Fall(rFrame, i, deltaTime);
		}
	}
}

void MissilesPostRender::PreCollision([[maybe_unused]] Frame& __restrict rFrame, [[maybe_unused]] const Frame& __restrict rPreviousFrame, [[maybe_unused]] const engine::CellStaticData& rStaticData)
{
	MissilesInterpolate& rCurrentInterpolate = *rFrame.interpolate.pMissiles;
	MissilesPostRender& rCurrentPostRender = *rFrame.postRender.pMissiles;

	if (rCurrentInterpolate.iCount == 0)
	{
		return;
	}

	siCollisionLayerIndex = engine::Collision::AddLayer(
	{
		.pVecStartPositions = rPreviousFrame.interpolate.pMissiles->pVecPositions,
		.pVecEndPositions = rCurrentInterpolate.pVecPositions,
		.pVecVelocities = rCurrentPostRender.pVecVelocities,
		.iCount = rCurrentInterpolate.iCount,
		.fDamage = 0.0f,  // Damage via area damage system
		.layerFlags = engine::CollisionLayerFlags::kSweptTest,
		.uiCategory = CollisionCategory::kuiMissile,
		.uiCollidesWith = CollisionCategory::kuiShip,
		.pAlignments = rCurrentPostRender.pAlignments,
		.pTerrainStaticData = &rStaticData,
	});

	std::span<engine::CollisionFlags_t> flags = engine::Collision::GetLayerFlags(siCollisionLayerIndex);
	for (int64_t i = 0; i < rCurrentInterpolate.iCount; ++i)
	{
		flags[static_cast<size_t>(i)] = (rCurrentPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kDying) ? engine::CollisionFlags_t {engine::CollisionFlags::kAlreadyCollided} : engine::CollisionFlags_t {engine::CollisionFlags::kDestroyOnCollide};
	}
}

void MissilesPostRender::PostCollision([[maybe_unused]] Frame& __restrict rFrame, [[maybe_unused]] const Frame& __restrict rPreviousFrame, [[maybe_unused]] const engine::CellStaticData& rStaticData)
{
	MissilesInterpolate& rCurrentInterpolate = *rFrame.interpolate.pMissiles;
	MissilesPostRender& rCurrentPostRender = *rFrame.postRender.pMissiles;

	for (int64_t i = 0; i < rCurrentInterpolate.iCount; ++i)
	{
		if (rCurrentPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kDying) [[unlikely]]
		{
			continue;
		}

		if (rCurrentPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kDestroy) [[unlikely]]
		{
			continue;
		}

		if (!common::IsValidVector<true>(rCurrentInterpolate.pVecPositions[i])) [[unlikely]]
		{
			engine::MarkDestroy(rCurrentPostRender.pLifecycleFlags[i]);
			continue;
		}

		// Entity results are pre-filtered against terrain and cell-exit cutoffs.
		engine::CollisionOutcome outcome = engine::Collision::GetOutcome(siCollisionLayerIndex, i);
		if (outcome.eType == engine::CollisionOutcomeType::kEntity)
		{
			const engine::CollisionResult& rResult = engine::Collision::GetCollisions(siCollisionLayerIndex, i).front();
			rCurrentInterpolate.pVecPositions[i] = rResult.vecSelfPosition;
#if defined(BT_CLIENT)
			SynchronizeMissileTrail(rFrame.interpolate, rCurrentInterpolate.puiSmokeTrails[i], rResult.vecSelfPosition);
#endif
			Explode(rFrame, rStaticData, i, false);
			continue;
		}

		if (outcome.eType == engine::CollisionOutcomeType::kTerrain)
		{
			rCurrentInterpolate.pVecPositions[i] = outcome.vecTerrainPosition;
#if defined(BT_CLIENT)
			SynchronizeMissileTrail(rFrame.interpolate, rCurrentInterpolate.puiSmokeTrails[i], outcome.vecTerrainPosition);
#endif
			if ((rCurrentPostRender.pFlags[i] & kFalling) && XMVectorGetZ(outcome.vecTerrainPosition) <= 0.0f)
			{
				engine::MarkDestroy(rCurrentPostRender.pLifecycleFlags[i]);
			}
			else
			{
				Explode(rFrame, rStaticData, i, true);
			}
		}
		else if (outcome.eType == engine::CollisionOutcomeType::kCellExit) [[unlikely]]
		{
			rCurrentPostRender.pLifecycleFlags[i].Set(engine::LifecycleFlags::kTransfer);
		}
	}
}

} // namespace game
