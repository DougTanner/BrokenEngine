<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-19T13:05:07.417Z","dependsOn":[],"tier":1} -->
# Fix Pch.h ShaderLayouts Include Comment

## Context

The include-order comment at `Projects/BrokenEngineSandbox/Source/Pch.h:20-21`
ends by saying that this is the repository's sole C++ include site for
`shaders::` constants and that engine translation units consume them only
through this precompiled header. Both statements are false:

- `Projects/ModelViewer/Source/Pch.h:12` also includes
  `Shaders/ShaderLayouts.h`.
- `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj`
  compiles `Engine/Source/Pch.cpp` and other engine sources, which get the
  constants from ModelViewer's own `Pch.h`.

Those two `Pch.h` files are the only tracked C++ sources that include the
wrapper. Root cause: the comment does not account for ModelViewer.
`Documents/C++StyleGuide.txt` rule 64 requires every statement in a comment to
be true of the code as it stands, including code elsewhere.

The ordering requirement itself is correct. Engine headers use `shaders::`
constants without including the wrapper, for example
`Engine/Source/Frame/Collections/HexShields/HexShields.h:39-41`, so the wrapper
must come before `Engine.h`.

Originating gap: a pre-existing false comment found while preparing an
unrelated change.

## Design

Recommended design (author's recommendation; the claiming session may revise
it): replace the false ending of the comment with the reason for the order.
After `and Shaders/ShaderLayouts.h must precede Engine.h`, the sentence
continues:

```text
because engine sources use its shaders:: constants without including it
```

This avoids a list or count of include sites, which would become false again
when another project is added. Keep the rest of the comment unchanged.

Exposure: comment-only. No determinism/CRC, serialization, replay, wire,
affinity, threading, allocation, or shader exposure. The file is a precompiled
header, so the edit rebuilds every translation unit of the client and server.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Pch.h` — include-order comment
  (lines 20-21)
- `Projects/ModelViewer/Source/Pch.h` — second include site (line 12, reference
  only)

## In scope

- The text after `must precede Engine.h` in the include-order comment at
  `Projects/BrokenEngineSandbox/Source/Pch.h:21`.

## Out of scope

- The order or set of includes in either `Pch.h`.
- Adding a comment to `Projects/ModelViewer/Source/Pch.h`.
- Any other comment, code, or project file.

## Acceptance criteria

1. The comment no longer claims a sole include site or that engine translation
   units use only this precompiled header, and it still states that
   `ExternalHeaders.h` comes first and that `Shaders/ShaderLayouts.h` must
   precede `Engine.h`.
2. The diff changes only comment text in
   `Projects/BrokenEngineSandbox/Source/Pch.h`.
3. The BrokenEngineSandbox client and server build cleanly through `/compile`.

## Notes

- Tier 1 (`.agents/references/risk-tiers.md`): mechanical comment-only fix with
  no public signature or invariant exposure.
