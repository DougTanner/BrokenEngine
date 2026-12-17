<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-16T19:28:07.776Z","dependsOn":[],"tier":3} -->
# Preserve Absolute Dependency Identity and Invalidate Relinked Blender Proofs

## Context

Two tracked `.BlenderExport` proof bugs were identified during adversarial
review and deferred out of the active change because
`DataPacker/Scripts/ExportBlenderScene.py` was outside its approved
implementation boundary, and an over-engineering review design suggestion
identified a C++ duplication that the planned v3 `"missingDependencies"` schema
removes:

1. **Missing relinked original images (`ADV004`,
   `DataPacker/Source/BlenderExport.cpp:383`)**: When a `.blend` (or imported
   `.fbx`/`.obj`) references an unpacked `FILE` image outside both candidate
   trees (the resolved source directory and its sibling `textures` directory)
   and that original image is absent on disk while a matching fallback exists in
   either candidate tree:
   - `relink_missing_images`
     (`DataPacker/Scripts/ExportBlenderScene.py:145-162`) replaces
     `image.filepath = str(matches[0])` (`:162`) before glTF export runs.
   - `ExportBlenderScene.py:399-400` adds all candidate images to `dependencies`
     before relinking, and `lookup` (`:473`) calls
     `record_image(result.shader_node.image)` only after `image.filepath`
     already points to the local fallback. The original unresolved path is
     discarded and never written to the staging report (`:502`).
   - If the authored image is later restored or created at its original path
     with different pixels and the DataPacker cache is cleared,
     `BlenderExportDirty` (`DataPacker/Source/BlenderExport.cpp:315-403`, lines
     `:344-396`) checks only recorded `"dependencies"`,
     `FindBlenderCandidateImages` (`:383`), and
     `FindBlenderObjMaterialLibraries` (`:390`). Because none of those changed,
     `BlenderExportDirty` returns `false` and `ExportScene::Export`
     (`DataPacker/Source/ExportJobs/ExportScene.cpp:535`) permanently skips
     conversion even on a cold cache, reusing the fallback image indefinitely.

2. **Existing consumed dependencies referenced by authored absolute path
   (`ADV008`, `DataPacker/Source/BlenderExport.cpp:149`)**: When a `.blend` (or
   imported scene) in checkout A references an *existing* unpacked image (or
   linked `.blend` library / OBJ `mtllib`) by an authored absolute path inside
   A's input root outside both candidate trees:
   - `ExportBlenderScene.py` (`record_library` `:44-51`, `record_image`
     `:54-65`, `record_material_libraries` `:68-83`, report write `:502`) writes
     only resolved canonical path strings to a bare JSON array without recording
     whether each reference was authored relative or absolute.
   - `BlenderDependency` (`DataPacker/Source/BlenderExport.cpp:142-153`, lines
     `:146-152`) unconditionally rebases any path inside an input root to
     `{"root": i, "path": "<input-root-relative>"}` and any path outside input
     roots to `lexically_relative` against `rSource.parent_path()`.
   - If checkout A and its tracked `.glb` and `.BlenderExport` proof are copied
     to checkout B and the image in A alone is edited, `BlenderExportDirty`
     (`DataPacker/Source/BlenderExport.cpp:362-380`, lines `:376-377`) validates
     B's unchanged copy instead of A's modified file and returns `false`.
     `ExportScene::Export`
     (`DataPacker/Source/ExportJobs/ExportScene.cpp:534-535`) therefore accepts
     the stale `.glb` even with an empty cache, whereas Blender opening B's
     `.blend` would still load A's modified absolute image.

