# Engine UI - Shared Wrapper and Screen Infrastructure

Shared runtime settings, standard localization, player-facing menu helpers, the
seven standard menu screens, renderer quality levels, network-pending controls,
and client-only curve/editor support. Screen composition and the standard-menu
game contract live in Screens (`Screens/AGENTS.md`); engine Tweaks registration
contracts live in TweaksScreen (`Screens/TweaksScreen/AGENTS.md`); the game-side
localization facade lives in game UI (the game project's own
`Source/Ui/AGENTS.md`). Tweaks, game, sound, and graphics settings persistence
is engine-owned here; keybind persistence lives in `../Input/AGENTS.md`.

## Wrapper Contracts

- `Wrapper` stores float, bool, or discrete values with one-consumer change
  tracking. `Changed<T>()` advances the previous-value state, so exactly one
  consumer may poll a wrapper each frame.
- Mutate through `Set` or `Reset`, or restore defaults with
  `mfCurrent = mfDefault`; wrapper assignment is disabled. `Set` leaves the
  prior value intact so the next poll observes a change. `Reset` updates both
  values and is for initialization or capability clamping that must not trigger
  rebuilds.
- A discrete wrapper holds only allowed values: loading follows
  `## Settings Persistence`, capability clamps write only allowed values, and
  `GetIndex()` asserts on any other value. Float wrappers may snap to a
  configured grid.
- One-argument construction is Boolean-only. Non-Boolean numeric and enum
  constructors are deleted so a scalar cannot silently convert to the Boolean
  overload; floats use the ranged constructor and discrete values supply an
  allowed-value set.
- A Tweaks control's visible label (including a slider's label) must use the
  wrapper identifier's words in the same order, with the naming prefix removed
  and spaces between words: `gPbrBrdfDiffuse` becomes `Pbr Brdf Diffuse`. This
  makes the wrapper searchable from its on-screen label. Player-facing menu
  labels are worded for the player and are harness names owned by
  `Screens/AGENTS.md` `## Shared Authoring Rules`.
- Wrapper bounds annotated with shader invariants (such as
  `gWaterMediumDirectionalSpread` in `WaterWrappersBase.h`) are correctness
  constraints, not UI tuning.
- Settings that alter baked render-target dimensions (such as
  `gWaterFoamTextureSize`) or recorded pass structure (such as `gWaterLevel`
  and `gWaterDisableMediumWaves`) must participate in `Graphics::Refresh`;
  prefer per-frame uniforms when recreation is unnecessary.
