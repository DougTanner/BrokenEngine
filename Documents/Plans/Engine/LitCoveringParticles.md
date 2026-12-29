<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T18:09:25.143Z","dependsOn":[],"tier":2} -->
# Particles That Cover and Take Light

## Context

A game built on the engine needs mist, drops, and spray in any colour: a cloud
of dark liquid that hides part of the sea behind it, drops that fall from a
moving body and leave a trail, and white spray where something heavy hits the
water. The engine cannot draw these today. Confirmed from the code:

- **Long and Square particles** (`ParticlesRender.frag`, drawn with
  `PipelineFlags::kAdd` in `PipelineManager.cpp`) only add light. A dark
  colour over bright water shows as a faint glow, never as something darker than
  the water. They also shine at night.
- **Flipbook particles** (`FlipbookParticlesRender.frag`,
  `ParticleManager::SpawnFlipbook`) do cover what is behind them, but every one
  plays the same fire picture, which `iExplosionFlipbookTextureIndex` chooses
  for the whole game. `FlipbookParticleLayout` has no colour, picture, or
  speed, so they stay where they start, and the sun does not light them.
- **Smoke puffs and trails** (`Smoke.frag`, `AddSmoke` in
  `ShaderFunctions.h`) are always grey or white. The smoke field stores one
  number per point, how dense the smoke is (`kVkFormatSmoke`), and its colour
  comes from the light alone. The field lies flat at the base height, so nothing
  in it can fall.

Two things need no engine work:

- **Movement.** `ParticlesUpdate.comp` already gives Long and Square particles
  speed, gravity, spin, and size change, and removes them at sea level.
- **A body that falls into the sea and sinks.** A game draws a model wherever it
  wants. Opaque models draw before the water, and deep water covers the part
  below the surface. TestGame's `Wrecks` collection does this for a Battleship.

Nothing in the repository spawns a Square particle:
`ParticleManager::mSquareParticlesSpawnLayout` has no user outside
`ParticleManager`. `ExplosionsPostRender::Spawn` uses only the Long particles
and the flipbooks.

## Design

The author recommends option A of `## Unresolved decisions`. Under A, Square
particles stop glowing. They cover what is behind them and take the light around
them:

- Add a fragment shader for Square particles alone and draw them with
  `PipelineFlags::kPremultipliedAlpha`. Long particles keep
  `ParticlesRender.frag` and `kAdd`.
- **Cover.** The picture's shape, times the colour's alpha, times what is left
  of the particle's life. The cover must reach zero when `ParticlesUpdate.comp`
  frees the particle, or it vanishes with a pop. `ParticlesRender.frag` already
  computes that share of life for its colour change.
- **Light.** Light the colour the way `AddSmoke` lights smoke: the sun, moon,
  and sky term `f4SmokeBaseLighting`, dimmed by object shadows, plus the light
  that explosions and lamps put into the directional lighting targets. Keep the
  existing smoke shadow. A particle in the dark is then dark, and an explosion
  beside it lights it up.
- **Order.** Draw Square particles before Long ones, so that sparks and
  fireballs stay in front of a cloud. Both still draw after the models, test
  depth, and write none. Particles of one cloud are not sorted among themselves;
  they have nearly the same colour, so it hardly shows.
- **Growing clouds.** A negative `fSizeDecay` already makes a particle grow. No
  change to `ParticlesUpdate.comp` or to any shared layout is needed.

A game then builds a cloud from many soft particles that grow and fade, drops
from small ones that fall, and a trail by spawning a few from the moving body on
every tick. The smoke puff picture that is always loaded
(`kpSmokePuffCrcs[gSmokePuffTexture.GetIndex()]`) is a good soft shape, so no
new picture is needed.

To let the user judge the look, the working session temporarily spawns three
test effects where a TestGame Fighter dies: a dark cloud, a trail of dark drops,
and white spray at sea level. It removes them before landing.

