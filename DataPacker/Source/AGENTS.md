# `DataPacker/Source`

Asset preprocessing tool that converts raw textures, models, shaders, and audio
into optimized binary formats for runtime loading.

The vcxproj provisions ThirdParty before linking and requires the prebuilt
configuration library. Linked worktrees consume validated stable primary
submodule trees and prebuilt Output; failures never trigger a nested ThirdParty
build.

## Architecture

`Main.cpp` orchestrates legacy-intermediate migration, Scene and Island
pre-export (including explicitly authorized Gaea baking), IBL cubemap
convolution, the remaining asset exports, generated headers, and ThirdParty
attribution collection. Every asset type and each IBL cubemap pre-pass runs even
after an earlier failure, and each type's job failures become one structured
aggregate diagnostic.

Scene ingestion, including direct exchange-format decoding, belongs to
the asynchronous scene job.
[ExportJobs/AGENTS.md](ExportJobs/AGENTS.md) owns the decoding/export boundary,
authored-scene identity, converter freshness, and source/output tracking.

DataPacker trusts a third-party converter's output by default, whether from
Blender's importers and glTF exporter, Assimp, or any other converter. Only a
specific value a converter is proven to get wrong is read from the original
source file instead, and each such override names, at the override site, the
converter defect it works around.

Each normal command emits a `kInfo` run summary after the single-instance mutex
is acquired, counting jobs across every export type; a zero-argument command
emits one summary per project. A dirty type counts as
exported each successful future whose job is dirty in its final state, after any
rejected cached body has re-exported, and counts each caught job exception once
as failed; a wholly clean type counts nothing. Setup, type-level stream,
publish, and contained IBL pre-pass failures affect the aggregate result without
becoming failed jobs, and an exceptional exit reports the partial counts before
rethrowing. Migration, Gaea baking, IBL generation, and `--materialize-data` are
not countable export jobs.

Opaque source and intermediate files are trust-boundary inputs. A
validation-only reader change must bound and completely read each fixed-size
field, verify that every read returned the requested bytes, then validate
values, derived arithmetic, and exact payload byte bounds — representability
only where the destination type can actually be exceeded — before allocation or
other use, leaving valid serialized formats and payloads unchanged. Preserve
each reader's established failure path: export jobs fail through their
aggregate, legacy migration skips malformed candidates. Versioned format or
payload changes follow the owning detail documentation.

The Gaea bake is separate from `ExportJob`: version-specific archetype handling
stays in `ExportJobs/Island/GaeaArchetype.{h,cpp}`, while route orchestration,
region processing, and shoreline subdivision remain version-agnostic. Each route
patches a temporary archetype inside the shared cache; source `.terrain` files
are never changed. `ExportJobs/Island/AGENTS.md` owns the cache location, and
`ExportJobs/AGENTS.md` owns chunk rules and island chunk consumption.

Island elevation is meters-absolute: archetype Sea level and `Island.json`
elevation scale place the beach at engine Z 0, and DataPacker validates the
resulting sea floor against `common::kfSeaBottomMeters`. Auto-crop removes only
deepest-water pixels, retaining the landmass plus shallow-water coastline halo.
The runtime applies no per-island height or water-depth multiplier, and export
applies the one island scale (`ExportJobs/Island/AGENTS.md`
`## Island Outputs`).

The named Win32 single-instance mutex makes a second process wait for the first.
Under a debugger, top-level exceptions remain unwrapped so they break at the
throw site. Otherwise the shared diagnostic reporter owns export aggregates, the
prompts and errors raised while materializing outputs, and top-level exception
presentation, and it LOGs every record before any UI. A materialization
diagnostic ends in a terminal `EnsureLocal` result rather than an exception, so
it never reaches the top-level exception presenter and is never reported twice.

Diagnostic mode defaults to interactive and changes monotonically to
noninteractive through either of two independent triggers:
`BT_DATAPACKER_NONINTERACTIVE=1`, read once inside `Report()` because top-level
exception handlers can report before `FileManager` exists, or `FileManager`
proving a linked worktree through Git common-directory agreement and the
expected output path. Without that variable, missing, malformed, ambiguous, or
early identity information fails closed to interactive system-modal behavior. A
noninteractive run never opens a diagnostic MessageBox: OK records are
acknowledged, while OK/Cancel warnings force Cancel before materialization or
output changes.

Set `BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT=1` for verification runs that must
stop before expensive export work; `ExportJobs/AGENTS.md` owns where the guard
stops each job. `BT_DATAPACKER_FORBID_GAEA_EXPORT=1` independently blocks only
immediately before a Gaea process launch. Gaea authoring and island publication
additionally require `BT_DATAPACKER_ALLOW_GAEA_EXPORT=1`; absence of a forbid
guard grants no authoring permission. Caller-provided forbid guards remain
stronger vetoes. Ordinary island packing uses the published portable inputs
described in `ExportJobs/Island/AGENTS.md`.

