<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T23:21:33.554Z","dependsOn":[],"tier":2} -->
# Let explosion trails fade out before they are removed

## Context

An explosion trail should be removed when it has faded out. Today the first
trail of every explosion is removed a third of the way along its path, while it
still has two thirds of its starting intensity.

Two pieces of code disagree about how long a trail lasts:

- `ExplosionsInterpolate::Update`
  (`Engine/Source/Frame/Collections/Explosions/ExplosionsUpdate.cpp:38-55`)
  moves and fades the trail over `pTrailTimes` times a duration multiplier:
  `gExplosionPrimaryTrailDuration` for trail 0,
  `gExplosionSecondaryTrailDuration` for the others.
- `ExplosionsPostRender::Destroy` (`Explosions.cpp:94-115`) releases the trail,
  and computes the row's `endTime`, from `pTrailTimes` without the multiplier.

`Spawn` (`ExplosionsSpawn.cpp:103-112`) already scales the travel distance by
the multiplier but stores the unscaled time.

For a multiplier k and a stored time T:

- k above 1: the trail is released at T, 1/k along its path, at 1 - 1/k of its
  starting intensity.
- k below 1: the trail fades out at k * T, then stays at zero intensity until T.

The defaults are in `Projects/BrokenEngineSandbox/Source/Ui/SmokeWrappers.h`.
The primary default is 3.0 (line 22), so the defect shows at shipped settings.
The secondary default is 1.0 (line 26), so side trails are wrong only after
their slider moves.

The comment at `Explosions.cpp:91-93` says using the multiplier in cleanup would
destroy the row before its trails end. That is false now: the same loop computes
both the trail ends and the row's `endTime`, so they cannot disagree. An earlier
version of the comment, in `Explosions.cpp` at commit `e571f6f11`, gave row
destruction shared with the server as the reason. Commit `8a0143c72` made the
collection client-only, and `fe1fb69bf` put both computations in one loop. The
3.0 default is as old as the recorded history, so nothing shows whether trails
three times longer were ever intended.

This comes from a comment review of `Explosions.cpp`. The evidence is a reading
of the code and history plus arithmetic; nothing was built or run. The executing
session re-verifies the code path before editing.

## Design

Recommended: scale the trail time once, at spawn.

1. In `Spawn`, store `durationTrailTime * fDurationMultiplier` in `pTrailTimes`,
   moving the store below the line that computes `fDurationMultiplier`.
2. In `ExplosionsInterpolate::Update`, delete the multiplier and use
   `pTrailTimes` directly. Remove the `Ui/WrapperBase.h` and
   `Ui/SmokeWrappers.h` includes, which nothing else in that file uses.
3. In `Destroy`, leave the code as it is, since `pTrailTimes` is now the real
   duration, and delete the false sentence of the comment, keeping the first
   sentence, which says cleanup runs every frame.
4. Correct the `Spawn` comment above the `fTrailLength` scaling, which says
   `Update` applies the multiplier, and the trail-duration bullet of
   `Explosions/AGENTS.md` `## Invariants`, which says cleanup intentionally uses
   the unscaled time.
5. Set the primary default as the user decides below.

The alternative is to apply the multiplier in `Destroy` as well. Scaling at
spawn is recommended because one stored duration cannot disagree with itself,
and it removes code. It also fixes distance and time together: today a slider
moved while a trail is alive changes its time but not its distance. The one
behavior difference is that a slider move affects only explosions spawned
afterwards.

## Unresolved decisions

**How long should primary trails be once they fade out properly?** Ask the user
before implementing. Any fix changes the look, because the trail now fades to
nothing instead of stopping while still bright. Steps 1-4 are the same either
way; only the default of `gExplosionPrimaryTrailDuration` differs.

The figures below compare with today's look. "Smoke" is the trail's intensity
added up over its life.

| Option | Primary default | Lasts | Reaches | Smoke |
|---|---|---|---|---|
| (a) Keep the default | 3.0 | 3x | about 3x | 1.8x |
| (b) Lower it, same length | 1.0 | 1x | about 1x | 0.6x |
| (b) Lower it, same smoke | about 1.7 | 1.7x | about 1.7x | about 1x |

- (a) gives the slider's 3.0 its literal meaning, but makes every explosion's
  main trail much longer than the one shipped today.
- (b) stays near today's look. No value matches it exactly: 1.0 keeps the length
  with thinner smoke, and 1.7 keeps the amount of smoke with a longer trail.

Recommendation: (b), starting at 1.7, because it keeps the amount of smoke
players see now. The user can then tune it with the slider, and the value they
settle on becomes the default.

Final visual sign-off is also the user's, through
`.agents/references/visual-verification.md`:

- Procedure: run the BrokenEngineSandbox client and server, destroy ships and
  let missiles explode, and watch the main trail along each explosion's
  direction. Tune with "Explosion Primary Trail Duration", in the
  "Explosions - Primary Trail" section of the Tweaks smoke deposits tab.
- Expected: each trail fades out smoothly to its end and none stops while still
  bright. With "Explosion Secondary Trail Duration" moved off 1.0, side trails
  do the same.
- Completion needs the user's observed result.

## Critical files

- `Engine/Source/Frame/Collections/Explosions/ExplosionsSpawn.cpp`
- `Engine/Source/Frame/Collections/Explosions/ExplosionsUpdate.cpp`
- `Engine/Source/Frame/Collections/Explosions/Explosions.cpp`
- `Engine/Source/Frame/Collections/Explosions/AGENTS.md`
- `Projects/BrokenEngineSandbox/Source/Ui/SmokeWrappers.h`

## In scope

- The `pTrailTimes` store and the `fTrailLength` comment in
  `ExplosionsPostRender::Spawn`.
- The trail time computation in `ExplosionsInterpolate::Update`, and that file's
  two wrapper includes.
- The comment above the trail cleanup loop in `ExplosionsPostRender::Destroy`.
- The trail-duration bullet in `Explosions/AGENTS.md` `## Invariants`.
- The default value of `gExplosionPrimaryTrailDuration`, only as the user
  decides.

## Out of scope

- The slider ranges, the secondary duration default, and the trail length and
  intensity defaults.
- `fTrailStart` and `fTrailGravity`, which do not scale with the multiplier. As
  a result head speed is only roughly constant as the multiplier changes.
- `ExplosionType` trail times and lengths, trail counts, and the callers of
  `Spawn`.
- `SmokeTrails` and how it renders.

## Acceptance criteria

- `Update` and `Destroy` use the same trail duration, and `Update` reads no
  duration multiplier.
- A trail is released only at the time its intensity reaches zero, for
  multipliers above, at, and below 1.0.
- No comment or `AGENTS.md` text in the collection says cleanup uses an unscaled
  trail time.
- The primary default is the value the user chose.
- The BrokenEngineSandbox client builds.
- The user signs off on the look.

## Notes

- Tier 2, trigger: one subsystem's runtime behavior.
- Explosions compile only under `BT_CLIENT` and are client-only visual state, so
  there is no CRC, wire, grid save, or replay exposure and no version bump. The
  order and number of random draws do not change.
- No column is added, removed, or retyped.
- With a multiplier above 1.0, trails and their explosion rows live longer, so
  more are alive at once. `SmokeTrailsInterpolate::BeginRender` already grows
  its buffer to fit.
