<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T23:16:43.870Z","dependsOn":[],"tier":2} -->
# Report every differing float field in desync logs, with distinct values

## Context

`common::LogDifference` (`Common/Log/LogDifference.h`) names the field that
diverged when two frames' CRCs disagree, and prints both sides. The live desync
diff (`Engine/Source/Network/Client/ClientDesyncCore.cpp:57`) and the replay
frame diff (`Engine/Source/File/DifferenceStreamReader.cpp:274`) both rely on
it. It fails that job in two ways, confirmed from source at `741f21e4c`:

1. **A differing field can go unreported.** Both overloads compare the
   DirectXMath types with `memcmp` but use `==` for everything else (lines 83
   and 105). `-0.0f == +0.0f`, while `common::Crc` hashes bytes
   (`Common/Crc.h:100-104`). For example, `FrameInterpolate::fSpawnTimer` in
   `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp` is hashed at line 739
   and compared at line 751, and `AdmitSpawnTimer` (line 16) accepts either
   zero, so a sign-only difference breaks the CRC with no field named.
   `==` also reports two NaNs with identical bytes as different.
   `Common/AGENTS.md` `## Determinism and Math` and the header comment of
   `Common/Determinism.h` both require byte comparison here, the latter naming
   `LogDifference`.
2. **A reported field can print the same text on both sides.**
   `WrapLogDifferenceValue` formats every float with
   `kiLogDifferencePrecision` (3) fixed decimals, so `0xBF800000` and
   `0xBF800001` both print `-1.000`. It also narrows `double` to `float`.

Both predate this Plan and were found by an analysis of `Common/Log`.

## Design

Recommended, with the code shape left to the executing session:

- Compare `float`, `double`, and `std::chrono::duration<float>` operands by
  bytes, as the vector types already are. MSVC's `duration<float>` is exactly
  one `float`, so it has no padding. Both overloads need the same rule, so
  share one comparison between them instead of editing two copies.
- Print floats in shortest round-trip form (`std::to_chars` without a
  precision), which gives different finite values, including the two zeros,
  different text. `FormatVector` in `Common/Log/LogFormatters.h` already does
  this into a stack buffer. Format a `double` as a `double`.

Keep byte comparison to the listed types: other operand types may have padding.

Tier 2 trigger: changes the runtime behavior of one diagnostic helper. It only
reads simulation state, so no CRC, wire, save, or replay byte changes and no
`kiVersion` moves.

## Critical files

- `Common/Log/LogDifference.h`
- `Common/Log/LogFormatters.h` (existing formatters to reuse)

## In scope

- `LogDifference` (both overloads), `WrapLogDifferenceValue`,
  `LogDifferenceValue`, `kiLogDifferencePrecision`, and their comments in
  `Common/Log/LogDifference.h`.
- In `Common/Log/LogFormatters.h`, only an addition the new output needs and
  the existing formatters do not cover.

## Out of scope

- The output of `Wb`, `WbV2`, `WbV3`, `WbV4`, and every existing formatter.
- Comparison of any other operand type, and distinct text for differing NaNs.
- `LogDifference` call sites, the `Determinism.h` operators, and `Crc`.

## Acceptance criteria

1. In both overloads, a `float`, `double`, or `std::chrono::duration<float>`
   pair is reported exactly when its bytes differ; other types compare as
   before.
2. Two finite operands with different bytes print different text, for scalars,
   durations, and vectors.
3. Formatting a difference allocates no heap memory.
4. The BrokenEngineSandbox client and server build.

## Notes

- The diff and the builds settle these criteria; no live `/agent-harness` run
  is needed.
