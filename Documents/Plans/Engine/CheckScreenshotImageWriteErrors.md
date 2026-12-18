<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T22:06:46.620Z","dependsOn":[],"tier":2} -->
# Check Screenshot and Render-Target Image Write Errors

## Context

`Engine/Source/Graphics/Screenshot.cpp` writes captured PNG and JPEG images
through `stbi_write_png` and `stbi_write_jpg`:

- `SaveScreenshot` PNG (`Engine/Source/Graphics/Screenshot.cpp:173`)
- `SaveScreenshot` JPEG (`Engine/Source/Graphics/Screenshot.cpp:181`)
- `EncodeAndWriteDump` color PNG (`Engine/Source/Graphics/Screenshot.cpp:450`)
- `EncodeAndWriteDump` grayscale PNG
  (`Engine/Source/Graphics/Screenshot.cpp:480`)

In the vendored `ThirdParty/stb/stb_image_write.h`, neither stdio entry point
checks write or close errors:

- `stbi_write_png` (`ThirdParty/stb/stb_image_write.h:1215-1228`) calls
  `fwrite(png, 1, len, f);` (line 1224) and `fclose(f);` (line 1225), discards
  both return values, and unconditionally returns `1` (line 1227) whenever
  `stbiw__fopen` succeeded.
- `stbi_write_jpg` (`ThirdParty/stb/stb_image_write.h:1616-1625`) writes
  through `stbi__stdio_write` (`ThirdParty/stb/stb_image_write.h:284-287`,
  unchecked `fwrite`) and closes through `stbi__end_write_file`
  (`ThirdParty/stb/stb_image_write.h:339-342`, unchecked `fclose`), returning
  the encoder's `1` regardless of I/O failure.

When a destination volume fills up or a disk write/flush fails after file
creation, `SaveScreenshot` and `EncodeAndWriteDump` treat the non-zero `stb`
return value as success, publish a success capture result JSON (`"path"`), and
leave a truncated or corrupt image on disk. Downstream callers (such as
automated capture scripts that hash the output file upon success) then accept
and hash a partial PNG.

By contrast, `EncodeAndWriteDump`'s raw `.bin` write in the same file
(`Engine/Source/Graphics/Screenshot.cpp:420-428`) already writes through
`std::ofstream`, calls `close()`, and checks `if (!binStream)` to catch open,
short-write, and close failures. Upstream `ThirdParty/` source must stay
pristine (`ThirdParty/AGENTS.md`), so the checked I/O wrapper belongs in
`Engine/Source/Graphics/Screenshot.cpp` using `stbi_write_png_to_func`
(`ThirdParty/stb/stb_image_write.h:1231-1239`) and `stbi_write_jpg_to_func`
(`ThirdParty/stb/stb_image_write.h:1607-1612`).

Originating gap: proven pre-existing out-of-scope residual surfaced during
Round 1 adversarial review (`ADV002`), where
`Engine/Source/Graphics/Screenshot.cpp` was untouched.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

1. Add a small file-local checked-write helper (or stream context + callback)
   in `Engine/Source/Graphics/Screenshot.cpp` that opens
   `std::ofstream stream(path, std::ios::binary)`, checks open status before
   encoding, passes a `stbi_write_func` callback that writes encoded bytes into
   `stream` while `stream` remains good, calls `stream.close()`, and returns
   success only when the `stb` callback encoder returned non-zero and
   `static_cast<bool>(stream)` is true (covering failed open, short write, and
   failed flush/close, matching `Screenshot.cpp:420-428`).
2. Route all four image-write sites in `Engine/Source/Graphics/Screenshot.cpp`
   through that checked helper:
   - `SaveScreenshot` PNG (`Screenshot.cpp:173`) via `stbi_write_png_to_func`
   - `SaveScreenshot` JPEG (`Screenshot.cpp:181`) via `stbi_write_jpg_to_func`
   - `EncodeAndWriteDump` color PNG (`Screenshot.cpp:450`) via
     `stbi_write_png_to_func`
   - `EncodeAndWriteDump` grayscale PNG (`Screenshot.cpp:480`) via
     `stbi_write_png_to_func`
