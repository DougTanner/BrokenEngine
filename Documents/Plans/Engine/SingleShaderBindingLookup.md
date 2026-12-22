<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:02:04.942Z","dependsOn":[],"tier":2} -->
# Use One Shader Binding Lookup for Existence and Set Index

## Context

Two functions in `Engine/Source/Graphics/Objects/` separately walk the same
shader reflection data, with the same rules: first shader, stop there for
compute, then second shader.

- `Pipeline::ResolveBindingSetIndex` (`Pipeline.cpp:52-69`) returns the
  descriptor set of a binding. It returns 0 both for a Set 0 binding and for a
  binding no shader declares.
- `PipelineDescriptorWriter::BindingExistsInShaderLayout`
  (`PipelineDescriptorWriter.cpp:198-211`) walks the shaders again to tell those
  two cases apart.

Because the resolver cannot report an absent binding, callers combine both:

- `ShouldRegisterBinding` (`PipelineDescriptorWriter.cpp:31-34`) calls the
  existence test, then `BindingIsInSet0` (`:10-16`), whose comment explains that
  the first call must guard the second.
- `Write` compacts each descriptor batch twice (`:318-321`):
  `FilterWritesByShaderLayout` (`:168-179`) drops absent bindings, then
  `RouteWritesBySet` (`:181-196`) keeps only Set 1. The second filter already
  drops absent bindings, since they resolve to 0.

The two lookups agree today, so no behavior is wrong. The problem is structural:
a change to the lookup rules must be made in both places. That leaves the DRY
rule in root `AGENTS.md` `## Directives` and the reuse bullet in
`.agents/references/cpp-conventions.md` unmet. A deep analysis that changed no
source found this at commit `930206eff`. No performance gain is claimed.

## Design

Recommended because it extends the existing resolver and adds no new helper:

1. `ResolveBindingSetIndex` returns -1 when no shader declares the binding, for
   compute and graphics alike. Move the range check from
   `BindingExistsInShaderLayout` to its start, also returning -1. Update its
   comment in `Pipeline.h`.
2. `BindingExistsInShaderLayout` keeps its signature and returns whether the
   resolver's result is at least 0.
3. `ShouldRegisterBinding` tests framebuffer 0 and a resolver result above 0.
   Delete `BindingIsInSet0`.
4. Delete `FilterWritesByShaderLayout` and its call. `RouteWritesBySet` is then
   the only filter; move the sparse-layout comment at the deleted call to it and
   have its dropped-writes comment cover absent bindings.

Expect about 29 fewer lines overall.

Keep these unchanged:

- The first shader that declares a binding decides its set.
- Registration accepts any declared nonzero set, while the write filter accepts
  exactly Set 1.
- Filtering stays after the descriptor loop, because an implicit binding number
  is the count of writes built so far, including writes later dropped.
- The four existence ASSERTs: `PipelineDescriptorWriter.cpp:332` and `:360`, and
  `Engine/Source/Graphics/Managers/TextureDescriptors.cpp:395` and `:525`.

`SplitBindingsBySet` (`PipelineCreator.cpp:125-139`), the only other caller of
the resolver, keeps only Set 1, so -1 does not affect it.

## Critical files

- `Engine/Source/Graphics/Objects/Pipeline.h`
- `Engine/Source/Graphics/Objects/Pipeline.cpp`
- `Engine/Source/Graphics/Objects/PipelineDescriptorWriter.cpp`

## In scope

- `Pipeline.h`: the comment on `ResolveBindingSetIndex`.
- `Pipeline.cpp`: `ResolveBindingSetIndex`.
- `PipelineDescriptorWriter.cpp`: `BindingIsInSet0`, `ShouldRegisterBinding`,
  `FilterWritesByShaderLayout`, `RouteWritesBySet`,
  `BindingExistsInShaderLayout`, and the two filter calls in `Write`.

## Out of scope

- `PipelineCreator.cpp`, including layout merging and its use of
  `Pipeline::kEmptyVkDescriptorSetLayoutBinding`.
- `TextureDescriptors.cpp` and other callers of `BindingExistsInShaderLayout`.
- Shader loading and its validation in `PipelineManager.cpp`.
- The rest of `PipelineDescriptorWriter::Write`, and descriptor recording.

## Acceptance criteria

- Only `ResolveBindingSetIndex` reads shader reflection to decide whether a
  binding exists or which set it is in; `Write` filters each batch once.
- The ModelViewer and the BrokenEngineSandbox client compile and link.
- A client run with the Vulkan validation layer active, without RenderDoc,
  enters the game with no descriptor validation error and no ASSERT. The finding
  came from code reading, so no earlier harness setup is recorded.

## Notes

- Tier 2: rendering is unchanged, but the return contract of a public `Pipeline`
  function changes, which Tier 1 excludes.
- Client-only code, with no determinism, CRC, serialization, `.pack`, wire,
  replay, threading, or shader exposure.
