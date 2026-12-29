#pragma once

namespace engine
{

enum class LaunchOptionFlags : uint8_t
{
	kLoopbackOnly = 1 << 0, // bind game/discovery sockets to loopback and disable LAN discovery broadcast
#if defined(BT_CLIENT)
	kRenderDoc    = 1 << 1, // force-load renderdoc.dll before instance creation and expose the in-app capture API (client; requires kbRenderDoc)
#endif
	kVerifyData   = 1 << 2, // verify required pack manifests in the resolved data directory and exit before normal startup
};

// Parsed once in ProcessMain before any subsystem starts.
struct LaunchOptions
{
	// An agent-launched process has no one to answer a modal dialog, so startup failures log and exit instead.
	int64_t iAgentPort = 0; // 0 = agent command channel disabled
	common::Flags<LaunchOptionFlags> flags;
	std::filesystem::path logFile; // empty = no log-file sink
	std::string scenePath;
	std::filesystem::path dataDirectory; // empty = executable-sibling Data; --data-directory supplies an existing absolute directory
	std::filesystem::path appDataDirectory; // empty = roaming AppData; --app-data-directory supplies an existing absolute directory
#if defined(BT_CLIENT)
	VkExtent2D vkWindowedExtent {.width = 0, .height = 0}; // {0,0} = not requested; --windowed WxH forces a windowed client size (overrides fullscreen at the read sites, never mutates gFullscreen)
#endif
};

inline LaunchOptions gLaunchOptions {};

// Parse GetCommandLineW() into gLaunchOptions. Unknown args log kWarning and are ignored. Returns false on a
// fatal argument error (e.g. --agent-port out of [1, 65535]) — the caller must abort startup.
bool ParseLaunchOptions();

#if defined(BT_CLIENT)
// True for an agent-harness client: a kbAgent build launched with --agent-port. Every physical (human) input
// chokepoint is suppressed for the process lifetime, leaving the harness's synthetic input as the sole source,
// except IME result characters, which still reach an active ImGui text field on a focused window.
// Constant from the ProcessMain parse (equals agent-channel existence) — never flips mid-run.
inline bool PhysicalInputSuppressed()
{
	return kbAgent && gLaunchOptions.iAgentPort != 0;
}

// std::nullopt keeps launch behavior; a set value overrides --windowed and the saved fullscreen preference without changing it.
inline std::optional<bool> gOptionalAgentFullscreenOverride = std::nullopt;

// Shows a modal startup-error dialog titled with the game name; an agent launch shows nothing.
void ShowStartupError(const char* pcText);
#endif

// Every game's client and ModelViewer create one name at startup and every game's server the other, so one Windows
// session runs at most one of each. Get-AgentInstanceMutexName in .agents/scripts/AgentScriptCommon.psm1 repeats both.
#if defined(BT_CLIENT)
inline constexpr const char* kpcInstanceMutexName = "Broken Engine Client";
#else
inline constexpr const char* kpcInstanceMutexName = "Broken Engine Server";
#endif

// An empty result means the start was refused and already reported, so the caller exits with a nonzero code. A caller
// that continues keeps the handle until it exits.
common::ScopedHandle AcquireInstanceMutex();

} // namespace engine