3. On open, encode, write, or close failure, remove any partially written output
   file on a best-effort basis (`std::error_code ec;
   std::filesystem::remove(path, ec);`) before calling
   `ReportCaptureFailure(..., rRequest.iCaptureToken)` so a failed write neither
   reports success nor leaves a truncated image at the destination path.
   Rationale: fixes the root cause across every runtime capture encoder in
   `Screenshot.cpp` without modifying `ThirdParty/`, reuses the checked
   `std::ofstream` idiom already used at `Screenshot.cpp:420-428`, and avoids
   `stbiw__fopen`'s 1024-wchar path cap.

Exposure:

- **Affinity**: client-only (`#if defined(BT_CLIENT)` in `Screenshot.cpp`).
- **Determinism / CRC**: none; client-only capture outside simulation and CRC.
- **Serialization / `.pack` / `kiVersion` / wire / replay**: none; the capture
  result JSON contract (`{"path", "width", "height"}` on success,
  `{"error": ...}` on failure) is unchanged.
- **Threading / allocation**: runs inside the existing `kThreadScreenshot`
  `std::async` lambdas, which already hold `ScopedSuppressAllocationTracking`
  (`Screenshot.cpp:120,592`) and already use `std::ofstream`
  (`Screenshot.cpp:420`).
- **Shader / trust boundary**: none.
- **Build**: client targets compiling `Engine/Source/Graphics/Screenshot.cpp`
  (Sandbox client and `ModelViewer`).
- **Verification**: disk-full write failure is not triggered by ordinary
  harness runs, so verify failure propagation by code reading per Change
  Workflow Step 5, plus clean builds and an ordinary screenshot capture check
  confirming valid PNG output still succeeds.

## Critical files

- `Engine/Source/Graphics/Screenshot.cpp` — `SaveScreenshot` (lines 171-186)
  and `EncodeAndWriteDump` (lines 420-488)
- `ThirdParty/stb/stb_image_write.h` — `stbi_write_png_to_func` (lines
  1231-1239) and `stbi_write_jpg_to_func` (lines 1607-1612, read-only reference)

## In scope

- Replacing the four unchecked `stbi_write_png` / `stbi_write_jpg` calls in
  `Engine/Source/Graphics/Screenshot.cpp` (`SaveScreenshot` lines 173, 181;
  `EncodeAndWriteDump` lines 450, 480) with checked `std::ofstream` writes via
  `stbi_write_png_to_func` and `stbi_write_jpg_to_func` that propagate open,
  write, and close failures to `ReportCaptureFailure`.

## Out of scope

- Modifying `ThirdParty/stb/stb_image_write.h` or any other `ThirdParty/` file.
- Changing `DataPacker/Source/ExportJobs/Texture/Texture.cpp:711`
  (`DataPacker` thumbnail JPEG export, separate tool subsystem).
- Changing agent capture scripts or the capture result JSON schema.

## Acceptance criteria

1. Static read: `Engine/Source/Graphics/Screenshot.cpp` contains no direct
   calls to `stbi_write_png` or `stbi_write_jpg`; all four image-write paths
   use `stbi_write_png_to_func` / `stbi_write_jpg_to_func` with checked write
   and `close()` error detection that routes any open, write, flush, or close
   failure to `ReportCaptureFailure` instead of publishing `"path"`.
2. Build verification: client targets compiling `Screenshot.cpp`
   (`BrokenEngineSandbox` client and `ModelViewer`) build cleanly with zero
   warnings or errors.

## Notes

- Tier 2 (`.agents/references/risk-tiers.md`): changes runtime capture I/O
  error handling within one subsystem (`Engine/Source/Graphics`), with no
  determinism/CRC, wire, serialization, save/replay, threading-model, or
  trust-boundary changes.