3. **Duplicated C++ OBJ material-library parser (`DS1`,
   `DataPacker/Source/BlenderExport.cpp:179-270`)**: Currently,
   `BlenderExport.cpp` duplicates `ExportBlenderScene.py`'s
   `record_material_libraries` (`:68-83`) via `IsAsciiWhitespace` (`:179-182`)
   and `FindBlenderObjMaterialLibraries` (`:185-270`) to detect newly added or
   mid-export-created OBJ `.mtl` files in `BlenderExportDirty` (`:390-396`) and
   `ExportBlenderScene` (`:413`, `:483`). Once the v3 `.BlenderExport` proof
   tracks absent dependencies in `"missingDependencies"`,
   `record_material_libraries` can emit absent OBJ `mtllib` and same-stem `.mtl`
   paths into `"missingDependencies"` alongside present ones in
   `"dependencies"`. The existing `ScopedInputPins` discovery-pass loop
   (`BlenderExport.cpp:423-477`) then pins present `.mtl` files while
   `"missingDependencies"` covers newly added or mid-export-created ones,
   making the C++ OBJ parser and its pre-launch, freshness, and recheck calls
   unnecessary.

## Design

Recommended approach: preserve authored relative vs. absolute identity for both
consumed `"dependencies"` and absent `"missingDependencies"` (covering relinked
missing images and absent OBJ material libraries) in `ExportBlenderScene.py`'s
staging report and a version 3 tracked `.BlenderExport` proof, verify recorded
absent paths remain absent before publication, remove the duplicated C++ OBJ
material-library parser, and invalidate the proof in `BlenderExportDirty`
whenever any consumed dependency changes at its authored location or any
recorded absent path exists on disk.

1. **`DataPacker/Scripts/ExportBlenderScene.py`**
   - Store `(path, is_relative)` entries in both `dependencies` and a new
     `missing_dependencies` set.
   - Add a helper (recommended name `is_relative_reference(filepath, library)`)
     that returns `True` only when `filepath` is relative (`filepath` starts
     with `"//"` or `not Path(filepath).is_absolute()`) and every ancestor in
     the `library` -> `library.parent` chain is also relative, because a
     relative path inside an absolutely linked library still resolves against
     that fixed library directory after checkout relocation.
   - Keep checkout-discovered candidates portable (`is_relative = True`):
     - Candidate images added at `:399-400` always record `is_relative = True`.
     - Track images whose `filepath` was reassigned by `relink_missing_images`
       (`:162`) or loaded from `candidates` by `wire_material` (`:211`) so
       `record_image` records those candidate-backed images with
       `is_relative = True` rather than misclassifying their resolved candidate
       path as an authored absolute reference.
   - Update consumed-dependency recording:
     - `record_library` (`:44-51`) records
       `(str(path), is_relative_reference(library.filepath, library.parent))`.
     - `record_image` (`:54-65`) records `(str(path), True)` for relinked or
       wired candidate images and
       `(str(path), is_relative_reference(image.filepath, image.library))`
       otherwise. During implementation, verify whether Blender 5.2's FBX and
       OBJ importers (`:115`, `:117`) store imported relative texture paths as
       resolved OS absolute strings in `image.filepath` (as in
       `MolniaAnimated.fbx`), so genuine relative FBX/OBJ references stay
       portable (`is_relative = True`) while authored absolute references keep
       `is_relative = False`.
     - `record_material_libraries` (`:68-83`) checks each `mtllib` target
       `(source.parent / name).resolve()` with
       `is_relative = not Path(name).is_absolute()` and the same-stem `.mtl`
       `source.with_suffix(".mtl").resolve()` with `is_relative = True`: when
       `path.is_file()` is true, record `(str(path), is_relative)` in
       `dependencies`; otherwise record `(str(path), is_relative)` in
       `missing_dependencies`.
   - In `relink_missing_images` (`:145-162`), immediately before reassigning
     `image.filepath = str(matches[0])` (`:162`), resolve
     `bpy.path.abspath(image.filepath, library=image.library)` into
     `original_abspath` and record `(str(Path(original_abspath).resolve()),`
     `is_relative_reference(image.filepath, image.library))` in
     `missing_dependencies`. Recording at relink time matches `:399`'s
     whole-candidate tracking and covers both exported material images (`:473`)
     and any relinked image whose changed filepath affects `wire_texture_sets`
     (`:229-254,401`).
   - Change the staging JSON report written at `:502` from a bare array of
     strings to one JSON object with keys `"dependencies"` and
     `"missingDependencies"`, each a sorted array of
     `{"path": "...", "isRelative": bool}` objects, removing the old bare-array
     format with no backward compatibility.

