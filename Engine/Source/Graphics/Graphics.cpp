#if defined(BT_CLIENT)

#include "Graphics.h"

#include "File/PackChunks.h"
#include "Ui/ExplosionWrappersBase.h"
#include "Ui/GraphicsQualityWrappersBase.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/HexShieldWrappersBase.h"
#include "Ui/LightingWrappersBase.h"
#include "Ui/MiscWrappersBase.h"
#include "Ui/PbrWrappersBase.h"
#include "Ui/ShadowWrappersBase.h"
#include "Ui/SmokeWrappersBase.h"
#include "Ui/TerrainWrappersBase.h"
#include "Ui/WaterWrappersBase.h"
#include "Ui/WindWrappersBase.h"
#include "Ui/WrapperBase.h"

#include "Game.h"

namespace engine
{

// Shadow-execution-aligned snap block size. FullDetail and WaterFullDetail both snap their render extents
// to this multiple; single-sourced here so the two snap loops cannot drift apart.
constexpr int64_t kiDetailBlockSize = 8 * static_cast<int64_t>(shaders::kiShadowTextureExecutionSize);

// Reference render width. WaterFullDetail anchors the resolution-independent Gerstner water grid to it, and
// SmokeSimulationPixels scales the smoke-sim resolution relative to it.
constexpr int64_t kiReferenceWidth = 3'840;
// Smoke-sim pixel budget at the reference width (smoke resolution scales by actual/reference width).
constexpr float kfSmokeReferencePixels = 8'192.0f;

static constexpr int64_t SnapToDetailBlock(int64_t iExtent)
{
	int64_t iSnappedExtent = kiDetailBlockSize;
	while ((10 * iSnappedExtent) / 9 < iExtent)
	{
		iSnappedExtent += kiDetailBlockSize;
	}
	return iSnappedExtent;
}

std::tuple<int64_t, int64_t> FullDetail()
{
	int64_t iX = SnapToDetailBlock(gpGraphics->mFramebufferVkExtent2D.width);
	int64_t iY = SnapToDetailBlock(gpGraphics->mFramebufferVkExtent2D.height);

	static int64_t siX = 0;
	static int64_t siY = 0;
	if (iX != siX || iY != siY)
	{
		LOG(kGraphics, kDebug, "FullDetail: {} x {}", iX, iY);
		siX = iX;
		siY = iY;
	}

	return std::make_tuple(iX, iY);
}

std::tuple<int64_t, int64_t> WaterFullDetail()
{
	// Gerstner frequencies are fixed, so the water vertex grid must be fixed too — anchor to a
	// reference 4K resolution instead of the live framebuffer extent. Block-snap matches FullDetail()
	// so the snapped result is deterministic and divides cleanly for shadow-execution-aligned consumers.
	static constexpr int64_t kiReferenceHeight = 2'160;
	int64_t iX = SnapToDetailBlock(kiReferenceWidth);
	int64_t iY = SnapToDetailBlock(kiReferenceHeight);

	return std::make_tuple(iX, iY);
}

float SmokeSimulationPixels()
{
	float fPixels = static_cast<float>(gpGraphics->mFramebufferVkExtent2D.width);
	return (fPixels / static_cast<float>(kiReferenceWidth)) * kfSmokeReferencePixels * gSmokeSimulationPixels.mfCurrent;
}

float SmokeSimulationPixelsY()
{
	// Floor to a multiple of kiComputeTileSize so uiSmokeTilesY divides evenly
	float fWidth = static_cast<float>(gpGraphics->mFramebufferVkExtent2D.width);
	float fHeight = static_cast<float>(gpGraphics->mFramebufferVkExtent2D.height);
	float fY = SmokeSimulationPixels() * (fHeight / fWidth);
	return std::floor(fY / static_cast<float>(shaders::kiComputeTileSize)) * static_cast<float>(shaders::kiComputeTileSize);
}

Graphics::Graphics(HINSTANCE hinstance, HWND hwnd)
: common::Singleton<Graphics>(gpGraphics, this)
, mHdrVkClearColorValue(game::kVkHdrClearColor)
{
	mHinstance = hinstance;
	mHwnd = hwnd;

	CHECK_VK(volkInitialize());

	try
	{
		Create();

		LoadAnimationDataFromEagerChunks();

		gpSwapchainManager->AcquireNextImage();
	}
	catch (...)
	{
		// A constructor failure skips ~Graphics, so this catch runs its teardown.
		meDestroyType = DestroyType::kSurface;
		Destroy();
		throw;
	}

	// Find the monitor refresh rate
	int64_t iDevices = 0;
	DISPLAY_DEVICE displayDevice {.cb = sizeof(DISPLAY_DEVICE)};
	while (EnumDisplayDevices(nullptr, static_cast<DWORD>(iDevices++), &displayDevice, EDD_GET_DEVICE_INTERFACE_NAME) == TRUE)
	{
		DEVMODEA displayMode {};
		if ((displayDevice.StateFlags & DISPLAY_DEVICE_ACTIVE) != 0 && EnumDisplaySettings(displayDevice.DeviceName, ENUM_CURRENT_SETTINGS, &displayMode) == TRUE)
		{
			LOG(kGraphics, kDebug, "Active display device \"{}\" has frequency of {} Hz", displayDevice.DeviceName, displayMode.dmDisplayFrequency);
			miMonitorRefreshRate = displayMode.dmDisplayFrequency;
		}
	}
}

Graphics::~Graphics()
{
	meDestroyType = DestroyType::kSurface;
	Destroy();
}

void Graphics::WaitFramebuffer(int64_t iCommandBuffer)
{
	CommandBuffers& rCommandBuffers = gpCommandBufferManager->mPerFramebufferCommandBuffers.at(iCommandBuffer);
	VkResult vkResult = vkGetFenceStatus(gpDeviceManager->mVkDevice, rCommandBuffers.mVkFence);
	if (vkResult == VK_NOT_READY)
	{
		ScopedCpuProfile scopedCpuProfile(kCpuTimerWaitFence);
		ScopedSlowOperation scopedSlowOperation(kGraphics, "Framebuffer fence wait");
		CHECK_VK(vkWaitForFences(gpDeviceManager->mVkDevice, 1, &rCommandBuffers.mVkFence, VK_TRUE, kFenceTimeoutNanoseconds.count()));
	}
	else
	{
		CHECK_VK(vkResult);
	}
	gpProfileManager->GpuFenceObserved(iCommandBuffer);

	// Outside the churn gate, so a retired resource is released in the frame its last holder is waited even in a quiet scene.
	gpTextureManager->MarkFramebufferWaited(iCommandBuffer);
	gpIslands->MarkFramebufferWaited(iCommandBuffer);

	bool bPreviousIntervalValid = mRenderFrameDeltaNanoseconds != 0ns;
	mRenderFrameDeltaNanoseconds = mRenderFrameTimer.GetDeltaNs(true);
	if constexpr (kbProfilingFrameSpike)
	{
		if (bPreviousIntervalValid && mRenderFrameDeltaNanoseconds > 0ns)
		{
			gpProfileManager->RecordRenderedFrameInterval(mRenderFrameDeltaNanoseconds);
		}
	}
}

void Graphics::UpdateFrameResidency(int64_t iCommandBuffer)
{
	// Only this framebuffer's sets are idle after its fence wait, so the epoch writes them alone; every other framebuffer applies
	// the queued publications once its own fence has signaled. AnyRestorationPending also covers template-owned elevation without a
	// texture-map chunk. Clear the prior acquire publication before testing the predicate so an idle frame cannot resubmit it.
	gpTextureManager->mFlags.Set(TextureManagerFlags::kPendingAcquireBarriers, false);

	struct Set1TexturePicker
	{
		TexturePickerSlot eSlot = TexturePickerSlot::kNone;
		Wrapper* pWrapper = nullptr;
		std::span<const common::crc_t> crcs;
	};
	static constexpr Set1TexturePicker kpSet1TexturePickers[]
	{
		{.eSlot = TexturePickerSlot::kWaterColorNoise, .pWrapper = &gWaterColorNoiseTexture, .crcs = TextureManager::kpNoiseTextureCrcs},
		{.eSlot = TexturePickerSlot::kWaterDepthLut, .pWrapper = &gWaterDepthLookupTableTexture, .crcs = TextureManager::kpWaterDepthLutCrcs},
		{.eSlot = TexturePickerSlot::kWaterNormalOne, .pWrapper = &gWaterNormalIndexOne, .crcs = TextureManager::kpWaterNormalCrcs},
		{.eSlot = TexturePickerSlot::kWaterNormalTwo, .pWrapper = &gWaterNormalIndexTwo, .crcs = TextureManager::kpWaterNormalCrcs},
		{.eSlot = TexturePickerSlot::kWaterNormalThree, .pWrapper = &gWaterNormalIndexThree, .crcs = TextureManager::kpWaterNormalCrcs},
		{.eSlot = TexturePickerSlot::kWaterFoamTexture, .pWrapper = &gWaterFoamTextureIndex, .crcs = TextureManager::kpWaterFoamCrcs},
		{.eSlot = TexturePickerSlot::kWaterFoamBreakupTexture, .pWrapper = &gWaterFoamBreakupTextureIndex, .crcs = TextureManager::kpNoiseTextureCrcs},
		{.eSlot = TexturePickerSlot::kWaterSkybox, .pWrapper = &gWaterSkyboxTexture, .crcs = TextureManager::kPrefilteredCubemapCrcs},
		{.eSlot = TexturePickerSlot::kPbrIblPrefiltered, .pWrapper = &gPbrIblPrefilteredTexture, .crcs = TextureManager::kPrefilteredCubemapCrcs},
		{.eSlot = TexturePickerSlot::kPbrIblIrradiance, .pWrapper = &gPbrIblIrradianceTexture, .crcs = TextureManager::kIrradianceCubemapCrcs},
		{.eSlot = TexturePickerSlot::kHexShieldSkybox, .pWrapper = &gHexShieldSkyboxTexture, .crcs = TextureManager::kRawCubemapCrcs},
		{.eSlot = TexturePickerSlot::kSmokePuff, .pWrapper = &gSmokePuffTexture, .crcs = TextureManager::kpSmokePuffCrcs},
		{.eSlot = TexturePickerSlot::kSmokeSpreadNoiseOne, .pWrapper = &gSmokeSpreadNoiseOneTexture, .crcs = TextureManager::kpNoiseTextureCrcs},
		{.eSlot = TexturePickerSlot::kSmokeSpreadNoiseTwo, .pWrapper = &gSmokeSpreadNoiseTwoTexture, .crcs = TextureManager::kpNoiseTextureCrcs},
		{.eSlot = TexturePickerSlot::kWindSpreadNoise, .pWrapper = &gWindSpreadNoiseTexture, .crcs = TextureManager::kpNoiseTextureCrcs},
		{.eSlot = TexturePickerSlot::kWindTrail, .pWrapper = &gWindTrailTexture, .crcs = TextureManager::kpWindTrailCrcs},
		{.eSlot = TexturePickerSlot::kWindRadial, .pWrapper = &gWindRadialTexture, .crcs = TextureManager::kpWindRadialCrcs},
	};
	struct PickerChange
	{
		TexturePickerSlot eSlot = TexturePickerSlot::kNone;
		common::crc_t oldCrc = 0;
		common::crc_t newCrc = 0;
	};
	PickerChange pPickerChanges[std::size(kpSet1TexturePickers)] {};
	int64_t iPickerChangeCount = 0;
	for (const Set1TexturePicker& rPicker : kpSet1TexturePickers)
	{
		auto [iNewIndex, iOldIndex, bChanged] = rPicker.pWrapper->Changed<int64_t>();
		if (bChanged)
		{
			pPickerChanges[iPickerChangeCount++] = {.eSlot = rPicker.eSlot, .oldCrc = rPicker.crcs[iOldIndex], .newCrc = rPicker.crcs[iNewIndex]};
		}
	}

	struct TerrainStylePicker
	{
		Wrapper* pWrapper = nullptr;
		std::span<const TerrainStyleEntry> styles;
	};
	static constexpr TerrainStylePicker kpTerrainStylePickers[]
	{
		{.pWrapper = &gTerrainRockTexture, .styles = TextureManager::kpTerrainRockStyles},
		{.pWrapper = &gTerrainBeachTexture, .styles = TextureManager::kpTerrainBeachStyles},
		{.pWrapper = &gTerrainGrassTexture, .styles = TextureManager::kpTerrainGrassStyles},
		{.pWrapper = &gTerrainSoilTexture, .styles = TextureManager::kpTerrainSoilStyles},
	};
	for (const TerrainStylePicker& rPicker : kpTerrainStylePickers)
	{
		[[maybe_unused]] auto [iNewIndex, iOldIndex, bChanged] = rPicker.pWrapper->Changed<int64_t>();
		if (bChanged)
		{
			const TerrainStyleEntry& rStyle = rPicker.styles[iNewIndex];
			TextureDescriptors::RequestChunkLoadIfNotReady(rStyle.albedoCrc);
			TextureDescriptors::RequestChunkLoadIfNotReady(rStyle.normalCrc);
		}
	}

	struct Set0TexturePicker
	{
		Wrapper* pWrapper = nullptr;
		std::span<const common::crc_t> crcs;
	};
	static constexpr Set0TexturePicker kpSet0TexturePickers[]
	{
		{.pWrapper = &gTerrainMacroBreakupNoiseTexture, .crcs = TextureManager::kpNoiseTextureCrcs},
		{.pWrapper = &gExplosionParticleTexture, .crcs = TextureManager::kpParticleLongCrcs},
	};
	for (const Set0TexturePicker& rPicker : kpSet0TexturePickers)
	{
		[[maybe_unused]] auto [iNewIndex, iOldIndex, bChanged] = rPicker.pWrapper->Changed<int64_t>();
		if (bChanged)
		{
			TextureDescriptors::RequestChunkLoadIfNotReady(rPicker.crcs[iNewIndex]);
		}
	}

	[[maybe_unused]] auto [iExplosionFlipbookIndex, iOldExplosionFlipbookIndex, bExplosionFlipbookChanged] = gExplosionFlipbookTextureIndex.Changed<int64_t>();
	if (bExplosionFlipbookChanged)
	{
		TextureDescriptors::RequestChunkLoadIfNotReady(TextureManager::kpExplosionFlipbookStyles[iExplosionFlipbookIndex].crc);
	}

	bool bDescriptorChurnPending = gpIslandTerrainResidency->AnyEvictionPending() || gpIslandTerrainResidency->AnyRestorationPending()
	                            || (gpTextureUploadManager->miPendingAdoptions.load(std::memory_order_relaxed) != 0)
	                            || gpTextureManager->mTextureDescriptors.HasUnappliedPublications(iCommandBuffer) || iPickerChangeCount > 0
	                            || gpTextureManager->HasPendingPointLightBlurs();
	if (bDescriptorChurnPending)
	{
		// A completion can race the pre-scan; when no epoch opens it waits until the next frame.
		TextureDescriptors::ScopedBindlessWriteEpoch bindlessWriteEpoch(gpTextureManager->mTextureDescriptors, iCommandBuffer);
		for (int64_t i = 0; i < iPickerChangeCount; ++i)
		{
			gpTextureManager->mTextureDescriptors.RebindTextureSlot(pPickerChanges[i].eSlot, pPickerChanges[i].oldCrc, pPickerChanges[i].newCrc);
		}
		gpIslandTerrainResidency->EvictionSweep();
		// Before RestorationSweep: it names the acquire command buffer the restoration uploads record into.
		{
			ScopedSlowOperation scopedSlowOperation(kGraphics, "Foreground texture adoption");
			gpTextureManager->ProcessPendingTextures(iCommandBuffer);
		}
		gpTextureManager->ProcessPendingPointLightBlurs();
		gpIslandTerrainResidency->RestorationSweep();
		gpTextureManager->EndAcquireCommandBuffer();
		gpTextureManager->mTextureDescriptors.PublishFramebuffer(iCommandBuffer);
		gpTextureManager->mTextureDescriptors.VerifyAllDescriptorGenerations();
	}
	// Vulkan does not bound how long an image index can go unacquired, so a starved framebuffer would hold every retired
	// resource and publication forever. Any other framebuffer whose fence has signaled has no pending work and is next submitted
	// only after its own re-acquire rewrites its indirect records, so it is treated as waited here without blocking.
	for (const auto& [i, rFramebufferCommandBuffers] : std::views::enumerate(std::as_const(gpCommandBufferManager->mPerFramebufferCommandBuffers)))
	{
		if (i == iCommandBuffer)
		{
			continue;
		}
		VkResult vkFenceResult = vkGetFenceStatus(gpDeviceManager->mVkDevice, rFramebufferCommandBuffers.mVkFence);
		if (vkFenceResult == VK_NOT_READY)
		{
			continue;
		}
		CHECK_VK(vkFenceResult);
		gpProfileManager->GpuFenceObserved(i);
		gpTextureManager->MarkFramebufferWaited(i);
		gpIslands->MarkFramebufferWaited(i);
		if (gpTextureManager->mTextureDescriptors.HasUnappliedPublications(i))
		{
			TextureDescriptors::ScopedBindlessWriteEpoch bindlessWriteEpoch(gpTextureManager->mTextureDescriptors, i);
			gpTextureManager->mTextureDescriptors.PublishFramebuffer(i);
		}
	}
	// After every signaled framebuffer's publication, so no set it binds still names a destroyed view.
	gpTextureManager->DestroyUnheldRetiredResources();
	gpIslands->FreeUnheldRetiredMeshRanges();

	// miFrameCounter advances every frame, independent of memory-budget support, as the LRU grace clock.
	if (gpDeviceManager->mCapabilities & DeviceCapabilityFlags::kMemoryBudgetAvailable)
	{
		vmaSetCurrentFrameIndex(gpDeviceManager->mpAllocator, static_cast<uint32_t>(miFrameCounter));
	}
	++miFrameCounter;
}

void Graphics::RenderGlobal(std::span<const CellStaticData* const> activeIslandCells, std::chrono::duration<double> currentTime)
{
	int64_t iCommandBuffer = gpSwapchainManager->miFramebufferIndex;

	WaitFramebuffer(iCommandBuffer);
	// Before the residency step, which reads the reference counts and last-used stamps this write sets.
	gpIslands->UpdateActiveIslands(activeIslandCells);
	UpdateFrameResidency(iCommandBuffer);

	gpProfileManager->GpuRead(iCommandBuffer);

	gpProfileManager->CpuStart(kCpuTimerRenderGlobal);
	RenderFrameGlobal(iCommandBuffer, currentTime);
	gpParticleManager->RenderGlobal(iCommandBuffer, currentTime);
	gpProfileManager->CpuStop(kCpuTimerRenderGlobal);

	gpProfileManager->GpuSubmitted(iCommandBuffer, true, gpTextureManager->mFlags & TextureManagerFlags::kPendingAcquireBarriers);
	gpCommandBufferManager->SubmitGlobalCommandBuffer(iCommandBuffer);
}

void Graphics::RenderMainPresentAcquire(int64_t iCommandBuffer, std::span<const game::FrameInterpolate> renderInterpolates, const std::vector<GridCoord>& rActiveCoords, GridCoord cameraCoord, std::chrono::duration<double> currentTime)
{
	gpProfileManager->CpuStart(kCpuTimerRenderMain);
	RenderFrameMain(iCommandBuffer, renderInterpolates, rActiveCoords, cameraCoord, currentTime);
	gpProfileManager->CpuStop(kCpuTimerRenderMain);

	gpImGuiManager->Prepare(iCommandBuffer);

	gpCommandBufferManager->SubmitMainCommandBuffer(iCommandBuffer);

	gpCommandBufferManager->SubmitUiCommandBuffer(iCommandBuffer);

	PresentAcquire(iCommandBuffer);
}

void Graphics::RenderUiPresentAcquire(std::span<const CellStaticData* const> activeIslandCells, int64_t iCommandBuffer)
{
	WaitFramebuffer(iCommandBuffer);
	gpIslands->UpdateActiveIslands(activeIslandCells);
	UpdateFrameResidency(iCommandBuffer);

	gpProfileManager->GpuRead(iCommandBuffer);

	// No Global submission stops the timer PresentAcquire started.
	gpProfileManager->CpuStop(kCpuTimerAcquireToGlobal, {CpuStopFlags::kSmoothNow, CpuStopFlags::kCrossThread});

	gpImGuiManager->Prepare(iCommandBuffer);

	gpProfileManager->GpuSubmitted(iCommandBuffer, false, gpTextureManager->mFlags & TextureManagerFlags::kPendingAcquireBarriers);
	gpCommandBufferManager->SubmitUiOnlyCommandBuffer(iCommandBuffer);

	PresentAcquire(iCommandBuffer);
}

void Graphics::PresentAcquire(int64_t iCommandBuffer)
{
	// Capture after the UI submission and before Present: the UI submit has queued mVkFence, so SaveScreenshot waits on a pending or
	// completed signal while the present image remains application-owned.
	// Screenshot capture incurs a full GPU synchronization and is dev-only.
	if constexpr (kbScreenshots)
	{
		if (mOptionalScreenshotRequest)
		{
			SaveScreenshot(iCommandBuffer, *mOptionalScreenshotRequest);
			mOptionalScreenshotRequest.reset();
		}

		if (mOptionalDumpRenderTargetRequest)
		{
			DumpRenderTarget(iCommandBuffer, *mOptionalDumpRenderTargetRequest);
			mOptionalDumpRenderTargetRequest.reset();
		}
	}

	gpSwapchainManager->Present(iCommandBuffer);

	// Signal upload thread to process one upload iteration
	gpTextureUploadManager->SignalFrame();

	// Renders per second
	mRendersInTheLastSecond.Set();

	gpProfileManager->UpdateProfileText();

	if constexpr (kbRenderThread)
	{
		gpProfileManager->CpuStart(kCpuTimerWaitPresentFuture);
		{
			ScopedSlowOperation scopedSlowOperation(kGraphics, "Presentation worker wait");
			gpSwapchainManager->mPresent.Wait();
		}
		gpProfileManager->CpuStop(kCpuTimerWaitPresentFuture);
	}

	Create();

	// Acquire only if the recreate proceeded. A deferred Create() (window off-screen/minimized) leaves the swapchain
	// retired, and a post-Destroy defer (TOCTOU zero-area re-check below) leaves the swapchain manager torn down —
	// acquiring in either case is at best a wasted OUT_OF_DATE and at worst a null deref. The next frame's render
	// skip (GameBase::HandleDeferredSwapchain) retries the recreate and re-acquires once it lands.
	if (!mbSwapchainRecreateDeferred)
	{
		gpSwapchainManager->AcquireNextImage();
	}
	gpProfileManager->CpuStart(kCpuTimerAcquireToGlobal);
}

bool Graphics::ExtentSettled() const
{
	// Settled = extents equal, no deferred recreate, no pending swapchain-tier teardown. The last term catches the state
	// after a failed tail acquire/present (tier escalated, mbSwapchainRecreateDeferred still false) — a retired swapchain
	// that has not yet been recreated, which extent equality alone would falsely report as settled.
	return mFramebufferVkExtent2D.width == gVkWantedFramebufferExtent2D.width
	    && mFramebufferVkExtent2D.height == gVkWantedFramebufferExtent2D.height && !mbSwapchainRecreateDeferred
	    && meDestroyType < DestroyType::kSwapchain;
}

bool Graphics::SurfaceExtentZeroArea(VkSurfaceCapabilitiesKHR& rVkSurfaceCapabilitiesKHR)
{
	rVkSurfaceCapabilitiesKHR = {};
	CHECK_VK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpInstanceManager->mVkPhysicalDevice, gpInstanceManager->mVkSurfaceKHR, &rVkSurfaceCapabilitiesKHR));
	return rVkSurfaceCapabilitiesKHR.currentExtent.width != 0xFFFFFFFF
	    && (rVkSurfaceCapabilitiesKHR.currentExtent.width == 0 || rVkSurfaceCapabilitiesKHR.currentExtent.height == 0);
}

