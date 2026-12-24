<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T02:22:07.509Z","dependsOn":[],"tier":3} -->
# Remove the debug texture formats and uniform no F2 view uses

## Context

Each F2 debug view is a slot that names a debug texture format, and
`DebugTexture.frag` has one branch per format. Two formats belong to no slot, so
their branches never run, and one of those dead branches is the only shader
reader of the uniform `fCombinePassNormalizationScale`. Root `AGENTS.md`
`## Directives` (KISS, YAGNI) is not met. This is pre-existing code, not a
regression; nothing shown on screen is wrong.

Verified in the source, with every tree under `Projects/` searched too:

- `RenderTargetTextures::RegisterDebugTextures`
  (`Engine/Source/Graphics/Managers/RenderTargetTextures.cpp:863`) is the only
  writer of `mpiDebugTextureFormats` (lines 873, 878, 883, 891 and 898). It
  registers terrain elevation, linear visible area, combined direction and UNORM
  directional. No slot names `kiDebugTextureFormatFloat16LightingDirectional`
  (0) or `kiDebugTextureFormatFloat16Linear` (2).
- The slots past `miDebugTextureCount` get no format, so they can hold the
  array's zero, which is format 0, but no view reaches them.
  `gDebugTextureIndex` is changed only by the F2 next and previous keys
  (`Engine/Source/GameBase.cpp:161-178`), which wrap at `miDebugTextureCount`,
  and by the clamp at the end of `RegisterDebugTextures`.
- `Engine/Source/Graphics/Render/GlobalUniforms.cpp:458` copies the slot's
  format into the uniform; it is the only source of `fDebugTextureFormat`.
- The two constants are otherwise used only by their branches,
  `Engine/Data/Shaders/DebugTexture.frag:31-40` and `:50-55`.
- `fCombinePassNormalizationScale` is declared at
  `Engine/Data/Shaders/ShaderGlobalLayout.h:185`, written every frame at
  `Engine/Source/Graphics/Render/LightingUniforms.cpp:118`, and read only at
  `DebugTexture.frag:34`. The local variable of the same name
  (`LightingUniforms.cpp:117`) also feeds `fCombinePassTotalScale`, which
  `Lighting/LightCombine.comp` reads and which stays.
- That dead branch is also the only call of `Uchimura` in `DebugTexture.frag`.
  Three comments still name `DebugTexture.frag` as a user of the tone curve or
  the scale: `ShaderGlobalLayout.h:171`, `ShaderGlobalLayout.h:183-184` and
  `LightingUniforms.cpp:105`.

## Design

These choices are the author's recommendation: they delete what nothing uses and
change nothing else.

1. In `DebugTexture.frag`, delete the two branches. The UNORM directional branch
   becomes the first `if`.
2. In `ShaderLayoutsBase.h`, delete the two constants and number the six that
   remain consecutively from 0, in their present order. Number 5 is already
   unused, so removing 0 and 2 would otherwise leave three gaps. The numbers
   carry no meaning: C++ copies one into the uniform, the shaders compare it
   with the named constants, and nothing stores it or indexes by it.
3. In `ShaderGlobalLayout.h`, delete the `fCombinePassNormalizationScale`
   member. Reword the comment above it to describe `fCombinePassTotalScale`
   alone, and drop `DebugTexture.frag` from the tone curve comment.
4. In `LightingUniforms.cpp`, delete the write to that member. Keep the local
   variable and the calculation of `fCombinePassTotalScale` as they are, so its
   value stays exactly the same. Reword the comment at line 105 so that it names
   `LightCombine.comp` alone.

## Critical files

- `Engine/Data/Shaders/DebugTexture.frag`
- `Engine/Data/Shaders/ShaderLayoutsBase.h`
- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Source/Graphics/Render/LightingUniforms.cpp`

## In scope

- `DebugTexture.frag`: the branches for
  `kiDebugTextureFormatFloat16LightingDirectional` and
  `kiDebugTextureFormatFloat16Linear`, and the `else if` that becomes the first
  `if`.
- `ShaderLayoutsBase.h`: the `kiDebugTextureFormat*` constants.
- `ShaderGlobalLayout.h`: the `fCombinePassNormalizationScale` member, the
  comment above it, and the tone curve comment.
- `LightingUniforms.cpp`: the write to that member and the comment on the tone
  curve segment constants.

## Out of scope

- `kiDebugTextureFormatRgb` and `kiDebugTextureFormatGrayscaleR`, apart from
  their numbers. No slot uses them today either, but the saved feature
  `Documents/Features/Graphics/ScreenSpaceIndirectLightingInputs.md`
  `### Inspection` relies on both.
- Slot registration, `DebugTexture.vert`, `GlobalUniforms.cpp`, and the F2 keys.
- `fDebugTextureLinearRange`, which other formats read.
- The `Uchimura` function, its inputs, `fCombinePassTotalScale`, and every
  lighting pass.

## Risk triggers and invariants

- Tier 3, trigger: data layout. Deleting a member moves every later member of
  the shared CPU/GLSL `GlobalLayout`. The change is otherwise confined to the
  client renderer.
- C++ and GLSL read the same header with scalar layout, so member order and
  offsets stay matched as long as programs and shaders are built from the same
  header.
- The hash of `ShaderLayoutsBase.h` and `ShaderGlobalLayout.h` is part of the
  shader pack version (`Engine/Platforms/VisualStudio2026/Engine.props`
  `GenerateShaderGlobalLayoutHash`, `DataPacker/Source/Main.cpp`), so old
  programs reject new packs and new programs reject old ones with no manual
  version change. All shaders export again.
- The displayed result of every F2 view and of the lit scene is unchanged.
- No simulation, CRC, replay, save, wire, or threading exposure.

## Acceptance criteria

- A search of `Engine`, `Projects`, `Common`, `DataPacker` and `Tools` finds
  neither removed constant and no shader or C++ use of a
  `fCombinePassNormalizationScale` member; only the local variable in
  `LightingUniforms.cpp` keeps the name.
- The six remaining format constants have the values 0 to 5, each once.
- No comment names `DebugTexture.frag` as a user of the tone curve or the pass
  scale.
- The shader export succeeds, and so do the BrokenEngineSandbox client, server
  and ModelViewer builds, which all compile the edited headers.
- By `.agents/references/visual-verification.md`, the lit scene and every F2
  view look the same as before the change. With the client in a world, press F2,
  then use the Right arrow key to step through terrain elevation, deposit
  intensity, deposit direction, each spread pass, and combine.

## Notes

The evidence is from reading the source; no run observed a fault, because there
is none to see. The gain is simpler code. No GPU time saving is claimed.
