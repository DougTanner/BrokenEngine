<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T21:52:48.223Z","dependsOn":[],"tier":1} -->
# Remove code-owned values from UserInterfaceDesign.txt body prose

## Context

`Documents/UserInterfaceDesign.txt` copies values that code owns into its body
prose (outside the `Files:` lists) at the sites below.

Section 2:

- The menu-text layer bullet reads `ScopedMenuFont / kfMenuUiScale (2.0)`.
  The value is owned by `kfMenuUiScale` in `Engine/Source/Ui/MenuUtils.h`
  (currently `inline constexpr float kfMenuUiScale = 2.0f;`).
- The TweaksScreen exception paragraph reads `uses its own kfUiScale = 1.5`.
  The value is owned by the file-local `kfUiScale` in
  `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreen.cpp`
  (currently `constexpr float kfUiScale = 1.5f;`).
- The Graphics scale-exception paragraph (the one beginning "MenuHeading always
  applies kfMainMenuHeadingScale") reads `its local base-font curve decreases
  from 2.0 to 1.2 across the supported Font Size preference`. The values are
  owned by the file-local `kfGraphicsFontScaleAtMinimum` and
  `kfGraphicsFontScaleAtMaximum` in
  `Engine/Source/Ui/Screens/GraphicsMenuScreen.cpp` (currently `2.0f` and
  `1.2f`, interpolated by `std::lerp` in `GraphicsMenuScreen::Render`).
- The style-geometry bullet reads `(padding, spacing, rounding, ~35 fields)`.
  The field count is owned by `ImGuiStyle::ScaleAllSizes` in
  `ThirdParty/imgui/imgui.cpp`, which currently scales 49 fields, so the
  copied count has already gone stale.
- The same bullet reads
  `ScaleAllSizes(std::max(kfMinimumStyleGeometryFactor, 2.0f * fUiScale))`
  and `small enough that 2.0f * fUiScale falls below
  kfMinimumStyleGeometryFactor`. The `2.0f` is an unnamed inline literal in
  `ImGuiManager::SetupThemeGeometry`
  (`Engine/Source/Graphics/Managers/ImGuiManager.cpp`, the
  `rStyle.ScaleAllSizes(...)` call), so code owns the value but no constant
  names it.

Section 6:

- The Graphics width paragraph reads `grows responsively from 0.5 to 0.9 of
  the display width`. The values are owned by the file-local
  `kfGraphicsMinimumWidthFraction` and `kfGraphicsMaximumWidthFraction` in
  `Engine/Source/Ui/Screens/GraphicsMenuScreen.cpp` (currently `0.5f` and
  `0.9f`, interpolated by `std::lerp` in `GraphicsMenuScreen::Render`).

Sections 3, 4, and 9:

- `4K-authored pixel constants` (section 3 rule (b) and the section 4
  paragraph) and `4K-pixel constants` (section 9) copy the reference
  resolution. Each game owns it as `kfUiReferenceHeight` in its
  `Data/TuningConstants.json` (currently `2160.0` in
  `Projects/BrokenEngineSandbox/Data/TuningConstants.json`), read by the engine
  as `game::kfUiReferenceHeight`; section 2 already names that constant and
  defines a screen "authored at that reference height".

Root cause: the prose restates numbers the code owns, contrary to the root
`AGENTS.md` progressive-disclosure directive ("A doc names the owning
identifier and never copies a number, default, range, or tuning value that
code owns"); the copied values go stale silently whenever the constants are
retuned.

Found as an out-of-scope leftover of a change that rewrote the section's
`Files:` list entries to symbol citations; that change left body prose
untouched.

## Design

Recommended: at each prose site, keep or substitute the owning identifier and
drop the copied value, so the prose names the owner only:

- `ScopedMenuFont / kfMenuUiScale (2.0)` becomes
  `ScopedMenuFont / kfMenuUiScale`.
- `uses its own kfUiScale = 1.5, pushing the font ...` becomes
  `uses its own kfUiScale, pushing the font ...`.
- `curve decreases from 2.0 to 1.2 across ...` becomes
  `curve decreases from kfGraphicsFontScaleAtMinimum to
  kfGraphicsFontScaleAtMaximum across ...`.
- `(padding, spacing, rounding, ~35 fields)` becomes
  `(padding, spacing, rounding, and every other field ScaleAllSizes scales)`.
- The `2.0f * fUiScale` formula and its repeat are described without the
  number: style geometry is pre-scaled by a fixed multiple of `fUiScale`
  through `ScaleAllSizes`, floored at `kfMinimumStyleGeometryFactor`, and the
  floor applies at a positive framebuffer height small enough that this
  product falls below `kfMinimumStyleGeometryFactor`.
- `from 0.5 to 0.9 of the display width` becomes
  `from kfGraphicsMinimumWidthFraction to kfGraphicsMaximumWidthFraction of
  the display width`.
- `4K-authored pixel constants` becomes `pixel constants authored at the
  reference height`, and `4K-pixel constants` becomes `pixel constants
  authored at the reference height`, relying on section 2's definition of
  `game::kfUiReferenceHeight`.

Rationale: the constant names identify the owners. The section 2 `Files:` list
already names the files of `kfMenuUiScale`, `kfUiScale`, the `ScaleAllSizes`
call, and `kfUiReferenceHeight`, and section 4's `Files:` list already names
`GraphicsMenuScreen.cpp` for the responsive width and font curve, so no further
citation is needed. For the unnamed `2.0f` literal, describing it without the
number keeps the change documentation-only; naming the literal as a constant
in `ImGuiManager.cpp` and citing that name would also remove the copy, but it
is a code change this Plan does not authorize. Rewrap only each edited
paragraph at about 80 columns per the root `AGENTS.md` prose-wrapping
directive.

## Critical files

- `Documents/UserInterfaceDesign.txt`

## In scope

- Body prose of `Documents/UserInterfaceDesign.txt` at these sites, each
  changed as `## Design` recommends, rewrapping only the edited paragraphs:
  - Section 2: the style-geometry bullet (its `~35 fields` count and both
    `2.0f * fUiScale` occurrences), the menu-text-layer bullet that names
    `ScopedMenuFont / kfMenuUiScale`, the "Documented exception: TweaksScreen"
    paragraph that names `kfUiScale`, and the Graphics base-font curve clause
    in the paragraph beginning "MenuHeading always applies
    kfMainMenuHeadingScale".
  - Section 3: rule (b)'s `4K-authored pixel constants`.
  - Section 4: the paragraph's `4K-authored pixel constants`.
  - Section 6: the Graphics width paragraph's `from 0.5 to 0.9 of the display
    width`.
  - Section 9: the paragraph's `4K-pixel constants`.

## Out of scope

- Other body prose in `Documents/UserInterfaceDesign.txt`. Checked and
  deliberately left: section 5's `rather than 0.5` (screen center, the
  geometric meaning of the pivot convention, not a tuning value), section 7's
  `BeginTable("GraphicsColumns", 2, ...)` (the two-column panel is the layout
  contract this document owns), section 3's `~1:1` and section 5's `/ 2`
  (arithmetic, not values).
- The `Files:` lists.
- Any code change, including naming the inline `2.0f` literal in
  `ImGuiManager::SetupThemeGeometry` or editing its `2x` code comments; any
  other document.

## Acceptance criteria

- Neither of these returns a match:
  `Select-String -LiteralPath 'Documents/UserInterfaceDesign.txt' -Pattern
  'kfMenuUiScale \(2\.0\)|kfUiScale = 1\.5|from 2\.0 to 1\.2|4K'` and
  `Select-String -LiteralPath 'Documents/UserInterfaceDesign.txt' -Pattern
  '~35 fields|2\.0f \* fUiScale|from 0\.5 to 0\.9'`.
- The prose sites name `kfMenuUiScale`, `kfUiScale`,
  `kfGraphicsFontScaleAtMinimum` / `kfGraphicsFontScaleAtMaximum`,
  `kfMinimumStyleGeometryFactor`, and
  `kfGraphicsMinimumWidthFraction` / `kfGraphicsMaximumWidthFraction`
  respectively, and the former `4K` sites refer to the reference height.

## Risk

Tier 1 trigger: documentation-only change with no code, invariant, or behavior
exposure. No determinism/CRC, serialization, wire, replay, affinity, threading,
shader, build, or live-verification exposure.

## Notes

- Locate the sites by their text rather than by line number.
- If preparation finds that describing the `2.0f` multiple without its number
  cannot keep section 2 accurate, naming the literal is a code change outside
  `## In scope`; surface it for re-planning rather than widening scope.
