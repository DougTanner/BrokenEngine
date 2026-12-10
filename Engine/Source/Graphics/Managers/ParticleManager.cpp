#if defined(BT_CLIENT)

#include "ParticleManager.h"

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
	// Cull before locking: this check uses the layout and immutable camera rect, so culled spawns do not take mSpawnMutex during
	// parallel dispatch.
	if (rLayout.f4Position.x < engine::gpCamera->mf4RenderVisibleArea.x || rLayout.f4Position.x > engine::gpCamera->mf4RenderVisibleArea.z || rLayout.f4Position.y > engine::gpCamera->mf4RenderVisibleArea.y || rLayout.f4Position.y < engine::gpCamera->mf4RenderVisibleArea.w)
	{
		return;
	}

	std::lock_guard<std::mutex> lock(gpParticleManager->mSpawnMutex);

	shaders::FlipbookParticlesSpawnLayout& rFlipbookParticlesSpawnLayout = gpParticleManager->mFlipbookParticlesSpawnLayout;
	if (rFlipbookParticlesSpawnLayout.iCount == shaders::kiMaxFlipbookParticlesSpawn)
	{
		DEBUG_BREAK();
		return;
	}

	rFlipbookParticlesSpawnLayout.pParticles[rFlipbookParticlesSpawnLayout.iCount] = rLayout;
	++rFlipbookParticlesSpawnLayout.iCount;
}

void ParticleManager::RenderGlobal(int64_t iCommandBuffer)
{
	shaders::GlobalLayout& rGlobalLayout = *reinterpret_cast<shaders::GlobalLayout*>(&gpBufferManager->mGlobalLayoutUniformBuffers.at(iCommandBuffer).mpMappedMemory[0]);
	shaders::ParticlesSpawnLayout& rLongParticlesSpawnLayout = *reinterpret_cast<shaders::ParticlesSpawnLayout*>(&gpBufferManager->mLongParticlesSpawnStorageBuffers.at(iCommandBuffer).mpMappedMemory[0]);
	shaders::ParticlesSpawnLayout& rSquareParticlesSpawnLayout = *reinterpret_cast<shaders::ParticlesSpawnLayout*>(&gpBufferManager->mSquareParticlesSpawnStorageBuffers.at(iCommandBuffer).mpMappedMemory[0]);
	shaders::FlipbookParticlesSpawnLayout& rFlipbookParticlesSpawnLayout = *reinterpret_cast<shaders::FlipbookParticlesSpawnLayout*>(&gpBufferManager->mFlipbookParticlesSpawnStorageBuffers.at(iCommandBuffer).mpMappedMemory[0]);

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

	rFlipbookParticlesSpawnLayout.iCount = mFlipbookParticlesSpawnLayout.iCount;
	std::copy(std::begin(mFlipbookParticlesSpawnLayout.pParticles), std::begin(mFlipbookParticlesSpawnLayout.pParticles) + rFlipbookParticlesSpawnLayout.iCount, std::begin(rFlipbookParticlesSpawnLayout.pParticles));
	mFlipbookParticlesSpawnLayout.iCount = 0;

	// Live particles and this iteration's staged spawns are in the previous camera cell's frame; a camera cell change
	// shifts them in the update pass. Written every call because each command buffer has its own global uniform.
	static RetainedAreaBasis sRetainedAreaBasis {};
	XMFLOAT2 f2Shift = sRetainedAreaBasis.Advance(engine::gpCamera->mBasisCoordinate);
	rGlobalLayout.f2ParticlesBasisShift.x = f2Shift.x;
	rGlobalLayout.f2ParticlesBasisShift.y = f2Shift.y;

	rLongParticlesSpawnLayout.iReset = mbReset ? 1 : 0;
	rSquareParticlesSpawnLayout.iReset = mbReset ? 1 : 0;
	rFlipbookParticlesSpawnLayout.iReset = mbReset ? 1 : 0;
	mbReset = false;
}

void ParticleManager::DiscardStagedSpawns()
{
	mLongParticlesSpawnLayout.iCount = 0;
	mSquareParticlesSpawnLayout.iCount = 0;
	mFlipbookParticlesSpawnLayout.iCount = 0;
}

} // namespace engine

#endif // BT_CLIENT
