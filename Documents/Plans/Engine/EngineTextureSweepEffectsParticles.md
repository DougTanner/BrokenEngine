<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-09T20:01:38.126Z","dependsOn":[],"tier":3,"agentCli":"agy"} -->
# Engine Texture Quality Sweep: Effects and Particles Shared Pools

## Context

The engine texture quality sweep replaces obsolete unselected texture
alternatives under `Engine/Data/Textures/` with curated alternatives generated
via Antigravity's `image-generator` subagents while keeping every active
picker's static default texture unchanged byte-for-byte. During the initial
sweep, the user approved shared-pool catalog reuse and chose to split execution
into four stages. This Plan covers Stage 3: smoke puff, wind trail, explosion
light, and particle (`kpParticleLongCrcs`, `kpParticleSquareCrcs`) shared
pools.

Current source state verified across the effects and particle catalogs:

- `kpSmokePuffCrcs`
  (`Engine/Source/Graphics/Managers/TextureManager.h:247-260`) holds 7 entries
  (`Smoke/[BC4]0.jpg`..`6.png`), serving `gSmokePuffTexture`
  (`Engine/Source/Ui/SmokeWrappersBase.h:44`, default `4`):
  `Smoke/[BC4]4.jpg`.
- `kpWindTrailCrcs` (`TextureManager.h:262-270`) holds 2 entries
  (`[BC4]Radial.png`, `[BC4]Radial2.png`), serving `gWindTrailTexture`
  (`Engine/Source/Ui/WindWrappersBase.h:33`, default `1`):
  `[BC4]Radial2.png`.
- `kpExplosionLightCrcs` (`TextureManager.h:272-276`) holds 1 entry, serving
  `gExplosionLightTexture` (`Engine/Source/Ui/LightingWrappersBase.h:21`,
  default `0`): `[BC7]Explosion.png`.
- `kpParticleLongCrcs` (`TextureManager.h:278-293`) holds 9 entries
  (`Particles/[BC4]Long/0.png`..`8.png`), serving `gExplosionParticleTexture`
  (`Engine/Source/Ui/MiscWrappersBase.h:19`, default `5`):
  `Particles/[BC4]Long/5.png`.
- `kpParticleSquareCrcs` (`TextureManager.h:295-364`) holds 55 entries
  (`Particles/[BC4]Square/0.png`..`54.png`), serving two pickers with distinct
  static defaults:
  - `gWindRadialTexture` (`Engine/Source/Ui/WindWrappersBase.h:34`, default
    `24`): `Particles/[BC4]Square/24.png`.
  - `gFighterBeamImpactTexture`
    (`Projects/BrokenEngineSandbox/Source/Ui/LightingWrappers.h:95`, default
    `46`): `Particles/[BC4]Square/46.png`.
- Lighting texture registration (`RegisterLightingTextureCrc` in
  `Engine/Source/Graphics/Managers/TextureManager.cpp:703-711`) asserts that
  total registered lighting texture CRCs stay `<= kiLightingBlurSlots` (`96`,
  `TextureManager.cpp:15`).

## Design

### Worktree Preparation

Session worktrees omit `Engine/Data/Textures/` via Git sparse checkout. Run
`git sparse-checkout disable` before inspecting, adding, or deleting files
under `Engine/Data/Textures/` (root `AGENTS.md` `## Environment`).

### Shared-Pool Asset Generation

Reuse `TextureManager`'s shared semantic pools, keeping every active static
default unchanged byte-for-byte plus all `LICENSE.md` / attribution files
(`Engine/Data/AGENTS.md`), deleting obsolete unselected alternatives and their
unreferenced `.txt` sidecars, and authoring 7 new alternatives per pool via
Antigravity's `image-generator` subagent:

1. **Smoke puff (`kpSmokePuffCrcs`, 8 entries)**: Keep `Smoke/[BC4]4.jpg` at
   index `0` and add 7 centered, soft-edged `[BC4]` smoke puff masks at `1..7`
   spanning billowing, wispy, turbulent, dense, layered, ringed, and fine-edge
   axes. Delete the 6 obsolete unselected smoke puff files (`0.jpg`..`3.jpg`,
   `5.png`, `6.png`) under `Engine/Data/Textures/Smoke/` while leaving the
   noise defaults (`tex_glass_0001_MK.jpg`, `tex_swirl_0002_MK.jpg`) untouched.
