# ThirdParty

Vendored external libraries. Upstream source stays pristine: never edit files
inside an external library tree. Adding a library requires explicit user
approval and license review.

## Adaptation and Consumption

- Implementation adaptation belongs in `Prebuilts/Source/` wrappers: unity
  units, generated configuration shims, implementation-only defines, and
  source-level warning boundaries. The executable-owned mimalloc wrapper lives
  in `Engine/Source/Memory/Mimalloc.cpp`.
- A wrapper routes its library's assert hook to the engine `ASSERT` from
  `Common/ErrorUtils.h`, so library checks fire in every configuration. When a
  header also expands that hook in PCH units, share it through a
  `Prebuilts/Source/` adapter header (as `Json.h` does for `JSON_ASSERT`), or
  define it token for token identically in the wrapper and
  `Common/ExternalHeaders.h` (as `ImGui.cpp` does for `IM_ASSERT`), so the
  header's inline functions keep one definition.
- PCH-backed consumption defines, suppressions, and includes belong in
  `Common/ExternalHeaders.h`, gated by `BT_CLIENT`, `BT_ENGINE`, `BT_SERVER`,
  or `BT_DATA_PACKER` as appropriate.
- PCH-less AgentTools centralize shared consumption in
  `Tools/ToolCommon/ToolCliCommon.h`.
- Outside those two headers that gather each library's includes, third-party
  headers appear only in shared `Prebuilts/Source/` adapters and implementation
  wrappers that must include upstream sources directly.

Compiled units link through the shared ThirdParty static library.
`Prebuilts/Platforms/VisualStudio2026/AGENTS.md` owns build configuration,
output naming, and project registration.

Runtime wrappers live mainly under `Prebuilts/Source/Engine/`; offline asset
wrappers live under `Prebuilts/Source/DataPacker/`. Some libraries compile
directly from a permitted upstream subtree when their build does not use a
unity wrapper. Preserve existing deterministic choices such as the scalar BC
encoder and integer-quantized Clipper2 path.

Leaving one of a library's files out of a wrapper is a decision, not an
oversight. DirectXTK's `Keyboard.cpp` is deliberately not compiled: our own Raw
Input path owns keyboard state. Compiling it would add a second source of
keyboard state, let the debug UI swallow key presses, and break bindings that
read the generic Alt/Shift/Ctrl virtual keys — the Alt+F4 quit binding among
them — because DirectXTK reports only the left/right-specific keys. Do not unify
the keyboard onto DirectXTK to match the mouse and gamepad paths; see
`Engine/Source/Input/AGENTS.md`.

Keep `IMGUI_IMPL_WIN32_DISABLE_GAMEPAD` in `Prebuilts/Source/Engine/ImGui.cpp`
(see `Engine/Source/Input/AGENTS.md` for ImGui gamepad ownership); `ModelViewer`
has no gamepad navigation.

ArcBall's complete implementation is compiled only through
`Prebuilts/Source/Engine/ArcBall.cpp`.
Its shared `ArcBall.h` adapter owns `GLM_FORCE_SWIZZLE`, `GLM_FORCE_CTOR_INIT`,
the `glm::float_t = float` alias, and namespace `arc_ball` before upstream
header consumption. Both the wrapper and client exposure use this adapter and
the existing `ThirdParty/glm` include root; keep their GLM configuration
identical.

`Prebuilts/Source/Engine/Json.h` is the shared `nlohmann::json` adapter owning
`JSON_ASSERT`, `JSON_STRICT_NUL_HANDLING`, and the `nlohmann/json.hpp` include
so consumers keep one definition and matching inline ABI tags; see that header
for its consumers and prerequisite include contract.

## License Policy

Only permissive licenses compatible with closed-source commercial
redistribution are accepted: MIT/X11, BSD-2/3-Clause, Apache-2.0, zlib/libpng,
Boost 1.0, ISC, Unlicense, public domain, and CC0.

Reject GPL, AGPL, LGPL, MPL, EPL, CDDL, SSPL, source-available, and
non-commercial-only terms. For a multi-licensed dependency, import and compile
only files covered by the approved permissive license.

Before importing or registering a library:

1. Read its `LICENSE` or `COPYING` file.
2. Confirm every compiled file is under accepted terms.
3. Record required notices and attribution with the repository's distributed
   licenses.
4. Obtain explicit user approval before adding the dependency.

`scb-check` is an upstream submodule. Preserve its upstream Apache-2.0
`LICENSE`; its pinned `pyproject.toml` declares `license = "MIT"`. These are
separate source facts, not a synthesized license conclusion.

`lz4/lib/**` is BSD-2-Clause and may be linked. Do not reference its
GPL-covered `programs`, `tests`, or `examples` trees from any project.

Assimp's root license does not cover every incorporated notice. Its selected
closure also uses MIT, ISC, Boost, zlib/Irrlicht, and Paul Hsieh's explicitly
offered three-clause BSD grant for SuperFastHash. Preserve the additional Qt,
Hsieh, and Irrlicht notices in `Prebuilts/Source/DataPacker/assimp/NOTICES.txt`;
DataPacker's attribution collector distributes them with the nested licenses.

`cpm-arc-ball` is approved under MIT, copyright 2013 James Hughes. Its selected
source closure is `arc-ball/ArcBall.cpp` and `arc-ball/ArcBall.hpp`; exclude its
CPM scripts, tests, examples, and dependency downloads from compilation.
Preserve the complete upstream root `LICENSE`; the existing attribution
collector copies it to `Attribution/cpm-arc-ball/LICENSE`.

## Boundaries

Do not add or edit `AGENTS.md` inside external library or submodule folders.
Upstream-owned copies are pristine third-party data and do not override Broken
Engine policy. This file owns the upstream and license boundary; the existing
Prebuilts platform document owns build registration.
