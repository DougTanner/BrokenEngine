<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T19:07:31.002Z","dependsOn":[],"tier":1} -->
# State the Keybinds.bin version rule beside the key action lists

## Context

`Keybinds.bin` stores one `ActionBindings` entry per action by position:
`KeybindsFile::pBindings` in `Engine/Source/Input/Input.cpp:21-30` holds the
engine `KeyAction` values followed by the game's `GameKeyAction` values. The
file is accepted when its version and its size match
(`ReadAndValidateVersionHeader` in `Engine/Source/File/FileManager.h`).

Adding or removing an action changes the size, so an old file is rejected.
Reordering actions, or replacing one with another, keeps the size. Unless
`KeybindsFile::kiVersion` is bumped, an old file then loads and gives a player's
saved keys to the wrong actions. The size `static_assert` below the struct
cannot catch this either.

Neither the comment on `KeyAction` (`Engine/Source/Input/Keybinds.h`),
`GameKeyAction` (`Projects/TestGame/Source/Input/GameKeybinds.h`), nor
`Engine/Source/Input/AGENTS.md` `## Bindings and Mode` says so. No reorder has
shipped; this is a missing instruction, found by reading the code.

## Design

Add one short comment line above each of the two enums: the saved file stores
these by position, so reordering or replacing a value needs a
`KeybindsFile::kiVersion` bump. The enums are the recommended place because
that is where the mistaken edit would be made, and a session editing a game's
enum does not have to read the engine's Input document.

A compile-time check is not recommended: it would need a second copy of the
action order to compare against.

## Critical files

- `Engine/Source/Input/Keybinds.h`
- `Projects/TestGame/Source/Input/GameKeybinds.h`

## In scope

- The comment above `enum class KeyAction`.
- A comment above `enum class GameKeyAction` in TestGame.

## Out of scope

- The value of `KeybindsFile::kiVersion`, which this change must not bump.
- The file layout, storing actions by name, and the load checks.
- `Engine/Source/Input/AGENTS.md`.

## Risk triggers and invariants

Tier 1: comments only. The compiled program and existing `Keybinds.bin` files
are unaffected.

## Acceptance criteria

The diff adds only the two comments, and both name `KeybindsFile::kiVersion`.
