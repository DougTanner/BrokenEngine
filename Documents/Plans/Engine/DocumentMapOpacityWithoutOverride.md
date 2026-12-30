<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-30T03:19:07.242Z","dependsOn":[],"tier":1} -->
# Document that map opacity is zero without the framing override

## Context

The `GameBase::MapOpacity` bullet in `Engine/Source/Ui/Screens/AGENTS.md`
`## Map Screen` says when the opacity also applies (while the framing override
releases), but not when it is zero. The missing condition is: the map opacity is
zero whenever the camera's framing override is inactive.

**Evidence.** The code already enforces the condition. `GameBase::MapOpacity` in
`Engine/Source/GameBase.cpp` (line 1061) returns `0.0f` when
`gpCamera->mbFramingOverride` is false, before it computes the log-scale fade
from the rendered framing. The declaration comment in `Engine/Source/GameBase.h`
gives only the fade, so it does not state this separate check either.

**Root cause.** The map contract moved to this document from
`Projects/TestGame/Source/Ui/Screens/AGENTS.md` when the map screen became engine
code. The old text, readable at commit `3b9c971e2`, said: "Opacity is zero while
the framing override is inactive; while active, including release, it is a
log-scale function of the rendered framing". Shortening the text during the move
dropped its first clause.

**Origin.** Two independent reviews in the last review round of that move
reported this as one Medium documentation finding. It was accepted and deferred
to this Plan because no code is wrong.

## Design

Recommended: rewrite the first sentence of the `GameBase::MapOpacity` bullet so
that it states both halves, for example:

> `GameBase::MapOpacity` is zero while the framing override is inactive, and
> applies through the override's release, so the fade matches the camera through
> a reversal mid-ease.

Leave the fade formula to the comment in `GameBase.h`, which owns it. Rewrap only
this bullet.

## Critical files

- `Engine/Source/Ui/Screens/AGENTS.md`

## In scope

- The `GameBase::MapOpacity` bullet of `## Map Screen` in
  `Engine/Source/Ui/Screens/AGENTS.md`.

## Out of scope

- Every other bullet of `## Map Screen`. The sentence saying that a `gMapFraming`
  or `gMapBlendSeconds` change applies at the next toggle stays: an earlier
  review asked to keep it, and a later request to remove it was rejected.
- Restoring other text that the move shortened or replaced with a reference to
  its owner in code.
- Any C++ change, including the comments in `GameBase.h` and `GameBase.cpp`.

## Acceptance criteria

1. The bullet states that the map opacity is zero while the framing override is
   inactive, and still states that it applies while the override releases and
   that full opacity makes the frame a world-hidden frame.
2. The statement matches `GameBase::MapOpacity` as it is when the Plan runs.

## Notes

- Tier 1. Trigger: a documentation-only change that describes existing behavior.
- No determinism, serialization, wire, threading, shader, build, or live
  verification exposure.
- Line numbers may move; the symbols are the anchors.
