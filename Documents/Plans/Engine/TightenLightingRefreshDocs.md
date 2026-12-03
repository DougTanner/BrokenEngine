<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-03T02:15:02.847Z","dependsOn":[]} -->
# Tighten Lighting Refresh Documentation in Render AGENTS.md

## Context

Two accepted review findings remain on the world-lighting refresh bullet in
`Engine/Source/Graphics/Render/AGENTS.md` (`## Ordering and Publication`,
lines 36-49):

1. Duplicate clear rationale (`Engine/Source/Graphics/Render/AGENTS.md:42`,
   progressive-disclosure finding PD003): lines 31-35 already establish that
   `CommandBufferRecordMain::Record` clears the deposit and spread attachments
   by load op on every enabled world frame, and
   `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp:143-145` owns
   the local comment explaining why `LOAD_OP_CLEAR` suffices on a cadence skip
   or empty refresh. Repeating that empty refreshes rely on the spread load-op
   clears at line 42 duplicates that contract instead of stating only the
   remaining history-update requirement.
2. Misleading pending-reset wording
   (`Engine/Source/Graphics/Render/AGENTS.md:43`, coherence finding CR-002):
   the phrase "preserving temporal fading and pending resets" reads as though
   an empty refresh leaves `gbLightingTemporalReset` armed. In code,
   `PopulateLightingParameters`
   (`Engine/Source/Graphics/Render/LightingUniforms.cpp:49-56`) runs
   `sTemporalAreaLatch.Update` on every refresh frame, and
   `TemporalAreaLatch::Update`
   (`Engine/Source/Graphics/Render/Render.h:162-177`) clears `rbReset` so the
   refresh consumes the reset and uses current data only.

## Design

The recommended change edits only the world-lighting bullet in
`Engine/Source/Graphics/Render/AGENTS.md` (`## Ordering and Publication`,
lines 36-49):

- Drop the repeated load-op clear rationale from the empty-refresh clause at
  line 42 while keeping the contract that `RenderLightingSpreadIndirect`
  (`Engine/Source/Graphics/Render/LightingUniforms.cpp:334-355`) publishes the
  post-spread compute chain on empty refreshes so history still updates.
- Replace "preserving temporal fading and pending resets" at line 43 with
  wording that accurately describes reset consumption, such as "preserving
  temporal fading and honoring any pending reset".
- Rewrap only the edited bullet at about 80 columns.

## Critical files

- `Engine/Source/Graphics/Render/AGENTS.md`

## In scope

- The world-lighting bullet in `Engine/Source/Graphics/Render/AGENTS.md`
  (`## Ordering and Publication`, lines 36-49).

## Out of scope

- Any C++ or GLSL source changes.
- Other bullets or sections in `Engine/Source/Graphics/Render/AGENTS.md` and
  other `AGENTS.md` files.

## Acceptance criteria

- `Engine/Source/Graphics/Render/AGENTS.md` (`## Ordering and Publication`)
  omits the duplicated spread load-op clear rationale from the world-lighting
  bullet while retaining the requirement that empty refreshes still update
  history.
- The same bullet uses "honoring any pending reset" (or equivalent wording
  that does not imply leaving `gbLightingTemporalReset` armed) to match
  `PopulateLightingParameters` (`LightingUniforms.cpp:49-56`) and
  `TemporalAreaLatch::Update` (`Render.h:162-177`).
- `Invoke-StaticChecks.ps1` passes with no `line-length` or link failures on
  the edited file.

## Notes

- Change Workflow tier: Tier 1 (documentation-only prose edit; no code,
  behavior, determinism/CRC, serialization, wire, threading, shader, build, or
  live-verification exposure).
