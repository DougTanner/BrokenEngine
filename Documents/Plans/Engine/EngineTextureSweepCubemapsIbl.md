<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-09T20:01:46.293Z","dependsOn":[],"tier":3,"agentCli":"agy"} -->
# Engine Texture Quality Sweep: Single-Source Cubemaps and IBL

## Context

The engine texture quality sweep replaces obsolete unselected texture
alternatives under `Engine/Data/Textures/` with curated alternatives generated
via Antigravity's `image-generator` subagents while keeping every active
picker's static default texture unchanged byte-for-byte. During the initial
sweep, the user approved single-source `[C]*.ktx` cubemap IBL derivation plus
reusing the existing 6-face cubemap loader for irradiance generation, and chose
to split execution into four stages. This Plan covers Stage 4: cubemaps, IBL
(`Raw`, `Prefiltered`, `Irradiance`), `ExportCubemapIbl.cpp` 6-face irradiance
support, and fixing the stale comment in
`Engine/Data/Shaders/Water/WaterSpecular.h:41`.

Current source state verified across the cubemap/IBL pipeline:

- Four active pickers consume three cubemap catalogs in
  `Engine/Source/Graphics/Managers/TextureManager.h:219-245`:
  - `gWaterSkyboxTexture` (`Engine/Source/Ui/WaterWrappersBase.h:50`,
    `kpPrefilteredCubemapCrcs`, default `1`):
    `[C]Ryfjallet_Prefiltered.R16G16B16A16_SFLOAT`.
  - `gPbrIblPrefilteredTexture` (`Engine/Source/Ui/PbrWrappersBase.h:20`,
    `kpPrefilteredCubemapCrcs`, default `0`):
    `[C]KloofendalPuresky_Prefiltered.R16G16B16A16_SFLOAT`.
  - `gPbrIblIrradianceTexture` (`Engine/Source/Ui/PbrWrappersBase.h:21`,
    `kpIrradianceCubemapCrcs`, default `0`):
    `[C]KloofendalPuresky_Irradiance.R16G16B16A16_SFLOAT`.
  - `gHexShieldSkyboxTexture` (`Engine/Source/Ui/HexShieldWrappersBase.h:23`,
    `kpRawCubemapCrcs`, default `0`): `[C]Skybox` (6 face PNGs).
- In `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp`:
  - `GeneratePreFilteredCubemaps()` (`591-638`) processes both `[C]*.ktx`
    sources (`ProcessKtxCubemaps`) and 6-face `[C]<dir>/` directories
    (`ProcessFaceImageCubemaps`, `482-589`).
  - `GenerateIrradianceCubemaps()` (`250-354`) scans `[C]*.ktx` only, so the
    6-face `[C]Ryfjallet/` and `[C]Skybox/` defaults do not emit irradiance
    intermediates.
  - Both passes run `ReconcileIblOutputs` (`345,629`), deleting intermediates
    whose source cubemaps are absent.
- `Engine/Data/Shaders/Water/WaterSpecular.h:41` retains a stale comment
  referencing `kPrefilteredWaterCrc`, which was removed from `TextureManager.h`
  when `kpPrefilteredCubemapCrcs` and `gWaterSkyboxTexture` were introduced.

## Design

### Worktree Preparation

Session worktrees omit `Engine/Data/Textures/` via Git sparse checkout. Run
`git sparse-checkout disable` before inspecting, adding, or deleting files
under `Engine/Data/Textures/` (root `AGENTS.md` `## Environment`).

### Single-Source Cubemaps and DataPacker IBL Pre-Pass

1. **Retain existing default sources byte-for-byte**: Keep
   `Engine/Data/Textures/[C]Skybox/`, `[C]Ryfjallet/`, and
   `[C]KloofendalPuresky.ktx` (and all `LICENSE.md` / attribution files)
   unchanged so every picker's default texture CRC remains identical and
   `ReconcileIblOutputs` (`ExportCubemapIbl.cpp:345,629`) retains their derived
   IBL intermediates.