2. **`DataPacker/Source/BlenderExport.h`**
   - Bump `kiBlenderExportVersion` (`:3`) from `2` to `3` so v2 `.BlenderExport`
     proofs are rejected cleanly with no backward compatibility.

3. **`DataPacker/Source/BlenderExport.cpp`**
   - Update `BlenderDependency` (`:142-153`) to accept `bool bIsRelative`:
     - When `bIsRelative` is false, emit
       `{"root": -1, "path": PathToUtf8(dependency), "hash": std::move(hash)}`
       directly, bypassing `FindInputRootPath` (`:146-150`) and
       `lexically_relative` (`:151-152`), so an authored absolute consumed
       dependency always validates its authored absolute location across
       checkout relocations and never encodes checkout directory depth.
     - When `bIsRelative` is true, keep the existing portable encoding
       (`FindInputRootPath(dependency)` first; otherwise `lexically_relative`
       against `std::filesystem::canonical(rSource).parent_path()`, falling back
       to `PathToUtf8(dependency)` if empty).
   - Remove the duplicated C++ OBJ material-library parser and its callers:
     delete `IsAsciiWhitespace` (`:179-182`), `FindBlenderObjMaterialLibraries`
     (`:185-270`), the `BlenderExportDirty` OBJ loop (`:390-396`, narrowing the
     comment at `:382` to candidate images), and `ExportBlenderScene`'s
     `preLaunchMaterialLibraries` capture and recheck (`:413`, `:483`).
     `FindBlenderCandidateImages` (`:383-389`) always passes
     `bIsRelative = true`. Present OBJ `.mtl` files reported in
     `"dependencies"` are pinned by the existing `ScopedInputPins`
     discovery-pass loop (`:423-477`), edits to `.obj` `mtllib` lines dirty
     `BlenderRecipe`'s `sourceHash` (`:138`, `:328`, `:482`), and newly added
     or mid-export-created `.mtl` files are caught by `"missingDependencies"`.
   - Add an absent-path helper (recommended name `BlenderMissingDependency`)
     using `std::filesystem::weakly_canonical` (since
     `std::filesystem::canonical` throws on absent paths) with the same
     `bIsRelative` rule:
     - When `bIsRelative` is false, emit
       `{"root": -1, "path": PathToUtf8(normalized)}` directly, independent of
       input-root membership, so an absolute authored absent reference always
       checks its authored absolute location and never encodes checkout
       directory depth as `../../../...`.
     - When `bIsRelative` is true, if the normalized path lies under
       `gpFileManager->mpInputDirectories[i]` (non-empty `lexically_relative`
       whose first component is not `".."`), emit
       `{"root": i, "path": PathToUtf8(relative)}` so in-root relative absent
       paths remain portable across checkouts; otherwise emit
       `{"root": -1, "path": ...}` using `lexically_relative` against
       `std::filesystem::canonical(rSource).parent_path()` (falling back to
       `PathToUtf8(normalized)` if empty) to keep external relative absent
       paths portable.
   - Sort and deduplicate both `"dependencies"` and `"missingDependencies"` by
     `(root, path)` via `SortAndDeduplicateDependencies`.
   - Update `ExportBlenderScene` (`:405-513`):
     - Parse the staging report as a JSON object requiring `"dependencies"` and
       `"missingDependencies"`, each an array of 2-field objects carrying
       non-empty string `"path"` and boolean `"isRelative"`, rejecting legacy
       bare-array or malformed reports.
     - Keep the bounded `ScopedInputPins` discovery-pass loop
       (`kiMaxBlenderDiscoveryPasses`) over `"dependencies"` paths, then build
       `dependencyEntries` via `BlenderDependency(rSource, path, true,`
       `bIsRelative)` and `missingDependencyEntries` via
       `BlenderMissingDependency`.
     - After convergence and during the post-conversion stability recheck
       (`:482-486`), verify every recorded missing dependency is still absent on
       disk; if any appeared mid-export or fails status inspection unexpectedly,
       throw `"Blender conversion inputs changed during export"`.
     - Write `"missingDependencies"` into the returned `.BlenderExport` proof
       JSON (`:498-504`) alongside `"recipe"`, `"dependencies"`, and
       `"outputHash"`.
   - Update `BlenderExportDirty` (`:315-403`):
     - Require `marker.size() == 4`. For `"dependencies"`, keep `:372-377`
       (where `iRoot == -1` evaluates `rSource.parent_path() / relative`, which
       preserves an absolute `relative` path unchanged while resolving relative
       paths against `rSource.parent_path()`, and `iRoot >= 0` rejects absolute
       and leading `".."` paths).
     - Validate `"missingDependencies"` as an array of 2-field objects (`"root"`
       integer in `[-1, ssize(mpInputDirectories))`, `"path"` non-empty string,
       rejecting absolute paths or leading `".."` when `root >= 0`).
     - Resolve each missing dependency via `rSource.parent_path() / path` when
       `iRoot == -1` or `gpFileManager->mpInputDirectories[iRoot] / path`
       otherwise, and check
       `std::filesystem::is_regular_file(missing, statusError)` (matching
       `ExportBlenderScene.py:147`'s `.is_file()`). Return `true` when
       `is_regular_file` is true or an unexpected `statusError` occurs. Verify
       MSVC `std::filesystem::is_regular_file` behavior for absent drive letters
       so an unavailable artist drive does not trigger permanent false
       dirtiness while genuine access errors still fail closed to dirty.

4. **Tracked proofs and documentation**
   - Regenerate tracked `.BlenderExport` proofs (currently
     `MolniaAnimated.fbx.glb.BlenderExport` under
     `Projects/BrokenEngineSandbox/Data/Models/MolniaFbx/source/`) with the
     updated DataPacker, confirming portable input-root-relative dependency
     paths (no machine-local absolute paths) and cold-cache convergence with
     zero writes to `Data/`.
   - Update `DataPacker/Source/ExportJobs/AGENTS.md` `## Scene and Model` to
     document authored absolute dependency identity preservation (`root: -1`
     with absolute path), `"missingDependencies"` recording (both relinked
     missing images and absent OBJ material libraries), absence recheck, and
     dirty invalidation in the v3 `.BlenderExport` proof contract, removing the
     obsolete `FindBlenderObjMaterialLibraries` and pre-launch OBJ
     material-library pinning references (noting present `.mtl` files are
     pinned through the discovery-pass loop).

## Critical files

- `DataPacker/Scripts/ExportBlenderScene.py`
- `DataPacker/Source/BlenderExport.h`
- `DataPacker/Source/BlenderExport.cpp`
- `DataPacker/Source/ExportJobs/AGENTS.md`
- Tracked `.BlenderExport` proofs under
  `Projects/BrokenEngineSandbox/Data/Models/MolniaFbx/source/`
  (`MolniaAnimated.fbx.glb.BlenderExport`)

## In scope

- `DataPacker/Scripts/ExportBlenderScene.py`: `record_library` (`:44-51`),
  `record_image` (`:54-65`), `record_material_libraries` (`:68-83`),
  `relink_missing_images` (`:145-162`), `wire_material` (`:211`), `main`
  (`:392-503`), and module-level dependency and missing-dependency state.
- `DataPacker/Source/BlenderExport.h`: `kiBlenderExportVersion` (`:3`).
- `DataPacker/Source/BlenderExport.cpp`: `BlenderDependency` (`:142-153`),
  removing `IsAsciiWhitespace` (`:179-182`), `FindBlenderObjMaterialLibraries`
  (`:185-270`), the `BlenderExportDirty` OBJ loop (`:390-396`), and
  `ExportBlenderScene`'s `preLaunchMaterialLibraries` capture/recheck (`:413`,
  `:483`), absent-path helper, `BlenderExportDirty` (`:315-403`), and
  `ExportBlenderScene` (`:405-513`).