void Graphics::Create()
{
	mFlags.Set(GraphicsFlags::kRecreated, false);

	// Heap: make_unique for each manager (~12 objects that live for the app's lifetime or until device or surface loss).
	// Can't use workbuffer (temporary) or pre-allocate (managers have complex internal state built in constructors)
	ScopedSuppressAllocationTracking suppress;

	Refresh();

	// Defer swapchain-tier recreation before Destroy when a defined surface extent is zero, leaving meDestroyType pending for retry as
	// Refresh's zero-extent guard does. A fresh Graphics construction (boot, or a device- or surface-loss rebuild) bypasses this gate and
	// reaches CreateSwapchain; the extent clamp cannot help when minImageExtent is also zero. That case has no recovery-retry handling.
	if (gpInstanceManager != nullptr && meDestroyType >= DestroyType::kSwapchain)
	{
		VkSurfaceCapabilitiesKHR vkSurfaceCapabilitiesKHR {};
		if (SurfaceExtentZeroArea(vkSurfaceCapabilitiesKHR))
		{
			if (!mbSwapchainRecreateDeferred)
			{
				LOG(kGraphics, kInfo, "Swapchain recreate deferred: surface extent {} x {} (window off-screen/minimized)", vkSurfaceCapabilitiesKHR.currentExtent.width, vkSurfaceCapabilitiesKHR.currentExtent.height);
				mbSwapchainRecreateDeferred = true;
			}
			return;
		}
	}

	// Any recreate that reaches here proceeds, so clear the once-per-transition latch: the next genuine defer must re-log
	// and re-arm.
	mbSwapchainRecreateDeferred = false;

	// Capture the tier before Destroy() zeroes meDestroyType: the surviving texture manager's rebuild below selects its
	// work by it, and the post-Destroy zero-area re-check applies only to a swapchain-tier recreate.
	DestroyType eDestroyType = meDestroyType;
	bool bSwapchainTierRecreate = gpInstanceManager != nullptr && meDestroyType >= DestroyType::kSwapchain;

	Destroy();

	// Minimize can zero the surface extent during Destroy's device wait, before CreateSwapchain re-queries it.
	// Re-query after Destroy and defer a defined zero-area extent; Vulkan requires a nonzero imageExtent.
	// With the swapchain manager absent, GameBase::HandleDeferredSwapchain skips rendering and retries Create;
	// its pre-Destroy gate defers until the extent is valid, and teardown tolerates the repeated Destroy on retry.
	if (bSwapchainTierRecreate)
	{
		VkSurfaceCapabilitiesKHR vkSurfaceCapabilitiesKHR {};
		if (SurfaceExtentZeroArea(vkSurfaceCapabilitiesKHR))
		{
			if (!mbSwapchainRecreateDeferred)
			{
				LOG(kGraphics, kInfo, "Swapchain recreate deferred post-Destroy: surface extent {} x {} (window off-screen/minimized)", vkSurfaceCapabilitiesKHR.currentExtent.width, vkSurfaceCapabilitiesKHR.currentExtent.height);
				mbSwapchainRecreateDeferred = true;
			}
			meDestroyType = std::max(DestroyType::kSwapchain, meDestroyType);
			return;
		}
	}

	if (mpInstanceManager == nullptr)
	{
		mpInstanceManager = std::make_unique<InstanceManager>(mHinstance, mHwnd);
	}
	if (mpDeviceManager == nullptr)
	{
		mpDeviceManager = std::make_unique<DeviceManager>();
		gpTextureUploadManager->InitializeTransferResources();
	}
	bool bSwapchainRecreated = (mpSwapchainManager == nullptr);
	if (mpSwapchainManager == nullptr)
	{
		mpSwapchainManager = std::make_unique<SwapchainManager>();
	}
	if constexpr (kbProfiling)
	{
		gpProfileManager->Create();
	}
	bool bRecordCommandBuffers = false;
	if (mpCommandBufferManager == nullptr)
	{
		mpCommandBufferManager = std::make_unique<CommandBufferManager>();
		bRecordCommandBuffers = true;
	}
	if (mpBufferManager == nullptr)
	{
		mpBufferManager = std::make_unique<BufferManager>();
	}
	else if (bSwapchainRecreated)
	{
		gpBufferManager->CreateSwapchainDependentBuffers();
	}
	if (mpIslands == nullptr)
	{
		mpIslands = std::make_unique<Islands>();
	}
	bool bInitializeBootTextures = false;
	// Open over a surviving texture manager's rebuild through the pipeline manager's construction; never encloses
	// InitializeBootTextures, whose waits open their own epoch.
	std::optional<TextureDescriptors::ScopedBindlessWriteEpoch> optionalBindlessWriteEpoch;
	bool bReblurLightingTextures = false;
	if (mpTextureManager == nullptr)
	{
		mpTextureManager = std::make_unique<TextureManager>();
		bInitializeBootTextures = true;
		// The fresh texture and buffer managers' constructors build every flagged resource
		mDestroyFlags = DestroyFlags_t {};
	}
	else
	{
		// Rebuild only after Destroy() ran this call, so its vkDeviceWaitIdle has drained every user of the old resources
		// and every framebuffer's sets are writable
		if (eDestroyType != DestroyType::kNone)
		{
			optionalBindlessWriteEpoch.emplace(gpTextureManager->mTextureDescriptors, TextureDescriptors::kiAllFramebuffers);
			// RecreateResources clears the flags
			bReblurLightingTextures = mDestroyFlags & DestroyFlags::kLightingBlur;
			if (bSwapchainRecreated)
			{
				// CreateScreenDependentResources below rebuilds and clears lighting textures; avoid duplicating that pass here.
				mDestroyFlags.Set(DestroyFlags::kLightingTextures, false);
			}
			else if ((mDestroyFlags & DestroyFlags::kLightingClear) && !gLightingEnabled.Get<bool>() && !(mDestroyFlags & DestroyFlags::kLightingTextures))
			{
				gpTextureManager->mRenderTargetTextures.ClearLightingTextures();
			}
			RecreateResources();
		}

		if (eDestroyType >= DestroyType::kSamplers)
		{
			gpTextureManager->DestroySamplers();
			gpTextureManager->CreateSamplers();

			// Global Set 0 survives pipeline recreation, always update it with new sampler handles
			gpTextureManager->mTextureDescriptors.WriteGlobalDescriptorSets();

			// Rewrite per-pipeline sampler descriptors unless all pipelines are being fully rebuilt
			if (eDestroyType < DestroyType::kPipelines)
			{
				gpTextureManager->mTextureDescriptors.RewriteSamplerDescriptors();
			}
		}

		// After the sampler rebuild: the new global sets are written with the current sampler handles
		if (bSwapchainRecreated)
		{
			gpTextureManager->CreateScreenDependentResources();
		}
	}
	if (mpPipelineManager == nullptr)
	{
		mpPipelineManager = std::make_unique<PipelineManager>();
	}
	if (optionalBindlessWriteEpoch.has_value())
	{
		// After the pipeline manager, which owns the lighting blur pipelines
		if (bReblurLightingTextures)
		{
			gpTextureManager->ReblurAllLightingTextures();
		}
		gpTextureManager->mTextureDescriptors.PublishAllFramebuffers();
		optionalBindlessWriteEpoch.reset();
	}
	// After the pipeline manager, so the lighting blur pipelines exist before any adoption the boot waits drive can
	// reach TextureManager::BlurLightingTexture. The texture manager is still constructed first, which the pipeline
	// manager's constructor requires.
	if (bInitializeBootTextures)
	{
		mpTextureManager->InitializeBootTextures();
	}
	if (mpParticleManager == nullptr)
	{
		mpParticleManager = std::make_unique<ParticleManager>();
	}
	if (mpImGuiManager == nullptr)
	{
		mpImGuiManager = std::make_unique<ImGuiManager>(mHwnd);
	}
	else if (bSwapchainRecreated)
	{
		gpImGuiManager->CreateScreenDependentResources();
	}

	if (bRecordCommandBuffers)
	{
		gpCommandBufferManager->RecordCommandBuffers();
	}

	mFlags.Set(GraphicsFlags::kRecreated, eDestroyType != DestroyType::kNone);
}