2. **Reuse 6-face loader in `GenerateIrradianceCubemaps`**: Extract or share
   the 6-face `[C]<dir>/` discovery and loading logic from
   `ProcessFaceImageCubemaps` (`ExportCubemapIbl.cpp:482-589`) so
   `GenerateIrradianceCubemaps` (`ExportCubemapIbl.cpp:250-354`) processes both
   `[C]*.ktx` files and 6-face `[C]<dir>/` directories under the same
   `ExpectedIblOutputs` reconciliation and fingerprint caching. This enables
   `[C]Ryfjallet` and `[C]Skybox` to emit matching irradiance cubemaps
   automatically.
3. **Author 7 new `[C]*.ktx` cubemaps**: Generate 7 distinct skybox/environment
   sources via Antigravity's `image-generator` subagent (spanning complementary
   sky, lighting, overcast, sunset, high-altitude, and moody atmosphere axes),
   convert them into Z-up engine-oriented `[C]*.ktx` cubemaps under
   `Engine/Data/Textures/`, and let `DataPacker`'s `ExportCubemapIbl` pre-pass
   derive all 7 matching `_Prefiltered` and `_Irradiance`
   `.R16G16B16A16_SFLOAT` intermediates from those single sources.
4. **Update catalogs, wrappers, and stale comment**:
   - Update `kpRawCubemapCrcs`, `kpPrefilteredCubemapCrcs`, and
     `kpIrradianceCubemapCrcs` (10 entries each: the 3 retained defaults plus
     the 7 new single-source cubemaps) and their display name arrays, count
     constants, and `static_assert`s in
     `Engine/Source/Graphics/Managers/TextureManager.h:219-245`.
   - Keep `gWaterSkyboxTexture` (`WaterWrappersBase.h:50`),
     `gPbrIblPrefilteredTexture` (`PbrWrappersBase.h:20`),
     `gPbrIblIrradianceTexture` (`PbrWrappersBase.h:21`), and
     `gHexShieldSkyboxTexture` (`HexShieldWrappersBase.h:23`) pointing to their
     exact pre-sweep default textures (updating default indices only if catalog
     ordering changes).
   - Update `Engine/Data/Shaders/Water/WaterSpecular.h:41` to replace the
     removed `kPrefilteredWaterCrc` reference with `kpPrefilteredCubemapCrcs` /
     `gWaterSkyboxTexture`.

### Risk Tier and Invariants

- **Tier 3**: spans independently owned subsystems (`Engine/Data/Textures/`,
  `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp`,
  `Engine/Data/Shaders/Water/WaterSpecular.h`,
  `Engine/Source/Graphics/Managers/TextureManager.h`, `Engine/Source/Ui/`),
  modifies DataPacker's IBL cubemap pre-pass and reconciliation, and
  regenerates `Textures.h`, `Data.h`, `Textures.pack`, and `Textures.manifest`
  under `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/Output/Data/`
  via Local `DataPacker` export.
- **Invariants**:
  - Default bindings for `gWaterSkyboxTexture`, `gPbrIblPrefilteredTexture`,
    `gPbrIblIrradianceTexture`, and `gHexShieldSkyboxTexture` keep the exact
    same texture CRCs as before, with retained default source assets unchanged
    byte-for-byte.
  - `ReconcileIblOutputs` in both `GenerateIrradianceCubemaps` and
    `GeneratePreFilteredCubemaps` keeps all 3 retained defaults and all 7 new
    cubemaps without deleting valid intermediates or leaving orphaned outputs.
  - Generated cubemaps match engine Z-up orientation so `WaterSpecular.h` and
    PBR/HexShield shaders sample reflections without axis flips or seams.
  - No texture catalog or UI wrapper feeds simulation state or Frame CRC.
  - All 4 excluded unused asset groups and all `LICENSE.md` files remain
    untouched.

## Critical files

- `Engine/Data/Textures/` (`[C]*.ktx`, retained `[C]Skybox/`, `[C]Ryfjallet/`,
  `[C]KloofendalPuresky.ktx`, and derived `*_Prefiltered` / `*_Irradiance`
  intermediates)