- `DataPacker/Source/ExportJobs/AGENTS.md`: `## Scene and Model` Blender proof
  contract.
- Regenerating existing tracked `.BlenderExport` proofs in
  `Projects/BrokenEngineSandbox/Data/Models/MolniaFbx/source/` to v3.

## Out of scope

- `DataPacker/Source/ExportJobs/ExportScene.cpp`, `.PreExport` / `.IblExport`
  proof formats, and `ExportScene::kiVersion`.
- Packed `.pack` / `.manifest` formats, `Common/DataFile.h`, runtime engine
  code, and `ExportBlenderScene.py` material/mesh/animation/candidate-matching
  behavior (`find_candidates`, `wire_texture_sets`, `invert_directx_normals`,
  `drop_static_actions`).
- `BlenderExportContentKeyInput` (`BlenderExport.cpp:290-313`), which
  intentionally excludes conversion-discovered dependencies per
  `DataPacker/Source/ExportJobs/AGENTS.md` `## Scene and Model`.
- Private project repositories (`Projects/Coretide/`,
  `Projects/CoretideSurvivors/`).

## Risk triggers and invariants

- Tier 3 (`.agents/references/risk-tiers.md`): serialization format change —
  modifies the persisted tracked `<source>.glb.BlenderExport` proof JSON schema,
  bumps `kiBlenderExportVersion` from `2` to `3`, and changes the JSON report
  schema between `DataPacker/Scripts/ExportBlenderScene.py` and
  `DataPacker/Source/BlenderExport.cpp`.
