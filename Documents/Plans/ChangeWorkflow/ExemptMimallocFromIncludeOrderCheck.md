<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T03:14:42.118Z","dependsOn":[],"tier":2} -->
# Exempt Mimalloc.cpp from the include-order check

## Context

`.agents/scripts/Invoke-IncludeOrderCheck.ps1` always fails on
`Engine/Source/Memory/Mimalloc.cpp`. With `-All` it scans 609 files and reports
one violation: line 6, kind `common`. Found while completing a private project
change; the include is older than that change.

Line 6 is `#include "DebugDefines.h"`, a header under `Common/`. The check
follows rule 47 d) of `Documents/C++StyleGuide.txt`, which sends `common::`
headers through `Pch.h` outside `Common/` and `Tools/`. This file cannot do that:

- It is compiled without a precompiled header or forced includes
  (`Projects/TestGame/Platforms/VisualStudio2026/AGENTS.md`).
- `DebugDefines.h` must come before `mimalloc/src/static.c`, because mimalloc
  selects its `MI_DEBUG` default from `NDEBUG`. The comment above line 6 says
  so.

The include is therefore correct and the check and rule are missing an
exemption. `-Fix` cannot repair a `common` violation, so every run that covers
this file ends with a failure that must be judged by hand.

## Design

Recommended: add `Engine/Source/Memory/Mimalloc.cpp` to `$script:ExcludedFiles`,
whose comment already describes files whose include order is load-bearing, and
name the same exemption in rule 47 d). This is one list entry, and the file has
no other include the check could order.

The alternative is to force-include `DebugDefines.h` for this file in every
project that compiles it. That repeats the setting in each project file and
contradicts the documented no-forced-includes rule, only to satisfy the check.

## Critical files

- `.agents/scripts/Invoke-IncludeOrderCheck.ps1`
- `Documents/C++StyleGuide.txt`

## In scope

- `$script:ExcludedFiles` and its comment in `Invoke-IncludeOrderCheck.ps1`.
- Rule 47 d) in `Documents/C++StyleGuide.txt`.

## Out of scope

- `Mimalloc.cpp` and the project files.
- Any other check behavior or violation kind.

## Acceptance criteria

1. `Invoke-IncludeOrderCheck.ps1` with `-All` returns `status` `pass` with no
   violations and exit code 0.
2. A `common::` header included in another file outside `Common/` and `Tools/` is
   still reported as `common`.

## Notes

- Future Change Workflow tier: Tier 2, because the change alters what a
  repository tool reports.
- No build is needed; no compiled file changes.
