#if defined(BT_CLIENT)

#include "Screenshot.h"

#include "Graphics/Managers/TextureCache.h"
#include "Graphics/Managers/TextureManager.h"

namespace engine
{

// Thread-safe hand-off of the finished result JSON from the async save/encode thread to the main-thread
// request owner. There is one active request/result slot, but abandoned screenshot and dump encoders
// may overlap because their independent futures outlive timeout/disconnect. The active token rejects their late
// publications so they cannot replace the newer request's result.
static std::mutex sCaptureResultMutex;
static std::optional<nlohmann::json> sOptionalCaptureResult;
static int64_t siCaptureTokenNext = 0; // monotonic mint (guarded by sCaptureResultMutex)
static int64_t siCaptureTokenActive = 0; // current request token (guarded by sCaptureResultMutex)

static void ReportCaptureFailure(std::string_view error, int64_t iCaptureToken)
{
	LOG(kGraphics, kWarning, "{}", error);
	nlohmann::json result;
	result["error"] = error;
	SetCaptureResult(iCaptureToken, std::move(result));
}

// %TEMP%\Screenshots, created when missing. Reports failureText and returns an empty path when GetTempPathW fails.
static std::filesystem::path ResolveDefaultCaptureDirectory(std::string_view failureText, int64_t iCaptureToken)
{
	wchar_t pcDirectory[MAX_PATH] {};
	int64_t iTemporaryPathLength = static_cast<int64_t>(GetTempPathW(static_cast<DWORD>(std::size(pcDirectory)), pcDirectory));
	if (iTemporaryPathLength == 0 || iTemporaryPathLength >= std::ssize(pcDirectory))
	{
		ReportCaptureFailure(failureText, iCaptureToken);
		return {};
	}
	std::filesystem::path directory = pcDirectory;
	directory /= "Screenshots";
	std::filesystem::create_directories(directory);
	return directory;
}

static constexpr bool IsBlueGreenRedAlpha(VkFormat vkFormat);

static constexpr uint32_t SwapRedBlue(uint32_t uiPixel)
{
	return ((uiPixel & 0x00FF0000) >> 16) | (uiPixel & 0x0000FF00) | ((uiPixel & 0x000000FF) << 16) | (uiPixel & 0xFF000000);
}

int64_t ResetCaptureResult()
{
	std::unique_lock lock(sCaptureResultMutex);
	sOptionalCaptureResult.reset();
	siCaptureTokenActive = ++siCaptureTokenNext;
	return siCaptureTokenActive;
}

void SetCaptureResult(int64_t iCaptureToken, nlohmann::json result)
{
	std::unique_lock lock(sCaptureResultMutex);
	if (iCaptureToken != siCaptureTokenActive)
	{
		return;
	}
	sOptionalCaptureResult = std::move(result);
}

std::optional<nlohmann::json> TakeCaptureResult(int64_t iCaptureToken)
{
	std::unique_lock lock(sCaptureResultMutex);
	if (iCaptureToken != siCaptureTokenActive)
	{
		return std::nullopt;
	}

	if (!sOptionalCaptureResult.has_value())
	{
		return std::nullopt;
	}
	std::optional<nlohmann::json> optionalResult = std::move(sOptionalCaptureResult);
	sOptionalCaptureResult.reset();
	return optionalResult;
}

void SaveScreenshot(int64_t iFramebufferIndex, const ScreenshotRequest& rRequest)
{
	LOG(kGraphics, kDebug, "SaveScreenshot()");

	// Wait for the acquired framebuffer's Image command buffer after the UI submission queues mVkFence and before Present; the fence must
	// carry a pending or completed signal for the captured content.
	CommandBuffers& rCommandBuffers = gpCommandBufferManager->mPerFramebufferCommandBuffers.at(iFramebufferIndex);
	CHECK_VK(vkWaitForFences(gpDeviceManager->mVkDevice, 1, &rCommandBuffers.mVkFence, VK_TRUE, kFenceTimeoutNanoseconds.count()));

	VkExtent3D vkExtent3D {.width = static_cast<uint32_t>(gpGraphics->mFramebufferVkExtent2D.width), .height = static_cast<uint32_t>(gpGraphics->mFramebufferVkExtent2D.height), .depth = 1};

	std::vector<std::byte> data;
	TextureCache::CopyImageToHostMemory(gpSwapchainManager->mFramebuffers.at(iFramebufferIndex).vkPresentImage, vkExtent3D, gpInstanceManager->mFramebufferVkFormat, 1, 1, true, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, data);

	// Async save to disk. Default path (empty request path): %TEMP%\Screenshots\agent_{N}.{jpg|png}.
	static int64_t siScreenshot = 1;
	int64_t iScreenshot = siScreenshot++;
	static std::future<void> sSaveScreenshot;

	// Heap: the std::async shared-state + worker thread (and the previous future's teardown) escape into the
	// screenshot save thread, so the workbuffer cannot hold them. Suppression is thread-local and covers the rest
	// of this (synchronous) function; the lambda body runs on the screenshot thread and suppresses tracking itself.
	// Main-loop-reachable per frame via the kbScreenshots trigger (Graphics::PresentAcquire -> here).
	// (CopyImageToHostMemory's data.resize + staging buffer are already suppressed in TextureCache.)
	ScopedSuppressAllocationTracking suppress;
	if (sSaveScreenshot.valid())
	{
		sSaveScreenshot.get();
	}
	bool bSwapRedBlue = IsBlueGreenRedAlpha(gpInstanceManager->mFramebufferVkFormat);
	sSaveScreenshot = std::async(std::launch::async, common::ThreadLocal::Entry([data = std::move(data), vkExtent3D, iScreenshot, rRequest, bSwapRedBlue]() mutable
	{
		// Heap: the encoder runs off the main loop on its own ThreadLocal, which still participates in tracking. Its
		// buffers are image-sized and the result path/JSON escape to the main thread, so none of it fits a workbuffer.
		ScopedSuppressAllocationTracking suppress;

		try
		{
			// Swap red/blue only for BGRA swapchains (the negotiated format can be RGBA or BGRA — InstanceManager
			// accepts either); alpha is forced opaque either way
			const uint32_t* puiAlphaRedGreenBlue = reinterpret_cast<const uint32_t*>(data.data());
			std::vector<uint32_t> redGreenBlueAlphaPixels(vkExtent3D.width * vkExtent3D.height);
			uint32_t* puiAlphaBlueGreenRed = redGreenBlueAlphaPixels.data();
			for (int64_t i = 0; i < vkExtent3D.height; ++i)
			{
				for (int64_t iColumn = 0; iColumn < vkExtent3D.width; ++iColumn)
				{
					uint32_t uiAlphaRedGreenBlue = puiAlphaRedGreenBlue[i * vkExtent3D.width + iColumn];
					puiAlphaBlueGreenRed[i * vkExtent3D.width + iColumn] = bSwapRedBlue ? SwapRedBlue(uiAlphaRedGreenBlue) | 0xFF000000 : (uiAlphaRedGreenBlue & 0x00FFFFFF) | 0xFF000000;
				}
			}

			int64_t iWidth = static_cast<int64_t>(vkExtent3D.width);
			int64_t iHeight = static_cast<int64_t>(vkExtent3D.height);
			const uint32_t* pPixels = puiAlphaBlueGreenRed;

			// Downscale preserving aspect when wider than iMaxWidth (for vision-model consumption).
			std::vector<uint32_t> resized;
			if (rRequest.iMaxWidth > 0 && iWidth > rRequest.iMaxWidth)
			{
				int64_t iNewWidth = rRequest.iMaxWidth;
				int64_t iNewHeight = std::max<int64_t>(1, (iHeight * iNewWidth) / iWidth);
				resized.resize(static_cast<size_t>(iNewWidth * iNewHeight));
				stbir_resize_uint8_srgb(reinterpret_cast<const unsigned char*>(puiAlphaBlueGreenRed), static_cast<int>(iWidth), static_cast<int>(iHeight), 0, reinterpret_cast<unsigned char*>(resized.data()), static_cast<int>(iNewWidth), static_cast<int>(iNewHeight), 0, STBIR_4CHANNEL);
				pPixels = resized.data();
				iWidth = iNewWidth;
				iHeight = iNewHeight;
			}

			std::filesystem::path filename;
			if (!rRequest.path.empty())
			{
				filename = rRequest.path;
			}
			else
			{
				filename = ResolveDefaultCaptureDirectory("SaveScreenshot GetTempPathW failed or returned insufficient capacity", rRequest.iCaptureToken);
				if (filename.empty())
				{
					return;
				}
				filename /= std::format("agent_{}.{}", iScreenshot, rRequest.bPng ? "png" : "jpg");
			}
			LOG(kGraphics, kDebug, "  {}", filename);

			// stbi_write_png and stbi_write_jpg ignore fwrite and fclose results, so a capture in this file whose image
			// write fails after the file opens still reports success; that is accepted.
			if (rRequest.bPng)
			{
				if (stbi_write_png(reinterpret_cast<const char*>(filename.u8string().c_str()), static_cast<int>(iWidth), static_cast<int>(iHeight), 4, pPixels, static_cast<int>(iWidth * 4)) == 0)
				{
					ReportCaptureFailure("SaveScreenshot stbi_write_png failed", rRequest.iCaptureToken);
					return;
				}
			}
			else
			{
				if (stbi_write_jpg(reinterpret_cast<const char*>(filename.u8string().c_str()), static_cast<int>(iWidth), static_cast<int>(iHeight), 4, pPixels, static_cast<int>(rRequest.iQuality)) == 0)
				{
					ReportCaptureFailure("SaveScreenshot stbi_write_jpg failed", rRequest.iCaptureToken);
					return;
				}
			}

			nlohmann::json result;
			result["path"] = common::ToString(filename.native());
			result["width"] = iWidth;
			result["height"] = iHeight;
			SetCaptureResult(rRequest.iCaptureToken, std::move(result));
		}
		catch (const std::exception& rException)
		{
			ReportCaptureFailure(std::format("SaveScreenshot failed: {}", rException.what()), rRequest.iCaptureToken);
		}
	}, common::kiMinWorkbufferSize, common::kThreadScreenshot));
}

static int64_t CheckDumpIndex(int64_t iIndex, int64_t iCount, std::string_view name)
{
	if (iIndex < 0 || iIndex >= iCount)
	{
		throw std::runtime_error("render target '" + std::string(name) + "' index out of range [0, " + std::to_string(iCount) + ")");
	}
	return iIndex;
}

constexpr const char* kpcValidDumpNames =
	"Log, TerrainElevation, SmokeGradient, SmokeOne, SmokeTwo, WindOne, WindTwo, "
	"Lighting[0-2], Combine[0-2], AmbientCombine, LightingHistory[0-2], "
	"Spread[0-N][0-2], SpreadOnly[0-N][0-2], "
	"ShadowElevation, Shadow, ShadowBlur, ShadowBlurIntermediate, ShadowHistory, "
	"ObjectShadows, ObjectShadowsBlur, ObjectShadowsBlurIntermediate, WaterDisplacement, WaterDisplacementNormal";

// Resolve a dump name (+ indices) to a live RenderTargetTextures member. Throws std::runtime_error listing valid
// names on an unknown name, or on an out-of-range index (both surfaced to the agent).
static Texture* ResolveRenderTarget(std::string_view name, int64_t iIndex, int64_t iChannel)
{
	RenderTargetTextures& rRenderTargetTextures = gpTextureManager->mRenderTargetTextures;

	if (name == "Log")
	{
		return &rRenderTargetTextures.mLogTexture;
	}
	if (name == "TerrainElevation")
	{
		return &rRenderTargetTextures.mTerrainElevationTexture;
	}
	if (name == "SmokeGradient")
	{
		return &rRenderTargetTextures.mSmokeGradientTexture;
	}
	if (name == "SmokeOne")
	{
		return &rRenderTargetTextures.mSmokeTextureOne;
	}
	if (name == "SmokeTwo")
	{
		return &rRenderTargetTextures.mSmokeTextureTwo;
	}
	if (name == "WindOne")
	{
		return &rRenderTargetTextures.mWindTextureOne;
	}
	if (name == "WindTwo")
	{
		return &rRenderTargetTextures.mWindTextureTwo;
	}
	if (name == "AmbientCombine")
	{
		return &rRenderTargetTextures.mAmbientCombineTexture;
	}
	if (name == "ShadowElevation")
	{
		return &rRenderTargetTextures.mShadowElevationTexture;
	}
	if (name == "Shadow")
	{
		return &rRenderTargetTextures.mShadowTexture;
	}
	if (name == "ShadowBlur")
	{
		return &rRenderTargetTextures.mShadowBlurTexture;
	}
	if (name == "ShadowBlurIntermediate")
	{
		return &rRenderTargetTextures.mShadowBlurIntermediateTexture;
	}
	if (name == "ShadowHistory")
	{
		return &rRenderTargetTextures.mShadowHistoryTexture;
	}
	if (name == "ObjectShadows")
	{
		return &rRenderTargetTextures.mObjectShadowsTexture;
	}
	if (name == "ObjectShadowsBlur")
	{
		return &rRenderTargetTextures.mObjectShadowsBlurTexture;
	}
	if (name == "ObjectShadowsBlurIntermediate")
	{
		return &rRenderTargetTextures.mObjectShadowsBlurIntermediateTexture;
	}
	if (name == "WaterDisplacement")
	{
		return &rRenderTargetTextures.mWaterDisplacementTexture;
	}
	if (name == "WaterDisplacementNormal")
	{
		return &rRenderTargetTextures.mWaterDisplacementNormalTexture;
	}

	if (name == "Lighting")
	{
		return &rRenderTargetTextures.mpLightingTextures[CheckDumpIndex(iIndex, 3, name)];
	}
	if (name == "Combine")
	{
		return &rRenderTargetTextures.mpCombineTextures[CheckDumpIndex(iIndex, 3, name)];
	}
	if (name == "LightingHistory")
	{
		return &rRenderTargetTextures.mpLightingHistoryTextures[CheckDumpIndex(iIndex, 3, name)];
	}

	if (name == "Spread")
	{
		return &rRenderTargetTextures.mSpreadTextures.at(CheckDumpIndex(iIndex, std::ssize(rRenderTargetTextures.mSpreadTextures), name))[CheckDumpIndex(iChannel, 3, name)];
	}
	if (name == "SpreadOnly")
	{
		return &rRenderTargetTextures.mSpreadOnlyTextures.at(CheckDumpIndex(iIndex, std::ssize(rRenderTargetTextures.mSpreadOnlyTextures), name))[CheckDumpIndex(iChannel, 3, name)];
	}

	throw std::runtime_error("unknown render target '" + std::string(name) + "'; valid names: " + kpcValidDumpNames);
}

static const char* FormatName(VkFormat vkFormat)
{
	switch (vkFormat)
	{
		case VK_FORMAT_R8G8B8A8_UNORM: return "R8G8B8A8_UNORM";
		case VK_FORMAT_R8G8B8A8_SRGB: return "R8G8B8A8_SRGB";
		case VK_FORMAT_B8G8R8A8_UNORM: return "B8G8R8A8_UNORM";
		case VK_FORMAT_B8G8R8A8_SRGB: return "B8G8R8A8_SRGB";
		case VK_FORMAT_R16_UNORM: return "R16_UNORM";
		case VK_FORMAT_R16_SFLOAT: return "R16_SFLOAT";
		case VK_FORMAT_R32_SFLOAT: return "R32_SFLOAT";
		case VK_FORMAT_R16G16_SFLOAT: return "R16G16_SFLOAT";
		case VK_FORMAT_R16G16B16A16_SFLOAT: return "R16G16B16A16_SFLOAT";
		default: return "unsupported";
	}
}

static constexpr bool IsFourByteColor(VkFormat vkFormat)
{
	return vkFormat == VK_FORMAT_R8G8B8A8_UNORM || vkFormat == VK_FORMAT_R8G8B8A8_SRGB || vkFormat == VK_FORMAT_B8G8R8A8_UNORM
	    || vkFormat == VK_FORMAT_B8G8R8A8_SRGB;
}

static constexpr bool IsBlueGreenRedAlpha(VkFormat vkFormat)
{
	return vkFormat == VK_FORMAT_B8G8R8A8_UNORM || vkFormat == VK_FORMAT_B8G8R8A8_SRGB;
}

static constexpr bool IsSingleChannelNormalizable(VkFormat vkFormat)
{
	return vkFormat == VK_FORMAT_R16_UNORM || vkFormat == VK_FORMAT_R16_SFLOAT || vkFormat == VK_FORMAT_R32_SFLOAT;
}

static constexpr bool IsGrayscaleNormalizable(std::string_view name, VkFormat vkFormat)
{
	return IsSingleChannelNormalizable(vkFormat) || (name == "TerrainElevation" && vkFormat == VK_FORMAT_R16G16B16A16_SFLOAT);
}

// Convert one grayscale-normalizable texel (R channel for RGBA16F TerrainElevation) to float, for min/max normalization.
static float GrayscaleChannelToFloat(const std::byte* pData, int64_t iTexel, VkFormat vkFormat)
{
	if (vkFormat == VK_FORMAT_R16_UNORM)
	{
		int64_t iValue = static_cast<int64_t>(reinterpret_cast<const uint16_t*>(pData)[iTexel]);
		return static_cast<float>(iValue) / static_cast<float>(std::numeric_limits<uint16_t>::max());
	}
	if (vkFormat == VK_FORMAT_R16_SFLOAT)
	{
		int64_t iValue = static_cast<int64_t>(reinterpret_cast<const uint16_t*>(pData)[iTexel]);
		return DirectX::PackedVector::XMConvertHalfToFloat(static_cast<DirectX::PackedVector::HALF>(iValue));
	}
	if (vkFormat == VK_FORMAT_R16G16B16A16_SFLOAT)
	{
		int64_t iValue = static_cast<int64_t>(reinterpret_cast<const uint16_t*>(pData)[iTexel * 4]);
		return DirectX::PackedVector::XMConvertHalfToFloat(static_cast<DirectX::PackedVector::HALF>(iValue));
	}
	// VK_FORMAT_R32_SFLOAT
	return reinterpret_cast<const float*>(pData)[iTexel];
}

// Async body: encode readback bytes to PNG (+ optional raw .bin) and publish the capture result. Runs on the
// screenshot thread (own ThreadLocal; the lambda suppresses tracking). Only formats pre-validated in
// ValidateDumpRenderTargetRequest reach the PNG paths; any unexpected failure publishes an error result so the
// deferred poll never hangs.
static void EncodeAndWriteDump(const std::vector<std::byte>& rData, VkExtent3D vkExtent3D, VkFormat vkFormat, const DumpRenderTargetRequest& rRequest)
{
	try
	{
		int64_t iWidth = static_cast<int64_t>(vkExtent3D.width);
		int64_t iHeight = static_cast<int64_t>(vkExtent3D.height);
		int64_t iPixels = iWidth * iHeight;

		std::filesystem::path basePath;
		if (!rRequest.path.empty())
		{
			basePath = rRequest.path;
			basePath.replace_extension();
		}
		else
		{
			static std::atomic<int64_t> siDump(1);
			int64_t iDump = siDump.fetch_add(1);
			basePath = ResolveDefaultCaptureDirectory("DumpRenderTarget GetTempPathW failed or returned insufficient capacity", rRequest.iCaptureToken);
			if (basePath.empty())
			{
				return;
			}
			basePath /= std::format("dump_{}_{}", rRequest.name, iDump);
		}

		nlohmann::json result;
		result["format"] = FormatName(vkFormat);
		result["width"] = iWidth;
		result["height"] = iHeight;

		if (rRequest.bRaw)
		{
			std::filesystem::path binPath = basePath;
			binPath += ".bin";
			std::ofstream binStream(binPath, std::ios::binary);
			binStream.write(reinterpret_cast<const char*>(rData.data()), static_cast<std::streamsize>(std::ssize(rData)));
			binStream.close();
			// !binStream tests failbit and badbit after close, covering a failed open, a short write, and a failed close.
			if (!binStream)
			{
				ReportCaptureFailure("DumpRenderTarget raw .bin write failed", rRequest.iCaptureToken);
				return;
			}
			result["raw"] = common::ToString(binPath.native());
		}

		std::filesystem::path pngPath = basePath;
		pngPath += ".png";

		if (IsFourByteColor(vkFormat))
		{
			std::vector<uint32_t> redGreenBlueAlphaPixels(static_cast<size_t>(iPixels));
			const uint32_t* pSource = reinterpret_cast<const uint32_t*>(rData.data());
			if (IsBlueGreenRedAlpha(vkFormat))
			{
				for (int64_t i = 0; i < iPixels; ++i)
				{
					redGreenBlueAlphaPixels.at(i) = SwapRedBlue(pSource[i]);
				}
			}
			else
			{
				std::memcpy(redGreenBlueAlphaPixels.data(), pSource, static_cast<size_t>(iPixels) * sizeof(uint32_t));
			}
			if (stbi_write_png(reinterpret_cast<const char*>(pngPath.u8string().c_str()), static_cast<int>(iWidth), static_cast<int>(iHeight), 4, redGreenBlueAlphaPixels.data(), static_cast<int>(iWidth * 4)) == 0)
			{
				ReportCaptureFailure("DumpRenderTarget color stbi_write_png failed", rRequest.iCaptureToken);
				return;
			}
			result["path"] = common::ToString(pngPath.native());
		}
		else if (IsGrayscaleNormalizable(rRequest.name, vkFormat))
		{
			float fMin = std::numeric_limits<float>::max();
			float fMax = std::numeric_limits<float>::lowest();
			for (int64_t i = 0; i < iPixels; ++i)
			{
				float fValue = GrayscaleChannelToFloat(rData.data(), i, vkFormat);
				fMin = std::min(fMin, fValue);
				fMax = std::max(fMax, fValue);
			}
			float fRange = fMax - fMin;
			if (fRange <= 0.0f)
			{
				fRange = 1.0f;
			}

			std::vector<uint8_t> gray(static_cast<size_t>(iPixels));
			for (int64_t i = 0; i < iPixels; ++i)
			{
				float fValue = GrayscaleChannelToFloat(rData.data(), i, vkFormat);
				float fNormalized = std::clamp((fValue - fMin) / fRange, 0.0f, 1.0f);
				gray.at(i) = static_cast<uint8_t>(std::lround(fNormalized * 255.0f));
			}
			if (stbi_write_png(reinterpret_cast<const char*>(pngPath.u8string().c_str()), static_cast<int>(iWidth), static_cast<int>(iHeight), 1, gray.data(), static_cast<int>(iWidth)) == 0)
			{
				ReportCaptureFailure("DumpRenderTarget grayscale stbi_write_png failed", rRequest.iCaptureToken);
				return;
			}
			result["path"] = common::ToString(pngPath.native());
			result["min"] = fMin;
			result["max"] = fMax;
		}
		// else: format not PNG-encodable; pre-validation guarantees rRequest.bRaw, so the .bin above is the output.

		LOG(kGraphics, kDebug, "DumpRenderTarget {} -> {}", rRequest.name, basePath);
		SetCaptureResult(rRequest.iCaptureToken, std::move(result));
	}
	catch (const std::exception& rException)
	{
		ReportCaptureFailure(std::format("DumpRenderTarget failed: {}", rException.what()), rRequest.iCaptureToken);
	}
}

static Texture* ResolveAndValidateDumpTarget(const DumpRenderTargetRequest& rRequest)
{
	Texture* pTexture = ResolveRenderTarget(rRequest.name, rRequest.iIndex, rRequest.iChannel);

	// Readback requires the source image carry TRANSFER_SRC usage (CopyImageToHostMemory issues a transfer read).
	if ((pTexture->mInfo.vkImageUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) == 0)
	{
		throw std::runtime_error("render target '" + rRequest.name + "' is not readback-capable (image lacks TRANSFER_SRC usage)");
	}

	// PNG encoding supports 4x8-bit color, single-channel (normalized) formats, and TerrainElevation's R channel; other formats need raw:true.
	if (!IsFourByteColor(pTexture->mInfo.vkFormat) && !IsGrayscaleNormalizable(rRequest.name, pTexture->mInfo.vkFormat) && !rRequest.bRaw)
	{
		throw std::runtime_error(std::string("render target format ") + FormatName(pTexture->mInfo.vkFormat) + " is not PNG-encodable; pass raw:true to dump the raw texels");
	}

	return pTexture;
}

void ValidateDumpRenderTargetRequest(const DumpRenderTargetRequest& rRequest)
{
	// Skip prevalidation for spread targets during deferred swapchain recreate while minimized; DumpRenderTarget validates after restore.
	const RenderTargetTextures& rRenderTargetTextures = gpTextureManager->mRenderTargetTextures;
	if (rRequest.name == "Spread" && rRenderTargetTextures.mSpreadTextures.empty())
	{
		return;
	}

	if (rRequest.name == "SpreadOnly" && rRenderTargetTextures.mSpreadOnlyTextures.empty())
	{
		return;
	}

	ResolveAndValidateDumpTarget(rRequest);
}

void DumpRenderTarget(int64_t iFramebufferIndex, const DumpRenderTargetRequest& rRequest)
{
	LOG(kGraphics, kDebug, "DumpRenderTarget({})", rRequest.name);

	// Wait the per-framebuffer fence exactly as SaveScreenshot does (same precondition: the UI submit that signals
	// mVkFence is already enqueued at this capture site, never a fresh reset depending on this caller returning).
	// This fully drains the frame's compute/transfer/graphics work, so the readback below is safe regardless of the
	// target's last-access scope — CopyImageToHostMemory's vkSourceStage (FRAGMENT_SHADER on the non-swapchain path)
	// cannot chain from a compute/transfer final transition (Shadow at GENERAL, Combine and ShadowHistory written by
	// compute, lighting-history transfer copies), so the fence wait is what serializes them, not the barrier.
	CommandBuffers& rCommandBuffers = gpCommandBufferManager->mPerFramebufferCommandBuffers.at(iFramebufferIndex);
	CHECK_VK(vkWaitForFences(gpDeviceManager->mVkDevice, 1, &rCommandBuffers.mVkFence, VK_TRUE, kFenceTimeoutNanoseconds.count()));

	// Re-resolve and validate (targets may have shrunk before readback or been recreated after minimized deferral).
	// The fence wait above guarantees all passes writing this target have completed.
	Texture* pTexture = nullptr;
	{
		// Heap: ResolveAndValidateDumpTarget formats a std::runtime_error message on validation failure,
		// and ReportCaptureFailure constructs the JSON error payload for the agent capture poll.
		ScopedSuppressAllocationTracking suppress;
		try
		{
			common::ScopedExpectedThrows scopedExpectedThrows;
			pTexture = ResolveAndValidateDumpTarget(rRequest);
		}
		catch (const std::exception& rException)
		{
			ReportCaptureFailure(rException.what(), rRequest.iCaptureToken);
			return;
		}
	}

	VkExtent3D vkExtent3D = pTexture->mInfo.vkExtent3D;
	VkFormat vkFormat = pTexture->mInfo.vkFormat;

	// Read the source's parked layout from its creation info rather than assuming SHADER_READ_ONLY — most render
	// targets park at SHADER_READ_ONLY, but Shadow (eTextureLayout kComputeReadWrite) parks at GENERAL, so a
	// hard-coded oldLayout would be spec-invalid and corrupt the next frame. Contract for every dumpable target:
	// it must be parked at mInfo.eTextureLayout's layout at this capture site.
	VkImageLayout vkCurrentLayout = ToVkImageLayout(pTexture->mInfo.eTextureLayout);

	std::vector<std::byte> data;
	TextureCache::CopyImageToHostMemory(pTexture->mVkImage, vkExtent3D, vkFormat, 1, 1, false, vkCurrentLayout, data);

	static std::future<void> sDump;

	// Heap: as SaveScreenshot — the std::async shared-state + moved-in readback bytes escape onto the dump thread,
	// so they cannot use the workbuffer; suppression covers the rest of this synchronous function.
	ScopedSuppressAllocationTracking suppress;
	if (sDump.valid())
	{
		sDump.get();
	}
	sDump = std::async(std::launch::async, common::ThreadLocal::Entry([data = std::move(data), vkExtent3D, vkFormat, rRequest]() mutable
	{
		// Heap: as SaveScreenshot's encoder.
		ScopedSuppressAllocationTracking suppress;
		EncodeAndWriteDump(data, vkExtent3D, vkFormat, rRequest);
	}, common::kiMinWorkbufferSize, common::kThreadScreenshot));
}

} // namespace engine

#endif // defined(BT_CLIENT)