- No backward compatibility: v2 `.BlenderExport` proofs and bare-array staging
  reports are rejected without compatibility fallbacks; tracked `.BlenderExport`
  proofs are updated to v3 in the same change.
- Determinism, CRC, `.pack`/`.manifest` chunk payloads, wire protocol, replay,
  client/server affinity, threading, allocation, and shaders are unaffected.
- Path-identity invariant: for both existing consumed dependencies and absent
  dependencies (relinked missing images and absent OBJ material libraries),
  relative references use input-root-relative identities when inside an input
  root and source-relative identities when outside; authored absolute
  references always preserve their absolute identity (`"root": -1`) regardless
  of input-root membership and never encode checkout directory depth.
- Cold-cache convergence invariant: valid v3 `.BlenderExport` proofs skip
  `FindBlender()` and conversion with zero writes to tracked `Data/`.
- Build and verification exposure: `DataPacker` `Release|x64` via `/compile`;
  live Blender conversion verification requires installed Blender 5.2 LTS.

## Acceptance criteria

1. `DataPacker` `Release|x64` builds cleanly through `/compile`.
2. Using Blender 5.2 LTS on a temporary `.blend` referencing an unpacked image
   outside both candidate trees with a same-named local fallback (cleaned up
   before completion):
   - Initial DataPacker export produces the `.glb` and a v3 `.BlenderExport`
     proof whose `"missingDependencies"` records the original unresolved path.
   - A subsequent cold-cache DataPacker run reports clean (`BlenderExportDirty`
     returns `false`) and skips conversion.
   - Restoring the authored image at that original path with different pixels
     and clearing the cache causes `BlenderExportDirty` to return `true`;
     DataPacker re-runs conversion using the restored image, updates the `.glb`
     and v3 `.BlenderExport` proof (removing that path from
     `"missingDependencies"`), and no longer uses the fallback image.
