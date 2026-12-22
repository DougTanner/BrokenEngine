# Common - Shared Utilities and Data Formats

## Overview

`common::` is the foundation layer shared by DataPacker, Engine, and Projects.
It may use standard, platform, and third-party headers centralized by
`ExternalHeaders.h`, but never depends on Engine, DataPacker, or Projects/game
code. If a Common change requires one of those dependencies, stop before
editing: move the behavior to its higher owner or obtain an architectural
decision. Add public headers to `Common.h`, the single Common aggregation header
included by `Pch.h`. The PCH-less AgentTools also compile `Sha256Hasher.h` and
`ProcessPriority.h` by path. ServerMonitor compiles `ServerMonitorProtocol.h` by
path.
`DebugDefines.h` decides every project's `DEBUG`, `_DEBUG`, `NDEBUG`,
and `_NDEBUG`: PCH units reach it through `ExternalHeaders.h`,
`Engine/Source/Memory/Mimalloc.cpp` includes it by path, and the PCH-less
ThirdParty, AgentTools, and ServerMonitor projects force-include it in every
configuration beside their `BT_*` configuration define.

Focused implementation contracts live in Log (`Log/AGENTS.md`), Math
(`Math/AGENTS.md`), and Threading (`Threading/AGENTS.md`). This hub owns only
their cross-codebase usage rules.

## Shared Data Contracts

