<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T23:40:00.040Z","dependsOn":[],"tier":2} -->
# Remove the Unused Packed-Color Helpers

## Context

`Common/Math/MathUtils.h:58-65` declares three packed-color functions, defined
at `Common/Math/MathUtils.cpp:288-308`: `ColorToVector`, `ColorToUint`, and
`InterpolatePackedColor`. Nothing calls `InterpolatePackedColor`, and the only
calls to the other two are inside its body at `MathUtils.cpp:307`, so the whole
chain is dead code. This was confirmed at commit `3a60e239f` by a name search of
the checkout, including ignored directories; no Plan or Feature names a pending
use.

This leaves the YAGNI and minimum-sufficient-change rules in root `AGENTS.md`
`## Directives` unmet: Common publishes a color packing, rounding, and
interpolation contract that no code uses. The functions predate the session that
found them.

## Design

Search the whole checkout for the three names again, including ignored
directories. If a caller has appeared, stop and report it. Otherwise delete the
three declarations and the three definitions, each with its comments. Leave one
blank line where each block was. No caller, include, or project file changes.

## Critical files

- `Common/Math/MathUtils.h`
- `Common/Math/MathUtils.cpp`

## In scope

- `Common/Math/MathUtils.h`: the declarations of `ColorToVector`, `ColorToUint`,
  and `InterpolatePackedColor`, and the comment above each.
- `Common/Math/MathUtils.cpp`: the definitions of the same three functions,
  including the comment inside `ColorToUint`.

## Out of scope

- Every other function, include, and comment in the two files.
- Any replacement color helper.

## Acceptance criteria

- A search of the checkout, including ignored directories, finds none of the
  three names in C++ source.
- DataPacker, ModelViewer, and the BrokenEngineSandbox client and server
  compile and link.

## Notes

- Tier 2: behavior is unchanged, but the change removes public signatures from a
  Common header, which Tier 1 excludes.
- No determinism, CRC, serialization, wire, replay, threading, or shader
  exposure: the deleted code never runs. No live verification is needed.
