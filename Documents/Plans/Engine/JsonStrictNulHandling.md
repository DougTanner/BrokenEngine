<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T17:12:16.749Z","dependsOn":[],"tier":3} -->
# Enable JSON_STRICT_NUL_HANDLING Globally for nlohmann::json

## Context

Vendored `nlohmann/json` 3.12.0 (commit
`5683f5e024549ee95cabf0298602ff142186408f`,
`ThirdParty/json/single_include/nlohmann/json.hpp` lines 108-109, 13440-13447,
19471-19490, and 36068-36079, matching
`ThirdParty/json/include/nlohmann/detail/input/lexer.hpp:2284-2291`) defaults
to `#define JSON_STRICT_NUL_HANDLING 0`. Under that default,
`scan_after_whitespace()` executes `case '\0':` alongside
`case char_traits<char_type>::eof(): return token_type::end_of_input;`, so
`basic_json::parse(first, last, nullptr, false)` treats a raw NUL byte after a
valid JSON object as end of input and accepts arbitrary trailing garbage
without returning a discarded value or setting an error (externally verified
against vendored `ThirdParty/json`: verdict VERIFIED).

Because `Common/ExternalHeaders.h:318-323` omits `JSON_STRICT_NUL_HANDLING 1`
before `#include "json/single_include/nlohmann/json.hpp"`, existing byte-range
trust-boundary readers — including pre-existing `ReadTuningConstants`
(`DataPacker/Source/Main.cpp:999`) and `common::ReadModelMetadata`
(`Common/ModelMetadata.h:69`) — accept valid JSON followed by a raw NUL byte
and trailing garbage. To work around that default locally,
`ReadBeachColorTuning`
(`DataPacker/Source/ExportJobs/Island/BeachPass.cpp:100-104`) currently runs a
manual `std::ranges::contains(bytes, std::byte {0})` pre-scan.

Originating gap: user-accepted design suggestion from an over-engineering
review combined with the proven pre-existing out-of-scope defect at
`DataPacker/Source/Main.cpp:999`.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

1. In `Common/ExternalHeaders.h:318-323`, define
   `#define JSON_STRICT_NUL_HANDLING 1` immediately beside
   `#define JSON_ASSERT(x) ASSERT(static_cast<bool>(x))` before
   `#include "json/single_include/nlohmann/json.hpp"`.
2. Mirror `#define JSON_STRICT_NUL_HANDLING 1` token-for-token beside
   `#define JSON_ASSERT(x) ASSERT(static_cast<bool>(x))` in
   `ThirdParty/Prebuilts/Source/DataPacker/tinygltf.cpp:12-14` to preserve the
   one-definition rule (`Common/ExternalHeaders.h:319` and
   `ThirdParty/AGENTS.md` `## Adaptation and Consumption`).
3. Remove the redundant local NUL-byte pre-scan and its comment from
   `ReadBeachColorTuning`
   (`DataPacker/Source/ExportJobs/Island/BeachPass.cpp:100-104`), so
   `nlohmann::json::parse` rejects raw NUL bytes uniformly across
   `ReadBeachColorTuning`, `ReadTuningConstants`
   (`DataPacker/Source/Main.cpp:999`), `common::ReadModelMetadata`
   (`Common/ModelMetadata.h:69`), and every other PCH-backed JSON reader.
4. Rebuild `ThirdParty` (`Debug|x64` and `Release|x64` per
   `ThirdParty/Prebuilts/Platforms/VisualStudio2026/AGENTS.md`) before building
   `DataPacker`, `ModelViewer`, and `BrokenEngineSandbox` client and server.