2. **Wind trail (`kpWindTrailCrcs`, 8 entries)**: Keep `[BC4]Radial2.png` at
   index `0` and add 7 centered `[BC4]` wind-trail/radial-falloff masks at
   `1..7`. Delete obsolete `[BC4]Radial.png`.
3. **Explosion light (`kpExplosionLightCrcs`, 8 entries)**: Keep
   `[BC7]Explosion.png` at index `0` and add 7 centered `[BC7]` emissive
   explosion light sprites at `1..7` with clean dark edges.
4. **Long particles (`kpParticleLongCrcs`, 8 entries)**: Keep
   `Particles/[BC4]Long/5.png` at index `0` and add 7 centered `[BC4]`
   elongated streak/spark masks at `1..7`. Delete the 8 obsolete unselected
   files under `Engine/Data/Textures/Particles/[BC4]Long/`.
5. **Square particles (`kpParticleSquareCrcs`, 9 entries)**: Keep both static
   defaults (`Particles/[BC4]Square/24.png` and `Particles/[BC4]Square/46.png`)
   at indices `0..1` and add 7 centered `[BC4]` radial/impact particle masks at
   `2..8`. Delete the 53 obsolete unselected files under
   `Engine/Data/Textures/Particles/[BC4]Square/`.

Follow `DataPacker/Source/ExportJobs/AGENTS.md` filename tags (`[BC4]`,
`[BC7]`), power-of-two sizing, and sidecar rules. Recommend placing static
defaults at the lowest indices (`0` for single-default pools, `0..1` for
`kpParticleSquareCrcs`) and updating each wrapper's default index accordingly.

### Catalog and Wrapper Updates

- Update `kpSmokePuffCrcs`, `kpWindTrailCrcs`, `kpExplosionLightCrcs`,
  `kpParticleLongCrcs`, and `kpParticleSquareCrcs` plus their display name
  arrays, count constants, and `static_assert`s in
  `Engine/Source/Graphics/Managers/TextureManager.h:247-364`.
- Update wrapper default indices in:
  - `Engine/Source/Ui/SmokeWrappersBase.h:44` (`gSmokePuffTexture` -> `0i64`)
  - `Engine/Source/Ui/WindWrappersBase.h:33-34` (`gWindTrailTexture` -> `0i64`,
    `gWindRadialTexture` -> `0i64`)
  - `Engine/Source/Ui/LightingWrappersBase.h:21` (`gExplosionLightTexture` ->
    `0i64`)
  - `Engine/Source/Ui/MiscWrappersBase.h:19` (`gExplosionParticleTexture` ->
    `0i64`)
  - `Projects/BrokenEngineSandbox/Source/Ui/LightingWrappers.h:95`
    (`gFighterBeamImpactTexture` -> `1i64`)
- Verify total registered lighting textures across all catalogs stays
  `<= kiLightingBlurSlots` (`96`, `TextureManager.cpp:15,710`).

### Risk Tier and Invariants

- **Tier 3**: spans independently owned subsystems (`Engine/Data/Textures/`,
  `Engine/Source/Graphics/Managers/TextureManager.h`, `Engine/Source/Ui/`,
  `Projects/BrokenEngineSandbox/Source/Ui/LightingWrappers.h`), interacts with
  the `kiLightingBlurSlots` descriptor budget, and regenerates `Textures.h`,
  `Data.h`, `Textures.pack`, and `Textures.manifest` under
  `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/Output/Data/` via
  Local `DataPacker` export.
- **Invariants**:
  - Every effects and particle picker binds the exact same default texture CRC
    (and byte-for-byte identical file) at its default index as before.
  - Total registered lighting texture CRCs remain `<= kiLightingBlurSlots`
    (`96`).
  - No texture catalog or UI wrapper feeds simulation state or Frame CRC.
  - All 4 excluded unused asset groups (`Ui/[BC7]CheckboxChecked.tga`,
    `Ui/[BC7]CheckboxUnchecked.tga`, `[BC4]Target.png`,
    `Particles/[BC4]Short/0.png`..`7.png`) and all `LICENSE.md` files remain
    untouched.