- `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp`
- `Engine/Data/Shaders/Water/WaterSpecular.h`
- `Engine/Source/Graphics/Managers/TextureManager.h`
- `Engine/Source/Ui/WaterWrappersBase.h`
- `Engine/Source/Ui/PbrWrappersBase.h`
- `Engine/Source/Ui/HexShieldWrappersBase.h`

## In scope

- Disable sparse checkout and author 7 new Z-up `[C]*.ktx` cubemaps under
  `Engine/Data/Textures/` while preserving `[C]Skybox/`, `[C]Ryfjallet/`,
  `[C]KloofendalPuresky.ktx`, and all `LICENSE.md` files byte-for-byte.
- Share the 6-face `[C]<dir>/` discovery/loading path in
  `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp` so
  `GenerateIrradianceCubemaps` also emits irradiance intermediates for 6-face
  cubemap directories alongside `[C]*.ktx`.
- Update `kpRawCubemapCrcs`, `kpPrefilteredCubemapCrcs`, and
  `kpIrradianceCubemapCrcs`, their name arrays, counts, and `static_assert`s
  in `TextureManager.h`, plus wrapper default indices in
  `WaterWrappersBase.h`, `PbrWrappersBase.h`, and `HexShieldWrappersBase.h` as
  needed.
- Fix the stale `kPrefilteredWaterCrc` comment in
  `Engine/Data/Shaders/Water/WaterSpecular.h:41`.
- Run `DataPacker` Local export (building `DataPacker` first) and verify
  builds, runtime stability, and visual quality.

## Out of scope

- Terrain detail pairs, water/noise catalogs, and smoke/wind/explosion/particle
  catalogs.
- Adding consumers, pickers, or alternatives for the 4 excluded unused asset
  groups.
- Changing Tweaks screen layouts, PBR/water/hex-shield shading math, or
  simulation / Frame CRC / network / save / replay formats.
- Modifying game-private assets under `Projects/`.

## Acceptance criteria

- AC-1: `DataPacker` builds cleanly (`Release|x64`), Local `DataPacker` export
  succeeds with 0 errors/warnings (deriving all 10 prefiltered and 10
  irradiance intermediates and regenerating `Textures.h`, `Data.h`,
  `Textures.pack`, and `Textures.manifest` under
  `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/Output/Data/`), and
  `BrokenEngineSandbox` (Client + Server, `Debug|x64` and `Release|x64`) and
  `ModelViewer` (`Debug|x64` and `Release|x64`) compile and link cleanly via
  `/compile` with 0 errors and 0 warnings.
- AC-2: All 3 cubemap catalogs in `TextureManager.h` contain 10 entries (the 3
  retained defaults plus 7 new single-source cubemaps) with default indices
  preserving every picker's pre-sweep default CRC; `GenerateIrradianceCubemaps`
  emits irradiance for both `[C]*.ktx` and 6-face `[C]<dir>/` inputs;
  `WaterSpecular.h:41` no longer references `kPrefilteredWaterCrc`; the 4
  excluded unused asset groups remain untouched.
- AC-3: Via `/agent-harness` against `BrokenEngineSandbox` Debug client (Local
  data), open Tweaks and cycle `gWaterSkyboxTexture`,
  `gPbrIblPrefilteredTexture`, `gPbrIblIrradianceTexture`, and
  `gHexShieldSkyboxTexture` through all 10 entries, confirming 0 assertions, 0
  crashes, 0 Vulkan validation errors, and 0 missing-chunk errors in
  `get_logs`; run `Invoke-ModelViewerCapture.ps1` against `ModelViewer` Debug
  (Local data) and confirm `code: ok`, `exitCode: 0`, and empty `crashReports`.
- AC-4: Visual quality verification follows
  `.agents/references/visual-verification.md` (user live inspection and
  sign-off on water reflections, PBR diffuse/specular IBL, and hex-shield
  skybox reflections for Z-up orientation, cubemap seam continuity, HDR
  response, and visual variety across all entries).

## Notes

- Locked to `agentCli: agy` because cubemap source generation requires
  Antigravity's `image-generator` subagent.