template <typename T>
void Graphics::PollSetting(Wrapper& rWrapper, const char* pcLabel, DestroyType eTier, std::optional<DestroyFlags> optionalFlag, bool bGate)
{
	auto [vCurrent, vPrevious, bChanged] = rWrapper.Changed<T>();
	if (bChanged && bGate) [[unlikely]]
	{
		if (pcLabel != nullptr)
		{
			if constexpr (std::is_floating_point_v<T>)
			{
				LOG(kGraphics, kDebug, "{}: {} -> {}", pcLabel, common::Wb(vPrevious, 3), common::Wb(vCurrent, 3));
			}
			else if constexpr (std::is_enum_v<T>)
			{
				LOG(kGraphics, kDebug, "{}: {} -> {}", pcLabel, static_cast<int64_t>(vPrevious), static_cast<int64_t>(vCurrent));
			}
			else
			{
				LOG(kGraphics, kDebug, "{}: {} -> {}", pcLabel, vPrevious, vCurrent);
			}
		}

		if (optionalFlag.has_value())
		{
			mDestroyFlags.Set(optionalFlag.value());
		}

		meDestroyType = std::max(eTier, meDestroyType);
	}
}

void Graphics::Refresh()
{
	PollSetting<bool>(gMultisampling, "Multisampling", DestroyType::kSwapchain);

	if (gpInstanceManager != nullptr)
	{
		VkSampleCountFlagBits vkSampleCount = gpInstanceManager->SelectSupportedSampleCount(gSampleCount.Get<VkSampleCountFlagBits>());
		if (vkSampleCount != gSampleCount.Get<VkSampleCountFlagBits>())
		{
			gSampleCount.Set<VkSampleCountFlagBits>(vkSampleCount);
		}
	}

	PollSetting<VkSampleCountFlagBits>(gSampleCount, "Sample count", DestroyType::kSwapchain);

	auto [vkPresentMode, vkPreviousPresentMode, bPresentModeChanged] = gPresentMode.Changed<VkPresentModeKHR>();
	if (bPresentModeChanged) [[unlikely]]
	{
		LOG(kGraphics, kDebug, "{} -> {}", string_VkPresentModeKHR(vkPreviousPresentMode), string_VkPresentModeKHR(vkPresentMode));
		meDestroyType = std::max(DestroyType::kSwapchain, meDestroyType);
	}

	if (gVkWantedFramebufferExtent2D.width != mFramebufferVkExtent2D.width || gVkWantedFramebufferExtent2D.height != mFramebufferVkExtent2D.height) [[unlikely]]
	{
		// Zero-dimension early-return before the LOG: while minimized Create() re-enters every deferred frame with a
		// 0x0 wanted extent, so logging here would spam per frame (the defer gate's own once-per-transition log covers it).
		if (gVkWantedFramebufferExtent2D.width == 0 || gVkWantedFramebufferExtent2D.height == 0)
		{
			return;
		}
		LOG(kGraphics, kDebug, "{} x {} -> {} x {}", mFramebufferVkExtent2D.width, mFramebufferVkExtent2D.height, gVkWantedFramebufferExtent2D.width, gVkWantedFramebufferExtent2D.height);
		mFramebufferVkExtent2D = gVkWantedFramebufferExtent2D;
		meDestroyType = std::max(DestroyType::kSwapchain, meDestroyType);
	}

	PollSetting<bool>(gAnisotropy, "Anisotropy", DestroyType::kSamplers);
	PollSetting<float>(gMaximumAnisotropy, "Max anisotropy", DestroyType::kSamplers);
	PollSetting<bool>(gSampleShading, "Sample shading", DestroyType::kPipelines);
	PollSetting<float>(gMinimumSampleShading, "Min sample shading", DestroyType::kPipelines);
	PollSetting<bool>(gWireframe, "Wireframe", DestroyType::kPipelines);
	PollSetting<bool>(gDebugTexture, nullptr, DestroyType::kCommandBuffers);
	PollSetting<bool>(gWaterFoamSystemEnabled, "Water foam", DestroyType::kCommandBuffers);
	PollSetting<int64_t>(gWaterLevel, "Water quality", DestroyType::kCommandBuffers);
	PollSetting<bool>(gWaterDisableMediumWaves, "Water disable medium waves", DestroyType::kCommandBuffers);
	PollSetting<bool>(gWaterMediumCascadeTwoEnabled, "Water medium cascade two enabled", DestroyType::kCommandBuffers);
	PollSetting<bool>(gLightingEnabled, "Lighting", DestroyType::kCommandBuffers, DestroyFlags::kLightingClear, gpTextureManager != nullptr);

	PollSetting<float>(gWaterShapeDetail, "Water shape detail", DestroyType::kPipelines, DestroyFlags::kWaterMesh, gpBufferManager != nullptr);
	PollSetting<int64_t>(gWaterFoamTileSize, "Water foam tile size", DestroyType::kPipelines, DestroyFlags::kWaterFoamTextures, gpTextureManager != nullptr);
	PollSetting<int64_t>(gWaterFoamTileTextureDensity, "Water foam tile texture density", DestroyType::kPipelines, DestroyFlags::kWaterFoamTextures, gpTextureManager != nullptr);
	// Foam storage counts follow the gameplay ceiling's ground span, which these settings and the framebuffer extent move.
	PollSetting<bool>(gOrthographicProjection, "Orthographic projection", DestroyType::kPipelines, DestroyFlags::kWaterFoamTextures, gpTextureManager != nullptr);
	PollSetting<float>(gCameraTilt, "Camera tilt", DestroyType::kPipelines, DestroyFlags::kWaterFoamTextures, gpTextureManager != nullptr);
	PollSetting<float>(gFieldOfView, "Field of view", DestroyType::kPipelines, DestroyFlags::kWaterFoamTextures, gpTextureManager != nullptr);
	PollSetting<int64_t>(gWaterMediumCascadeZeroResolution, "Water medium cascade zero resolution", DestroyType::kPipelines, DestroyFlags::kWaterFftTextures, gpTextureManager != nullptr);
	PollSetting<int64_t>(gWaterMediumCascadeOneResolution, "Water medium cascade one resolution", DestroyType::kPipelines, DestroyFlags::kWaterFftTextures, gpTextureManager != nullptr);
	PollSetting<int64_t>(gWaterMediumCascadeTwoResolution, "Water medium cascade two resolution", DestroyType::kPipelines, DestroyFlags::kWaterFftTextures, gpTextureManager != nullptr);

	PollSetting<float>(gShadowRenderMultiplier, "Shadow render multiplier", DestroyType::kPipelines, DestroyFlags::kShadowTextures, gpTextureManager != nullptr);

	PollSetting<float>(gLightingDepositTextureMultiplier, nullptr, DestroyType::kPipelines, DestroyFlags::kLightingTextures, gpTextureManager != nullptr);
	PollSetting<float>(gSpreadTextureMultiplierStart, nullptr, DestroyType::kPipelines, DestroyFlags::kLightingTextures, gpTextureManager != nullptr);
	PollSetting<float>(gSpreadTextureMultiplierEnd, nullptr, DestroyType::kPipelines, DestroyFlags::kLightingTextures, gpTextureManager != nullptr);
	PollSetting<float>(gSpreadPassCount, nullptr, DestroyType::kPipelines, DestroyFlags::kLightingTextures, gpTextureManager != nullptr);

	PollSetting<float>(gLightingBlurSigma, nullptr, DestroyType::kPipelines, DestroyFlags::kLightingBlur, gpTextureManager != nullptr);
	PollSetting<float>(gLightingBlurSampleCount, nullptr, DestroyType::kPipelines, DestroyFlags::kLightingBlur, gpTextureManager != nullptr);
	PollSetting<float>(gLightingBlurEdgeFalloff, nullptr, DestroyType::kPipelines, DestroyFlags::kLightingBlur, gpTextureManager != nullptr);

	PollSetting<float>(gObjectShadowsRenderMultiplier, nullptr, DestroyType::kPipelines, DestroyFlags::kObjectShadows, gpTextureManager != nullptr);
	PollSetting<float>(gObjectShadowsBlurMultiplier, nullptr, DestroyType::kPipelines, DestroyFlags::kObjectShadows, gpTextureManager != nullptr);

	[[maybe_unused]] auto [fExtraArea, fExtraAreaPrevious, bExtraAreaChanged] = gExtraArea.Changed<float>();
	if (bExtraAreaChanged && gpTextureManager != nullptr) [[unlikely]]
	{
		mDestroyFlags.Set(DestroyFlags::kShadowTextures);
		mDestroyFlags.Set(DestroyFlags::kLightingTextures);
		mDestroyFlags.Set(DestroyFlags::kObjectShadows);

		meDestroyType = std::max(DestroyType::kPipelines, meDestroyType);
	}

	if (gpInstanceManager != nullptr) [[likely]]
	{
		PollSetting<float>(gTerrainElevationTextureMultiplier, "TerrainElevationTexture multiplier", DestroyType::kPipelines, DestroyFlags::kTerrainElevation);

		[[maybe_unused]] auto [fSmokeTrailAlpha, fSmokeTrailAlphaPrevious, bSmokeTrailAlphaChanged] = gSmokeTrailAlpha.Changed<float>();
		auto [fSmokeSimulationPixels, fPreviousSmokeSimulationPixels, bSmokeSimulationPixelsChanged] = gSmokeSimulationPixels.Changed<float>();
		auto [fSmokeSimulationArea, fPreviousSmokeSimulationArea, bSmokeSimulationAreaChanged] = gSmokeSimulationArea.Changed<float>();
		if (bSmokeTrailAlphaChanged || bSmokeSimulationPixelsChanged || bSmokeSimulationAreaChanged) [[unlikely]]
		{
			LOG(kGraphics, kDebug, "SmokeSimulationPixels: {} -> {} ({} -> {})", common::Wb(fPreviousSmokeSimulationPixels, 3), common::Wb(fSmokeSimulationPixels, 3), common::Wb(gSmokeSimulationPixels.mfCurrent, 3), common::Wb(SmokeSimulationPixels(), 3));
			LOG(kGraphics, kDebug, "SmokeSimulationArea: {} -> {}", common::Wb(fPreviousSmokeSimulationArea, 3), common::Wb(fSmokeSimulationArea, 3));

			mDestroyFlags.Set(DestroyFlags::kSmokeTextures);
			meDestroyType = std::max(DestroyType::kPipelines, meDestroyType);
		}
	}
}

