#pragma once

#if defined(BT_CLIENT)

namespace engine
{

class ParticleManager : public common::Singleton<ParticleManager>
{
public:

	static void Spawn(shaders::ParticlesSpawnLayout& rParticlesSpawnLayout, shaders::ParticleLayout layout, common::crc_t uiTextureCrc);
	static void SpawnFlipbook(const shaders::FlipbookParticleLayout& rLayout);

	ParticleManager();

	void RenderGlobal(int64_t iCommandBuffer);
	void DiscardStagedSpawns();

	std::mutex mSpawnMutex;

	bool mbReset = true;

	shaders::ParticlesSpawnLayout mLongParticlesSpawnLayout {};
	shaders::ParticlesSpawnLayout mSquareParticlesSpawnLayout {};
	shaders::FlipbookParticlesSpawnLayout mFlipbookParticlesSpawnLayout {};

};

inline ParticleManager* gpParticleManager = nullptr;

} // namespace engine

#endif // defined(BT_CLIENT)
