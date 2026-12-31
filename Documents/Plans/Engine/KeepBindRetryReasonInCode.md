<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T20:39:35.478Z","dependsOn":[],"tier":1} -->
# Keep the reason for the agent bind retry only in the code

## Context

When a game program starts its agent command listener, Windows can briefly
refuse the port, so the listener tries again a few times. The reason is written
twice, once in the code and once in the agent subsystem's `AGENTS.md`. A later
change to one copy can leave the other one wrong.

Confirmed in the current tree:

- `Engine/Source/Agent/AgentCommandServer.cpp:31-33`, the comment above the bind
  loop in the `AgentCommandServer` constructor, says that Windows can refuse an
  exclusive bind until the last connection of a closed listener ends, so
  `WSAEADDRINUSE` is retried.
- `Engine/Source/Agent/AGENTS.md:88-89`, in the `## Architecture` bullet that
  starts "Hosts initialize Winsock before constructing `AgentCommandServer`",
  repeats that reason in parentheses.

Root `AGENTS.md` `## Directives` asks that each fact live once: `AGENTS.md`
carries constraints and invariants, and code comments carry the local reason.

Originating gap: a `Medium` duplication finding of a progressive-disclosure
review, accepted as separate from the change that gave the listener its port
exclusively. The text is correct today, and no behavior depends on this edit.

## Design

The author recommends deleting the parenthesis from the `AGENTS.md` sentence and
adding nothing in its place. The sentence already names the constructor and
`WSAEADDRINUSE`, which lead a reader to the comment. The rest of the sentence is
the contract and stays.

## Critical files

- `Engine/Source/Agent/AGENTS.md`

## In scope

- `Engine/Source/Agent/AGENTS.md` `## Architecture`, the bullet on listener
  construction: the parenthesis after "retries a `WSAEADDRINUSE` bind", and the
  rewrap of that paragraph.

## Out of scope

- The rest of that bullet and every other bullet.
- `AgentCommandServer.cpp` and `AgentCommandServer.h`, comments included.
- The socket option, the retry count and interval, and which error is retried.

## Risk triggers and invariants

Tier 1: a documentation edit with no change to behavior or to a stated contract
(`.agents/references/risk-tiers.md`). Nothing needs a build or a game launch.

- The bullet still states that the port is claimed with `SO_EXCLUSIVEADDRUSE`,
  that Windows refuses a second listener, and that a `WSAEADDRINUSE` bind is
  retried a bounded number of times before `std::runtime_error`.
- The constructor comment still gives the reason for the retry.

## Acceptance criteria

The diff settles it: only that parenthesis is gone, and the paragraph is
rewrapped.

## Notes

- Line numbers are from the time of writing. The named bullet or function
  decides.