3. Using Blender 5.2 LTS on a temporary `.blend` in checkout A referencing a
   missing unpacked image by an absolute authored path inside A's input root
   (outside both candidate trees) with a same-named local fallback (cleaned up
   before completion):
   - Initial DataPacker export records that missing dependency with `"root": -1`
     and its absolute authored path rather than an input-root-relative path.
   - After moving the `.blend`, local fallback, `.glb`, and v3 `.BlenderExport`
     proof to checkout B, a cold-cache DataPacker run in B stays clean while the
     authored path in A remains absent.
   - Restoring the image at its authored absolute location in A (leaving B's
     corresponding in-root path absent) and clearing the cache causes
     `BlenderExportDirty` in B to return `true`, and re-exporting uses the
     restored image from A instead of the fallback.
4. Using Blender 5.2 LTS on a temporary `.blend` in checkout A referencing an
   *existing* unpacked image by an absolute authored path inside A's input root
   (outside both candidate trees), cleaned up before completion:
   - Initial DataPacker export records that consumed dependency in
     `"dependencies"` with `"root": -1` and its absolute authored path rather
     than an input-root-relative path.
   - After copying the checkout (including the `.blend`, the referenced image at
     the corresponding in-root path, the `.glb`, and the v3 `.BlenderExport`
     proof) to checkout B, a cold-cache DataPacker run in B stays clean while
     the authored image in A is unchanged.
   - Modifying the image in A alone (leaving B's corresponding in-root copy
     unchanged) and clearing the cache causes `BlenderExportDirty` in B to
     return `true`, and re-exporting uses A's modified image and updates the
     `.glb` and v3 `.BlenderExport` proof.
5. Using Blender 5.2 LTS on a temporary `.obj` referencing an absent `mtllib`
   target (and having an absent same-stem `.mtl`), cleaned up before
   completion:
   - Initial DataPacker export produces the `.glb` and a v3 `.BlenderExport`
     proof recording the absent `.mtl` path(s) in `"missingDependencies"`
     (preserving `"root": -1` and the absolute path for an authored absolute
     `mtllib`, and portable relative encoding for a relative `mtllib` or
     same-stem `.mtl`).
   - A subsequent cold-cache DataPacker run reports clean (`BlenderExportDirty`
     returns `false`) and skips conversion.
   - Creating the referenced `.mtl` (or same-stem `.mtl`) and clearing the
     cache causes `BlenderExportDirty` to return `true`; re-exporting pins the
     newly present `.mtl` via the discovery-pass loop, moves it from
     `"missingDependencies"` to `"dependencies"`, and updates the `.glb` and v3
     proof.
   - `IsAsciiWhitespace`, `FindBlenderObjMaterialLibraries`, and the C++ OBJ
     material-library pre-launch, freshness, and recheck calls are removed from
     `DataPacker/Source/BlenderExport.cpp`.
6. Existing tracked authored scene proofs
   (`MolniaAnimated.fbx.glb.BlenderExport` under
   `Projects/BrokenEngineSandbox/Data/Models/MolniaFbx/source/`) are updated to
   v3 with unchanged `.glb` bytes and portable input-root-relative dependency
   paths (no machine-local absolute paths), and a cold-cache DataPacker run
   converges with zero writes to tracked `Data/`.
7. `BlenderExportDirty` returns `true` for v2 proofs and malformed
   `"missingDependencies"` entries, and `ExportBlenderScene` rejects legacy
   bare-array or malformed object staging reports (both `"dependencies"` and
   `"missingDependencies"`).
8. `DataPacker/Source/ExportJobs/AGENTS.md` `## Scene and Model` accurately
   documents the v3 `.BlenderExport` proof, authored absolute dependency
   identity preservation, `"missingDependencies"` coverage for relinked images
   and absent OBJ material libraries, and discovery-pass pinning of present OBJ
   material libraries (with `FindBlenderObjMaterialLibraries` removed).

## Notes

- No `dependsOn` edge is required.
- Live conversion verification requires Blender 5.2 LTS installed per
  `DataPacker/Source/ExportJobs/AGENTS.md` `## Scene and Model`.