`FileManager` (`gpFileManager`) owns input/output/cache paths, ThirdParty
resolution, CLI parsing, and worktree output copy-on-write. An eligible linked
worktree reads validated primary-checkout ThirdParty and generated
Data/Attribution symlinks. A linked worktree pointed at any output directory
other than its canonical
`Projects/<project>/Platforms/VisualStudio2026/Output/Data` under that worktree,
with `<project>` taken from the supplied project data directory, fails the whole
run before any export. Unexpected reparse points fail closed. Writers must call
`EnsureLocal` after detecting a required change and before opening an output
handle; materialization validates and copies into a sibling staging directory
before replacing only the recognized symlink, and low-disk cancellation
preserves that symlink. `kFailed` and `kCancelled` are terminal materialization
results, while an export function's contained `false` records an ordinary export
failure and still permits later asset types to run. Construction returns its
initialization result through the required output parameter; on either terminal
result, callers immediately destroy the local owner and stop before using cache
or export accessors, and destruction clears the early-published `gpFileManager`.

Input fingerprints are hex SHA-256 content hashes; directory fingerprints
combine sorted relative child paths. Gaea `BakeFingerprint` hashes `Island.json`
and its resolved `.terrain` in a line-ending-stable text mode that normalizes
CRLF, lone LF, and lone CR to CRLF while preserving every other byte, including
a BOM and final-newline presence. The fingerprint-cache identity includes the
hash mode, so stable-text and raw hashes never alias. During a dirty export, a
single non-nested thread-local `InputFingerprintCache::ScopedInputPins` pins
each fingerprinted input so concurrent mutations cannot alter it before
consumption (it and `InputFingerprint.cpp` own the handle-sharing and hashing
mechanics), and failed reads never populate the cache; `IsPinned` and
`RequirePinned` enforce active pins at read sites, while `GetUnpinned` hashes
without pinning. A persistent snapshot-validated fingerprint cache keeps warm
runs sub-second by rehashing only changed files. Its entries are written sorted
by path, so rewriting unchanged content produces byte-identical output.

When a DataPacker change alters only fingerprint or cache-metadata formats, not
exported bytes, do not verify by letting the format mismatch trigger a full
re-export: the existing chunks, packs, and Gaea caches are known-good. Instead
write every new-format fingerprint and cache-metadata file by hand from the
current known-good inputs and caches, then verify with a warm-cache run, which
exports nothing and finishes sub-second.

CLI accepts zero arguments or exactly three paths: engine data, project data,
and output. Zero arguments packs every game project that follows
`Projects/AGENTS.md` `## Standard Project Layout` into its own
`Projects/<Name>/Platforms/VisualStudio2026/Output/Data`, with the repository
root derived from the executable layout, and exits non-zero when any project's
run fails. `--materialize-data <engine-data> <project-data> <output-data>` is
the exact-arity data-only copy-on-write entry point.

`DataPacker.exe` embeds an application manifest
(`DataPacker/Platforms/VisualStudio2026/DataPacker.manifest`) making its
process code page UTF-8 on Windows 10 version 1903 and later, so its narrow
path text, `argv`, and A-suffixed Win32 text are UTF-8; earlier builds ignore
its `activeCodePage` setting and keep the ANSI code page.

Tools builds have no allocation tracker, so the engine LOG float-format-spec
restriction does not apply here. `Pch.h` log categories default to `kVerbose`.

## Design Patterns

- Export processing: `RunExportJobs<T>()` performs content-based dirty checks
  and launches one `std::async` task per asset. The whole type dirties when the
  current jobs' path CRCs differ from the published manifest's path CRCs, so an
  add, removal, or count-preserving rename cannot keep a stale pack, manifest,
  or generated header, and also when the published pack is older than any job's
  `.meta` fingerprint, so an export killed between fingerprint commit and pack
  rename republishes from cached chunks on the next run, and also when any
  job's `.meta` chunk CRC differs from the published manifest's `contentCrc`,
  so a return to an earlier entry cannot keep a stale pack
  ([ExportJobs/AGENTS.md](ExportJobs/AGENTS.md)
  `## Shared Pipeline` owns content keys). Case-folded relative
  paths must be unique before deterministic sorting and aggregate assembly.
  Generated CRC header symbols must be unique per project run, and every
  discovered job participates in that check even when its type is clean.
- Attribution generation: ThirdParty license collection detects changes before
  materializing Attribution and is additive: it copies selected licenses that
  are missing or newer than the generated files, but does not reconcile obsolete
  generated files or directories, so stale Attribution entries are accepted.
  Assimp's nested dependency licenses and additional incorporated-code notices
  are explicitly queued through the same destination validation and copy path.
