#if defined(BT_CLIENT)

#include "ParticleManager.h"

#include "Ui/ExplosionWrappersBase.h"
#include "Ui/LightingWrappersBase.h"

namespace engine
{

ParticleManager::ParticleManager()
: common::Singleton<ParticleManager>(gpParticleManager, this)
{
	ScopedBootTimer scopedBootTimer(kBootTimerParticleManager);
}

void ParticleManager::Spawn(shaders::ParticlesSpawnLayout& rParticlesSpawnLayout, shaders::ParticleLayout layout, common::crc_t uiTextureCrc)
{
	// Cull before locking: both checks use the by-value layout and immutable camera rect, so culled spawns do not take mSpawnMutex during
	// parallel dispatch.
	if (layout.f4Position.x < engine::gpCamera->mf4RenderVisibleArea.x || layout.f4Position.x > engine::gpCamera->mf4RenderVisibleArea.z || layout.f4Position.y > engine::gpCamera->mf4RenderVisibleArea.y || layout.f4Position.y < engine::gpCamera->mf4RenderVisibleArea.w)
	{
		return;
	}

	if (layout.fVisibleIntensity <= 0.0f)
	{
		return;
	}

	std::lock_guard<std::mutex> lock(gpParticleManager->mSpawnMutex);

	if (rParticlesSpawnLayout.iCount == shaders::kiMaxParticlesSpawn)
	{
		DEBUG_BREAK();
		return;
	}

	layout.iCookie = static_cast<int32_t>(gpTextureManager->mTextureDescriptors.CrcToIndex(uiTextureCrc));
	layout.fSpawnIntensity = layout.fVisibleIntensity;
	rParticlesSpawnLayout.pParticles[rParticlesSpawnLayout.iCount] = layout;
	++rParticlesSpawnLayout.iCount;
}

void ParticleManager::SpawnFlipbook(const shaders::FlipbookParticleLayout& rLayout)
{
	std::lock_guard<std::mutex> lock(gpParticleManager->mSpawnMutex);

	if (gpParticleManager->miStagedFlipbookCount == kiMaxFlipbookParticlesSpawn)
	{
		DEBUG_BREAK();
		return;
	}

	gpParticleManager->mpStagedFlipbookParticles[gpParticleManager->miStagedFlipbookCount] =
	{
		.layout = rLayout,
		.basisCoordinate = engine::gpCamera->mBasisCoordinate,
	};
	++gpParticleManager->miStagedFlipbookCount;
}

void ParticleManager::RenderGlobal(int64_t iCommandBuffer, std::chrono::duration<double> currentTime)
{
	shaders::GlobalLayout& rGlobalLayout = *reinterpret_cast<shaders::GlobalLayout*>(&gpBufferManager->mGlobalLayoutUniformBuffers.at(iCommandBuffer).mpMappedMemory[0]);
	shaders::ParticlesSpawnLayout& rLongParticlesSpawnLayout = *reinterpret_cast<shaders::ParticlesSpawnLayout*>(&gpBufferManager->mLongParticlesSpawnStorageBuffers.at(iCommandBuffer).mpMappedMemory[0]);
	shaders::ParticlesSpawnLayout& rSquareParticlesSpawnLayout = *reinterpret_cast<shaders::ParticlesSpawnLayout*>(&gpBufferManager->mSquareParticlesSpawnStorageBuffers.at(iCommandBuffer).mpMappedMemory[0]);

	float fStretchVelocityStart = 1.0f;
	float fStretchVelocityEnd = 10.0f;
	rGlobalLayout.fParticlesStretchVelocityStart = fStretchVelocityStart;
	rGlobalLayout.fParticlesStretchVelocityMultiplier = 2.0f;
	// Compute the stretch-range reciprocal once on the CPU; it is invariant across shader invocations.
	rGlobalLayout.fParticlesStretchRangeInverse = 1.0f / (fStretchVelocityEnd - fStretchVelocityStart);

	rLongParticlesSpawnLayout.iCount = mLongParticlesSpawnLayout.iCount;
	std::memcpy(&rLongParticlesSpawnLayout.pParticles[0], &mLongParticlesSpawnLayout.pParticles[0], rLongParticlesSpawnLayout.iCount * sizeof(shaders::ParticleLayout));
	mLongParticlesSpawnLayout.iCount = 0;

	rSquareParticlesSpawnLayout.iCount = mSquareParticlesSpawnLayout.iCount;
	std::memcpy(&rSquareParticlesSpawnLayout.pParticles[0], &mSquareParticlesSpawnLayout.pParticles[0], rSquareParticlesSpawnLayout.iCount * sizeof(shaders::ParticleLayout));
	mSquareParticlesSpawnLayout.iCount = 0;

	// Live particles and this iteration's staged spawns are in the previous camera cell's frame; a camera cell change
	// shifts them in the update pass. Written every call because each command buffer has its own global uniform.
	static RetainedAreaBasis sRetainedAreaBasis {};
	XMFLOAT2 f2Shift = sRetainedAreaBasis.Advance(engine::gpCamera->mBasisCoordinate);
	rGlobalLayout.f2ParticlesBasisShift.x = f2Shift.x;
	rGlobalLayout.f2ParticlesBasisShift.y = f2Shift.y;

	float fDeltaTime = mbReset ? 0.0f : static_cast<float>(std::max(0.0, (currentTime - mLastUpdateTime).count()));
	mLastUpdateTime = currentTime;
	rGlobalLayout.fParticlesDeltaTime = fDeltaTime;

	rLongParticlesSpawnLayout.iReset = mbReset ? 1 : 0;
	rSquareParticlesSpawnLayout.iReset = mbReset ? 1 : 0;

	if (mbReset)
	{
		miActiveFlipbookCount = 0;
		miStagedFlipbookCount = 0;
	}
	else
	{
		// Preserve relative draw order for overlapping premultiplied-alpha flipbooks via in-place compaction.
		int64_t iWriteIndex = 0;
		for (int64_t i = 0; i < miActiveFlipbookCount; ++i)
		{
			shaders::FlipbookParticleLayout& rParticle = mpActiveFlipbookParticles[i];
			rParticle.f4Position.x += f2Shift.x;
			rParticle.f4Position.y += f2Shift.y;
			rParticle.fAge += fDeltaTime;

			float fDuration = std::max(gExplosionFlipbookDuration.mfCurrent * rParticle.fTimePercent, 0.01f);
			if (fDeltaTime > 0.0f && rParticle.fAge >= fDuration)
			{
				continue;
			}

			if (iWriteIndex != i)
			{
				mpActiveFlipbookParticles[iWriteIndex] = rParticle;
			}
			++iWriteIndex;
		}
		miActiveFlipbookCount = iWriteIndex;

		for (int64_t i = 0; i < miStagedFlipbookCount && miActiveFlipbookCount < kiMaxFlipbookParticles; ++i)
		{
			const StagedFlipbookParticle& rStaged = mpStagedFlipbookParticles[i];
			shaders::FlipbookParticleLayout particle = rStaged.layout;
			XMFLOAT2 f2StagedShift = MakeRenderBasis(rStaged.basisCoordinate, engine::gpCamera->mBasisCoordinate).f2Offset;
			particle.f4Position.x += f2StagedShift.x;
			particle.f4Position.y += f2StagedShift.y;
			particle.f4Position.w = 1.0f;
			particle.fAge = 0.0f;
			mpActiveFlipbookParticles[miActiveFlipbookCount] = particle;
			++miActiveFlipbookCount;
		}
		miStagedFlipbookCount = 0;
	}
	mbReset = false;

	if (miActiveFlipbookCount > 0)
	{
		auto [pBuffer, iCapacity] = gpBufferManager->GetDynamicStorageBuffer<shaders::FlipbookParticleLayout>(kuiFlipbookCrc, kBufferMain, iCommandBuffer);
		ASSERT(miActiveFlipbookCount <= iCapacity);
		std::copy(std::begin(mpActiveFlipbookParticles), std::begin(mpActiveFlipbookParticles) + miActiveFlipbookCount, pBuffer);
	}

	common::crc_t uiFlipbookCrc = TextureManager::kpExplosionFlipbookStyles[gExplosionFlipbookTextureIndex.GetIndex()].crc;
	bool bFlipbookTextureReady = gpTextureManager->mTextureMap.at(uiFlipbookCrc).mVkImage != VK_NULL_HANDLE;
	bool bDepositLighting = gbLightingRefreshFrame && gpIsolatedLightingDeposit == nullptr && bFlipbookTextureReady
	                     && gExplosionFlipbookLightingArea.mfCurrent > 0.0f && gExplosionFlipbookLightingIntensity.mfCurrent > 0.0f;

	gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineFlipbookParticles].at(kuiFlipbookCrc)->WriteIndirectBuffer(iCommandBuffer, bFlipbookTextureReady ? miActiveFlipbookCount : 0);
	gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineFlipbookParticlesLighting].at(kuiFlipbookCrc)->WriteIndirectBuffer(iCommandBuffer, bDepositLighting ? miActiveFlipbookCount : 0);
}

void ParticleManager::DiscardStagedSpawns()
{
	mLongParticlesSpawnLayout.iCount = 0;
	mSquareParticlesSpawnLayout.iCount = 0;
	miStagedFlipbookCount = 0;
}

} // namespace engine

#endif // BT_CLIENT
