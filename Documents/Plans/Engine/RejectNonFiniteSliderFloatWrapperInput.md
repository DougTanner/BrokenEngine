<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T14:41:13.940Z","dependsOn":[],"tier":2} -->
# Reject Non-Finite ImGui SliderFloat Input Before Wrapper::Set

## Context

ImGui's `SliderFloat` supports Ctrl-click text entry, which parses floating-point
input through UCRT `sscanf("%f")` (`ThirdParty/imgui/imgui_widgets.cpp`,
`DataTypeApplyFromText`). On Windows, UCRT parses `"nan"` into a quiet NaN.
`engine::Wrapper::Set(float)` (`Engine/Source/Ui/WrapperBase.h:127-130`) computes
`mfCurrent = std::clamp(Snap(fValue, mfStep), mfMin, mfMax)`, which preserves
NaN because both clamp comparisons against NaN evaluate false.

Three client UI slider helpers still pass `ImGui::SliderFloat` output directly
to `Wrapper::Set(float)` without checking `std::isfinite`:

1. `engine::WrapperSlider` in `Engine/Source/Ui/MenuUtils.cpp:60-68` — passes
   `fValue` from `ImGui::SliderFloat` at line 64 to `pWrapper->Set(fValue)` and
   sets `bChanged = true`.
2. `QualitySlider` in
   `Projects/ModelViewer/Source/ModelViewerApplication.cpp:1056-1067` — passes
   `fValue` from `ImGui::SliderFloat` at line 1062 to `rWrapper.Set(fValue)`.
3. `LightingSlider` in
   `Projects/ModelViewer/Source/ModelViewerApplication.cpp:1167-1188` — passes
   `fValue` from `ImGui::SliderFloat` at line 1175 to `rWrapper.Set(fValue)`
   and persists the values via `SaveLightingPreset(values)`.

Sibling sites `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreen.cpp:153` and
`Projects/ModelViewer/Source/ModelViewerApplication.cpp:1318` already gate
`ImGui::SliderFloat` with `&& std::isfinite(...)`. These remaining sibling
`Wrapper` slider sites are pre-existing and were deferred to a follow-up Plan.

## Design

Recommended change: append `&& std::isfinite(fValue)` to the `ImGui::SliderFloat`
`if` conditions at:

- `Engine/Source/Ui/MenuUtils.cpp:64` (`WrapperSlider`);
- `Projects/ModelViewer/Source/ModelViewerApplication.cpp:1062` (`QualitySlider`);
- `Projects/ModelViewer/Source/ModelViewerApplication.cpp:1175` (`LightingSlider`).

Rationale: checking `std::isfinite(fValue)` at the `ImGui::SliderFloat` branch
matches the existing sibling pattern in `TweaksScreen.cpp:153` and
`ModelViewerApplication.cpp:1318`, and prevents both storing NaN in
`Wrapper::mfCurrent` and firing downstream side effects (`bChanged = true` in
`WrapperSlider` and `SaveLightingPreset` in `LightingSlider`).

## Critical files

- `Engine/Source/Ui/MenuUtils.cpp` — `WrapperSlider` (lines 60-74).
- `Projects/ModelViewer/Source/ModelViewerApplication.cpp` — `QualitySlider`
  (lines 1056-1067) and `LightingSlider` (lines 1167-1188).

## In scope

- Guarding the `ImGui::SliderFloat` `if` conditions with `&& std::isfinite(fValue)`
  in `WrapperSlider` (`Engine/Source/Ui/MenuUtils.cpp:64`), `QualitySlider`
  (`Projects/ModelViewer/Source/ModelViewerApplication.cpp:1062`), and
  `LightingSlider` (`Projects/ModelViewer/Source/ModelViewerApplication.cpp:1175`).

## Out of scope

- Changing `engine::Wrapper::Set(float)` in `Engine/Source/Ui/WrapperBase.h` or
  adding a new wrapper helper.
- Non-`Wrapper` `ImGui::SliderFloat` controls (such as sun angle or `Nav Delay`).
- Any server targets or settings file formats.

## Acceptance criteria

- Code inspection confirms `WrapperSlider` (`Engine/Source/Ui/MenuUtils.cpp`),
  `QualitySlider`, and `LightingSlider`
  (`Projects/ModelViewer/Source/ModelViewerApplication.cpp`) each check
  `std::isfinite(fValue)` before calling `Set(fValue)` and any post-edit
  callback or preset save.
- BrokenEngineSandbox client and ModelViewer compile cleanly through `/compile`.

## Notes

- Change Workflow tier: Tier 2 (scoped behavior — client UI slider input
  validation in `Engine/Source/Ui/MenuUtils.cpp` and
  `Projects/ModelViewer/Source/ModelViewerApplication.cpp`).
- Exposure: client-only (`Engine/Source/Ui/MenuUtils.cpp` is whole-file
  `BT_CLIENT`-guarded; `ModelViewer` is client-only). No determinism/CRC,
  serialization/`.pack`/`kiVersion`, replay, wire, threading, shader, or
  allocation-contract changes.
