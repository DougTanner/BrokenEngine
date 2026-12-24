<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T00:31:27.610Z","dependsOn":[],"tier":2} -->
# Read the deposit debug views from the shared debug texture arrays

## Context

The F2 debug views read their textures from three indexed arrays with one entry
per slot, one array per color channel (`mppDebugTextures`, `mppDebugTexturesB`,
`mppDebugTexturesC`). The two lighting-deposit views bypass the second and
third arrays and read a separate three-entry array instead. Root `AGENTS.md`
`## Directives` (KISS, YAGNI, DRY: reuse existing mechanisms) is not met: the
same three deposit textures are published twice, and the combined-direction
calculation exists twice. The finding comes from an architecture review of
`Engine/Data/Shaders`; it is pre-existing code, not a regression.

Verified at `b8138cb4e41446a4171f17ee7625d18ff2e7bacb`:

- `Engine/Source/Graphics/Managers/RenderTargetTextures.h:41` declares
  `mppLightingDepositTextures[3]`; `RenderTargetTextures.cpp:859`, in
  `CreateLightingTextures`, fills it with the three `mpLightingTextures`. Its
  only reader is `PipelineManager.cpp:136`.
- `RegisterDebugTextures` (`RenderTargetTextures.cpp:865`) registers the deposit
  intensity slot at lines 876-879 and the deposit direction slot at lines
  881-884. Both put `mpLightingTextures[0]` in all three arrays, so their B and
  C entries never name the green and blue deposit textures. The spread slots
  (lines 886-893) already register channels 0, 1, and 2 in A, B, and C.
- `PipelineManager.cpp:135-138` binds the A array, the deposit array, the B
  array, and the C array, all with only `DescriptorFlags::kCombinedSamplers`, so
  they share one sampler. None sets `iExplicitBinding`, so each binding number
  is its position in the list (`Objects/PipelineDescriptorWriter.cpp:257`).
- `Engine/Data/Shaders/DebugTexture.frag:13-16` declares the matching bindings 2
  to 5. The deposit intensity branch (lines 57-67) and deposit direction branch
  (lines 68-83) sample `pLightingDepositSamplers`. The spread direction branch
  (lines 84-97) samples the indexed arrays, then repeats the deposit direction
  arithmetic exactly.
- `f4Sample` (line 30) already holds `debugTextures[iIndex]`, which is deposit
  channel 0 in both deposit slots, so the deposit branches sample it a second
  time.

## Design

These choices are the author's recommendation: they reuse the route the spread
views already take.

1. In `RegisterDebugTextures`, register `mpLightingTextures[1]` as the B entry
   and `mpLightingTextures[2]` as the C entry of both deposit slots. The A
   entries and formats stay as they are.
2. Remove `mppLightingDepositTextures` and its assignment in
   `CreateLightingTextures`, keeping the `mppLightingFinalTextures` assignment
   in the same loop.
3. Remove the deposit entry from the debug texture pipeline's
   `descriptorInfos`.
4. In `DebugTexture.frag`, remove `pLightingDepositSamplers` and move
   `pDebugTexturesB` to binding 3 and `pDebugTexturesC` to binding 4. This lands
   together with item 3, because the C++ binding numbers follow list order.
5. In the deposit intensity branch, use `f4Sample`, `pDebugTexturesB[iIndex]`,
   and `pDebugTexturesC[iIndex]` for red, green, and blue.
6. Replace the two combined-direction branches with one that accepts
   `kiDebugTextureFormatFloat16DepositDirectionCombined` or
   `kiDebugTextureFormatFloat16SpreadDirectionCombined`, with the existing
   indexed samples and arithmetic. Keep the comment on the EWNS channel order
   and weighting, and word the branch comment for both formats.

The displayed result of every F2 view stays the same: the image views, sampler,
texture coordinates, channel order, and arithmetic are unchanged. The gain is
simpler code; no GPU time saving is claimed.

## Critical files

- `Engine/Data/Shaders/DebugTexture.frag`
- `Engine/Source/Graphics/Managers/RenderTargetTextures.h`
- `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp`
- `Engine/Source/Graphics/Managers/PipelineManager.cpp`

## In scope

- `DebugTexture.frag`: the Set 1 sampler declarations, the deposit intensity
  branch, and the two combined-direction branches.
- `RenderTargetTextures`: the `mppLightingDepositTextures` member, its
  assignment in `CreateLightingTextures`, and the B and C entries of the two
  deposit slots in `RegisterDebugTextures`.
- `PipelineManager.cpp`: the `descriptorInfos` list of `kPipelineDebugTexture`.

## Out of scope

- Slot order and count, the unused-slot fill, and the terrain, spread, and
  combine registrations.
- The `kiDebugTextureFormat*` constants, including those no slot uses, and their
  other branches in `DebugTexture.frag`.
- `DebugTexture.vert`, `GlobalUniforms.cpp`, and the F2 input and Tweaks
  controls.
- `mppLightingFinalTextures` and every lighting pass.

## Risk triggers and invariants

- Tier 2: the change is scoped to one subsystem, the client renderer. It is
  above Tier 1 because it changes a descriptor binding contract between C++ and
  GLSL and removes a public member.
- The Set 1 binding numbers in `DebugTexture.frag` must match the order of
  `descriptorInfos`.
- Every array entry must keep naming a live texture after the lighting textures
  are recreated; `CreateLightingTextures` still ends by calling
  `RegisterDebugTextures`.
- The shader change needs a DataPacker export with the client build.
- No simulation, CRC, replay, save, wire, threading, or shared uniform layout
  exposure.

## Acceptance criteria

- `mppLightingDepositTextures` and `pLightingDepositSamplers` no longer appear
  in the source tree, and `DebugTexture.frag` holds one combined-direction
  calculation.
- The shader export succeeds, and so do the client and ModelViewer builds, which
  both compile the two changed `.cpp` files.
- The user confirms by `.agents/references/visual-verification.md` that the F2
  views look the same as before. Press F2, then use the Left and Right arrow
  keys to step through the slots: terrain elevation, deposit intensity in RGB,
  deposit direction, each spread pass, then combine. Deposit intensity must
  still show colored light in its own color, which proves the green and blue
  channels are routed correctly.

## Notes

The evidence is from reading the source; the supplied review records no build,
rendered comparison, or timing measurement.