## Unresolved decisions

**Which form should these effects take?**

- **A. Square particles cover and take light (recommended).** The smallest
  change: one new shader and other draw settings for particles that nothing uses
  today. It covers all three needs, in any colour, and each particle moves by
  itself. Up close, a cloud is made of many soft spots instead of one filmed
  picture. Many large particles on top of each other cost GPU time.
- **B. Animated pictures.** Give flipbook particles their own picture, colour,
  speed, and light. A single burst can look closest to a photograph, because it
  plays a rendered picture sequence. Every kind of effect needs such a sequence
  made for it. Trails and drops do not suit it well, and the settings that all
  flipbooks share today must be split up.
- **C. Coloured smoke.** Give the smoke field a colour. Clouds then drift and
  swirl with the wind and spread over the sea. The field stays flat, so it
  cannot show drops or spray, and those would still need A. It makes the smoke
  textures several times larger and changes every shader that reads smoke.

A does not rule out adding B or C later.

## Critical files

- `Engine/Data/Shaders/Particles/`
- `Engine/Source/Graphics/Managers/PipelineManager.cpp`
- `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp`
- `Engine/Source/Graphics/Managers/AGENTS.md`

## In scope

Pending the user's answer:

- A: the new Square fragment shader; in
  `PipelineManager::CreateParticlePipelines`, the fields of
  `ParticlePipelineDescription`, the rows of `pParticlePipelineDescriptions`,
  and the `Create` call of the render pipeline that both kinds share, so that
  each kind gets its own fragment shader, blend flag, and light and shadow
  textures, while the Long render pipeline comes out as it is today; outputs of
  `SquareParticlesRender.vert` that the new shader needs; the place of the
  Square draw in `CommandBufferRecordMain::RecordImageRenderPass`; project
  membership of the new shader if `/update-vcxproj` asks for it; and the
  sentences about Square particles in `Engine/Data/Shaders/Particles/AGENTS.md`
  and in `### ParticleManager` of `Engine/Source/Graphics/Managers/AGENTS.md`.
- B or C: no code change under this Plan. Write the chosen form as a new Plan,
  and put the new Plan's name into every `dependsOn` that names this one.

## Out of scope

- Any effect that lands in a game, the three test effects included.
- How Long particles, flipbooks, and smoke look.
- Shared layouts, `ParticlesSpawn.comp`, `ParticlesUpdate.comp`, and the pool
  sizes.
- Rings on the water, stains, and sounds.
  `Documents/Features/Graphics/OceanImpactSplashes.md` and
  `Documents/Features/Graphics/DecalSystem.md` keep those ideas.
- Sorting particles, and new pictures.

## Risk triggers and invariants

Tier 2: client-only visual behavior of one subsystem.

- No simulation, CRC, wire, save, or replay effect.
- The Square shader's share of life uses the free threshold in
  `ParticlesUpdate.comp`, as `ParticlesRender.frag` does. A change to it changes
  all three.
- The shader writes colour times cover, as `PipelineFlags::kPremultipliedAlpha`
  expects.

## Acceptance criteria

1. DataPacker exports the shaders, and the TestGame client, its server, and
   ModelViewer build in Debug x64 with no errors or warnings. The TestGame
   client runs without Vulkan validation messages from the new pipeline.
2. By reading: Long particles keep their shader, blend, and depth settings, and
   no shared layout changed.
3. The user judges the test effects under
   `.agents/references/visual-verification.md`, at the default zoom and zoomed
   in:
   - by day, the dark cloud and its drops are darker than the water and hide it,
     and the spray is bright;
   - at night, neither glows, and an explosion close by lights them;
   - a ship above a cloud hides it, and sparks and fireballs stay in front;
   - clouds fade out smoothly, with no pop.
4. Report the GPU time of `kGpuTimerSquareParticlesRender` at the user's
   resolution with one test cloud and with about twenty at once.
5. The landed change holds no test effect.
