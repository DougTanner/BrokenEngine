#include "Agent/AgentCommands.h"

#include "Graphics/Camera.h"
#include "ModelViewerApplication.h"

namespace game
{

static void ValidateParameterKeys(std::string_view command, const nlohmann::json& rParameters, std::initializer_list<std::string_view> allowedKeys)
{
	for ([[maybe_unused]] const auto& [rKey, rValue] : rParameters.items())
	{
		if (!std::ranges::contains(allowedKeys, std::string_view(rKey)))
		{
			throw std::runtime_error(std::format("{} unknown parameter '{}'", command, rKey));
		}
	}
}

// The direction the nose points in a check view, or empty for any other name.
static std::optional<XMVECTOR> ParseCheckViewDirection(std::string_view name)
{
	if (name == "check-east")
	{
		return XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
	}
	if (name == "check-north")
	{
		return XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
	}
	if (name == "check-west")
	{
		return XMVectorSet(-1.0f, 0.0f, 0.0f, 0.0f);
	}
	if (name == "check-south")
	{
		return XMVectorSet(0.0f, -1.0f, 0.0f, 0.0f);
	}
	return std::nullopt;
}

static OrbitView ParseOrbitView(std::string_view name)
{
	if (name == "top-down")
	{
		return OrbitView::kTopDown;
	}
	if (name == "three-quarter")
	{
		return OrbitView::kThreeQuarter;
	}
	if (name == "side")
	{
		return OrbitView::kSide;
	}
	if (name == "front")
	{
		return OrbitView::kFront;
	}
	throw std::runtime_error(std::format("capture unknown view '{}'; valid views: top-down, three-quarter, side, front, check-east, check-north, check-west, check-south", name));
}

static std::string FormatAvailableAnimations(const engine::AnimationData& rAnimation)
{
	std::string available;
	for (int64_t i = 0; std::cmp_less(i, rAnimation.mHeader.uiAnimationCount); ++i)
	{
		if (i > 0)
		{
			available += ", ";
		}
		available += std::format("[{}] '{}'", i, rAnimation.mpAnimations[i].pcName);
	}
	return available;
}

struct ResolvedAnimation
{
	int64_t iIndex = -1;
	const common::AnimationClip* pClip = nullptr;
};

static ResolvedAnimation ResolveAnimation(const nlohmann::json& rValue, const engine::AnimationData* pAnimation)
{
	if (rValue.is_null())
	{
		return {};
	}
	if (rValue.is_number_integer())
	{
		int64_t iIndex = engine::IntegerFromValue<int64_t>(rValue, "animation");
		if (iIndex == -1)
		{
			return {};
		}
		if (pAnimation == nullptr)
		{
			throw std::runtime_error("capture selected model has no animations");
		}
		if (iIndex < 0 || !std::cmp_less(iIndex, pAnimation->mHeader.uiAnimationCount))
		{
			throw std::runtime_error(std::format("capture animation index {} out of range [0, {}); available: {}", iIndex, pAnimation->mHeader.uiAnimationCount, FormatAvailableAnimations(*pAnimation)));
		}
		return {.iIndex = iIndex, .pClip = &pAnimation->mpAnimations[iIndex]};
	}
	if (rValue.is_string())
	{
		if (pAnimation == nullptr)
		{
			throw std::runtime_error("capture selected model has no animations");
		}
		std::string query = rValue.get<std::string>();
		// Exact clip names win over numeric parsing so a clip literally named with digits stays addressable.
		for (int64_t i = 0; std::cmp_less(i, pAnimation->mHeader.uiAnimationCount); ++i)
		{
			if (query == pAnimation->mpAnimations[i].pcName)
			{
				return {.iIndex = i, .pClip = &pAnimation->mpAnimations[i]};
			}
		}
		int64_t iParsedIndex = -1;
		const char* pBegin = query.data();
		const char* pEnd = pBegin + query.size();
		std::from_chars_result parseResult = std::from_chars(pBegin, pEnd, iParsedIndex, 10);
		if (parseResult.ec == std::errc() && parseResult.ptr == pEnd && iParsedIndex >= 0 && std::cmp_less(iParsedIndex, pAnimation->mHeader.uiAnimationCount))
		{
			return {.iIndex = iParsedIndex, .pClip = &pAnimation->mpAnimations[iParsedIndex]};
		}
		throw std::runtime_error(std::format("capture animation '{}' not found; available: {}", query, FormatAvailableAnimations(*pAnimation)));
	}
	throw std::runtime_error("capture 'animation' must be a string, integer, or null");
}

static double ParseFiniteDouble(const nlohmann::json& rValue, std::string_view name)
{
	if (!rValue.is_number())
	{
		throw std::runtime_error(std::format("capture '{}' must be a finite number", name));
	}
	return rValue.get<double>();
}

static void CommandStatus(const nlohmann::json& rParameters, nlohmann::json& rResult)
{
	ValidateParameterKeys("status", rParameters, {});
	const ModelViewerApplication& rApplication = *gpModelViewerApplication;
	rResult = nlohmann::json
	{
		{"pid", static_cast<int64_t>(GetCurrentProcessId())},
		{"initialStreamingDone", rApplication.mFlags & ModelViewerApplication::ViewerFlags::kInitialStreamingDone},
		{"flight", rApplication.mFlags & ModelViewerApplication::ViewerFlags::kFlying},
		{"dataDirectory", common::ToString(engine::FileManager::ResolveDataDirectory().native())},
		{"modelPath", rApplication.mPreviews.empty() ? nlohmann::json(nullptr) : nlohmann::json(rApplication.mPreviews.at(rApplication.miSelected).pcPath)},
	};
}

static void CommandFlight(const nlohmann::json& rParameters, nlohmann::json& rResult)
{
	ValidateParameterKeys("flight", rParameters, {"enabled"});
	if (!rParameters.contains("enabled") || !rParameters.at("enabled").is_boolean())
	{
		throw std::runtime_error("flight requires boolean 'enabled'");
	}
	gpModelViewerApplication->SetFlight(rParameters.at("enabled").get<bool>());
	rResult = nlohmann::json
	{
		{"flight", gpModelViewerApplication->mFlags & ModelViewerApplication::ViewerFlags::kFlying},
	};
}

static void CommandCapture(const nlohmann::json& rParameters, [[maybe_unused]] nlohmann::json& rResult)
{
	ValidateParameterKeys("capture", rParameters, {"path", "view", "animation", "animationTime", "animationFraction"});
	if constexpr (!kbScreenshots)
	{
		throw std::runtime_error("capture is compiled out (kbScreenshots is false)");
	}
	if (engine::gpGraphics->mbSwapchainRecreateDeferred)
	{
		throw std::runtime_error("swapchain recreate is deferred");
	}
	if (engine::gpGraphics->mOptionalScreenshotRequest.has_value())
	{
		throw std::runtime_error("screenshot capture is already in progress");
	}
	if (!rParameters.contains("path") || !rParameters.at("path").is_string())
	{
		throw std::runtime_error("capture requires non-empty string 'path'");
	}
	std::string pathUtf8 = rParameters.at("path").get<std::string>();
	if (pathUtf8.empty())
	{
		throw std::runtime_error("capture requires non-empty string 'path'");
	}
	std::filesystem::path targetPath(reinterpret_cast<const char8_t*>(pathUtf8.c_str()));

	std::optional<OrbitView> optionalView;
	std::optional<XMVECTOR> optionalCheckViewDirection;
	std::optional<std::string> optionalViewName;
	if (rParameters.contains("view") && !rParameters.at("view").is_null())
	{
		if (!rParameters.at("view").is_string())
		{
			throw std::runtime_error("capture 'view' must be a string");
		}
		std::string viewName = rParameters.at("view").get<std::string>();
		optionalCheckViewDirection = ParseCheckViewDirection(viewName);
		if (!optionalCheckViewDirection.has_value())
		{
			if (gpModelViewerApplication->mFlags & ModelViewerApplication::ViewerFlags::kFlying)
			{
				throw std::runtime_error("capture orbit 'view' cannot be used in flight mode");
			}
			optionalView = ParseOrbitView(viewName);
		}
		optionalViewName = std::move(viewName);
	}

	const engine::AnimationData* pAnimation = nullptr;
	if (!gpModelViewerApplication->mPreviews.empty())
	{
		const ModelViewerApplication::Preview& rPreview = gpModelViewerApplication->mPreviews.at(gpModelViewerApplication->miSelected);
		if (!rPreview.meshData.empty())
		{
			pAnimation = &engine::gAnimationDataMap.at(rPreview.crc);
		}
	}

	ResolvedAnimation resolvedAnimation {};
	if (rParameters.contains("animation"))
	{
		resolvedAnimation = ResolveAnimation(rParameters.at("animation"), pAnimation);
	}

	bool bHasAnimationTime = rParameters.contains("animationTime") && !rParameters.at("animationTime").is_null();
	bool bHasAnimationFraction = rParameters.contains("animationFraction") && !rParameters.at("animationFraction").is_null();
	if (bHasAnimationTime && bHasAnimationFraction)
	{
		throw std::runtime_error("capture 'animationTime' and 'animationFraction' are mutually exclusive");
	}

	float fAnimationTime = 0.0f;
	if (bHasAnimationTime)
	{
		double fRequestedTime = ParseFiniteDouble(rParameters.at("animationTime"), "animationTime");
		if (fRequestedTime < 0.0)
		{
			throw std::runtime_error("capture 'animationTime' must be >= 0");
		}
		if (resolvedAnimation.pClip == nullptr)
		{
			throw std::runtime_error("capture 'animationTime' requires a selected animation clip");
		}
		fAnimationTime = static_cast<float>(std::min(fRequestedTime, static_cast<double>(resolvedAnimation.pClip->fDuration)));
	}
	else if (bHasAnimationFraction)
	{
		double fFraction = ParseFiniteDouble(rParameters.at("animationFraction"), "animationFraction");
		if (fFraction < 0.0 || fFraction > 1.0)
		{
			throw std::runtime_error("capture 'animationFraction' must be in [0, 1]");
		}
		if (resolvedAnimation.pClip == nullptr)
		{
			throw std::runtime_error("capture 'animationFraction' requires a selected animation clip");
		}
		fAnimationTime = static_cast<float>(fFraction * static_cast<double>(resolvedAnimation.pClip->fDuration));
	}

	// Mutate viewer state only after every parameter and precondition check has passed.
	if (optionalView.has_value())
	{
		static_cast<Camera*>(engine::gpCamera)->SetOrbitView(*optionalView);
	}
	else if (optionalCheckViewDirection.has_value())
	{
		gpModelViewerApplication->PoseCheckView(*optionalCheckViewDirection);
	}
	gpModelViewerApplication->miSelectedAnimation = resolvedAnimation.iIndex;
	gpModelViewerApplication->mAnimationTime = std::chrono::duration<float>(fAnimationTime);
	// Clearing kPlaying without setting kPaused freezes mAnimationTime without drawing the PAUSED overlay.
	gpModelViewerApplication->mFlags.Set(ModelViewerApplication::ViewerFlags::kPlaying, false);

	int64_t iCaptureToken = engine::ResetCaptureResult();
	engine::gpGraphics->mOptionalScreenshotRequest = engine::ScreenshotRequest
	{
		.path = std::move(targetPath),
		.iMaxWidth = 0,
		.bPng = true,
		.iCaptureToken = iCaptureToken,
	};

	engine::gpAgentCommandServer->DeferResponse([iCaptureToken, optionalViewName = std::move(optionalViewName)]() -> std::optional<nlohmann::json>
	{
		std::optional<nlohmann::json> optionalResult = engine::TakeCaptureResult(iCaptureToken);
		if (!optionalResult.has_value())
		{
			return std::nullopt;
		}
		nlohmann::json result = std::move(*optionalResult);
		// Rethrow async save failures so Drain publishes {"ok":false,"error":...} instead of wrapping them in ok:true.
		if (result.contains("error"))
		{
			throw std::runtime_error(result.at("error").get<std::string>());
		}
		const ModelViewerApplication::CapturedFrameMetadata& rMetadata = gpModelViewerApplication->mCapturedFrameMetadata;
		result["view"] = optionalViewName.has_value() ? nlohmann::json(*optionalViewName) : nlohmann::json(nullptr);
		result["camera"] = nlohmann::json
		{
			{"right", nlohmann::json::array({rMetadata.cameraRight.x, rMetadata.cameraRight.y, rMetadata.cameraRight.z})},
			{"up", nlohmann::json::array({rMetadata.cameraUp.x, rMetadata.cameraUp.y, rMetadata.cameraUp.z})},
			{"toEye", nlohmann::json::array({rMetadata.cameraToEye.x, rMetadata.cameraToEye.y, rMetadata.cameraToEye.z})},
		};
		result["animation"] = rMetadata.pcAnimationName != nullptr ? nlohmann::json(rMetadata.pcAnimationName) : nlohmann::json(nullptr);
		result["animationIndex"] = rMetadata.iAnimationIndex;
		result["animationTime"] = rMetadata.fAnimationTime;
		result["animationDuration"] = rMetadata.fAnimationDuration;
		return result;
	});
}

static void CommandQuit(const nlohmann::json& rParameters, nlohmann::json& rResult)
{
	ValidateParameterKeys("quit", rParameters, {});
	rResult = nlohmann::json::object();
	engine::gbQuit.store(true, std::memory_order_relaxed);
}

void ExecuteAgentCommand(std::string_view command, const nlohmann::json& rParameters, nlohmann::json& rResult)
{
	if (command == "status")
	{
		CommandStatus(rParameters, rResult);
	}
	else if (command == "flight")
	{
		CommandFlight(rParameters, rResult);
	}
	else if (command == "capture")
	{
		CommandCapture(rParameters, rResult);
	}
	else if (command == "quit")
	{
		CommandQuit(rParameters, rResult);
	}
	else
	{
		throw std::runtime_error(std::format("unknown command '{}'", command));
	}
}

} // namespace game