- `WaterWrappersBase.h` keeps Low and Medium FFT wave controls independent with
  no shared wave-scale wrapper, and keeps foam texture picker ranges aligned
  with the catalogs in
  [TextureManager](../Graphics/Managers/AGENTS.md#texturemanager).

## Localization

- `LocalizationBase.h` owns the localization vocabulary: `Language` (a scoped
  `int32_t` enum whose values 0..5 are persisted in the game settings file),
  `kiLanguageCount`, the `LanguageOption` labels in enum order, the
  selected-language state `geLanguage`, and `StandardString` with the standard
  menu strings. Game UI re-exports these through its facade (the game project's
  own `Source/Ui/AGENTS.md`).
- The UTF-32 standard table lives in `LocalizationBase.cpp` with internal
  linkage. Its outer extent stays deduced so the trailing all-empty sentinel row
  plus the `static_assert` catches a dropped or added row; an empty language
  cell falls back to English.
- `InitializeLocalization` sets the locale and uppercases the table in place. It
  is startup work, called from the `Game` constructor on both builds, and never
  runs in the main loop.

## Menu and Panel Helpers

- Engine UI owns reusable player-facing menu layout and interaction helpers,
  including workbuffer-backed localized text conversion, wrapper controls,
  common sizing, menu chrome, and slide-panel behavior. Game UI owns the HUD's
  composition, game-state gating, labels, and interaction flows.
- Side-panel hover (`ComputeMouseOpennessTarget`) is the full-height strip on
  the panel's side, measured by horizontal distance only, per the layout
  contract (`../../../Documents/UserInterfaceDesign.txt` section
  `11. Verification`). Layout rule: any future top or bottom bar's hover is the
  full-width strip on its edge, measured by vertical distance only.

## Graphics Quality Levels

- The renderer quality levels are engine-owned client-only wrappers that drive
  derived renderer wrappers (see `## Settings Persistence` for storage;
  `GraphicsQualityWrappersBase.h` owns `gWaterLevel`'s extra per-frame role).
  Water recreation rules live in
  [CommandBufferManager](../Graphics/Managers/AGENTS.md#commandbuffermanager).
- Apply functions write derived renderer wrappers through `Set` when a level
  changes and once after both successful and failed graphics-settings loads.
  `Graphics::Refresh` is the sole consumer polling those wrappers; apply
  functions never call `Changed<T>()`.

## Settings Persistence

- `SoundSettings.bin`, versioned by `SoundSettings::kiVersion`, persists the
  three volume controls plus `gMuteInBackground` (`Mute in background`), which
  save and load preserve and reset restores to its default. When
  `ReadAndValidateVersionHeader` rejects the file, settings fall back to
  defaults.
- Background mute is client presentation state and remains outside
  Frame/PostRender CRC and network state.
- `GraphicsSettings.cpp` persists the engine-owned player-facing quality levels
  declared in `GraphicsQualityWrappersBase.h` in `GraphicsSettings.bin`. A
  selected level is the persisted source of truth; derived renderer wrapper
  values are not serialized. Water mesh detail is fixed at the
  `gWaterShapeDetail` default and is not persisted.
- `GraphicsSettings.bin`, versioned by `GraphicsSettings::kiVersion`, persists
  the fields of `struct GraphicsSettings` in `GraphicsSettings.cpp`, which owns
  what is persisted. Lighting, Water Foam and Break Repetition default on, and
  Defaults restores them. Older versions fail the current-format gate and use
  defaults. Water Foam, Break Repetition and Orthographic Projection are
  validated Boolean bytes; any value other than zero or one rejects the whole
  file before application. Undefined bits in `GraphicsSettingsFlags` also reject
  the file, so flag-bit changes must update `FindInvalidGraphicsSetting`.
- The game, sound, and graphics loaders check every persisted language index,
  float, quality level, present mode, sample count, and UI theme before applying
  any. A non-finite or out-of-range value, or a discrete value (present mode,
  sample count, quality level, UI theme) that its wrapper's `IsAllowed` rejects,
  rejects the whole file with one warning, and every setting it holds stays at
  its default, as when the file is missing. Accepted floats keep the wrapper's
  normal snapping.
  The Tweaks layout is gated instead as `Screens/TweaksScreen/AGENTS.md`
  `## Registration and Layout Contracts` states.
- `GameSettings.cpp` persists the selected language, UI font scale, opaque-UI
  toggle, UI opacity, and UI theme in `GameSettings.bin`, versioned by
  `GameSettings::kiVersion`. The language is stored as a fixed-width `int32_t`
  so the `Language` enum's underlying type never decides the file layout; an
  index outside the enum rejects the file.
- `TweaksSettings.cpp` persists the Tweaks visibility flag and the Tweaks
  section state in `TweaksSettings.bin`, POD versioned by
  `TweaksSettings::kiVersion` and written through the engine versioned-file
  helpers, in `kbDebugInput` builds only.

## Shared Types

- `engine::UiState`, the unguarded `engine::GameBase` members `meUiState` and
  `mpcModalMessage`, and the unguarded `GameBase::mGameFlags` main-menu flag
  form the shared engine/game UI-state contract. The engine owns their public
  vocabulary and storage for both client and server; the game HUD retains its
  own state transitions, gating, and rendering semantics.
- The client-only `engine::gbShowImGui` in `ImGuiManager.h` is the Tweaks
  visibility flag every client program reads and writes, outside that shared
  contract.
- The client-only `StandardMenuFeature`, `StandardMenuState`,
  `StandardMenuModel`, and `StandardMenuAction` types plus the `game::Game`
  member `GetStandardMenuModel` and the `GameBase` member
  `ApplyStandardMenuAction`, which the screens call, extend that contract for
  the engine-owned menus. They are the only surface through which a standard
  screen reaches the client session runtime and frame transitions; their usage
  rules live in Screens (`Screens/AGENTS.md`). No server declaration depends on
  them.
- The client-only `GameBase::mChatLog` (`ChatLog.h`) is the shared chat and
  editor state that `Client::ServerChat` appends to. `GameBase::ProcessInput`
  opens the chat box and suppresses gameplay input while `IsAnyEditorOpen()`
  holds; `ChatScreen` owns rendering and dismissing the UI
  (`Screens/AGENTS.md` `## Screen-Specific Contracts`).
- Height-dependent wrapper groups resolve camera-height-conditioned render
  values; Render (`../Graphics/Render/AGENTS.md`) owns how those resolved values
  reach the per-frame GPU buffers.
- Client-only curves use bounded monotone cubic interpolation and an ImPlot
  editor. Endpoints remain X-locked and interior control points ordered.
- The Lighting tab deliberately keeps two combine curves, `gCombineCurveOld` and
  `gCombineCurveNew`, behind the `gbUseCombineCurveNew` toggle so tuning can be
  compared live against the shipping baseline (collapse to a single curve once
  tuning settles), alongside two independent enable toggles
  (`gCombineDirectionalEnabled`, `gCombineAmbientEnabled`) that gate
  presentation intensity without altering lighting passes or stored slider
  values (`RenderLightingMain` in `LightingUniforms.cpp` and
  `PopulateSunAndLighting` in `GlobalUniforms.cpp` own the published uniforms).
- `NetworkUiControl` disables a control while authoritative state has not
  resolved its request; call `Update` every frame with that authoritative state.

Engine UI headers stay out of `Engine.h` and are included directly, or through
the game facade for localization, so a tuning edit to a wrapper header's inline
definitions recompiles only that header's includers, not the PCH. `ChatLog.h`
is the one exception: `GameBase.h` stores `mChatLog` by value, so it includes
`ChatLog.h` and carries it into the game PCH. Only localization
(`LocalizationBase.h`/`.cpp`) compiles into both builds without a
`BT_CLIENT`/`BT_SERVER` guard; every other file under `Engine/Source/Ui/`
(wrappers, settings, menu helpers, ImPlot types, and screens) is whole-file
`BT_CLIENT`-guarded and excluded from the server project, and no simulation code
reads a wrapper value (`../Frame/AGENTS.md` `## Simulation and Visual State`).

## See Also

- Screens (`Screens/AGENTS.md`) - Engine screen routing
- TweaksScreen (`Screens/TweaksScreen/AGENTS.md`) - Runtime parameter UI
  contracts
