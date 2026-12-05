#pragma once

#if defined(BT_CLIENT)

namespace engine
{

class Wrapper;

// Ceiling is 31, not 32: TweakSectionFlags is backed by uint32_t and AllSectionFlags() would need 1u << 32 (UB) at 32.
inline constexpr int64_t kiMaxTweakSections = 31;
inline constexpr int64_t kiInvalidTweakSection = -1;

// Enumerator-free by design. Section identity is assigned at startup by RegisterSection, so the engine names
// no section here and nothing has to be kept in lockstep. common::Flags only requires an unsigned underlying type.
enum class TweakSectionFlags : uint32_t
{
};

inline TweakSectionFlags SectionFlag(int64_t iSection)
{
	return static_cast<TweakSectionFlags>(1ui32 << iSection);
}

class TweaksScreen;

struct TweakSectionDescription
{
	// Toggle-bar label and ImGui window title/ID. Register with string literals only: consumed as a C string.
	std::string_view displayName;
	// Persisted identity, folded into the layout CRC. Kept distinct from displayName so relabeling a section
	// does not discard saved layout.
	std::string_view stableKey;
	void (*pRender)(TweaksScreen& rScreen) = nullptr;
};

// Persisted section layout, embedded by value in the engine TweaksSettings struct so exactly one
// array bound and one sizeof exist in the program. Padding is explicit (puiPadding) because the whole object is
// written verbatim and repeated saves of unchanged settings must be byte-identical.
struct TweakSectionState
{
	common::Flags<TweakSectionFlags> visible {};
	common::Flags<TweakSectionFlags> collapsed {};
	float pfWindowPositionX[kiMaxTweakSections] {};
	float pfWindowPositionY[kiMaxTweakSections] {};
	int8_t piActiveSubtab[kiMaxTweakSections] {};
	uint8_t puiPadding[1] {};
	// CRC of stable keys in registration order; on mismatch LoadState ignores saved layout and keeps defaults.
	common::crc_t crcLayout = 0;
};
static_assert(std::is_trivially_copyable_v<TweakSectionState>);
static_assert(sizeof(TweakSectionState) == 296, "TweaksSettings::kiVersion must be bumped with this layout");

class TweaksScreen
{
public:

	// Registry storage. Startup-only writes, immutable during rendering, and fixed-size so registration never allocates.
	inline static TweakSectionDescription mspSectionDescriptions[kiMaxTweakSections] {};
	inline static int64_t msiSectionCount = 0;

	TweaksScreen();

	// RegisterEngineTweakSections and game::RegisterGameTweakSections register sections on one thread before the first UI frame; the registry is immutable during rendering.
	static void RegisterSection(int64_t& riSection, const TweakSectionDescription& rDescription);
	static common::Flags<TweakSectionFlags> AllSectionFlags();

	void SaveState(TweakSectionState& rState) const;
	void LoadState(const TweakSectionState& rState);

	void Render();

	void RenderToggleBar();
	void RenderSectionWindow(int64_t iSection);

	bool BeginSubtab(const char* pcLabel, int64_t iSection, int64_t iTab);
	void WrapperSlider(std::string_view label, Wrapper& rWrapper, int64_t iSection, float fWidthMultiplier = 2.0f);
	void WrapperSeparatorText(std::string_view label);
	// Chevron selection wraps; names must contain exactly the wrapper's allowed values.
	void ChevronIndexSelector(std::string_view label, Wrapper& rWrapper, std::span<const std::string_view> names);

	std::string_view mActiveSlider;
	int64_t miActiveSliderSection = -1; // -1 for toggle bar, 0+ for sections

	common::Flags<TweakSectionFlags> mSectionVisible {};
	ImVec2 mpWindowPositions[kiMaxTweakSections] {};
	int8_t mpiActiveSubtab[kiMaxTweakSections] {};
	common::Flags<TweakSectionFlags> mApplySubtab {};
	common::Flags<TweakSectionFlags> mSectionCollapsed {};
	float mfToggleBarBottom = 0.0f;
};

// Startup-assigned dense section indices, written by RegisterEngineTweakSections(). kiInvalidTweakSection until then.
inline int64_t giTweakSectionPbr = kiInvalidTweakSection;
inline int64_t giTweakSectionTerrain = kiInvalidTweakSection;
inline int64_t giTweakSectionWater = kiInvalidTweakSection;
inline int64_t giTweakSectionLighting = kiInvalidTweakSection;
inline int64_t giTweakSectionShadow = kiInvalidTweakSection;
inline int64_t giTweakSectionSunMoon = kiInvalidTweakSection;
inline int64_t giTweakSectionMiscellaneous = kiInvalidTweakSection;
inline int64_t giTweakSectionSound = kiInvalidTweakSection;
inline int64_t giTweakSectionSmoke = kiInvalidTweakSection;
inline int64_t giTweakSectionWind = kiInvalidTweakSection;
inline int64_t giTweakSectionHexShield = kiInvalidTweakSection;

void RenderPhysicallyBasedRenderingSection(TweaksScreen& rScreen);
void RenderTerrainSection(TweaksScreen& rScreen);
void RenderWaterSection(TweaksScreen& rScreen);
void RenderLightingSection(TweaksScreen& rScreen);
void RenderShadowSection(TweaksScreen& rScreen);
void RenderSunMoonSection(TweaksScreen& rScreen);
void RenderMiscellaneousSection(TweaksScreen& rScreen);
void RenderSoundSection(TweaksScreen& rScreen);
void RenderSmokeSection(TweaksScreen& rScreen);
void RenderWindSection(TweaksScreen& rScreen);
void RenderHexShieldSection(TweaksScreen& rScreen);

// Registers the engine's sections. Called from Main.cpp immediately before the Graphics ctor (which builds
// ImGuiManager -> TweaksScreen) and therefore before LoadTweaksSettings(). Deliberately not in the
// TweaksScreen ctor: device loss recreates Graphics in place and would double-register.
void RegisterEngineTweakSections();

// Lists rWrapper for the toggle bar's Export the first time a Tweaks control changes it while a section draws. label
// must outlive the run (a string literal).
void RecordTweakChange(std::string_view label, const Wrapper& rWrapper);

TweaksScreen& GetTweaksScreen();

} // namespace engine

namespace game
{

// Defined by every client program and called by name from the engine Lighting, Smoke, Wind, and Sound sections.
// Sub-tabs are numbered from iFirstSubtab in the order drawn; Sound draws inline in the engine Volumes sub-tab.
void RenderLightingTweakExtensions(engine::TweaksScreen& rScreen, int64_t iSection, int64_t iFirstSubtab);
void RenderSmokeTweakExtensions(engine::TweaksScreen& rScreen, int64_t iSection, int64_t iFirstSubtab);
void RenderWindTweakExtensions(engine::TweaksScreen& rScreen, int64_t iSection, int64_t iFirstSubtab);
void RenderSoundTweakExtensions(engine::TweaksScreen& rScreen);

} // namespace game

#endif // BT_CLIENT
