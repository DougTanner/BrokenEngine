#pragma once

#if defined(BT_CLIENT)

namespace engine
{

enum class CommandBufferManagerFlags : uint8_t
{
	kParticleSemaphoreSignaled = 1 << 0,
	// Latched in RecordCommandBuffers() so RecordBloom and RenderLightingMain's fBloomStrength stay coherent across Ctrl+F2 and Bloom toggles.
	kBloomRecorded = 1 << 1,
};

class CommandBufferManager : public common::Singleton<CommandBufferManager>
{
public:

	CommandBufferManager();
	~CommandBufferManager();

	void RecordCommandBuffers();
	void RecordCommandBuffer(int64_t iFramebuffer);

	void SubmitGlobalCommandBuffer(int64_t iFramebufferIndex);
	void SubmitMainCommandBuffer(int64_t iFramebufferIndex);
	void SubmitUiCommandBuffer(int64_t iFramebufferIndex);
	// A world-hidden frame's submissions: resets the fence Main would have reset, submits the acquire command buffer alone when
	// this frame recorded into it, then submits ImGui.
	void SubmitUiOnlyCommandBuffer(int64_t iFramebufferIndex);

	std::vector<CommandBuffers> mPerFramebufferCommandBuffers;

	common::PersistentWorker mSubmitGlobal = common::PersistentWorker(common::kThreadSubmitGlobal, common::kiMinWorkbufferSize);

	// Semaphore waits operate at submission granularity; finer synchronization offers minimal occupancy gains for this workload.
	VkSemaphore mParticleSyncVkSemaphore = VK_NULL_HANDLE;
	common::Flags<CommandBufferManagerFlags> mFlags;

private:

	void SubmitGlobalToQueue(int64_t iFramebufferIndex);
	void SubmitMainToQueue(int64_t iFramebufferIndex);
};

inline CommandBufferManager* gpCommandBufferManager = nullptr;

} // namespace engine

#endif // defined(BT_CLIENT)
