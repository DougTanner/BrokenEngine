<!-- broken-engine-plan/v3 {"createdUtc":"2027-01-01T15:07:47.643Z","dependsOn":[],"tier":1} -->
# State the Chat Key Comment as a Present Fact

## Context

In `ProcessMessages` (`Engine/Source/Main.cpp:634-635`), the comment above the
condition that fills `Input::mpSuppressedChatOpenKeys` reads: "While a text
field is edited, Input::BeginPoll's same WantTextInput test keeps every key but
Tab from opening chat, so withholding the key here would lose it."

Its last clause tells what would happen on a path the condition never takes:
the condition's `WantTextInput` test skips the withholding while a text field is
edited. `Documents/C++StyleGuide.txt` rule 64 says a comment never describes a
hypothetical code path. The comment's facts are right, and the code is right.

A comment review at commit `fd7ca6816` found this. The finding was accepted at
`Low`, for wording only, and deferred because it is separable and changes no
behavior. This is an agent's finding from a review, not a request from the user.

## Design

This is the author's recommendation: keep the first clause, which names the
relationship to `Input::BeginPoll` that the local code cannot show, and state
the consequence in the present tense:

```cpp
// While a text field is edited, Input::BeginPoll's same WantTextInput test keeps every key but Tab from opening chat,
// so withholding the key here loses it.
```

## Critical files

- `Engine/Source/Main.cpp`

## In scope

- The comment above the `mpSuppressedChatOpenKeys` condition in
  `ProcessMessages`.

## Out of scope

- The condition itself, the rest of `ProcessMessages`, and every other comment.
- `Input::BeginPoll` and its comment on `WantTextInput`.

## Risk triggers and invariants

- **Tier 1 trigger:** a comment's wording, with no change to behavior, a
  signature, or an invariant.

## Acceptance criteria

1. The comment describes no hypothetical path, and each statement in it is true
   of `ProcessMessages` and `Input::BeginPoll` as they then stand.
2. The diff changes only that comment.

## Notes

- The line numbers are those at filing; find the site by its symbol.
- No harness run is needed.