## Critical files

- `Engine/Data/Textures/` (`[BC4]Radial*.png`, `[BC7]Explosion.png`)
- `Engine/Data/Textures/Smoke/`
- `Engine/Data/Textures/Particles/[BC4]Long/`
- `Engine/Data/Textures/Particles/[BC4]Square/`
- `Engine/Source/Graphics/Managers/TextureManager.h`
- `Engine/Source/Graphics/Managers/TextureManager.cpp` (verify
  `kiLightingBlurSlots` budget)
- `Engine/Source/Ui/SmokeWrappersBase.h`
- `Engine/Source/Ui/WindWrappersBase.h`
- `Engine/Source/Ui/LightingWrappersBase.h`
- `Engine/Source/Ui/MiscWrappersBase.h`
- `Projects/BrokenEngineSandbox/Source/Ui/LightingWrappers.h`

## In scope

- Disable sparse checkout and replace obsolete unselected smoke puff, wind
  trail, explosion light, long particle, and square particle textures with 7
  newly generated alternatives per shared pool while preserving all active
  static defaults and `LICENSE.md` files byte-for-byte.
- Update `kpSmokePuffCrcs`, `kpWindTrailCrcs`, `kpExplosionLightCrcs`,
  `kpParticleLongCrcs`, and `kpParticleSquareCrcs`, their name arrays, count
  constants, and `static_assert`s in `TextureManager.h`.
- Update wrapper default indices in `SmokeWrappersBase.h`, `WindWrappersBase.h`,
  `LightingWrappersBase.h`, `MiscWrappersBase.h`, and
  `Projects/BrokenEngineSandbox/Source/Ui/LightingWrappers.h`.
- Run `DataPacker` Local export and verify builds, lighting-blur slot budget,
  runtime stability, and visual quality.

## Out of scope

- Terrain detail pairs, water/noise catalogs, cubemaps/IBL, and the
  `WaterSpecular.h:41` comment.
- Adding consumers, pickers, or alternatives for the 4 excluded unused asset
  groups (including `Particles/[BC4]Short/0.png`..`7.png`).
- Changing Tweaks screen layouts or simulation / Frame CRC / network / save /
  replay formats.
- Modifying game-private assets under `Projects/` outside
  `Projects/BrokenEngineSandbox/Source/Ui/LightingWrappers.h`.

## Acceptance criteria

- AC-1: `DataPacker` Local export succeeds with 0 errors/warnings and
  regenerates `Textures.h`, `Data.h`, `Textures.pack`, and `Textures.manifest`
  under `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/Output/Data/`;
  `BrokenEngineSandbox` (Client + Server, `Debug|x64` and `Release|x64`) and
  `ModelViewer` (`Debug|x64` and `Release|x64`) compile and link cleanly via
  `/compile` with 0 errors and 0 warnings.
- AC-2: All 5 effects/particle catalogs keep their static default textures
  unchanged byte-for-byte at each picker's default index and add 7 generated
  alternatives per shared pool; total registered lighting CRCs remain
  `<= kiLightingBlurSlots` (`96`); all 4 excluded unused asset groups and
  `Smoke/[BC4]tex_*` noise defaults remain untouched.
- AC-3: Via `/agent-harness` against `BrokenEngineSandbox` Debug client (Local
  data), open Tweaks and cycle `gSmokePuffTexture`, `gWindTrailTexture`,
  `gWindRadialTexture`, `gExplosionLightTexture`, `gExplosionParticleTexture`,
  and `gFighterBeamImpactTexture` through all entries, confirming 0 assertions,
  0 crashes, 0 Vulkan validation errors, and 0 missing-chunk errors in
  `get_logs`; run `Invoke-ModelViewerCapture.ps1` against `ModelViewer` Debug
  (Local data) and confirm `code: ok`, `exitCode: 0`, and empty `crashReports`.
- AC-4: Visual quality verification follows
  `.agents/references/visual-verification.md` (user live inspection and
  sign-off on smoke puffs, wind trails/radials, explosion lights/particles, and
  fighter beam impacts for clean edges, centering, channel behavior, and visual
  variety across all entries).

## Notes

- Locked to `agentCli: agy` because texture generation requires Antigravity's
  `image-generator` subagent.
