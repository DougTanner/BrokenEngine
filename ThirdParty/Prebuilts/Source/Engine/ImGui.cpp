#include <cstdint>
#include <source_location>
#include <string_view>
#include "../../../../Common/ErrorUtils.h"

// ImGui Vulkan backend needs Volk for function loading
#define IMGUI_DEFINE_MATH_OPERATORS

// Compile in the test-engine ItemAdd/ItemInfo hooks (implemented in engine::AgentUiRegistry on the client). The
// ImGuiContext member gating them (TestEngineHookItems) exists unconditionally, so this adds no struct-layout change;
// hooks only fire when the agent layer sets g.TestEngineHookItems. Server translation units never reference ImGui
// symbols, so the linker does not pull this object from the shared static library.
#define IMGUI_ENABLE_TEST_ENGINE
#define IMGUI_IMPL_VULKAN_USE_VOLK
#define IMGUI_IMPL_VULKAN_VOLK_FILENAME <volk/volk.h>

// Engine input forwards gamepad navigation to ImGui; disable the Win32 backend's independent XInput poll.
#define IMGUI_IMPL_WIN32_DISABLE_GAMEPAD

#pragma warning(push, 0)
#pragma warning(disable: ALL_CODE_ANALYSIS_WARNINGS)

// Must match the Common/ExternalHeaders.h definition token for token, so imgui.h inline functions stay identical
// across units. Defining IM_ASSERT also keeps imgui.h from including <assert.h>.
#define IM_ASSERT(_EXPR) ASSERT(_EXPR)

#include "imgui/imgui.cpp"
#include "imgui/imgui_draw.cpp"
#include "imgui/imgui_tables.cpp"
#include "imgui/imgui_widgets.cpp"
#include "imgui/backends/imgui_impl_win32.cpp"
#include "imgui/backends/imgui_impl_vulkan.cpp"

#include "implot/implot.cpp"
#include "implot/implot_items.cpp"

#pragma warning(pop)