- `DataFile.h` defines `.pack` chunk headers, alignment, payload-offset helpers,
  texture-size metadata, and shared elevation thresholds.
  `DataHeader::kiVersion` incorporates `sizeof(ChunkHeader)` as the base
  manifest version; Islands manifests fold `IslandBakeContractHash` (taking the
  game's island scale as a parameter because Common cannot read it) into it,
  Shader manifests fold a shared shader-layout header hash that must stay
  identical between `ExpectedManifestVersion<ExportShader>` in
  `DataPacker/Source/Main.cpp` and `GenerateShaderGlobalLayoutHash` in
  `Engine/Platforms/VisualStudio2026/Engine.props` (`HashLfNormalizedText`,
  using `Crc.h`'s constants), and payload sizes fold into owning export-job
  versions. Same-size layout or semantic changes still require the explicit
  version bump named by the nearby layout assertion.
- Payload structs whose raw object representation is written into a chunk
  declare every alignment gap as an explicit zero-initialized pad member. A
  compiler-inserted gap holds indeterminate bytes that copies carry into the
  emitted chunk, so exports from identical inputs produce differing bytes and
  differing content CRCs; the accompanying offset `static_assert` locks the
  layout the pad establishes.
- `ModelMetadata.h` implements the authored `.model.json` sidecar format that
  ExportJobs owns (`../DataPacker/Source/ExportJobs/AGENTS.md`
  `## Model Alignment`); change the reader and that contract together.
- Manifest integrity keeps asset-path identity separate from the CRC of the
  exact emitted chunk bytes. Changes to layout or digest semantics require
  regeneration of local packed data.
- `Serialization.h` is the binary `Read`/`Write` surface, including `XMVECTOR`
  round-tripping through `XMFLOAT4`. Never hand-roll equivalent casts. A reader
  of an untrusted source validates counts with the provided count/capacity
  helpers before allocation or iteration, then lets the owning boundary answer
  corrupt input; which sources are untrusted, and how each boundary answers, is
  set by the trust-policy bullet in root `AGENTS.md` `## Key Patterns` and the
  owners it routes to. `.pack` chunk counts are bounded the same way, and
  corrupt `.pack` data halts (`../Engine/Source/File/AGENTS.md`). Those helpers
  only bound a count against how many bytes are left in the stream, so a `.pack`
  field with a fixed structural maximum must also be bounded against the
  matching `DataFile.h` `kiMax*` constant — otherwise a header count that fits
  the stream still overruns a fixed-size destination buffer.
- `Crc.h` owns the repository's non-standard 64-bit CRC family and compile-time
  string helpers. Preserve its exact semantics wherever values feed
  deterministic state, manifests, or protocol identity.
- `Flags<EnumType>` is the serializable and CRC-hashable bitfield wrapper for
  unsigned enum types.
- Texture sizing uses `SizeInBytes` for one mip and `ComputeImageByteSize` for a
  complete mip chain, and `TextureHeader::AreDimensionsValid` owns the fixed
  pack dimension and mip ceilings; do not duplicate that math or those ceilings
  in producers or consumers.

## Allocation-Free Scratch

Use `gpThreadLocal->mWorkbuffer` for transient buffers in tracked Engine/Game
paths. `Push()` and `PushBuffer<T>()` return move-only RAII handles; keep all
views inside the owning frame. `PushBack<T>()` requires a trivially copyable
element type because it appends the object's bytes. Frames begin 16-byte
aligned, so typed SIMD scratch is safe. Its storage is a `StableVector`
(`StableVector.h`), so handles, pointers, spans, and views stay valid across a
grow, while `DEBUG_BREAK()` and a `kError` log remain the under-sizing signal:
size the buffer before the hot path instead of relying on growth.

Allocation tracking is switched off by the `ScopedSuppressAllocationTracking`
guard. It lives in the global namespace (not `common::`), but its counter is
per-thread, so a guard silences only the thread that constructs it: wrapping a
`gpMultithreading->Dispatch()` call site does not cover the worker threads that
dispatch fans work out to, and each allocating worker still trips
`DEBUG_BREAK()`. Suppress inside the dispatched function instead.
`ScopedResumeAllocationTracking` temporarily re-arms tracking inside an active
suppression scope. Both guards are noncopyable and nonmovable, and each stays
within its owning scope on the constructing thread. Suppress only unavoidable,
reviewed heap work and retain the root-required `// Heap:` rationale.

## Determinism and Math

- Simulation and CRC-fed math uses the deterministic helpers in Math
  (`Math/AGENTS.md`), including the sanctioned RNG and transcendental
  replacements. Render-only paths may use non-deterministic library math.
- DirectXMath stays SSE4-only; AVX/AVX2 is rejected in `ExternalHeaders.h`.
  Every engine-managed thread configures MXCSR through `ThreadLocal`.
- `Determinism.h` owns exact IEEE equality for DirectXMath storage/vector types.
  Byte-identity diagnostics use byte comparison instead.
- `IsValidVector<IS_POSITION>` tests finite lanes and the repository W
  invariant; `ValidateVector<IS_POSITION>` asserts it at collection boundaries.
  Position W is `1.0f`; direction, velocity, normal, and offset W is `0.0f`.

## Logging and Threading Usage

- `LOG(category, level, format, ...)` is compile-time and runtime filtered.
  Allocation-tracked call sites must stay allocation-free; use the Common
  formatters/workbuffer wrappers rather than temporary strings. New formatters
  for Common-visible types belong in `Log/LogFormatters.h`; higher-layer
  formatters stay with their owning hub.
- On threads with a live `ThreadLocal` (`Log/AGENTS.md` `## Contracts`), format
  `std::filesystem::path` directly through `Log/LogFormatters.h` instead of
  `.string()`, which narrows through the active code page and throws
  `std::system_error` when characters cannot map to it. Format `std::error_code`
  text through `common::ErrorMessage` (`StringUtils.h`) instead of raw
  `.message()`; it allocates, so keep it out of allocation-tracked call sites.
- `kTemp` is reserved for transient diagnostics. Durable messages use the owning
  category and the root log-level meanings. Temporary code, including `kTemp`
  logs, never lands, so never review or style-check it beyond removing it.
- Use `gpMultithreading->Dispatch()` for bounded data-parallel work. For a
  long-lived single worker, follow the scheduling and lifecycle constraints in
  `Threading/AGENTS.md`. A pool dispatch is non-reentrant. Temporary allocations
  inside dispatched work use that worker's `ThreadLocal` workbuffer.

## Headers, Validation, and Platform

- PCH-backed standard-library and third-party consumption headers belong in
  `ExternalHeaders.h`, gated by the applicable build defines. The PCH-less
  AgentTools use `Tools/ToolCommon/ToolCliCommon.h`; third-party implementation
  units keep upstream implementation includes in `ThirdParty/Prebuilts/Source/`.
- Use `ASSERT`, `CHECK_HRESULT`, and `VERIFY_SUCCESS`; standard `assert` is
  deliberately unavailable. `DEBUG_BREAK()` always logs one `kWarning` naming
  its call site, so a break stays visible with no debugger attached, and breaks
  into the debugger only when one is attached; the helpers behind the macros
  above throw after that break. `DEBUG_BREAK_NO_LOG()` is the non-logging
  variant reserved for a path that must not take the log mutex or allocate, such
  as crash handling (`../Engine/Source/AGENTS.md`). All three macros end in an
  `_Analysis_assume_` line that generates no code and exists only to tell the
  Release `/analyze` static-analysis build that the checked condition holds
  afterwards; without it the ordinary `ASSERT(p); p->...` pattern floods that
  build with null-dereference warnings, so keep it and give any new validation
  macro the same tail.
- Reuse Common's small utilities instead of writing local equivalents:
  `AlignedMemory.h` (`MakeAligned` / `AlignedUniquePtr` for 64-byte-aligned SIMD
  storage), `Smoothed.h` (`Smoothed<T, COUNT>` rolling average,
  `InTheLastSecond` rate counter), `Timer.h`, `ScopedLambda.h` (run a lambda
  when the scope exits), `StableVector.h` (`StableVector<T>`, grow-only storage
  that commits pages inside one address-space reservation taken on first use, so
  its base address never moves and growth past the reservation asserts), and the
  `StringUtils.h` / `FileUtils.h` helpers. `Common.h` is the full index.
- `ThreadLocal` installs per-thread exception handlers and process-wide handlers
  through one-time initialization. Stack walking is serialized through the
  shared DbgHelp mutex; do not call DbgHelp independently.
  `ScopedExpectedThrows` suppresses designed C++-throw diagnostics, not the
  handling of Windows structured exceptions — crashes such as access violations.
- `WindowsUtils.h` is the shared Win32 wrapper surface. Prefer its error,
  file-time, processor-topology, and child-process helpers and its
  `ScopedHandle` `HANDLE` owner over parallel wrappers. `ProcessPriority.h`
  provides header-only physical-core count (`TryPhysicalCoreCount`),
  low-resource process/thread priority helpers
  (`ApplyLowResourcePriorityToCurrentProcess`,
  `ScopedBackgroundThreadPriority`), and the replace-rename buffer
  (`BuildReplaceRenameInfo`), shared with the PCH-less AgentTools.

## See Also

- `Log/AGENTS.md` - filtering, buffers, formatting, and difference diagnostics
- `Math/AGENTS.md` - deterministic algorithms, RNG, and convex hulls
- `Threading/AGENTS.md` - pool, persistent-worker, and thread-local lifecycle
- Engine Memory (`../Engine/Source/Memory/AGENTS.md`) - allocator override and
  tracked-loop policy
