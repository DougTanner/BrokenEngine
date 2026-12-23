<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T04:08:30.892Z","dependsOn":["Documents/Plans/Engine/AdvanceParticlesByRealRenderTime.md"],"tier":2} -->
# Order particle allocation reads in the update shader

## Context

The Long and Square particle pools keep one allocation bit per particle, 32 to a
word, in `ParticlesLayout::puiAllocated`
(`Engine/Data/Shaders/ShaderLayoutsBase.h:430`). One dispatch of
`Engine/Data/Shaders/Particles/ParticlesUpdate.comp` runs one invocation per
particle, so up to 32 invocations share a word. Read at commit `5167d482d`:

- Every invocation first reads its word with a plain load (`:31`).
- An invocation whose particle dies clears its own bit in the same word with
  `atomicAnd` (`:112`).

Nothing orders the two inside the dispatch. The barrier that
`CommandBufferRecordGlobal::RecordParticleUpdatePasses` records sits between the
spawn and update dispatches, so it cannot.

Vulkan defines this as a data race. The Vulkan 1.2 specification, Appendix B
"Memory Model", "Data Race", covers two operations on overlapping memory where
at least one writes and the two "are not mutually-ordered atomic operations".
The load is not atomic, and testing a different bit does not help, because both
operations access the same 32-bit word.

A review of the shader found the race. No visible effect has been reported, and
none has been reproduced. The unmet requirement is that the shader has no data
race on the allocation words.

The other accesses need no change. Update touches `iMinFreeIndex` only through
`atomicMin` (`:119`) and only reads `iLastCount` (`:25`). The spawn pass is a
single invocation, and the render shaders read the words after a barrier.

## Design

These are the author's recommendations.

1. In `ParticlesUpdate.comp`, read the allocation word with
   `atomicOr(particles.puiAllocated[i / 32], 0u)` instead of the plain load, and
   test the returned value against the same bit. This returns the word without
   changing it, and makes both conflicting operations atomic. `atomicOr` is
   already used on storage buffers in this shader tree
   (`Engine/Data/Shaders/Smoke/SmokeSpreadTwo.comp:123`) and needs no extension.
2. Give the read a short comment saying that neighbours clear bits in this word
   during the same dispatch.
3. Before editing, confirm through `/verify-external-claims` that a GLSL
   `atomicOr` and `atomicAnd` on the same storage-buffer `uint`, from different
   invocations of one dispatch, are mutually ordered atomic operations under
   Vulkan 1.2. If they are not, return for re-planning.

The cost is one atomic operation instead of one load per slot in the live range.
Rejected alternative: one word per particle, which changes the shared data
layout and uses 32 times the memory for the flags.

## Critical files

- `Engine/Data/Shaders/Particles/ParticlesUpdate.comp`

## In scope

- `ParticlesUpdate.comp` `main`: the allocation test that skips free slots, and
  its comment.

## Out of scope

- The `atomicAnd` clear, the `atomicMin` on `iMinFreeIndex`, and every other
  line of `ParticlesUpdate.comp`.
- `ParticlesSpawn.comp` and the particle render shaders.
- `ParticlesLayout` and every other shared layout.
- Particle timing, and barriers between passes.

## Acceptance criteria

1. By code reading, every access to `puiAllocated` in `ParticlesUpdate.comp` is
   an atomic operation, and a slot is skipped exactly when its bit is clear. The
   unedited shader fails: its first access is a plain load.
2. The diff changes only the region `## In scope` names.
3. The BrokenEngineSandbox client and ModelViewer build, and the shader exports
   without a failure.
4. The user confirms through `.agents/references/visual-verification.md` that
   explosion particles appear, move, fade, and disappear as before.

The supplied evidence records no live setup that shows the race, so criterion 1
rests on code reading.

## Notes

- Tier 2. Trigger: scoped runtime behavior in one subsystem, client rendering.
  It changes how GPU invocations of one shader synchronize; no CPU threading,
  data layout, CRC, wire, save, or replay surface changes.
- This Plan depends on `AdvanceParticlesByRealRenderTime.md`, which removes the
  `ENABLE_32_BIT_BOOL` conditional around this same test and requires every
  `puiAllocated` operation to stay unchanged in its own diff. Landing the two in
  the other order would break that Plan's criterion. The `Context` line numbers
  will have moved by then; find the code by symbol.
