#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/MenuUtils.h"
#include "Ui/PbrWrappersBase.h"
#include "Ui/SunMoonWrappersBase.h"

#include "Graphics/Camera.h"
#include "ModelViewerApplication.h"

namespace game
{

struct LightingPreset
{
	static constexpr int64_t kiVersion = 5;
	std::array<float, 21> values {};
};

static_assert(sizeof(LightingPreset) == 84, "LightingPreset::kiVersion must be bumped with its layout or participant order");
static_assert(std::is_trivially_copyable_v<LightingPreset>);

constexpr std::array<const char*, 3> kLightingPresetPaths {"ModelViewerPresetW.bin", "ModelViewerPresetE.bin", "ModelViewerPresetR.bin"};

struct LightingDescriptor
{
	engine::Wrapper* pWrapper = nullptr;
	const char* pcLabel = nullptr;
	const char* pcHeading = nullptr;
};

constexpr std::array<LightingDescriptor, 21> kLightingDescriptors
{
	LightingDescriptor {.pWrapper = &engine::gSunMoonDayMinimumAmbient, .pcLabel = "Sun Moon Day Minimum Ambient", .pcHeading = "Ambient and environment"},
	LightingDescriptor {.pWrapper = &engine::gSunMoonNightMinimumAmbient, .pcLabel = "Sun Moon Night Minimum Ambient", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gSunMoonDayAmbientMultiplier, .pcLabel = "Sun Moon Day Ambient Multiplier", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gSunMoonNightAmbientMultiplier, .pcLabel = "Sun Moon Night Ambient Multiplier", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gPbrIblAmbient, .pcLabel = "Pbr Ibl Ambient", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gPbrIblDiffuse, .pcLabel = "Pbr Ibl Diffuse", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gPbrIblDiffusePower, .pcLabel = "Pbr Ibl Diffuse Power", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gPbrIblSpecular, .pcLabel = "Pbr Ibl Specular", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gPbrIblSpecularPower, .pcLabel = "Pbr Ibl Specular Power", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gPbrCubemapLodPower, .pcLabel = "Pbr Cubemap Lod Power", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gPbrCubemapLodOffset, .pcLabel = "Pbr Cubemap Lod Offset", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gPbrBrdfDiffuse, .pcLabel = "Pbr Brdf Diffuse", .pcHeading = "BRDF"},
	LightingDescriptor {.pWrapper = &engine::gPbrBrdfDiffusePower, .pcLabel = "Pbr Brdf Diffuse Power", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gPbrBrdfSpecular, .pcLabel = "Pbr Brdf Specular", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gPbrBrdfSpecularPower, .pcLabel = "Pbr Brdf Specular Power", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gPbrEmissive, .pcLabel = "Pbr Emissive", .pcHeading = "Emissive"},
	LightingDescriptor {.pWrapper = &engine::gPbrExposure, .pcLabel = "Pbr Exposure", .pcHeading = "HDR color grading"},
	LightingDescriptor {.pWrapper = &engine::gPbrGamma, .pcLabel = "Pbr Gamma", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gColorGradingSaturation, .pcLabel = "Color Grading Saturation", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gColorGradingContrast, .pcLabel = "Color Grading Contrast", .pcHeading = nullptr},
	LightingDescriptor {.pWrapper = &engine::gColorGradingTemperature, .pcLabel = "Color Grading Temperature", .pcHeading = nullptr},
};

static std::array<float, 21> GetLightingDefaults()
{
	std::array<float, 21> values {};
	for (const auto& [i, rDescriptor] : std::views::enumerate(kLightingDescriptors))
	{
		values.at(i) = rDescriptor.pWrapper->mfDefault;
	}
	return values;
}

void UpdateDefaultComparison(ModelViewerApplication& rApplication, bool bHeld)
{
	if (bHeld == (rApplication.mFlags & ModelViewerApplication::ViewerFlags::kComparingDefaults))
	{
		return;
	}
	if (bHeld)
	{
		for (const auto& [i, rDescriptor] : std::views::enumerate(kLightingDescriptors))
		{
			rApplication.mLightingTweaks.at(i) = rDescriptor.pWrapper->mfCurrent;
		}
	}
	for (const auto& [i, rDescriptor] : std::views::enumerate(kLightingDescriptors))
	{
		rDescriptor.pWrapper->Set(bHeld ? rDescriptor.pWrapper->mfDefault : rApplication.mLightingTweaks.at(i));
	}
	rApplication.mFlags.Set(ModelViewerApplication::ViewerFlags::kComparingDefaults, bHeld);
}

static void ApplyLightingValues(ModelViewerApplication& rApplication, const std::array<float, 21>& rValues)
{
	// End slider interactions with the previous lighting state.
	++rApplication.muiLightingRevision;
	if (rApplication.mFlags & ModelViewerApplication::ViewerFlags::kComparingDefaults)
	{
		rApplication.mLightingTweaks = rValues;
		return;
	}
	for (const auto& [i, rDescriptor] : std::views::enumerate(kLightingDescriptors))
	{
		rDescriptor.pWrapper->Set(rValues.at(i));
	}
}

static void SaveLightingPreset(const ModelViewerApplication& rApplication, const std::array<float, 21>& rValues)
{
	// Heap: preset file I/O allocates paths and streams.
	ScopedSuppressAllocationTracking suppress;
	LightingPreset preset {.values = rValues};
	const char* pcPath = kLightingPresetPaths.at(rApplication.miSelectedLightingPreset);
	if (!engine::WriteVersionedFile(pcPath, preset))
	{
		LOG(kLoading, kError, "ModelViewer preset save failed: {}", pcPath);
	}
}

void SelectLightingPreset(ModelViewerApplication& rApplication, int64_t iSlot)
{
	// Heap: preset file I/O allocates paths and streams.
	ScopedSuppressAllocationTracking suppress;
	LightingPreset preset {};
	const char* pcPath = kLightingPresetPaths.at(iSlot);
	bool bRead = engine::ReadVersionedFile(pcPath, preset);
	if (bRead)
	{
		for (const auto& [i, rDescriptor] : std::views::enumerate(kLightingDescriptors))
		{
			if (!rDescriptor.pWrapper->IsInRange(preset.values.at(i)))
			{
				LOG(kLoading, kWarning, "{} rejected: invalid slider {}", pcPath, i);
				bRead = false;
				break;
			}
		}
	}
	rApplication.miSelectedLightingPreset = iSlot;
	ApplyLightingValues(rApplication, bRead ? preset.values : GetLightingDefaults());
}

void ResetLightingPreset(ModelViewerApplication& rApplication)
{
	std::array<float, 21> values = GetLightingDefaults();
	ApplyLightingValues(rApplication, values);
	SaveLightingPreset(rApplication, values);
}

void RenderModelViewerUi(ModelViewerApplication& rApplication)
{
	// Heap: ImGui retains window and draw storage between frames and rebuilds it after recreation, and an outline offset
	// edit rebuilds the previewed outline.
	ScopedSuppressAllocationTracking suppress;
	const ImGuiViewport* pViewport = ImGui::GetMainViewport();
	Camera* pCamera = static_cast<Camera*>(engine::gpCamera);
	// True only on a frame whose drawn right window selects the Edit Hardpoints tab in orbit with Rest pose: the one
	// gate for picking and hardpoint markers, whose entries are rest-pose coordinates drawn through the accepted alignment.
	bool bHardpointsActive = false;
	// True only on a frame whose drawn right window selects the Collision tab in orbit with Rest pose on a model with a
	// packed outline: the one gate for the offset slider and the outline overlay, whose lines are in the rest model's
	// aligned space.
	bool bOutlineActive = false;
	if (!engine::gbShowImGui)
	{
		float fScale = engine::UiScale();
		float fMargin = 16.0f * fScale;
		float fSunTrackWidth = 0.5f * pViewport->Size.x;
		float fSunWindowWidth = fSunTrackWidth + 2.0f * ImGui::GetStyle().WindowPadding.x;
		ImGuiWindowFlags iWindowFlags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
		ImGui::SetNextWindowPos(ImVec2(pViewport->Pos.x + 0.5f * (pViewport->Size.x - fSunWindowWidth), pViewport->Pos.y + fMargin));
		ImGui::SetNextWindowSize(ImVec2(fSunWindowWidth, 0.0f));
		if (ImGui::Begin("Sun angle", nullptr, iWindowFlags | ImGuiWindowFlags_NoTitleBar))
		{
			ImGui::TextUnformatted("Sun angle");
			float fNormalFrameHeight = ImGui::GetFrameHeight();
			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, (2.0f * fNormalFrameHeight - ImGui::GetFontSize()) / 2.0f));
			ImGui::SetNextItemWidth(fSunTrackWidth);
			ImGui::SliderFloat("##Sun angle", &engine::gpCamera->mfSunAngle, 0.0f, XM_2PI, "%.2f rad", ImGuiSliderFlags_NoInput);
			ImGui::PopStyleVar();
			engine::gpImGuiManager->RegisterOpaqueRectangle(ImGui::GetWindowPos(), ImGui::GetWindowSize());
		}
		float fPanelsTop = ImGui::GetWindowPos().y + ImGui::GetWindowSize().y + fMargin;
		ImGui::End();
		float fPanelsBottom = pViewport->Pos.y + pViewport->Size.y - fMargin;
		float fPanelHeight = std::max(1.0f, fPanelsBottom - fPanelsTop);
		float fPanelCenter = pViewport->Pos.y + 0.5f * pViewport->Size.y;
		float fCenteredPanelHeight = std::max(1.0f, 2.0f * std::min(fPanelCenter - fPanelsTop, fPanelsBottom - fPanelCenter));
		float fCatalogWidth = std::min(460.0f * fScale, 0.4f * pViewport->Size.x);
		float fAvailableWidth = std::max(1.0f, pViewport->Size.x - 2.0f * fMargin);
		float fLightingTrackWidth = 2.0f * std::max(1.0f, std::min(340.0f * fScale, 0.4f * pViewport->Size.x) - 2.0f * ImGui::GetStyle().WindowPadding.x);
		float fLightingWidth = fLightingTrackWidth + 2.0f * ImGui::GetStyle().WindowPadding.x + ImGui::GetStyle().ScrollbarSize;
		bool bStackPanels = fCatalogWidth + fLightingWidth + 3.0f * fMargin > pViewport->Size.x || fPanelsTop >= fPanelCenter;
		float fCatalogHeight = bStackPanels ? std::max(1.0f, (fPanelHeight - fMargin) * 0.5f) : fCenteredPanelHeight;
		fCatalogWidth = bStackPanels ? fAvailableWidth : fCatalogWidth;
		fLightingWidth = std::min(fLightingWidth, fAvailableWidth);
		ImGuiWindowFlags iPanelWindowFlags = iWindowFlags | (bStackPanels ? 0 : ImGuiWindowFlags_AlwaysAutoResize);
		ImGui::SetNextWindowPos(ImVec2(pViewport->Pos.x + fMargin, bStackPanels ? fPanelsTop : fPanelCenter), ImGuiCond_Always, ImVec2(0.0f, bStackPanels ? 0.0f : 0.5f));
		if (bStackPanels)
		{
			ImGui::SetNextWindowSize(ImVec2(fCatalogWidth, fCatalogHeight));
		}
		else
		{
			ImGui::SetNextWindowSizeConstraints(ImVec2(fCatalogWidth, 0.0f), ImVec2(fCatalogWidth, fCatalogHeight));
		}
		if (ImGui::Begin("Model Viewer", nullptr, iPanelWindowFlags))
		{
			ImGui::BeginDisabled(rApplication.mFlags & ModelViewerApplication::ViewerFlags::kFlying);
			ImGui::Checkbox("World background", &rApplication.mbWorldBackground);
			ImGui::EndDisabled();
			ImGui::BeginDisabled(rApplication.WorldVisible());
			ImGui::TextUnformatted("Background gray");
			ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
			// Reversed range puts white at the left.
			ImGui::SliderFloat("##Background gray", &rApplication.mfBackgroundGray, 1.0f, 0.0f, "%.3f", ImGuiSliderFlags_NoInput);
			ImGui::EndDisabled();
			ImGui::Separator();
			if (!rApplication.mPreviews.empty())
			{
				const ModelViewerApplication::Preview& rPreview = rApplication.mPreviews.at(rApplication.miSelected);
				const engine::AnimationData* pAnimation = rPreview.meshData.empty() ? nullptr : &engine::gAnimationDataMap.at(rPreview.crc);
				const char* pcAnimation = rApplication.miSelectedAnimation < 0 ? "Rest pose" : pAnimation->mpAnimations[rApplication.miSelectedAnimation].pcName;
				if (ImGui::BeginCombo("Animation", pcAnimation))
				{
					if (ImGui::Selectable("Rest pose", rApplication.miSelectedAnimation < 0))
					{
						rApplication.miSelectedAnimation = -1;
						rApplication.mAnimationTime = 0s;
						rApplication.mFlags.Set(ModelViewerApplication::ViewerFlags::kPlaying, false);
					}
					if (pAnimation != nullptr)
					{
						for (int64_t i = 0; std::cmp_less(i, pAnimation->mHeader.uiAnimationCount); ++i)
						{
							ImGui::PushID(static_cast<int>(i));
							if (ImGui::Selectable(pAnimation->mpAnimations[i].pcName, i == rApplication.miSelectedAnimation))
							{
								rApplication.miSelectedAnimation = i;
								rApplication.mAnimationTime = 0s;
								rApplication.mFlags.Set(ModelViewerApplication::ViewerFlags::kPlaying);
							}
							ImGui::PopID();
						}
					}
					ImGui::EndCombo();
				}
				ImGui::Separator();
			}
			float fQualityTrackWidth = ImGui::GetContentRegionAvail().x;
			float fNormalFrameHeight = ImGui::GetFrameHeight();
			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, (1.5f * fNormalFrameHeight - ImGui::GetFontSize()) / 2.0f));
			auto QualitySlider = [fQualityTrackWidth](const char* pcLabel, engine::Wrapper& rWrapper)
			{
				ImGui::PushID(pcLabel);
				ImGui::TextUnformatted(pcLabel);
				ImGui::SetNextItemWidth(fQualityTrackWidth);
				float fValue = rWrapper.mfCurrent;
				if (ImGui::SliderFloat("##Value", &fValue, rWrapper.mfMin, rWrapper.mfMax, "%.3f", ImGuiSliderFlags_AlwaysClamp) && std::isfinite(fValue))
				{
					rWrapper.Set(fValue);
				}
				ImGui::PopID();
			};
			ImGui::SeparatorText("Render quality");
			if (engine::WrapperToggle("Multisampling", &engine::gMultisampling) && !engine::gMultisampling.Get<bool>())
			{
				engine::gSampleShading.Set(false);
			}
			ImGui::BeginDisabled(!engine::gMultisampling.Get<bool>());
			ImGui::TextUnformatted("Sample count");
			ImGui::SetNextItemWidth(fQualityTrackWidth);
			char pcSampleCount[16];
			std::snprintf(pcSampleCount, sizeof(pcSampleCount), "%dx", engine::gSampleCount.Get<int>());
			if (ImGui::BeginCombo("##Sample count", pcSampleCount))
			{
				for (float fSampleCount : engine::gSampleCount.mAllowed)
				{
					VkSampleCountFlagBits vkSampleCount = static_cast<VkSampleCountFlagBits>(fSampleCount);
					std::snprintf(pcSampleCount, sizeof(pcSampleCount), "%dx", static_cast<int>(vkSampleCount));
					if (ImGui::Selectable(pcSampleCount, vkSampleCount == engine::gSampleCount.Get<VkSampleCountFlagBits>()))
					{
						engine::gSampleCount.Set(vkSampleCount);
					}
				}
				ImGui::EndCombo();
			}
			engine::WrapperToggle("Sample Shading", &engine::gSampleShading);
			ImGui::BeginDisabled(!engine::gSampleShading.Get<bool>());
			QualitySlider("Minimum Sample Shading", engine::gMinimumSampleShading);
			ImGui::EndDisabled();
			ImGui::EndDisabled();
			engine::WrapperToggle("Anisotropy", &engine::gAnisotropy);
			ImGui::BeginDisabled(!engine::gAnisotropy.Get<bool>());
			QualitySlider("Maximum Anisotropy", engine::gMaximumAnisotropy);
			ImGui::EndDisabled();
			ImGui::PopStyleVar();
			ImGui::Separator();
			ImGui::SeparatorText("Islands");
			ImGui::TextUnformatted((rApplication.mFlags & ModelViewerApplication::ViewerFlags::kFlying) ? "TAB: orbit preview" : "TAB: autonomous flight");
			ImGui::TextUnformatted((rApplication.mFlags & ModelViewerApplication::ViewerFlags::kPaused) ? "SPACE: resume" : "SPACE: pause");
			if (ImGui::Button("Reroll"))
			{
				rApplication.mIslandSeed = engine::GridCoord::FromKey(common::RandomNext(rApplication.mSeedRandomEngine));
				rApplication.GenerateIslands();
			}
			ImGui::Separator();
			ImGui::Text("Scenes: %lld", static_cast<long long>(std::ssize(rApplication.mPreviews)));
			ImGui::Separator();
			if (rApplication.mPreviews.empty())
			{
				ImGui::TextWrapped("No selectable model. No renderable scenes were found.");
			}
			for (int64_t i = 0; i < std::ssize(rApplication.mPreviews); ++i)
			{
				if (ImGui::Selectable(rApplication.mPreviews.at(i).pcPath, i == rApplication.miSelected))
				{
					rApplication.SelectModel(i - rApplication.miSelected);
				}
			}
			ImGui::Spacing();
			if (ImGui::CollapsingHeader("Data directory"))
			{
				common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
				// Paths show as wrapped text: ImGui hides a label's text after "##" and clips a combo preview.
				auto AppendDataSetText = [&rWorkbuffer](const DataSet& rDataSet)
				{
					rWorkbuffer.Append(rDataSet.projectName.native());
					rWorkbuffer.Append(": ");
					rWorkbuffer.Append(rDataSet.directory.native());
					rWorkbuffer.PushBack('\0');
				};
				// The popup otherwise takes its width from its rows alone: unwrapped text is clipped at the viewport
				// and wrapped text stays at the arrow's width.
				ImGui::SetNextWindowSize(ImVec2(ImGui::GetContentRegionAvail().x, 0.0f));
				if (ImGui::BeginCombo("##Data directory", nullptr, ImGuiComboFlags_NoPreview))
				{
					for (const DataSet& rDataSet : gDataSets.entries)
					{
						[[maybe_unused]] common::ScopedWorkbufferArena arena = rWorkbuffer.Push();
						AppendDataSetText(rDataSet);
						const char* pcText = rWorkbuffer.View().data();
						ImGui::PushID(&rDataSet);
						// The switch waits for the main loop: this pass runs inside Graphics rendering.
						if (ImGui::Selectable("##Data set", &rDataSet == gDataSets.pActive, ImGuiSelectableFlags_None, ImVec2(0.0f, ImGui::CalcTextSize(pcText, nullptr, false, ImGui::GetContentRegionAvail().x).y)) && &rDataSet != gDataSets.pActive)
						{
							gDataSets.pPending = &rDataSet;
						}
						ImGui::PopID();
						ImGui::SameLine(0.0f, 0.0f);
						ImGui::TextWrapped("%s", pcText);
					}
					ImGui::EndCombo();
				}
				ImGui::SameLine();
				[[maybe_unused]] common::ScopedWorkbufferArena arena = rWorkbuffer.Push();
				if (gDataSets.pActive == nullptr)
				{
					rWorkbuffer.Append(engine::gLaunchOptions.dataDirectory.native());
					rWorkbuffer.PushBack('\0');
				}
				else
				{
					AppendDataSetText(*gDataSets.pActive);
				}
				ImGui::TextWrapped("%s", rWorkbuffer.View().data());
				if (!gDataSets.saveError.empty())
				{
					ImGui::TextWrapped("%s", gDataSets.saveError.c_str());
				}
			}
			engine::gpImGuiManager->RegisterOpaqueRectangle(ImGui::GetWindowPos(), ImGui::GetWindowSize());
		}
		ImGui::End();
		float fLightingTop = bStackPanels ? fPanelsTop + fCatalogHeight + fMargin : fPanelCenter;
		float fLightingHeight = bStackPanels ? std::max(1.0f, fPanelHeight - fCatalogHeight - fMargin) : fCenteredPanelHeight;
		ImGui::SetNextWindowPos(ImVec2(pViewport->Pos.x + pViewport->Size.x - fMargin - fLightingWidth, fLightingTop), ImGuiCond_Always, ImVec2(0.0f, bStackPanels ? 0.0f : 0.5f));
		ImGui::SetNextWindowSize(ImVec2(fLightingWidth, fLightingHeight));
		char pcLightingTitle[32];
		std::snprintf(pcLightingTitle, sizeof(pcLightingTitle), "Preset: %c###Lighting", "WER"[rApplication.miSelectedLightingPreset]);
		if (ImGui::Begin(pcLightingTitle, nullptr, iWindowFlags | ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_AlwaysVerticalScrollbar))
		{
			auto SourceMetadataControls = [&rApplication]()
			{
				common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
				[[maybe_unused]] common::ScopedWorkbufferArena arena = rWorkbuffer.Push();
				rWorkbuffer.Append("Source: ");
				rWorkbuffer.Append(rApplication.mModelMetadataPath.native());
				rWorkbuffer.PushBack('\0');
				ImGui::TextWrapped("%s", rWorkbuffer.View().data());
				ImGui::BeginDisabled(!(rApplication.mFlags & ModelViewerApplication::ViewerFlags::kMetadataLoaded) || !(rApplication.mFlags & ModelViewerApplication::ViewerFlags::kMetadataValid) || !rApplication.mModelOutlineError.empty());
				if (ImGui::Button("Save"))
				{
					SaveModelMetadata(rApplication);
				}
				ImGui::EndDisabled();
				ImGui::SameLine();
				ImGui::TextWrapped("%s", rApplication.mModelMetadataStatus.c_str());
				if (!rApplication.mModelAlignmentError.empty())
				{
					ImGui::TextWrapped("%s", rApplication.mModelAlignmentError.c_str());
				}
				if (!rApplication.mModelOutlineError.empty())
				{
					ImGui::TextWrapped("%s", rApplication.mModelOutlineError.c_str());
				}
				ImGui::TextWrapped("Save changes this checkout's source. Games use it after their next data build.");
			};
			if (ImGui::BeginTabBar("Panels", ImGuiTabBarFlags_AutoSelectNewTabs))
			{
				if (ImGui::BeginTabItem("Lighting"))
				{
					float fNormalFrameHeight = ImGui::GetFrameHeight();
					ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, (1.5f * fNormalFrameHeight - ImGui::GetFontSize()) / 2.0f));
					auto LightingSlider = [&rApplication, fLightingTrackWidth](const char* pcLabel, engine::Wrapper& rWrapper)
					{
						ImGui::BeginDisabled(rApplication.mFlags & ModelViewerApplication::ViewerFlags::kComparingDefaults);
						ImGui::PushID(static_cast<int>(rApplication.muiLightingRevision));
						ImGui::PushID(pcLabel);
						ImGui::TextUnformatted(pcLabel);
						ImGui::SetNextItemWidth(fLightingTrackWidth);
						float fValue = rWrapper.mfCurrent;
						if (ImGui::SliderFloat(rApplication.mFlags & ModelViewerApplication::ViewerFlags::kComparingDefaults ? "##ComparisonValue" : "##Value", &fValue, rWrapper.mfMin, rWrapper.mfMax, "%.3f", ImGuiSliderFlags_AlwaysClamp) && !(rApplication.mFlags & ModelViewerApplication::ViewerFlags::kComparingDefaults) && std::isfinite(fValue))
						{
							rWrapper.Set(fValue);
							std::array<float, 21> values {};
							for (const auto& [i, rDescriptor] : std::views::enumerate(kLightingDescriptors))
							{
								values.at(i) = rDescriptor.pWrapper->mfCurrent;
							}
							SaveLightingPreset(rApplication, values);
						}
						ImGui::PopID();
						ImGui::PopID();
						ImGui::EndDisabled();
					};
					for (const LightingDescriptor& rDescriptor : kLightingDescriptors)
					{
						if (rDescriptor.pcHeading != nullptr)
						{
							ImGui::SeparatorText(rDescriptor.pcHeading);
						}
						LightingSlider(rDescriptor.pcLabel, *rDescriptor.pWrapper);
					}
					ImGui::PopStyleVar();
					ImGui::EndTabItem();
				}
				if ((rApplication.mFlags & ModelViewerApplication::ViewerFlags::kFlying) && ImGui::BeginTabItem("Flight"))
				{
					auto SliderRows = [fScale](const char* pcLabel, std::span<float* const> values, std::span<const char* const> rowLabels, float fMin, float fMax)
					{
						bool bChanged = false;
						ImGui::PushID(pcLabel);
						ImGui::SeparatorText(pcLabel);
						for (const auto& [i, pfValue] : std::views::enumerate(values))
						{
							ImGui::PushID(rowLabels[i]);
							ImGui::TextUnformatted(rowLabels[i]);
							ImGui::SameLine();
							float fInputWidth = 65.0f * fScale;
							ImGui::SetNextItemWidth(std::max(1.0f, ImGui::GetContentRegionAvail().x - fInputWidth - ImGui::GetStyle().ItemSpacing.x));
							float fValue = std::isfinite(*pfValue) ? *pfValue : fMin;
							if (ImGui::SliderFloat("##Slider", &fValue, fMin, fMax, "%.3f", ImGuiSliderFlags_NoInput | ImGuiSliderFlags_NoRoundToFormat))
							{
								*pfValue = fValue;
								bChanged = true;
							}
							ImGui::SameLine();
							ImGui::SetNextItemWidth(fInputWidth);
							bChanged |= ImGui::InputFloat("##Exact", pfValue, 0.0f, 0.0f, "%.9g");
							ImGui::PopID();
						}
						ImGui::PopID();
						return bChanged;
					};
					const char* ppcAxes[] {"X", "Y", "Z"};
					bool bAlignmentChanged = SliderRows("Scale", std::array {&rApplication.mf3ModelScale.x, &rApplication.mf3ModelScale.y, &rApplication.mf3ModelScale.z}, ppcAxes, 0.01f, 10.0f);
					bAlignmentChanged |= SliderRows("Rotation (degrees)", std::array {&rApplication.mf3ModelRotation.x, &rApplication.mf3ModelRotation.y, &rApplication.mf3ModelRotation.z}, ppcAxes, -180.0f, 180.0f);
					bAlignmentChanged |= SliderRows("Offset", std::array {&rApplication.mf3ModelOffset.x, &rApplication.mf3ModelOffset.y, &rApplication.mf3ModelOffset.z}, ppcAxes, -1.0f, 1.0f);
					if (bAlignmentChanged)
					{
						ValidateModelAlignment(rApplication);
						if (rApplication.mFlags & ModelViewerApplication::ViewerFlags::kMetadataLoaded)
						{
							rApplication.mModelMetadataStatus = "Unsaved source edits";
						}
					}
					SourceMetadataControls();
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Edit Hardpoints"))
				{
					bHardpointsActive = !(rApplication.mFlags & ModelViewerApplication::ViewerFlags::kFlying) && rApplication.miSelectedAnimation < 0;
					if (ImGui::BeginTabBar("Hardpoint categories"))
					{
						auto EditHardpoints = [&](common::ModelHardpointKind eKind)
						{
							rApplication.meSelectedHardpointKind = eKind;
							ImGui::PushID(static_cast<int>(eKind));
							ImGui::BeginDisabled(!bHardpointsActive);
							bool bPicking = rApplication.mFlags & ModelViewerApplication::ViewerFlags::kPicking;
							if (ImGui::Checkbox("Pick", &bPicking))
							{
								rApplication.mFlags.Set(ModelViewerApplication::ViewerFlags::kPicking, bPicking);
							}
							ImGui::EndDisabled();
							int64_t iDeleted = -1;
							for (const auto& [i, rHardpoint] : std::views::enumerate(std::as_const(rApplication.mHardpoints)))
							{
								if (rHardpoint.eKind != eKind)
								{
									continue;
								}
								ImGui::PushID(static_cast<int>(i));
								if (ImGui::SmallButton("X"))
								{
									iDeleted = i;
								}
								ImGui::SameLine();
								ImGui::Text("(%.3f, %.3f, %.3f) dir (%.3f, %.3f, %.3f)", rHardpoint.f3Position.x, rHardpoint.f3Position.y, rHardpoint.f3Position.z, rHardpoint.f3Direction.x, rHardpoint.f3Direction.y, rHardpoint.f3Direction.z);
								ImGui::PopID();
							}
							if (iDeleted >= 0)
							{
								rApplication.mHardpoints.erase(rApplication.mHardpoints.begin() + iDeleted);
								if (rApplication.mFlags & ModelViewerApplication::ViewerFlags::kMetadataLoaded)
								{
									rApplication.mModelMetadataStatus = "Unsaved source edits";
								}
							}
							ImGui::PopID();
						};
						if (ImGui::BeginTabItem("Missile tubes", nullptr, (rApplication.mFlags & ModelViewerApplication::ViewerFlags::kResetHardpointTab) ? ImGuiTabItemFlags_SetSelected : 0))
						{
							EditHardpoints(common::ModelHardpointKind::kMissileTube);
							rApplication.mFlags.Set(ModelViewerApplication::ViewerFlags::kResetHardpointTab, false);
							ImGui::EndTabItem();
						}
						if (ImGui::BeginTabItem("Fighter launch bays"))
						{
							if (!(rApplication.mFlags & ModelViewerApplication::ViewerFlags::kResetHardpointTab))
							{
								EditHardpoints(common::ModelHardpointKind::kFighterLaunchBay);
							}
							ImGui::EndTabItem();
						}
						bHardpointsActive = bHardpointsActive && !(rApplication.mFlags & ModelViewerApplication::ViewerFlags::kResetHardpointTab);
						ImGui::EndTabBar();
					}
					SourceMetadataControls();
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Collision"))
				{
					bool bPackedOutline = !rApplication.mPreviews.empty() && GetSelectedModelOutline(rApplication).eHitboxLevel == common::ModelHitboxLevel::kOutline;
					bOutlineActive = bPackedOutline && !(rApplication.mFlags & ModelViewerApplication::ViewerFlags::kFlying) && rApplication.miSelectedAnimation < 0;
					ImGui::BeginDisabled(!bOutlineActive);
					// ImGui parses inf and nan; keep the last value.
					float fOutlineOffset = rApplication.mfOutlineOffset;
					if (ImGui::SliderFloat("Offset (m)", &fOutlineOffset, -2.0f, 2.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp) && std::isfinite(fOutlineOffset))
					{
						rApplication.mfOutlineOffset = fOutlineOffset;
						if (rApplication.mFlags & ModelViewerApplication::ViewerFlags::kMetadataLoaded)
						{
							rApplication.mModelMetadataStatus = "Unsaved source edits";
						}
						UpdateModelOutline(rApplication);
					}
					ImGui::EndDisabled();
					if (bPackedOutline)
					{
						ImGui::Text("Outline vertices: %lld", static_cast<long long>(std::ssize(rApplication.mOutlineVertices)));
					}
					else
					{
						ImGui::TextWrapped("This model has no packed outline. A data build applies a hitbox change.");
					}
					SourceMetadataControls();
					ImGui::EndTabItem();
				}
				ImGui::EndTabBar();
			}
			engine::gpImGuiManager->RegisterOpaqueRectangle(ImGui::GetWindowPos(), ImGui::GetWindowSize());
		}
		ImGui::End();
		if (bHardpointsActive && !rApplication.mPreviews.empty())
		{
			// Picked hardpoints need no near-plane clipping: the orbit eye stays over 1.4 fitted radii from the aligned center,
			// and a picked surface position plus its unit direction scaled by 0.1 rest radius lies within 1.1 fitted radii.
			const ModelViewerApplication::Preview& rPreview = rApplication.mPreviews.at(rApplication.miSelected);
			XMMATRIX matWorld = rApplication.mMatModelAlignment;
			ImDrawList* pDrawList = ImGui::GetBackgroundDrawList();
			for (const common::ModelHardpoint& rHardpoint : rApplication.mHardpoints)
			{
				ImU32 uiMarkerColor = rHardpoint.eKind == common::ModelHardpointKind::kMissileTube ? IM_COL32(255, 96, 0, 255) : IM_COL32(0, 224, 255, 255);
				XMVECTOR vecPosition = XMVectorSetW(XMLoadFloat3A(&rHardpoint.f3Position), 1.0f);
				XMVECTOR vecEnd = XMVectorMultiplyAdd(XMLoadFloat3A(&rHardpoint.f3Direction), XMVectorReplicate(0.1f * rPreview.fRadius), vecPosition);
				XMVECTOR vecScreenPosition = XMVector3Project(vecPosition, pViewport->Pos.x, pViewport->Pos.y, pViewport->Size.x, pViewport->Size.y, 0.0f, 1.0f, pCamera->mMatModelPerspective, pCamera->mMatModelView, matWorld);
				XMVECTOR vecScreenEnd = XMVector3Project(vecEnd, pViewport->Pos.x, pViewport->Pos.y, pViewport->Size.x, pViewport->Size.y, 0.0f, 1.0f, pCamera->mMatModelPerspective, pCamera->mMatModelView, matWorld);
				ImVec2 screenPosition(XMVectorGetX(vecScreenPosition), XMVectorGetY(vecScreenPosition));
				pDrawList->AddLine(screenPosition, ImVec2(XMVectorGetX(vecScreenEnd), XMVectorGetY(vecScreenEnd)), uiMarkerColor, 2.0f * fScale);
				pDrawList->AddCircleFilled(screenPosition, 4.0f * fScale, uiMarkerColor);
			}
		}
		if (bOutlineActive)
		{
			// Packed outline vertices keep their packed alignment, so alignment edits or outward miter offsets can leave them
			// behind the orbit camera near plane; clip edges in clip space before projecting.
			const common::ModelOutline& rOutline = GetSelectedModelOutline(rApplication);
			float fOutlineZ = 0.5f * (rOutline.fMinimumZ + rOutline.fMaximumZ);
			ImDrawList* pDrawList = ImGui::GetBackgroundDrawList();
			XMMATRIX matViewProjection = XMMatrixMultiply(pCamera->mMatModelView, pCamera->mMatModelPerspective);
			auto ProjectClipPoint = [&](const XMFLOAT4A& rf4Clip) -> ImVec2
			{
				float fInverseW = 1.0f / rf4Clip.w;
				return ImVec2(pViewport->Pos.x + (0.5f + 0.5f * rf4Clip.x * fInverseW) * pViewport->Size.x, pViewport->Pos.y + (0.5f - 0.5f * rf4Clip.y * fInverseW) * pViewport->Size.y);
			};
			auto DrawOutline = [&](std::span<const XMFLOAT2> vertices, ImU32 uiColor, float fThickness)
			{
				int64_t iVertexCount = std::ssize(vertices);
				if (iVertexCount < 2)
				{
					return;
				}
				XMFLOAT4A pf4ClipPoints[common::kiModelOutlineVertexMaximum] {};
				for (const auto& [i, rVertex] : std::views::enumerate(vertices))
				{
					XMStoreFloat4A(&pf4ClipPoints[i], XMVector4Transform(XMVectorSet(rVertex.x, rVertex.y, fOutlineZ, 1.0f), matViewProjection));
				}
				for (int64_t i = 0; i < iVertexCount; ++i)
				{
					int64_t iNext = (i + 1) % iVertexCount;
					XMFLOAT4A f4Start = pf4ClipPoints[i];
					XMFLOAT4A f4End = pf4ClipPoints[iNext];
					if (f4Start.z < 0.0f && f4End.z < 0.0f)
					{
						continue;
					}
					if (f4Start.z < 0.0f || f4End.z < 0.0f)
					{
						float fT = f4Start.z / (f4Start.z - f4End.z);
						XMFLOAT4A f4Clipped {};
						XMStoreFloat4A(&f4Clipped, XMVectorLerp(XMLoadFloat4A(&f4Start), XMLoadFloat4A(&f4End), fT));
						if (f4Start.z < 0.0f)
						{
							f4Start = f4Clipped;
						}
						else
						{
							f4End = f4Clipped;
						}
					}
					pDrawList->AddLine(ProjectClipPoint(f4Start), ProjectClipPoint(f4End), uiColor, fThickness);
				}
			};
			// Magenta is what the game holds; green is the slider's approximation of the next bake, drawn on top.
			DrawOutline(std::span<const XMFLOAT2>(rOutline.pf2OutlineVertices, static_cast<size_t>(rOutline.iOutlineVertexCount)), IM_COL32(255, 0, 255, 255), 4.0f * fScale);
			DrawOutline(rApplication.mOutlineVertices, IM_COL32(0, 255, 0, 255), 1.5f * fScale);
		}
	}
	// Rewritten every frame because a surface-tier recreation replaces the manager and its text areas.
	engine::gpImGuiManager->UpdateTextArea(engine::kTextDebug, (rApplication.mFlags & ModelViewerApplication::ViewerFlags::kPaused) ? "PAUSED" : "");
	engine::gpImGuiManager->RenderTextAreas();
	const ImGuiIO& rInputOutput = ImGui::GetIO();
	bool bCaptureMouse = rInputOutput.WantCaptureMouse || ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow);
	float fViewportSize = std::min(pViewport->Size.x, pViewport->Size.y);
	if (bCaptureMouse || rApplication.mPreviews.empty() || !ImGui::IsMousePosValid(&rInputOutput.MousePos) || fViewportSize <= 0.0f)
	{
		rApplication.miDragButton = -1;
	}
	else
	{
		glm::vec2 mousePosition(2.0f * (rInputOutput.MousePos.x - pViewport->Pos.x - 0.5f * pViewport->Size.x) / fViewportSize, -2.0f * (rInputOutput.MousePos.y - pViewport->Pos.y - 0.5f * pViewport->Size.y) / fViewportSize);
		if (rApplication.miDragButton >= 0 && !ImGui::IsMouseDown(static_cast<ImGuiMouseButton>(rApplication.miDragButton)))
		{
			rApplication.miDragButton = -1;
		}
		else if (rApplication.miDragButton < 0)
		{
			// A picking click starts no drag, so neither the click nor holding it afterwards orbits.
			if (bHardpointsActive && (rApplication.mFlags & ModelViewerApplication::ViewerFlags::kPicking) && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
			{
				PickHardpoint(rApplication);
			}
			else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right))
			{
				rApplication.miDragButton = ImGui::IsMouseClicked(ImGuiMouseButton_Left) ? ImGuiMouseButton_Left : ImGuiMouseButton_Right;
				rApplication.mPreviousMousePosition = mousePosition;
			}
		}
		else
		{
			glm::vec2 delta = mousePosition - rApplication.mPreviousMousePosition;
			glm::vec2 anchor = rApplication.mPreviousMousePosition;
			rApplication.mPreviousMousePosition = mousePosition;
			float fDeltaLength = glm::length(delta);
			if (fDeltaLength > 0.0f)
			{
				float fAnchorLength = glm::length(anchor);
				if (fAnchorLength > 0.375f)
				{
					anchor *= 0.375f / fAnchorLength;
				}
				int64_t iSteps = std::max(1i64, static_cast<int64_t>(std::ceil(fDeltaLength / 0.25f)));
				glm::vec2 increment = delta / static_cast<float>(iSteps);
				for (int64_t i = 0; i < iSteps; ++i)
				{
					if (rApplication.miDragButton == ImGuiMouseButton_Left && !(rApplication.mFlags & ModelViewerApplication::ViewerFlags::kFlying))
					{
						pCamera->mArcBall.beginDrag(anchor);
						pCamera->mArcBall.drag(anchor + increment);
					}
					else if (rApplication.miDragButton == ImGuiMouseButton_Right)
					{
						pCamera->RotateSun(anchor, anchor + increment);
					}
				}
			}
		}
	}
	int64_t iScrollDelta = 0;
	if (!bCaptureMouse && !rApplication.mPreviews.empty())
	{
		if (rApplication.mFlags & ModelViewerApplication::ViewerFlags::kFlying)
		{
			// ImGui reports wheel notches; the engine framing zoom consumes raw Win32 wheel units, as Sandbox's Input does.
			iScrollDelta = std::lround(rInputOutput.MouseWheel * WHEEL_DELTA);
		}
		else
		{
			pCamera->Zoom(rInputOutput.MouseWheel);
		}
	}
	pCamera->mCameraInput.iScrollDelta = iScrollDelta;
	engine::gpGraphics->Refresh();
}

} // namespace game