void Graphics::RecreateResources()
{
	if (mDestroyFlags & DestroyFlags::kShadowTextures)
	{
		gpTextureManager->mRenderTargetTextures.CreateShadowTextures();
	}

	if (mDestroyFlags & DestroyFlags::kObjectShadows)
	{
		gpTextureManager->mRenderTargetTextures.CreateObjectShadowsTextures();
	}

	if (mDestroyFlags & DestroyFlags::kLightingTextures)
	{
		gpTextureManager->mRenderTargetTextures.CreateLightingTextures();
	}

	if (mDestroyFlags & DestroyFlags::kWaterMesh)
	{
		gpBufferManager->CreateWaterMesh();
		// Texel grid must match the water-mesh vertex grid (see RenderTargetTextures.h comment).
		gpTextureManager->mRenderTargetTextures.CreateWaterDisplacementTextures();
	}

	if ((mDestroyFlags & DestroyFlags::kWaterMesh) || (mDestroyFlags & DestroyFlags::kWaterFoamTextures))
	{
		gpTextureManager->mRenderTargetTextures.CreateWaterFoamTextures();
	}

	if (mDestroyFlags & DestroyFlags::kWaterFftTextures)
	{
		gpTextureManager->mRenderTargetTextures.CreateWaterFftTextures();
	}

	if (mDestroyFlags & DestroyFlags::kTerrainElevation)
	{
		gpTextureManager->mRenderTargetTextures.CreateTerrainTextures();
	}

	if (mDestroyFlags & DestroyFlags::kSmokeTextures)
	{
		gpTextureManager->mRenderTargetTextures.CreateSmokeTextures();
		gpTextureManager->mRenderTargetTextures.CreateWindTextures();
	}

	mDestroyFlags.meFlags = static_cast<decltype(mDestroyFlags.meFlags)>(0);
}