- Atomic output: Jobs write temporary files and rename only on complete success,
  discarding a failed temporary output without replacing the prior one;
  generated headers update only when content differs. Scene, Blender, and IBL
  intermediate publication stages candidate outputs outside `Data/` under
  `GetStagingDirectory` and publishes atomically through `PublishFileIfChanged`
  ([ExportJobs/Island/AGENTS.md](ExportJobs/Island/AGENTS.md)
  `## Cache Lifecycle` owns island geometry publication). `PublishFileIfChanged`
  handles source disposal per `PublishSourceMode` (`FileManager.h`), and leaves
  `Data/` untouched and skips the caller's invalidation hook when a regular-file
  destination already has matching bytes and exact filename spelling
  (`HasExactFilename`). A dirty export stages its manifest, pack, and header
  beside their finals in the output tree, so each publish rename stays on one
  volume, and every dirty type stages first and publishes only after the last
  export. Every existing pack this run replaces is locked, unless it fails to
  open for another cause, before any rename; when any is held by a process that
  does not share delete (lazy-pack holders share it, per
  [File](../../Engine/Source/File/AGENTS.md) `## Packed Assets`), one
  retry-or-cancel prompt names every locked pack, and Cancel there fails the run
  with nothing replaced. Each type then publishes its manifest, deletes a
  changed header's old file, swaps its pack, and only then renames the changed
  header in; the pack swap is one POSIX replace-if-exists rename that leaves
  holders reading the old file. A sharing or lock violation at the manifest
  rename, or any pack rename failure, prompts to retry or cancel rather than
  failing unannounced. Cancelling discards that type's temporary manifest, pack,
  and header and fails the type; an already-published manifest then stays beside
  an unreplaced or missing pack, and a changed header stays missing, until the
  next run re-dirties the type and republishes it.
- Reproducibility: Chunk ordering and direct base BC encoding are
  machine-independent, but CPU-only IBL convolution and GPU-accelerated Gaea
  bytes assume one authoritative bake host; published island `Elevation.r32`
  heights, which `BeachPass` computes with `std::sin` and `std::pow`, also
  assume one authoritative host.

## Output Structure

Each asset type produces a `.manifest`, `.pack`, and generated CRC header.
Manifest entries keep the path CRC separate from a content CRC computed over the
exact emitted chunk bytes. DataPacker also generates `DataTypes.h`, aggregate
`Data.h`, `TuningConstants.h`, and the sibling `Attribution/` tree.

Before a run's first changing output write, after that writer's `EnsureLocal`,
`RecordPublishIdentity` writes a fresh random token to `SharedDataPublish.txt`
beside the output directory (`GetPublishIdentityPath` resolves the path);
`BT_DATAPACKER_PUBLISH_IDENTITY`, when set, supplies the token instead.
`RecordPublishIdentity` publishes the token by a replace-if-exists rename, so a
reader shares delete. A run also writes one when the file is absent, even when
it changes no output; a run that finds no output to change leaves an existing
identity untouched, while a recorded identity stays even when the output write
after it fails. A failed identity read or write fails the run before any output
write; when that writer's `EnsureLocal` has already materialized a linked
output directory, the materialized copy is the run's only change inside the
output directory.
`.agents/skills/compile/references/runtime-data-mode.md` `## Mode selection`
owns how the Shared data stamp uses it.

`TuningConstants.h` comes from the project's `Data/TuningConstants.json`, which
`MainThread` reads and validates before any export (`--materialize-data` never
reads it). The file holds exactly two objects, `simulation` and `client`, of
`"<name>": <number>` members named by their C++ constant, which `IsTuningName`
checks: `kf` (a number that fits a finite `float`) or `ki` (a JSON integer
within `int64_t`), then an uppercase letter, then only letters and digits.
`simulation` must hold `kiIslandScalePermille`, and the tuning rule table
`kpTuningRules` in `Main.cpp` bounds keys whose consumer fails outside a range;
a bound a consumer checks at compile time stays a `static_assert` there, such
as `kfBaseHeightMeters` in `Engine/Source/Engine.h`. A missing, unreadable, or
malformed file, or a wrong top level, throws naming the file; an invalid
section also names the section, and an invalid value its section, key, and any
bound; every such failure fails the run. `BuildTuningConstantsHeader` emits
each value as a `game::` `inline constexpr`, plus
`kiSimulationTuningFingerprint`, which covers only the `simulation` section and
which `engine::kiFrameBaseVersion` folds; the `client` values compile only
under `BT_CLIENT`. `kiIslandScalePermille` also reaches the Islands export
(`ExportJobs/Island/AGENTS.md` `## Versioning`), so `MainThread` writes the
header only after any required Islands export and publication succeed; the
comment on that guard owns the reason.
