<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-29T23:57:42.678Z","dependsOn":[]} -->
# Deduplicate Input and Pipeline Documentation

## Context

Progressive-disclosure review of the input and client main-loop documentation
identified five duplication findings (`PD001` through `PD005`) across three
instruction documents where ownership is split between
`Engine/Source/Input/AGENTS.md`,
`Projects/BrokenEngineSandbox/Source/AGENTS.md`, and
`Documents/Architecture/FrameUpdatePipeline.md`:

- `Engine/Source/Input/AGENTS.md:58` lists arrow keys for Observer pan in the
  binding overview (`## Bindings and Mode`), duplicating the Observer movement
  bullet at `Engine/Source/Input/AGENTS.md:76-79` that already assigns arrow
  keys to `mCameraInput.f2Move` while observing (`PD001`).
- `Engine/Source/Input/AGENTS.md:73` states that `KeyAction::kToggleObserver`
  is polled right after `Game::ProcessGameMenuInput`, duplicating the sequence
  already owned by the `## Client Main Loop` diagram in
  `Documents/Architecture/FrameUpdatePipeline.md:61` (`PD002`).
- `Projects/BrokenEngineSandbox/Source/AGENTS.md:40` restates where
  `GameBase::ProcessInput` calls `Game::ProcessGameMenuInput` relative to
  engine menu policy and `KeyAction::kToggleObserver`, duplicating
  `Documents/Architecture/FrameUpdatePipeline.md:61` (`PD003`).
- `Documents/Architecture/FrameUpdatePipeline.md:47` restates in prose that
  `GameBase::ProcessInput` polls `KeyAction::kToggleObserver` between
  `Game::ProcessGameMenuInput` and `Input::previous-snapshot assignment`,
  duplicating the Mermaid diagram at line 61 (`PD004`).
- `Documents/Architecture/FrameUpdatePipeline.md:49` restates that
  `Input::previous-snapshot assignment` advances on modal and chat early-return
  paths, duplicating `Engine/Source/Input/AGENTS.md:14-20` (`## Poll Lifetime`)
  and the gates owned by `Engine/Source/GameBase.cpp:72-87` (`PD005`).

## Design

Recommended approach: keep each fact once at its owning document and replace
each duplicated clause with a link to that owner, preserving every technical
contract and eligibility rule:

1. In `Engine/Source/Input/AGENTS.md` (`## Bindings and Mode`), note that arrow
   keys are fixed in the Observer movement bullet (lines 76-79) and remove the
   repeated arrow-key Observer pan assignment from the binding overview
   (line 58).
2. In `Engine/Source/Input/AGENTS.md` (`## Bindings and Mode`, line 73), remove
   the inline `(right after Game::ProcessGameMenuInput)` ordering phrase and
   link to `../../../Documents/Architecture/FrameUpdatePipeline.md`
   `## Client Main Loop` for main-loop/input ordering while keeping the
   Observer toggle eligibility rules in `Engine/Source/Input/AGENTS.md`.
3. In `Projects/BrokenEngineSandbox/Source/AGENTS.md` (`## Ownership`,
   lines 37-41), keep the game-owned `Game::ProcessGameMenuInput` hook and its
   game-side responsibilities, and link to
   `../../../Documents/Architecture/FrameUpdatePipeline.md`
   `## Client Main Loop` instead of restating engine menu-policy, debug-control
   request, and Observer poll ordering (after carrying engine debug-control
   requests into `## Client Main Loop` in step 4).
4. In `Documents/Architecture/FrameUpdatePipeline.md` (`## Client Main Loop`,
   lines 42-50), preserve the general ordering of engine debug-control requests
   (such as save, load, replay, reset, time-speed, and pause requests in
   `Engine/Source/GameBase.cpp:175-211`) before `Game::ProcessGameMenuInput`,
   trim the prose that repeats the `KeyAction::kToggleObserver` position so the
   diagram at line 61 carries that sequence, keep the explicit modal and chat
   bypass of `Game::ProcessGameMenuInput` and the Observer poll (which the
   linear diagram omits), and link to `../../Engine/Source/Input/AGENTS.md`
   `## Poll Lifetime` for `Input::previous-snapshot assignment` advancement.

## Critical files

- `Engine/Source/Input/AGENTS.md`
- `Projects/BrokenEngineSandbox/Source/AGENTS.md`
- `Documents/Architecture/FrameUpdatePipeline.md`

## In scope

- Removing the five documented duplication clauses (`PD001` through `PD005`) and
  adding cross-links while preserving explicit debug-control request ordering
  before `Game::ProcessGameMenuInput` and the modal/chat bypass of the game
  hook and Observer poll at:
  - `Engine/Source/Input/AGENTS.md` (`## Bindings and Mode`, lines 55-83)
  - `Projects/BrokenEngineSandbox/Source/AGENTS.md` (`## Ownership`,
    lines 37-45)
  - `Documents/Architecture/FrameUpdatePipeline.md` (`## Client Main Loop`,
    lines 42-62)
- Rewrapping only the edited paragraphs to stay within the repository
  line-length limit.

## Out of scope

- Any C++, GLSL, build, or runtime changes.
- Editing unrelated sections of the three documents, including the pre-existing
  normalization-threshold sentence at `Engine/Source/Input/AGENTS.md:82-83`.
- Rewriting or reorganizing other `AGENTS.md` or `Documents/Architecture/`
  files.

## Risk and Invariants

- Change Workflow tier: Tier 1 (mechanical documentation-only edits with no
  code, public signature, build, or runtime invariant exposure).
- Invariants: all relative Markdown links resolve from their containing file;
  no behavioral contract, eligibility rule, debug-control request ordering
  before `Game::ProcessGameMenuInput`, or modal/chat bypass of the game hook
  and Observer poll is dropped when deduplicating; every edited paragraph
  passes `Invoke-StaticChecks.ps1` `line-length` and link checks.

## Notes

- No builds or live harness runs are required; diff inspection,
  `Invoke-StaticChecks.ps1`, and `/progressive-disclosure-review` settle the
  change.
