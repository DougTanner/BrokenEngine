<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T20:24:33.358Z","dependsOn":[],"tier":2} -->
# Require the binding number when registering a texture binding

## Context

`TextureDescriptors::TextureBindingInfo::iBinding` defaults to -1
(`Engine/Source/Graphics/Managers/TextureDescriptors.h:55`), so a caller of
`TextureDescriptors::RegisterTextureBinding` can leave the binding number out
and still compile. The mistake only shows at run time, through the ASSERT at
`Engine/Source/Graphics/Managers/TextureDescriptors.cpp:525`.

For that ASSERT to report the missing number instead of reading before the
shader's binding array, `Pipeline::ResolveBindingSetIndex` starts with a check
that returns -1 for a negative binding
(`Engine/Source/Graphics/Objects/Pipeline.cpp:54-58`). Its comment names this
default as the reason for the check.

No current caller leaves the number out, and no other route passes a negative
one:

- All six `RegisterTextureBinding` calls set `.iBinding`:
  `Engine/Source/Graphics/Objects/PipelineDescriptorWriter.cpp:126`, `:131`,
  `:150`, and `:155`, and `TextureDescriptors.cpp:427` and `:437`.
- The number those calls pass starts at `PipelineDescriptorWriter.cpp:257`,
  which picks an explicit binding only when it is at least 0 and otherwise uses
  the count of descriptors written so far.
- The other resolver callers pass an unsigned Vulkan binding number
  (`Engine/Source/Graphics/Objects/PipelineCreator.cpp:130-131` and
  `PipelineDescriptorWriter.cpp:168-169`).
- Every `UpdateStorageBuffer` and `UpdateImageDescriptorInSet` call passes a
  literal, a shader binding constant, or the number stored by an earlier
  registration.

This is not a live bug. The gain is that the compiler rejects a missing binding
number, and the run-time check that exists only for the default goes away.

## Design

Recommended, because it is the smallest change that makes the number mandatory:

1. Remove `iBinding` from `TextureBindingInfo` and make it a separate parameter
   without a default:
   `RegisterTextureBinding(int64_t iBinding, const TextureBindingInfo& rInfo)`.
2. In `RegisterTextureBinding`, use the parameter in the ASSERT and in the
   stored `TextureBinding`. The ASSERT stays: it still catches a binding no
   shader declares.
3. Pass the same value as the new argument at the six calls listed above.
4. Delete the negative-binding check and its comment from
   `Pipeline::ResolveBindingSetIndex`. Before deleting it, search again for
   callers of the resolver, `BindingExistsInShaderLayout`,
   `UpdateStorageBuffer`, and `UpdateImageDescriptorInSet`, and confirm none
   can pass a negative binding.

## Critical files

- `Engine/Source/Graphics/Managers/TextureDescriptors.h`
- `Engine/Source/Graphics/Managers/TextureDescriptors.cpp`
- `Engine/Source/Graphics/Objects/PipelineDescriptorWriter.cpp`
- `Engine/Source/Graphics/Objects/Pipeline.cpp`

## In scope

- `TextureDescriptors.h`: `TextureBindingInfo::iBinding` and the
  `RegisterTextureBinding` declaration.
- `TextureDescriptors.cpp`: `RegisterTextureBinding`, and its calls in
  `RegisterBindlessArrayConsumer` and `RegisterIslandSlotBindings`.
- `PipelineDescriptorWriter.cpp`: the four calls in
  `RegisterCombinedSamplerBindings`.
- `Pipeline.cpp`: the negative-binding check and its comment in
  `ResolveBindingSetIndex`.

## Out of scope

- The other `TextureBindingInfo` members and their defaults.
- The -1 defaults in the private `TextureBinding` and `BindlessArrayConsumer`
  structs, which are filled from a number already checked at registration.
- `DescriptorInfo::iExplicitBinding`, whose negative value means "not explicit".
- The rest of `ResolveBindingSetIndex`, including its -1 result for a binding no
  shader declares, and every existing ASSERT.

## Acceptance criteria

- `TextureBindingInfo` has no binding member, and `RegisterTextureBinding`
  takes the binding number as a parameter with no default.
- Each of the six calls passes the same binding value as before.
- `ResolveBindingSetIndex` has no negative-binding check, and a search shows no
  caller that can pass a negative binding.
- BrokenEngineSandbox Client and ModelViewer build in Debug x64.

## Notes

- Tier 2. Trigger: the signature of a public `TextureDescriptors` member
  function changes, which Tier 1 excludes. The work stays inside the graphics
  subsystem and reaches no Tier 3 surface.
- `TextureDescriptors` is client-only code (`BT_CLIENT`). Descriptor contents do
  not change for any current call, and simulation, CRC, saved data, network
  data, shaders, and threading are untouched.