Exposure: spans `Common/ExternalHeaders.h` (consumed by `BT_ENGINE` client and
server, `BT_DATA_PACKER`, and `Projects/ModelViewer`),
`ThirdParty/Prebuilts/Source/DataPacker/tinygltf.cpp` (requiring a ThirdParty
static-library rebuild), and
`DataPacker/Source/ExportJobs/Island/BeachPass.cpp`. Valid JSON documents
without raw NUL bytes parse identically; no wire format, `.pack` layout, CRC,
determinism, or save/replay format changes. `Tools/ToolCommon/ToolCliCommon.h`
builds separate PCH-less AgentTools executables with no ODR link to
`Common/ExternalHeaders.h`.

## Critical files

- `Common/ExternalHeaders.h` — `nlohmann::json` macro and include block
  (lines 318-323)
- `ThirdParty/Prebuilts/Source/DataPacker/tinygltf.cpp` — ODR-mirrored
  `nlohmann::json` defines (lines 10-15)
- `DataPacker/Source/ExportJobs/Island/BeachPass.cpp` — `ReadBeachColorTuning`
  local NUL-byte check (lines 100-104)
- `DataPacker/Source/Main.cpp` — `ReadTuningConstants` (line 999, verification
  target)
- `Common/ModelMetadata.h` — `ReadModelMetadata` (line 69, verification target)

## In scope

- Adding `#define JSON_STRICT_NUL_HANDLING 1` beside `JSON_ASSERT` in
  `Common/ExternalHeaders.h:318-323` and
  `ThirdParty/Prebuilts/Source/DataPacker/tinygltf.cpp:10-14`.
- Removing the redundant local NUL-byte check at
  `DataPacker/Source/ExportJobs/Island/BeachPass.cpp:100-104`.
- Updating adjacent ODR comments in `Common/ExternalHeaders.h` or
  `ThirdParty/AGENTS.md` if needed for accuracy.

## Out of scope

- Modifying upstream vendored `ThirdParty/json/**` files (`ThirdParty/AGENTS.md`
  requires upstream libraries to stay pristine).
- Changing `Tools/ToolCommon/ToolCliCommon.h` (`WorktreeCli` and `AgentHarness`
  are separate executables with no ODR coupling to `Common/ExternalHeaders.h`).
- Changing JSON schemas or validation rules beyond rejecting raw NUL bytes via
  `JSON_STRICT_NUL_HANDLING 1`.

## Acceptance criteria

1. Static read: `Common/ExternalHeaders.h` and
   `ThirdParty/Prebuilts/Source/DataPacker/tinygltf.cpp` carry identical
   `#define JSON_STRICT_NUL_HANDLING 1` and
   `#define JSON_ASSERT(x) ASSERT(static_cast<bool>(x))` definitions before
   `#include "json/single_include/nlohmann/json.hpp"`, and
   `DataPacker/Source/ExportJobs/Island/BeachPass.cpp` no longer contains the
   manual `std::ranges::contains(bytes, std::byte {0})` check.
2. Negative parse verification: after rebuilding `ThirdParty` and
   `DataPacker|Release|x64`, temporarily append a raw NUL byte plus trailing
   garbage to `Projects/BrokenEngineSandbox/Data/TuningConstants.json` and run
   a Local generation build — DataPacker fails closed naming
   `TuningConstants.json` as not valid JSON; restore `TuningConstants.json`.
   Repeat with `Engine/Data/Islands/BeachColorTuning.json` — DataPacker fails
   closed naming `BeachColorTuning.json` as not valid JSON without mutating any
   `BakedIsland.json`; restore `BeachColorTuning.json`.
3. Build verification: `/compile` builds `ThirdParty` (Debug and Release),
   `DataPacker`, `ModelViewer`, and `BrokenEngineSandbox` client and server
   cleanly, and a clean Local generation build passes.

## Notes

- Tier 3 (`.agents/references/risk-tiers.md`): spans independently owned
  subsystems (`Common/`, `ThirdParty/Prebuilts/`, `DataPacker/`, and `Engine/`
  via `Common/ExternalHeaders.h`) and updates a `ThirdParty/Prebuilts` wrapper
  requiring a ThirdParty static-library rebuild.
