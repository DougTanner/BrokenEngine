#include "Fighters.h"

#include "Data/Texture.h"
#include "Frame/Collections/Explosions/Explosions.h"
#include "Frame/Collections/Pushers/Pushers.h"
#include "Frame/Collections/Collection.h"
#include "Frame/CellStaticData.h"

#include "Frame/Collections/Ships/FleetCoordination.h"
#include "Frame/Collections/Ships/ShipBehaviours.h"
#include "Frame/Collections/Ships/ShipHitboxes.h"
#include "Frame/Collections/Ships/ShipNavigationUtils.h"
#include "Frame/HealthDamage.h"
#include "Frame/TerrainUtils.h"
#include "Profile/ProfileRows.h"
#if defined(BT_CLIENT)
#include "Frame/Collections/PointLights/PointLights.h"
#include "Frame/Collections/Ships/ShipModels.h"
#include "Ui/LightingWrappers.h"
#include "Ui/ParticleWrappers.h"
#include "Ui/WindDepositsWrappers.h"
#endif

namespace engine
{

template struct Collection<game::FightersInterpolate, CollectionFlags::kIdToIndex>;
template struct Collection<game::FightersPostRender>;

} // namespace engine

namespace game
{

constexpr float kfDeathKnockbackSpeed = 20.0f;

constexpr float kfFighterExplosionParticleCount = 8.0f;
constexpr float kfFighterExplosionSizeStart = 0.9375f;
constexpr float kfFighterExplosionSizeEnd = 0.375f;
constexpr float kfFighterExplosionSmoke = 0.5f;
constexpr float kfFighterExplosionPositionJitter = 0.5625f;
constexpr float kfFighterExplosionDirectionJitter = 0.5f;
constexpr int64_t kiFighterExplosionTrailCount = 5;

#if defined(BT_CLIENT)
// Type indices set during Register(); FightersCombat.cpp reads the g-prefixed ones via extern.
static int64_t siFighterExplosionTypeIndex = 0xFF;
static int64_t siFighterHitFlashTypeIndex = 0xFF;
int64_t giFighterHitFlashControllerTypeIndex = 0xFF;
static int64_t siFighterBeamImpactTypeIndex = 0xFF;
int64_t giFighterBeamImpactControllerTypeIndex = 0xFF;
int64_t giFighterBeamAreaLightTypeIndex = 0xFF;

static void RegisterFighterHitFlashEffect();
static void RegisterFighterBeamImpactEffect();
#endif

constexpr int64_t kiFighterExplosionBaseParticleCount = 16;
constexpr uint32_t kuiFighterExplosionParticleColor = 0xFF0000FF;
constexpr float kfFighterExplosionParticleVelocityMinimum = 1.0f;
constexpr float kfFighterExplosionParticleVelocityRandom = 9.0f;
constexpr float kfFighterExplosionParticleVerticalVelocityMinimum = -5.0f;
constexpr float kfFighterExplosionParticleVerticalVelocityRandom = 10.0f;
constexpr float kfFighterExplosionParticleIntensityDecay = 2.4f;
constexpr float kfFighterExplosionTrailLengthRandom = 1.875f;
constexpr int64_t kiFighterExplosionSecondaryCount = 1;

#if defined(BT_CLIENT)
constexpr std::chrono::duration<float> kHitFlashDuration(0.3f);

constexpr std::chrono::duration<float> kFighterBeamFadeTime(0.5f);
constexpr float kfFighterBeamStartOffset = 1.0f;
#endif // BT_CLIENT

void FightersInterpolate::Register()
{
#if defined(BT_CLIENT)
	engine::ExplosionsInterpolate::RegisterType(siFighterExplosionTypeIndex,
	{
		.iBaseParticleCount = kiFighterExplosionBaseParticleCount,
		.uiParticleColor = kuiFighterExplosionParticleColor,
		.fParticleVelocityMinimum = kfFighterExplosionParticleVelocityMinimum,
		.fParticleVelocityRandom = kfFighterExplosionParticleVelocityRandom,
		.fParticleVerticalVelocityMinimum = kfFighterExplosionParticleVerticalVelocityMinimum,
		.fParticleVerticalVelocityRandom = kfFighterExplosionParticleVerticalVelocityRandom,
		.fParticleIntensityDecay = kfFighterExplosionParticleIntensityDecay,
		.fTrailLengthRandom = kfFighterExplosionTrailLengthRandom,
		.iSecondaryExplosionCount = kiFighterExplosionSecondaryCount,
		.pParticleWidthScale = &gFighterExplosionParticleWidth,
		.pParticleLengthScale = &gFighterExplosionParticleLength,
		.pParticleLengthSpreadScale = &gFighterExplosionParticleLengthSpread,
		.pParticlePositionJitterScale = &gFighterExplosionParticlePositionJitter,
		.pParticleVelocityBaseScale = &gFighterExplosionParticleVelocityBase,
		.pParticleVelocitySpreadScale = &gFighterExplosionParticleVelocitySpread,
		.pParticleVerticalVelocityBaseScale = &gFighterExplosionParticleVerticalVelocityBase,
		.pParticleVerticalVelocitySpreadScale = &gFighterExplosionParticleVerticalVelocitySpread,
		.pParticleVelocityDecayScale = &gFighterExplosionParticleVelocityDecay,
		.pParticleGravityScale = &gFighterExplosionParticleGravity,
		.pParticleIntensitySpreadScale = &gFighterExplosionParticleIntensitySpread,
		.pParticleIntensityDecayScale = &gFighterExplosionParticleIntensityDecay,
		.pParticleIntensityPowerScale = &gFighterExplosionParticleIntensityPower,
	});

	RegisterFighterHitFlashEffect();
	RegisterFighterBeamImpactEffect();

	// Every corner samples the texture's middle column, so the line is equally bright from end to end instead of
	// fading out toward the shooter and the target.
	engine::AreaLightsInterpolate::RegisterType(giFighterBeamAreaLightTypeIndex,
	{
		.uiCrc = data::kTexturesBlasterBC72pngCrc,
		.pf2TextureCoordinates = {{0.5f, 0.0f}, {0.5f, 1.0f}, {0.5f, 0.0f}, {0.5f, 1.0f}},
		.fVisibleIntensity = gFighterBeamVisibleIntensity.mfCurrent,
		.pVisibleIntensityWrapper = &gFighterBeamVisibleIntensity,
		.pLightingSizeWrapper = &gFighterBeamLightingArea,
		.pLightingIntensityWrapper = &gFighterBeamLightingIntensity,
		.bExpandLength = false,
		.flags = engine::AreaLightsTypeFlags::kDivideLightingByLength,
	});
#endif
}

// The registry binds this collection's position column directly, so its ID needs no per-tick sync.
static void XM_CALLCONV SyncFighter(FrameInterpolate& rFrameInterpolate, engine::pusher_t uiPusher, FXMVECTOR vecPosition, ShipController eController)
{
	engine::PushersInterpolate::Sync(rFrameInterpolate, uiPusher,
	{
		.vecPosition = vecPosition,
		.fRadius = gShipHitboxShapes[std::to_underlying(ShipType::kFighter)][std::to_underlying(eController)].fPusherRadius,
		.fIntensity = kfFighterPusherIntensity,
		.uiPower = kuiFighterPusherPower,
		.flags = ShipPusherFlags(ShipType::kFighter, eController),
	});
}

#if defined(BT_CLIENT)
void XM_CALLCONV SyncFighterBeam(FrameInterpolate& rFrameInterpolate, engine::area_lights_t uiAreaLight, int64_t iTypeIndex, FXMVECTOR vecStart, FXMVECTOR vecEnd, float fHalfWidth, float fEffectScale, float fIntensityMultiplier)
{
	XMVECTOR vecStartToEnd = XMVectorSubtract(vecEnd, vecStart);
	XMVECTOR vecDirection = XMVector3Normalize(vecStartToEnd);
	float fDistance = XMVectorGetX(XMVector3Length(vecStartToEnd));
	float fStartOffset = std::min(kfFighterBeamStartOffset * fEffectScale, fDistance);
	XMVECTOR vecOffsetStart = XMVectorMultiplyAdd(XMVectorReplicate(fStartOffset), vecDirection, vecStart);
	float fLength = fDistance - fStartOffset;
	auto [vecTopLeft, vecTopRight, vecBottomLeft, vecBottomRight] = common::CalculateArea(vecOffsetStart, vecDirection, fLength, 0.0f, fHalfWidth * fEffectScale);
	engine::AreaLightsInterpolate::Sync(rFrameInterpolate, uiAreaLight,
	{
		.iTypeIndex = iTypeIndex,
		.pVecVisiblePositions = {vecTopLeft, vecTopRight, vecBottomLeft, vecBottomRight},
		.fIntensityMultiplier = fIntensityMultiplier,
		.fLightingSizeScale = fEffectScale,
	});
}

static void RegisterFighterBeamImpactEffect()
{
	engine::PointLightsInterpolate::RegisterType(siFighterBeamImpactTypeIndex,
	{
		.uiCrc = engine::TextureManager::kpParticleSquareCrcs[gFighterBeamImpactTexture.GetIndex()],
		.uiColor = 0xFF6C47FF,
		.bCameraAligned = false,
		.textureCrcs = engine::TextureManager::kpParticleSquareCrcs,
		.pTextureIndexWrapper = &gFighterBeamImpactTexture,
	});

	engine::PointLightsInterpolate::RegisterControllerType(giFighterBeamImpactControllerTypeIndex,
	{
		.iBaseTypeIndex = siFighterBeamImpactTypeIndex,
		.iKeyframeCount = 2,
		.pTimes = {std::chrono::duration<float>(0.0f), kHitFlashDuration, std::chrono::duration<float>(0.0f), std::chrono::duration<float>(0.0f)},
		.pKeyframes =
		{
			{.fVisibleArea = 1.0f, .fVisibleIntensity = 1.0f, .fLightingArea = 1.0f, .fLightingIntensity = 1.0f, .fRotation = 0.0f},
			{.fVisibleArea = 1.0f, .fVisibleIntensity = 1.0f, .fLightingArea = 1.0f, .fLightingIntensity = 1.0f, .fRotation = XM_PI},
			{},
			{},
		},
		.ppVisibleAreaScales = {&gFighterBeamImpactVisibleAreaOne, &gFighterBeamImpactVisibleAreaTwo, nullptr, nullptr},
		.ppVisibleIntensityScales = {&gFighterBeamImpactVisibleIntensityOne, &gFighterBeamImpactVisibleIntensityTwo, nullptr, nullptr},
		.ppLightingAreaScales = {&gFighterBeamImpactLightingAreaOne, &gFighterBeamImpactLightingAreaTwo, nullptr, nullptr},
		.ppLightingIntensityScales = {&gFighterBeamImpactLightingIntensityOne, &gFighterBeamImpactLightingIntensityTwo, nullptr, nullptr},
	});
}

static void RegisterFighterHitFlashEffect()
{
	engine::PointLightsInterpolate::RegisterType(siFighterHitFlashTypeIndex,
	{
		.uiCrc = data::kTexturesBlasterBC74pngCrc,
		.uiColor = 0xFFFFFFFF,
	});

	engine::PointLightsInterpolate::RegisterControllerType(giFighterHitFlashControllerTypeIndex,
	{
		.iBaseTypeIndex = siFighterHitFlashTypeIndex,
		.iKeyframeCount = 2,
		.pTimes = {std::chrono::duration<float>(0.0f), kHitFlashDuration, std::chrono::duration<float>(0.0f), std::chrono::duration<float>(0.0f)},
		.pKeyframes =
		{
			{.fVisibleArea = 1.0f, .fVisibleIntensity = 1.0f, .fLightingArea = 1.0f, .fLightingIntensity = 1.0f, .fRotation = 0.0f},
			{.fVisibleArea = 1.0f, .fVisibleIntensity = 1.0f, .fLightingArea = 1.0f, .fLightingIntensity = 1.0f, .fRotation = 0.0f},
			{},
			{},
		},
		.ppVisibleAreaScales = {&gHitFlashVisibleAreaOne, &gHitFlashVisibleAreaTwo, nullptr, nullptr},
		.ppVisibleIntensityScales = {&gHitFlashVisibleIntensityOne, &gHitFlashVisibleIntensityTwo, nullptr, nullptr},
		.ppLightingAreaScales = {&gHitFlashLightingAreaOne, &gHitFlashLightingAreaTwo, nullptr, nullptr},
		.ppLightingIntensityScales = {&gHitFlashLightingIntensityOne, &gHitFlashLightingIntensityTwo, nullptr, nullptr},
	});
}

void SpawnFighterExplosion(Frame& __restrict rFrame, engine::GridCoord emitterCoordinate, XMVECTOR vecPosition, XMVECTOR vecDirection, ShipController eController, float fPercent)
{
	float fEffectScale = ShipEffectScale(ShipType::kFighter, eController);
	common::RandomEngine randomEngine(static_cast<uint64_t>(engine::Uuid::GenerateVisual(rFrame.postRender).iValue));
	XMVECTOR vecJitteredPosition = common::RandomPositionJitter(vecPosition, kfFighterExplosionPositionJitter * fEffectScale, randomEngine);
	XMVECTOR vecJitteredDirection = common::RandomDirectionJitter<kfFighterExplosionDirectionJitter>(vecDirection, randomEngine);

	engine::ExplosionsPostRender::Spawn(rFrame, emitterCoordinate, engine::TickToSimulationTime(rFrame.interpolate.iTick),
	{
		.iTypeIndex = siFighterExplosionTypeIndex,
		.vecPosition = vecJitteredPosition,
		.vecDirection = vecJitteredDirection,
		.flags = {engine::ExplosionFlags::kRed},
		.iTrailCount = kiFighterExplosionTrailCount,
		.fTrailAngle = fPercent * XM_PI,
		.iParticleCount = static_cast<int64_t>(fPercent * kfFighterExplosionParticleCount),
		.fParticleAngle = fPercent * XM_PIDIV2,
		.fSizePercent = fPercent * kfFighterExplosionSizeStart + (1.0f - fPercent) * kfFighterExplosionSizeEnd,
		.fSmokePercent = fPercent * kfFighterExplosionSmoke,
		.fTimePercent = fPercent,
		.fSizeScale = fEffectScale,
	}, randomEngine);
}
#endif

void FightersInterpolate::Update([[maybe_unused]] FrameInterpolate& __restrict rCurrentFrameInterpolate, [[maybe_unused]] const Frame& __restrict rPreviousFrame, const engine::CellStaticData& rStaticData)
{
	engine::ScopedCpuProfile scopedCpuProfile(game::kCpuTimerInterpolateUpdateFighters);

	FightersInterpolate& rCurrent = *rCurrentFrameInterpolate.pFighters;
	const FightersInterpolate& rPrevious = *rPreviousFrame.interpolate.pFighters;
	const FightersPostRender& rPreviousPostRender = *rPreviousFrame.postRender.pFighters;
	std::chrono::duration<float> deltaTime(rCurrentFrameInterpolate.fDeltaTime);
	float fClimbStep = kfFighterClimbRate * deltaTime.count();

#if defined(BT_CLIENT)
	// Indexed by ShipController: each row's clock advances through its own model's animation.
	std::array<const engine::AnimationData*, std::to_underlying(ShipController::kCount)> animationDatas {engine::FindAnimationData(kuiFighterFleetModel), engine::FindAnimationData(kuiFighterRandomModel)};
#endif

	for (int64_t i = 0; i < rCurrent.iCount; ++i)
	{
		XMVECTOR vecPosition = rPrevious.pVecPositions[i];
		XMVECTOR vecDirection = rPrevious.pVecDirections[i];
		std::chrono::duration<float> destroyedTime = rPrevious.pDestroyedTimes[i];
		float fDeltaRotation = rPrevious.pfDeltaRotations[i];
#if defined(BT_CLIENT)
		std::chrono::duration<float> animationTime = rPrevious.pAnimationTimes[i];
		const engine::AnimationData* pAnimationData = animationDatas[std::to_underlying(rPreviousPostRender.pController[i])];
#endif

		vecPosition = XMVectorMultiplyAdd(XMVectorReplicate(deltaTime.count()), rPreviousPostRender.pVecVelocities[i], vecPosition);
		// Enforce W=1.0 — prevents drift via MultiplyAdd's 4-lane propagation.
		vecPosition = XMVectorSetW(vecPosition, 1.0f);
		float fEffectiveFlightHeight = EffectiveShipFlightHeight(ShipType::kFighter, rPreviousPostRender.pController[i]);
		if (rPreviousPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kDying)
		{
			// Dying rows step down from previous Z so inherited vertical velocity never alters descent into ApplyTerrainBounce.
			vecPosition = XMVectorSetZ(vecPosition, StepHeightTowards(XMVectorGetZ(rPrevious.pVecPositions[i]), fEffectiveFlightHeight, fClimbStep));
		}
		else
		{
			if (XMVectorGetZ(vecPosition) < fEffectiveFlightHeight)
			{
				vecPosition = XMVectorSetZ(vecPosition, fEffectiveFlightHeight);
			}
			vecPosition = RaiseAboveTerrain(rStaticData, vecPosition);
		}

		vecDirection = common::RotateDirectionAboutZ(vecDirection, deltaTime.count() * fDeltaRotation);
		// PostRender Update ramps the rate to exactly 0 inside the capture angle, so the last of the turn is a percent rotation toward the
		// previous tick's wanted heading, one tick behind PostRender's angle test.
		if (fDeltaRotation == 0.0f && !(rPreviousPostRender.pFlags[i] & ShipFlags::kNoAiDirection))
		{
			vecDirection = CaptureHeading(vecDirection, rPreviousPostRender.pVecAiDirections[i], deltaTime, kFighterMovement);
		}

		// The -1.0f sentinel means not exploding and must remain unchanged.
		if (destroyedTime > std::chrono::duration<float>::zero())
		{
			destroyedTime = std::max(destroyedTime - deltaTime, std::chrono::duration<float>::zero());
		}

#if defined(BT_CLIENT)
		if (pAnimationData != nullptr)
		{
			animationTime = pAnimationData->AdvanceLoopingTime(animationTime, deltaTime);
		}
#endif // BT_CLIENT

		rCurrent.pVecPositions[i] = vecPosition;
		rCurrent.pVecDirections[i] = vecDirection;
		rCurrent.pDestroyedTimes[i] = destroyedTime;
		rCurrent.pfDeltaRotations[i] = fDeltaRotation;
#if defined(BT_CLIENT)
		rCurrent.pAnimationTimes[i] = animationTime;
#endif

		// Sync owned objects (IDs copied in AllocateAndCopy)
		SyncFighter(rCurrentFrameInterpolate, rCurrent.pPushers[i], vecPosition, rPreviousPostRender.pController[i]);

#if defined(BT_CLIENT)
		if ((rCurrent.pWindTrails[i].uuid.iValue != 0))
		{
			engine::WindTrailsInterpolate::Sync(rCurrentFrameInterpolate, rCurrent.pWindTrails[i],
			{
				.vecPosition = vecPosition,
				.fIntensity = game::gWindDepositFightersIntensity.mfCurrent,
				.fWidth = game::gWindDepositFightersWidth.mfCurrent * ShipEffectScale(ShipType::kFighter, rPreviousPostRender.pController[i]),
				.fLengthMultiplier = game::gWindDepositFightersLengthMultiplier.mfCurrent,
			});
		}

		// The fade derives from the shared cooldown alone, so it holds at any delta, render interpolation included.
		if ((rCurrent.pBeamAreaLights[i].uuid.iValue != 0))
		{
			std::chrono::duration<float> fade = rPreviousPostRender.pNextBeamFireTimes[i] - deltaTime - (kFighterBeamCooldown - kFighterBeamFadeTime);
			SyncFighterBeam(rCurrentFrameInterpolate, rCurrent.pBeamAreaLights[i], giFighterBeamAreaLightTypeIndex, vecPosition, rCurrent.pVecBeamEnds[i], 0.5f * gFighterBeamWidth.mfCurrent, ShipEffectScale(ShipType::kFighter, rPreviousPostRender.pController[i]), fade / kFighterBeamFadeTime);
		}
#endif // BT_CLIENT
	}
}

void FightersInterpolate::AllocateAndCopy(FightersInterpolate& rCurrent, const FightersInterpolate& rPrevious)
{
	engine::ScopedCpuProfile scopedCpuProfile(game::kCpuTimerInterpolateAllocateAndCopyFighters);
	engine::AllocateAndCopyMembers(rCurrent, rPrevious);
}

void FightersPostRender::Transfer([[maybe_unused]] Frame& __restrict rFrame, [[maybe_unused]] const engine::CellStaticData& rStaticData)
{
	FightersInterpolate& rCurrentInterpolate = *rFrame.interpolate.pFighters;
	FightersPostRender& rCurrentPostRender = *rFrame.postRender.pFighters;

	engine::DestroySweep(rCurrentInterpolate, rCurrentPostRender, [&](int64_t i)
	{
		return rCurrentPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kTransfer;
	}, [&](int64_t i)
	{
		XMVECTOR vecPosition = rCurrentInterpolate.pVecPositions[i];

		TransferRequest request
		{
			.change = MakeTransfer(SpawnInfo
			{
				.vecPosition = vecPosition,
				.vecDirection = rCurrentInterpolate.pVecDirections[i],
				.vecVelocity = rCurrentPostRender.pVecVelocities[i],
				.alignment = rCurrentPostRender.pAlignments[i],
				.eController = rCurrentPostRender.pController[i],
				.orders = rCurrentPostRender.pOrders[i],
				.fHealth = rCurrentPostRender.pfHealths[i],
				.nextBeamFireTime = rCurrentPostRender.pNextBeamFireTimes[i],
				.arrivalGracePeriod = kArrivalGracePeriod,
				.fDeltaRotation = rCurrentInterpolate.pfDeltaRotations[i],
				.globalId = rCurrentPostRender.pGlobalIds[i],
				.clientGuid = rCurrentPostRender.pClientGuids[i],
				.flagshipGlobalId = rCurrentPostRender.pFlagshipGlobalIds[i],
				.fleetWantedCoordinate = rCurrentPostRender.pFleetWantedCoordinates[i],
				.uiPendingFleetWantedCoordinateTicks = rCurrentPostRender.puiPendingFleetWantedCoordinateTicks[i],
				.bTransfer = true,
			}),
		};
		if (!rFrame.postRender.PrepareTransferRequest(request)) [[unlikely]]
		{
			LOG(kDefault, kError, "Fighter Transfer capacity hit Tick: {} Source: ({},{}) Index: {} Position: {} Velocity: {} Direction: {} Health: {} Alignment: {} SourceCount: {} Pushed: {} Capacity: {}", rFrame.interpolate.iTick, rStaticData.coordinate.iQ, rStaticData.coordinate.iR, i, common::WbV2(vecPosition, 1), common::WbV2(rCurrentPostRender.pVecVelocities[i], 1), static_cast<int32_t>(request.iDirection), common::Wb(rCurrentPostRender.pfHealths[i], 1), rCurrentPostRender.pAlignments[i], rCurrentInterpolate.iCount, std::ssize(rFrame.postRender.transferRequests), rFrame.postRender.transferRequests.capacity());
			DEBUG_BREAK();
		}
		rFrame.postRender.PushTransferRequest(request);
	});
}

void FightersPostRender::Destroy([[maybe_unused]] Frame& __restrict rFrame, [[maybe_unused]] const engine::CellStaticData& rStaticData)
{
	FightersInterpolate& rCurrentInterpolate = *rFrame.interpolate.pFighters;
	FightersPostRender& rCurrentPostRender = *rFrame.postRender.pFighters;

	engine::DestroySweep(rCurrentInterpolate, rCurrentPostRender, [&](int64_t i)
	{
		return (rCurrentPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kDying) && !(rCurrentInterpolate.pDestroyedTimes[i] > std::chrono::duration<float>::zero());
	}, [&](int64_t i)
	{
		engine::MarkDestroy(rCurrentPostRender.pLifecycleFlags[i]);
	});
}

void FightersPostRender::Spawn([[maybe_unused]] Frame& __restrict rFrame, [[maybe_unused]] const engine::CellStaticData& rStaticData)
{
#if defined(BT_CLIENT)
	FightersInterpolate& rCurrentInterpolate = *rFrame.interpolate.pFighters;
	FightersPostRender& rCurrentPostRender = *rFrame.postRender.pFighters;

	for (int64_t i = 0; i < rCurrentInterpolate.iCount; ++i)
	{
		if ((rCurrentPostRender.pLifecycleFlags[i] & engine::LifecycleFlags::kDying) && rCurrentPostRender.pDestroyedExplosionTimes[i].count() <= 0.0f)
		{
			rCurrentPostRender.pDestroyedExplosionTimes[i] = kFighterDestroyExplosionInterval;

			float fPercent = rCurrentInterpolate.pDestroyedTimes[i] / kFighterDestroyTime;
			XMVECTOR vecDirection = XMVector3Normalize(rCurrentPostRender.pVecVelocities[i]);
			SpawnFighterExplosion(rFrame, rStaticData.coordinate, rCurrentInterpolate.pVecPositions[i], vecDirection, rCurrentPostRender.pController[i], fPercent);
		}
	}
#endif // BT_CLIENT
}

#if defined(BT_CLIENT)
void FightersInterpolate::ClientInitialize(Frame& rFrame, int64_t iIndex)
{
	FightersInterpolate& rFighters = *rFrame.interpolate.pFighters;

	rFighters.pWindTrails[iIndex] = {};
	engine::WindTrailsPostRender::Add(rFrame, rFighters.pWindTrails[iIndex],
	{
		.vecPosition = rFighters.pVecPositions[iIndex],
		.fIntensity = game::gWindDepositFightersIntensity.mfCurrent,
		.fWidth = game::gWindDepositFightersWidth.mfCurrent * ShipEffectScale(ShipType::kFighter, rFrame.postRender.pFighters->pController[iIndex]),
		.fLengthMultiplier = game::gWindDepositFightersLengthMultiplier.mfCurrent,
	});

	// A transfer arrival carries the cooldown but draws no beam until its next shot.
	rFighters.pBeamAreaLights[iIndex] = {};
	rFighters.pVecBeamEnds[iIndex] = XMVectorZero();
}

void FightersInterpolate::ClientInitializeAll(Frame& rFrame)
{
	FightersInterpolate& rFighters = *rFrame.interpolate.pFighters;
	for (int64_t i = 0; i < rFighters.iCount; ++i)
	{
		if (rFighters.pDestroyedTimes[i].count() >= 0.0f)
		{
			continue;
		}
		ClientInitialize(rFrame, i);
	}
}
#endif // BT_CLIENT

bool FightersPostRender::Spawn(Frame& __restrict rFrame, const SpawnInfo& rInfo)
{
	// A fighter outside its own cell is a bug, not gameplay.
	ASSERT(engine::IsInsideCell(rInfo.vecPosition));

	FightersInterpolate& rCurrentInterpolate = *rFrame.interpolate.pFighters;
	FightersPostRender& rCurrentPostRender = *rFrame.postRender.pFighters;

	common::ValidateVector<true >(rInfo.vecPosition);
	common::ValidateVector<false>(rInfo.vecDirection);
	common::ValidateVector<false>(rInfo.vecVelocity);

	[[maybe_unused]] auto [iIndex, newId] = engine::AddIndexableElement(rCurrentInterpolate, rCurrentPostRender, rFrame.postRender);

	XMVECTOR vecPosition = rInfo.bTransfer ? rInfo.vecPosition : XMVectorSetZ(rInfo.vecPosition, EffectiveShipFlightHeight(ShipType::kFighter, rInfo.eController));
	rCurrentInterpolate.pVecPositions[iIndex] = vecPosition;
	rCurrentInterpolate.pVecDirections[iIndex] = rInfo.vecDirection;
	rCurrentInterpolate.pDestroyedTimes[iIndex] = std::chrono::duration<float>(-1.0f); // Sentinel: -1.0f = not exploding
	rCurrentInterpolate.pfDeltaRotations[iIndex] = rInfo.fDeltaRotation;
#if defined(BT_CLIENT)
	rCurrentInterpolate.pAnimationTimes[iIndex] = std::chrono::duration<float>::zero();
#endif

	rCurrentInterpolate.pPushers[iIndex] = {};
	engine::PushersPostRender::Add(rFrame, rCurrentInterpolate.pPushers[iIndex]);

	// ClientInitialize reads the row's controller to size its wind trail.
	rCurrentPostRender.pController[iIndex] = rInfo.eController;
#if defined(BT_CLIENT)
	FightersInterpolate::ClientInitialize(rFrame, iIndex);
#endif

	// Generate the missile-homing registry ID with one frame UUID after the pusher ID, preserving per-spawn UUID
	// order for replay.
	rCurrentInterpolate.pRegistryIds[iIndex] = engine::registry_id_t::Generate(rFrame.postRender);

	rCurrentPostRender.pOrders[iIndex] = rInfo.orders;
	// Flags describe reactions to the previous frame, so each spawned row starts from defaults. Entering a cell is a
	// fresh spawn for navigation, cross-cell transfers included: a flagship navigates to an island destination and every
	// other row starts roaming. Genuine fleet launches ignore capital-ship blockers until clear in the spawn cell.
	ShipFlags_t spawnFlags {};
	SetNavigationDirection(spawnFlags, (rInfo.orders & ShipOrders::kIsFlagship) ? 6i64 : -1i64);
	spawnFlags.Set(ShipFlags::kLaunching, !rInfo.bTransfer && rInfo.eController == ShipController::kFleet);
	rCurrentPostRender.pFlags[iIndex] = spawnFlags;
	rCurrentPostRender.pVecVelocities[iIndex] = rInfo.bTransfer ? rInfo.vecVelocity : XMVectorSetZ(rInfo.vecVelocity, 0.0f);
	rCurrentPostRender.pVecDamageDirections[iIndex] = XMVectorZero();
	rCurrentPostRender.pfHealths[iIndex] = rInfo.bTransfer ? rInfo.fHealth : kfFighterHealth;
#if defined(BT_CLIENT)
	rCurrentPostRender.pDestroyedExplosionTimes[iIndex] = std::chrono::duration<float>::zero();
#endif
	rCurrentPostRender.pNextBeamFireTimes[iIndex] = rInfo.nextBeamFireTime;
	rCurrentPostRender.pAlignments[iIndex] = rInfo.alignment;
	rCurrentPostRender.pArrivalGracePeriods[iIndex] = rInfo.arrivalGracePeriod;
	rCurrentPostRender.pGlobalIds[iIndex] = rInfo.globalId;
	rCurrentPostRender.pClientGuids[iIndex] = rInfo.clientGuid;
	rCurrentPostRender.pFlagshipGlobalIds[iIndex] = rInfo.flagshipGlobalId;
	rCurrentPostRender.pFleetWantedCoordinates[iIndex] = rInfo.fleetWantedCoordinate;
	rCurrentPostRender.puiPendingFleetWantedCoordinateTicks[iIndex] = rInfo.uiPendingFleetWantedCoordinateTicks;
	rCurrentPostRender.pCellChangeTimers[iIndex] = std::chrono::duration<float>(15.0f + common::Random<10.0f>(rFrame.postRender.randomEngine));
	rCurrentPostRender.pVecAiDirections[iIndex] = rInfo.vecDirection;
	rCurrentPostRender.pVecIslandDestinations[iIndex] = XMVectorZero();
	rCurrentPostRender.pVecVeerOffPoints[iIndex] = XMVectorZero();
	// Registry ids are per cell, so a transfer arrival starts without a kept target too.
	rCurrentPostRender.pRegistryTargets[iIndex] = {};
#if defined(BT_CLIENT)
	rCurrentPostRender.pVecDebugNavigationWaypoints[iIndex] = XMVectorZero();
#endif // BT_CLIENT

	// Sync owned objects after Add()
	SyncFighter(rFrame.interpolate, rCurrentInterpolate.pPushers[iIndex], vecPosition, rInfo.eController);

	return true;
}

void FightersPostRender::Update([[maybe_unused]] Frame& __restrict rFrame, [[maybe_unused]] const Frame& __restrict rPreviousFrame, [[maybe_unused]] const engine::CellStaticData& rStaticData)
{
	engine::ScopedCpuProfile scopedCpuProfile(game::kCpuTimerPostRenderUpdateFighters);

	FightersPostRender& __restrict rCurrent = *rFrame.postRender.pFighters;
	FightersInterpolate& rCurrentInterpolate = *rFrame.interpolate.pFighters;
	const FightersPostRender& rPrevious = *rPreviousFrame.postRender.pFighters;
	const FightersInterpolate& rPreviousInterpolate = *rPreviousFrame.interpolate.pFighters;
	std::chrono::duration<float> deltaTime(rFrame.interpolate.fDeltaTime);

	FleetBoard fleetBoard(rPreviousFrame);
	NavRectangleBoard navRectangleBoard(rPreviousFrame, ShipType::kFighter);
	engine::CellElevationSampler elevationSampler = engine::gpIslandTerrain->MakeCellElevationSampler(rStaticData);
	float fDeltaTime = deltaTime.count();
	NavigationBlockerBoard blockerBoard(rPreviousFrame, rStaticData, fDeltaTime);
	std::span<const NavigationBlockerBoard::Blocker> blockers(blockerBoard.mBlockers.mpData, static_cast<size_t>(blockerBoard.miBlockerCount));
	float fMaximumDeltaSpeed = kfFighterVerticalAcceleration * fDeltaTime;
	float fCaptureDistance = fMaximumDeltaSpeed * fDeltaTime;
	float fTickLookaheadFraction = fDeltaTime / kfFighterBlockerLookaheadTime;

	for (int64_t i = 0; i < rCurrent.iCount; ++i)
	{
		// Load from PostRender (static fields copied via memcpy in AllocateAndCopy)
		ShipFlags_t flags = rPrevious.pFlags[i];
		engine::LifecycleFlags_t lifecycleFlags = rPrevious.pLifecycleFlags[i];
		XMVECTOR vecVelocity = rPrevious.pVecVelocities[i];
		float fVerticalSpeed = XMVectorGetZ(vecVelocity);
		// Strip Z before horizontal movement, pusher push, and terrain bounce so 3D length scaling never couples vertical speed into horizontal speed.
		vecVelocity = XMVectorSetZ(vecVelocity, 0.0f);
		float fHealth = rPrevious.pfHealths[i];
#if defined(BT_CLIENT)
		std::chrono::duration<float> destroyedExplosionTime = rPrevious.pDestroyedExplosionTimes[i] - deltaTime;
#endif
		std::chrono::duration<float> nextBeamFireTime = rPrevious.pNextBeamFireTimes[i] - deltaTime;
		std::chrono::duration<float> arrivalGracePeriod = std::max(std::chrono::duration<float>::zero(), rPrevious.pArrivalGracePeriods[i] - deltaTime);
		engine::GridCoord fleetWantedCoordinate = rPrevious.pFleetWantedCoordinates[i];
		int64_t iPendingFleetWantedCoordinateTicks = rPrevious.puiPendingFleetWantedCoordinateTicks[i];
		std::chrono::duration<float> cellChangeTimer = rPrevious.pCellChangeTimers[i];
		XMVECTOR vecAiDirection = rPrevious.pVecAiDirections[i];
		XMVECTOR vecIslandDestination = rPrevious.pVecIslandDestinations[i];
		XMVECTOR vecVeerOffPoint = rPrevious.pVecVeerOffPoints[i];
		engine::registry_id_t registryTarget = rPrevious.pRegistryTargets[i];
		int64_t iNavigationDirection = GetNavigationDirection(flags);
		int64_t iNavigationWaypointIndex = GetNavigationWaypointIndex(flags);

		float fDeltaRotation = rPreviousInterpolate.pfDeltaRotations[i];
		XMVECTOR vecPosition = rCurrentInterpolate.pVecPositions[i];
		XMVECTOR vecDirection = rCurrentInterpolate.pVecDirections[i];

#if defined(BT_CLIENT)
		if constexpr (kbDebugRender)
		{
			// ComputeNavigation overwrites the debug waypoint only on a recompute tick, so carry it forward here.
			rCurrent.pVecDebugNavigationWaypoints[i] = rPrevious.pVecDebugNavigationWaypoints[i];
		}

		// The fade has ended; the cooldown exceeds the fade, so the light is gone before the next shot.
		if (nextBeamFireTime <= kFighterBeamCooldown - kFighterBeamFadeTime)
		{
			engine::ReleaseIndexableElementAndClearHandle(rFrame, rCurrentInterpolate.pBeamAreaLights[i]);
		}
#endif // BT_CLIENT

		CountdownPendingOrders(iPendingFleetWantedCoordinateTicks);
		float fPositionCorrectionX = 0.0f;

		if (!(lifecycleFlags & engine::LifecycleFlags::kDying)) [[likely]]
		{
			if (arrivalGracePeriod <= std::chrono::duration<float>::zero())
			{
				if (rPrevious.pController[i] == ShipController::kFleet && !(rPrevious.pOrders[i] & ShipOrders::kSeekAndDestroy))
				{
					// Patrol. A Seek and Destroy tick may have set kNoAiDirection.
					flags.Set(ShipFlags::kNoAiDirection, false);
					ShipTactic tactic = ChooseFighterFleetTactic(rPreviousFrame, rStaticData, fleetBoard.Find(rPrevious.pFlagshipGlobalIds[i]), rPrevious.pGlobalIds[i], rPreviousInterpolate.pRegistryIds[i], vecPosition, navRectangleBoard, rPrevious.pAlignments[i], rPrevious.pOrders[i], flags, vecVeerOffPoint, registryTarget);
					if (tactic.bHasDestination)
					{
						// A tactic tick leaves the row roaming, so the next navigation tick re-steers by roaming or changes
						// mode and recomputes its path; no cached path direction survives.
						AimAiDirection(XMVectorSubtract(tactic.vecDestination, vecPosition), vecAiDirection);
						iNavigationDirection = -1;
					}
					else
					{
						ComputeNavigation(rFrame, rPreviousFrame, rStaticData, {.eType = ShipType::kFighter, .iRow = i}, vecPosition, navRectangleBoard, fleetWantedCoordinate, iPendingFleetWantedCoordinateTicks, rPrevious.pOrders[i], iNavigationDirection, iNavigationWaypointIndex, vecAiDirection, vecIslandDestination, cellChangeTimer);
					}
					bool bAligning = !IsWithinHeadingCone(vecDirection, vecAiDirection);
					fDeltaRotation = SteerHeading(vecDirection, vecAiDirection, kFighterMovement);
					HeadingMovementConstants movement = kFighterMovement;
					if (tactic.fMaximumSpeed != 0.0f)
					{
						movement.fMaximumSpeed = tactic.fMaximumSpeed;
					}
					ApplyHeadingMovement(vecDirection, flags, !bAligning, deltaTime, movement, vecVelocity);
				}
				else if (rPrevious.pController[i] == ShipController::kFleet)
				{
					// Seek and Destroy, in any cell: attack, or with no enemy idle in place under drag, ignoring the flagship
					// and the fleet's wanted cell. The row stays roaming, so a switch back to Patrol recomputes its path.
					ShipTactic tactic {};
					bool bHasTactic = ChooseAttackTactic(rPreviousFrame, rStaticData, vecPosition, rPreviousInterpolate.pRegistryIds[i], navRectangleBoard, rPrevious.pAlignments[i], rPrevious.pOrders[i], rPrevious.pFlagshipGlobalIds[i], flags, vecVeerOffPoint, registryTarget, tactic);
					iNavigationDirection = -1;
					// The stored wanted heading feeds the heading capture, which kNoAiDirection gates while idle, and the fleet
					// cone test in AvoidTerrain, which reads it ungated.
					flags.Set(ShipFlags::kNoAiDirection, !bHasTactic);
					fDeltaRotation = 0.0f;
					bool bAccelerate = false;
					if (bHasTactic)
					{
						AimAiDirection(XMVectorSubtract(tactic.vecDestination, vecPosition), vecAiDirection);
						bAccelerate = IsWithinHeadingCone(vecDirection, vecAiDirection);
						fDeltaRotation = SteerHeading(vecDirection, vecAiDirection, kFighterMovement);
					}
					ApplyHeadingMovement(vecDirection, flags, bAccelerate, deltaTime, kFighterMovement, vecVelocity);
				}
				else
				{
					ShipTactic tactic {};
					if (!ChooseAttackTactic(rPreviousFrame, rStaticData, vecPosition, rPreviousInterpolate.pRegistryIds[i], navRectangleBoard, rPrevious.pAlignments[i], rPrevious.pOrders[i], rPrevious.pFlagshipGlobalIds[i], flags, vecVeerOffPoint, registryTarget, tactic))
					{
						// No enemy in the cell: return to an island.
						tactic.vecDestination = ComputeReturnDestination(rStaticData, ShipTypeClearanceTier(ShipType::kFighter), vecPosition, false, XMVectorZero(), navRectangleBoard, flags, tactic.bHasDestination);
					}
					// The stored wanted heading feeds only the heading capture, which kNoAiDirection gates while there is no destination.
					flags.Set(ShipFlags::kNoAiDirection, !tactic.bHasDestination);
					fDeltaRotation = 0.0f;
					if (tactic.bHasDestination)
					{
						AimAiDirection(XMVectorSubtract(tactic.vecDestination, vecPosition), vecAiDirection);
						fDeltaRotation = SteerHeading(vecDirection, vecAiDirection, kFighterMovement);
					}
					ApplyHeadingMovement(vecDirection, flags, true, deltaTime, kFighterMovement, vecVelocity);
				}
			}
			ApplyPusherPush(rFrame, rCurrentInterpolate.pPushers[i], XMVectorGetZ(vecPosition), kfFighterMaxPusherPushVelocity, vecVelocity, fPositionCorrectionX, engine::PusherFlags::kTypeObstacle);
		}
		else
		{
			vecVelocity = XMVectorSetZ(XMVectorScale(XMVectorNegate(rPrevious.pVecDamageDirections[i]), kfDeathKnockbackSpeed), 0.0f);
		}

		if (lifecycleFlags & engine::LifecycleFlags::kDying)
		{
			ApplyTerrainBounce(rStaticData, {.eType = ShipType::kFighter, .iRow = i}, rPreviousInterpolate.pVecPositions[i], rCurrentInterpolate.pVecPositions[i], vecDirection, deltaTime, fDeltaRotation, vecVelocity);
		}
		rCurrentInterpolate.pVecPositions[i] = XMVectorSetX(rCurrentInterpolate.pVecPositions[i], XMVectorGetX(rCurrentInterpolate.pVecPositions[i]) + fPositionCorrectionX);
		if (!(lifecycleFlags & engine::LifecycleFlags::kDying))
		{
			XMVECTOR vecPostCorrectionPosition = rCurrentInterpolate.pVecPositions[i];
			float fEffectiveFlightHeight = EffectiveShipFlightHeight(ShipType::kFighter, rPrevious.pController[i]);
			float fCurrentElevation = elevationSampler.Sample(vecPostCorrectionPosition);

			float fBlockerFloor = -std::numeric_limits<float>::max();
			float fBlockerLookaheadHeight = -std::numeric_limits<float>::max();
			bool bInsideBlocker = false;
			if (!blockers.empty())
			{
				const engine::CollisionHitbox& rFighterShapeHitbox = gShipHitboxShapes[std::to_underlying(ShipType::kFighter)][std::to_underlying(rPrevious.pController[i])].hitbox;
				XMFLOAT3A f3Start {XMVectorGetX(vecPostCorrectionPosition), XMVectorGetY(vecPostCorrectionPosition), 0.0f};
				float fFighterVelocityX = XMVectorGetX(vecVelocity);
				float fFighterVelocityY = XMVectorGetY(vecVelocity);
				for (const NavigationBlockerBoard::Blocker& rBlocker : blockers)
				{
					if (rBlocker.locator.eType == ShipType::kFighter && rBlocker.locator.iRow == i)
					{
						continue;
					}

					XMFLOAT3A f3Delta
					{
						kfFighterBlockerLookaheadTime * (fFighterVelocityX - rBlocker.f2Velocity.x),
						kfFighterBlockerLookaheadTime * (fFighterVelocityY - rBlocker.f2Velocity.y),
						0.0f,
					};
					float fEnter = 0.0f;
					float fExit = 1.0f;
					if (common::ClipSegmentToPrism(f3Start, f3Delta, rBlocker.pf2Box, 0.0f, 0.0f, fEnter, fExit))
					{
						if (fEnter == 0.0f)
						{
							bInsideBlocker = true;
						}
						float fClearanceHeight = rBlocker.fTopZ - rFighterShapeHitbox.fMinimumZ + kfFighterBlockerVerticalMargin;
						fBlockerLookaheadHeight = std::max(fBlockerLookaheadHeight, fClearanceHeight);
						if (fEnter <= fTickLookaheadFraction)
						{
							fBlockerFloor = std::max(fBlockerFloor, fClearanceHeight);
						}
					}
				}
			}
			if (flags & ShipFlags::kLaunching)
			{
				if (bInsideBlocker)
				{
					fBlockerFloor = -std::numeric_limits<float>::max();
					fBlockerLookaheadHeight = -std::numeric_limits<float>::max();
				}
				else
				{
					flags.Set(ShipFlags::kLaunching, false);
				}
			}

			float fCurrentFloor = std::max({fEffectiveFlightHeight, fCurrentElevation + kfBaseHeightMeters, fBlockerFloor});
			float fHeight = XMVectorGetZ(vecPostCorrectionPosition);
			if (fHeight <= fCurrentFloor)
			{
				fHeight = fCurrentFloor;
				rCurrentInterpolate.pVecPositions[i] = XMVectorSetZ(vecPostCorrectionPosition, fCurrentFloor);
				fVerticalSpeed = std::max(fVerticalSpeed, 0.0f);
			}

			float fMaximumSampledElevation = fCurrentElevation;
			for (int64_t j = 1; j <= kiFighterTerrainLookaheadSamples; ++j)
			{
				float fSampleTime = (static_cast<float>(j) / static_cast<float>(kiFighterTerrainLookaheadSamples)) * kfFighterTerrainLookaheadTime;
				XMVECTOR vecProbePosition = XMVectorMultiplyAdd(XMVectorReplicate(fSampleTime), vecVelocity, vecPostCorrectionPosition);
				fMaximumSampledElevation = std::max(fMaximumSampledElevation, elevationSampler.Sample(vecProbePosition));
			}

			float fTargetHeight = std::max({fEffectiveFlightHeight, fMaximumSampledElevation + kfBaseHeightMeters, fBlockerLookaheadHeight});
			float fHeightGap = fTargetHeight - fHeight;
			float fDesiredSpeed = 0.0f;
			if (std::abs(fHeightGap) <= fCaptureDistance)
			{
				fDesiredSpeed = fHeightGap / fDeltaTime;
			}
			else
			{
				// Offset desired braking speed by half a tick's speed step to match discrete-tick deceleration toward fTargetHeight.
				float fBrakingSpeed = std::min(kfFighterClimbRate, std::sqrt(2.0f * kfFighterVerticalAcceleration * std::abs(fHeightGap)) - 0.5f * fMaximumDeltaSpeed);
				fDesiredSpeed = fHeightGap > 0.0f ? fBrakingSpeed : -fBrakingSpeed;
			}
			fVerticalSpeed = common::ClampMagnitude(fVerticalSpeed + common::ClampMagnitude(fDesiredSpeed - fVerticalSpeed, fMaximumDeltaSpeed), kfFighterClimbRate);
			// Prevent next-tick linear render interpolation from descending below the blocker floor.
			if (fHeight + fVerticalSpeed * fDeltaTime < fBlockerFloor)
			{
				fVerticalSpeed = std::max(fVerticalSpeed, 0.0f);
			}
			vecVelocity = XMVectorSetZ(vecVelocity, fVerticalSpeed);
		}
		else
		{
			vecVelocity = XMVectorSetZ(vecVelocity, 0.0f);
		}

		// Navigation and terrain bounce share one acceleration-limited step per tick.
		fDeltaRotation = RampHeadingTurnRate(rPreviousInterpolate.pfDeltaRotations[i], fDeltaRotation, deltaTime, kFighterMovement);

		SetNavigationDirection(flags, iNavigationDirection);
		SetNavigationWaypointIndex(flags, iNavigationWaypointIndex);
		rCurrent.pFlags[i] = flags;
		rCurrent.pVecVelocities[i] = vecVelocity;
		rCurrent.pfHealths[i] = fHealth;
#if defined(BT_CLIENT)
		rCurrent.pDestroyedExplosionTimes[i] = destroyedExplosionTime;
#endif
		rCurrent.pNextBeamFireTimes[i] = nextBeamFireTime;
		rCurrent.pArrivalGracePeriods[i] = arrivalGracePeriod;
		rCurrent.pFleetWantedCoordinates[i] = fleetWantedCoordinate;
		rCurrent.puiPendingFleetWantedCoordinateTicks[i] = static_cast<uint8_t>(iPendingFleetWantedCoordinateTicks);
		rCurrent.pCellChangeTimers[i] = cellChangeTimer;
		rCurrent.pVecAiDirections[i] = vecAiDirection;
		rCurrent.pVecIslandDestinations[i] = vecIslandDestination;
		rCurrent.pVecVeerOffPoints[i] = vecVeerOffPoint;
		rCurrent.pRegistryTargets[i] = registryTarget;

		rCurrentInterpolate.pfDeltaRotations[i] = fDeltaRotation;
	}

	AvoidTerrain<ShipType::kFighter>(rFrame, rPreviousFrame, rStaticData);
}

bool FightersInterpolate::LogDifferences(const FightersInterpolate& rOther) const
{
	common::ScopedLogDifferenceContext context("FightersInterpolate");
	bool bEqual = true;
	bEqual &= Collection::LogDifferences(rOther);

	for (int64_t i = 0; i < std::min(iCount, rOther.iCount); ++i)
	{
		bEqual &= common::LogDifference<"pVecPositions">(i, pVecPositions[i], rOther.pVecPositions[i]);
		bEqual &= common::LogDifference<"pVecDirections">(i, pVecDirections[i], rOther.pVecDirections[i]);
		bEqual &= common::LogDifference<"pDestroyedTimes">(i, pDestroyedTimes[i], rOther.pDestroyedTimes[i]);
		bEqual &= common::LogDifference<"pPushers">(i, pPushers[i], rOther.pPushers[i]);
		bEqual &= common::LogDifference<"pRegistryIds">(i, pRegistryIds[i], rOther.pRegistryIds[i]);
		bEqual &= common::LogDifference<"pfDeltaRotations">(i, pfDeltaRotations[i], rOther.pfDeltaRotations[i]);
	}

	return bEqual;
}

bool FightersPostRender::LogDifferences(const FightersPostRender& rOther) const
{
	common::ScopedLogDifferenceContext context("FightersPostRender");
	bool bEqual = true;
	bEqual &= Collection::LogDifferences(rOther);

	for (int64_t i = 0; i < std::min(iCount, rOther.iCount); ++i)
	{
		bEqual &= common::LogDifference<"pIds">(i, pIds[i].uuid.iValue, rOther.pIds[i].uuid.iValue);
		bEqual &= common::LogDifference<"pLifecycleFlags">(i, pLifecycleFlags[i], rOther.pLifecycleFlags[i]);
		bEqual &= common::LogDifference<"pController">(i, std::to_underlying(pController[i]), std::to_underlying(rOther.pController[i]));
		bEqual &= common::LogDifference<"pOrders">(i, pOrders[i], rOther.pOrders[i]);
		bEqual &= common::LogDifference<"pFlags">(i, pFlags[i], rOther.pFlags[i]);
		bEqual &= common::LogDifference<"pVecVelocities">(i, pVecVelocities[i], rOther.pVecVelocities[i]);
		bEqual &= common::LogDifference<"pVecDamageDirections">(i, pVecDamageDirections[i], rOther.pVecDamageDirections[i]);
		bEqual &= common::LogDifference<"pfHealths">(i, pfHealths[i], rOther.pfHealths[i]);
		bEqual &= common::LogDifference<"pNextBeamFireTimes">(i, pNextBeamFireTimes[i], rOther.pNextBeamFireTimes[i]);
		bEqual &= common::LogDifference<"pAlignments">(i, pAlignments[i], rOther.pAlignments[i]);
		bEqual &= common::LogDifference<"pArrivalGracePeriods">(i, pArrivalGracePeriods[i], rOther.pArrivalGracePeriods[i]);
		bEqual &= common::LogDifference<"pGlobalIds">(i, pGlobalIds[i], rOther.pGlobalIds[i]);
		bEqual &= common::LogDifference<"pFlagshipGlobalIds">(i, pFlagshipGlobalIds[i], rOther.pFlagshipGlobalIds[i]);
		bEqual &= common::LogDifference<"pFleetWantedCoordinates.iQ">(i, pFleetWantedCoordinates[i].iQ, rOther.pFleetWantedCoordinates[i].iQ);
		bEqual &= common::LogDifference<"pFleetWantedCoordinates.iR">(i, pFleetWantedCoordinates[i].iR, rOther.pFleetWantedCoordinates[i].iR);
		bEqual &= common::LogDifference<"puiPendingFleetWantedCoordinateTicks">(i, puiPendingFleetWantedCoordinateTicks[i], rOther.puiPendingFleetWantedCoordinateTicks[i]);
		bEqual &= common::LogDifference<"pCellChangeTimers">(i, pCellChangeTimers[i], rOther.pCellChangeTimers[i]);
		bEqual &= common::LogDifference<"pVecAiDirections">(i, pVecAiDirections[i], rOther.pVecAiDirections[i]);
		bEqual &= common::LogDifference<"pVecIslandDestinations">(i, pVecIslandDestinations[i], rOther.pVecIslandDestinations[i]);
		bEqual &= common::LogDifference<"pVecVeerOffPoints">(i, pVecVeerOffPoints[i], rOther.pVecVeerOffPoints[i]);
		bEqual &= common::LogDifference<"pRegistryTargets">(i, pRegistryTargets[i].uuid.iValue, rOther.pRegistryTargets[i].uuid.iValue);
	}

	return bEqual;
}

} // namespace game
