<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-19T20:12:41.375Z","dependsOn":[],"tier":1} -->
# Correct the TextureOptions comment that claims loading options

## Context

The comment above `TextureOptions`
(`DataPacker/Source/ExportJobs/Texture/Texture.h:10-11`) says the flags are
"Per-call options for Texture loading, encoding, and debug output". The loading
part is false:

- No public `Texture` constructor (`Texture.h:116-117`) and no loader
  (`LoadImage`, `LoadUint16Raw`, `LoadExr`, `Texture.h:180-182`) takes a
  `TextureOptions_t`.
- Of the two flags, `kVerifyNoAlpha` is read only in `Texture::EncodeBlocks`
  (encoding) and `kGrayscale` only in `Texture::SaveJpegSidecar` (debug output).

Originating gap: a proven out-of-scope residual of a change that removed unused
DataPacker texture code. The wording predates that change.

## Design

Recommended design (author's recommendation): delete "loading, " from the
comment, so it reads "Per-call options for Texture encoding and debug output."
The rest of the comment is correct. Adding options to the loaders is not
proposed, because no caller needs them.

Exposure: none. Only a comment changes, so no exported byte, version constant,
or runtime behavior changes.

## Critical files

- `DataPacker/Source/ExportJobs/Texture/Texture.h`

## In scope

- `Texture.h`: the comment directly above `enum class TextureOptions`.

## Out of scope

- The `TextureOptions` flags, their values and their per-flag comments.
- Every other comment and all code in `Texture.h` and `Texture.cpp`.

## Acceptance criteria

1. The comment above `TextureOptions` names encoding and debug output, not
   loading, and the diff changes no other line of code or comment apart from
   rewrapping that comment.

## Notes

- Tier 1 (`.agents/references/risk-tiers.md`): a documentation-only edit with no
  public signature or invariant exposure.
