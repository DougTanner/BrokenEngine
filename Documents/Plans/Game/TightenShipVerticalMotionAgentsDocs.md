<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-29T17:31:12.110Z","dependsOn":[]} -->
# Tighten Fighter and Ship Vertical-Motion AGENTS Docs

## Context

Review of the vertical-motion documentation in
`Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/AGENTS.md` and
`Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/AGENTS.md` found
five Medium progressive-disclosure and coherence gaps in the current tracked
text:

1. Procedural narration in `Fighters/AGENTS.md:62-77` (`## Behavior
   Invariants`) walks through the per-tick Z-strip, post-correction clamp,
   lookahead probe loop, discrete-tick braking and target capture, final
   velocity write, and Interpolate Update integration sequence. Those mechanics
   are owned by `FightersPostRender::Update` (`Fighters.cpp:560-562`,
   `:679-729`) and `FightersInterpolate::Update` (`Fighters.cpp:270-286`).
2. `Fighters/AGENTS.md:59-61` restates transfer-marker selection (`bTransfer` /
   `!bTransfer`) for Fighter vertical speed. `Collections/AGENTS.md:20-33`
   (`## Game-Specific Rules`) owns carried-state preservation and explicit
   transfer-marker selection across collections, and `FightersPostRender::Spawn`
   (`Fighters.cpp:507`) implements it.
3. `Ships/AGENTS.md:143-145` (`## Ship Invariants`) restates that Omnis and
   Battleships zero velocity Z as PostRender Update's last velocity write.
   `BattleshipsPostRender::Update` (`Battleships.cpp:504-506`) and
   `OmnisPostRender::Update` (`OmnisUpdate.cpp:393-394`) own the zeroing step
   and its placement.
4. `Fighters/AGENTS.md:75-77` omits the dying Fighter's descent target and rate
   even though `Ships/AGENTS.md:141-143` now directs readers to
   `Fighters/AGENTS.md` `## Behavior Invariants` for dying-row descent.
   `FightersInterpolate::Update` (`Fighters.cpp:252`, `:273`, `:277`) steps
   dying rows from previous Z toward `EffectiveShipFlightHeight` at
   `kfFighterClimbRate`.
5. `Fighters/AGENTS.md:67` includes `(preserving XY/W)` for the Fighter height
   clamp, duplicating the shared clamp preservation invariant at
   `Ships/AGENTS.md:140-141` ("height clamping preserves XY/W, target orders,
   and the effective model-origin floor").

Originating gap: five accepted Medium progressive-disclosure and coherence
review findings deferred from the session that updated Fighter vertical motion.

## Design

Recommended approach: tighten the two vertical-motion bullets in place so each
invariant lives once at its owning layer and cites the owning C++ functions for
per-tick write order, while restoring the missing dying-Fighter descent target
and rate:

1. In `Fighters/AGENTS.md` `## Behavior Invariants` (lines 59-77):
   - State that live Fighter vertical speed
     (`FightersPostRender::pVecVelocities` Z, bounded by
     `FightersPostRender::IsVerticalSpeedInRange`) is carried state across
     transfer and is zeroed on genuine spawn and for rows already dying when
     PostRender Update runs, linking to `../AGENTS.md` `## Game-Specific Rules`
     for the shared transfer-marker selection rule instead of repeating
     `bTransfer` / `!bTransfer`.
   - Replace the step-by-step per-tick narration with the motion and phase
     invariants: velocity Z is excluded from horizontal velocity calculations
     (horizontal movement, pusher push, and terrain bounce); for live rows
     whose incoming Z after pusher correction is at or below the higher of
     `EffectiveShipFlightHeight` and the current-XY terrain floor, PostRender
     Update sets Z to that floor (clearing negative vertical speed including at
     equality) and steers smoothly toward `EffectiveShipFlightHeight` or the
     lookahead terrain floor; Interpolate Update integrates velocity, clamping
     live rows to `EffectiveShipFlightHeight` and `RaiseAboveTerrain` as the
     last-resort hard floor. Cite `FightersPostRender::Update` and
     `FightersInterpolate::Update` (`Fighters.cpp`) for the exact sampling,
     braking, clamping, and write sequence.
   - Remove the duplicate `(preserving XY/W)` parenthetical so
     `Ships/AGENTS.md` `## Ship Invariants` remains the single owner of the
     shared clamp preservation invariant.
   - Restore the dying Fighter's descent target (`EffectiveShipFlightHeight`)
     and descent rate (`kfFighterClimbRate`) while preserving that dying rows
     overwrite Z from previous Z via `StepHeightTowards` and skip
     `RaiseAboveTerrain` to descend into `ApplyTerrainBounce`.
2. In `Ships/AGENTS.md` `## Ship Invariants`, in the Omni and Battleship
   fixed-height and zero-velocity-Z sentence:
   - Keep the fixed-height and zero-vertical-velocity invariants for Omnis and
     Battleships, and cite `BattleshipsPostRender::Update` and
     `OmnisPostRender::Update` for the velocity-Z write order instead of
     restating "as PostRender Update's last velocity write".

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/AGENTS.md`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/AGENTS.md`

## In scope

- Editing the vertical-motion bullet in
  `Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/AGENTS.md`
  `## Behavior Invariants` (currently lines 59-77) to resolve all four Fighter
  documentation gaps listed in `## Context`.
- Editing the Omni and Battleship fixed-height sentence in
  `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/AGENTS.md`
  `## Ship Invariants` to cite the owning `Update` functions for velocity-Z
  write order.

## Out of scope

- Any C++, GLSL, shader, `.vcxproj`, or runtime behavior changes.
- Editing other sections of `Fighters/AGENTS.md`, `Ships/AGENTS.md`, or sibling
  collection `AGENTS.md` files.

## Acceptance criteria

- `Fighters/AGENTS.md` `## Behavior Invariants` states the live Fighter
  vertical-speed and phase invariants, links to `../AGENTS.md`
  `## Game-Specific Rules` for transfer-marker selection, cites
  `FightersPostRender::Update` and `FightersInterpolate::Update` for the
  per-tick sequence, omits the duplicate `(preserving XY/W)` parenthetical, and
  names both `EffectiveShipFlightHeight` and `kfFighterClimbRate` for dying-row
  descent.
- `Ships/AGENTS.md` `## Ship Invariants` states the Omni and Battleship
  fixed-height and horizontal-velocity invariants and cites
  `BattleshipsPostRender::Update` and `OmnisPostRender::Update` for write
  order.
- `Invoke-StaticChecks.ps1` passes with no `line-length` or Markdown failures.

## Notes

- Change Workflow tier: Tier 1 — documentation-only edits to two `AGENTS.md`
  files with no code, public signature, or runtime invariant exposure.
- Exposure: none (no determinism/CRC, serialization/`.pack`/`kiVersion`, replay,
  wire, affinity, threading, allocation, shader, build, or live-verification
  impact).
- Verification: diff review plus `Invoke-StaticChecks.ps1`; no `/compile` or
  `/agent-harness` run required.