void Graphics::Destroy()
{
	if (meDestroyType == DestroyType::kNone)
	{
		return;
	}

	LOG(kGraphics, kInfo, "Graphics::Destroy() {}", static_cast<int64_t>(meDestroyType));

	// Drain worker threads (Vulkan requires exclusive host access to all queues)
	if (gpSwapchainManager != nullptr)
	{
		gpSwapchainManager->mPresent.Wait();
	}
	if (gpCommandBufferManager != nullptr)
	{
		gpCommandBufferManager->mSubmitGlobal.Wait();
	}
	if (meDestroyType >= DestroyType::kSurface)
	{
		// Full recovery ends with ResetTextureChunkStates() below, which must find no PackChunks loader running:
		// a loader that popped a whole-texture request before the reset would otherwise publish kUploading after
		// it, leaving a chunk in a state RequestChunkLoad skips forever. Lighter destroy levels keep no such
		// reset, so they keep their current cost.
		gpFileManager->mpPackChunks->mLoader.WaitForLoadersIdle();
	}
	{
		// Must follow the loader drain: a whole-texture job finishing inside the drain stores kUploading and posts
		// an upload, and the reset maps kUploading back to kDiskLoaded and re-arms the pending-adoption counter —
		// so without this wait the reset could rewrite a chunk whose upload thread is still writing vkUploadImage and
		// vmaAllocation.
		ScopedSlowOperation scopedSlowOperation(kGraphics, "Texture upload drain");
		gpTextureUploadManager->WaitIdle();
	}

	if (gpDeviceManager != nullptr)
	{
		// Teardown must continue even if the device is already lost; result escalation is not actionable here.
		ScopedSlowOperation scopedSlowOperation(kGraphics, "Device idle wait");
		vkDeviceWaitIdle(gpDeviceManager->mVkDevice);
	}

	// At every tier: a recreation can lower the framebuffer count, leaving retirement bits no later fence wait clears.
	if (gpTextureManager != nullptr)
	{
		gpTextureManager->DestroyAllRetiredResources();
	}
	if (gpIslands != nullptr)
	{
		gpIslands->FreeAllRetiredMeshRanges();
	}

	if (meDestroyType >= DestroyType::kCommandBuffers)
	{
		mpCommandBufferManager.reset();
	}

	if (meDestroyType >= DestroyType::kPipelines)
	{
		mpPipelineManager.reset();
	}

	if (meDestroyType >= DestroyType::kSwapchain)
	{
		if (meDestroyType < DestroyType::kSurface)
		{
			// Partial destroy: keep TextureManager, BufferManager, and ImGuiManager alive, only destroy screen-dependent internals
			if (gpTextureManager != nullptr)
			{
				gpTextureManager->DestroyScreenDependentResources();
			}
			if (gpBufferManager != nullptr)
			{
				gpBufferManager->DestroySwapchainDependentBuffers();
			}
			if (gpImGuiManager != nullptr)
			{
				gpImGuiManager->DestroyScreenDependentResources();
			}
		}
		else
		{
			// Full destroy: tear down completely for device recreation
			mpTextureManager.reset();
			mpBufferManager.reset();
			mpImGuiManager.reset();
		}
		if constexpr (kbProfiling)
		{
			gpProfileManager->Destroy();
		}
		mpSwapchainManager.reset();
	}

	if (meDestroyType >= DestroyType::kSurface)
	{
		mpIslands.reset();
		gpTextureUploadManager->DestroyTransferResources();
		// Reset lazy-loaded texture chunk states so they reload after device recreation
		gpFileManager->mpPackChunks->ResetTextureChunkStates();
		// IslandTerrainResidency is owned by Main.cpp (outlives Graphics); mesh arena allocations belong to Islands,
		// which was destroyed above before mpDeviceManager.reset(). Release only template-owned resources here.
		gpIslandTerrainResidency->ReleaseGpuResources();
		mpDeviceManager.reset();
		mpInstanceManager.reset();
	}

	meDestroyType = DestroyType::kNone;
}

} // namespace engine

#endif // defined(BT_CLIENT)
