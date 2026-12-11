#pragma once

#if defined(BT_CLIENT)

namespace engine
{

class ParticleManager : public common::Singleton<ParticleManager>
{
public:

	static constexpr const char* kpcFlipbookName = "FlipbookParticles";
	static constexpr common::crc_t kuiFlipbookCrc = common::CrcConsteval("FlipbookParticles");
	static constexpr int64_t kiMaxFlipbookParticles = 4'096;
	static constexpr int64_t kiMaxFlipbookParticlesSpawn = 1'024;

	static void Spawn(shaders::ParticlesSpawnLayout& rParticlesSpawnLayout, shaders::ParticleLayout layout, common::crc_t uiTextureCrc);
	static void SpawnFlipbook(const shaders::FlipbookParticleLayout& rLayout);

	ParticleManager();

	void RenderGlobal(int64_t iCommandBuffer, std::chrono::duration<double> currentTime);
	void DiscardStagedSpawns();

	std::mutex mSpawnMutex;

	bool mbReset = true;

	shaders::ParticlesSpawnLayout mLongParticlesSpawnLayout {};
	shaders::ParticlesSpawnLayout mSquareParticlesSpawnLayout {};

	struct StagedFlipbookParticle
	{
		shaders::FlipbookParticleLayout layout {};
		GridCoord basisCoordinate {};
	};

	StagedFlipbookParticle mpStagedFlipbookParticles[kiMaxFlipbookParticlesSpawn] {};
	int64_t miStagedFlipbookCount = 0;
	shaders::FlipbookParticleLayout mpActiveFlipbookParticles[kiMaxFlipbookParticles] {};
	int64_t miActiveFlipbookCount = 0;
	std::chrono::duration<double> mLastFlipbookUpdateTime = std::chrono::duration<double>::zero();

};

inline ParticleManager* gpParticleManager = nullptr;

} // namespace engine

#endif // defined(BT_CLIENT)
