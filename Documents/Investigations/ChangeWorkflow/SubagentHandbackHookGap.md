# SubagentStop handoff checks and SubagentHandback delivery

Claude Code's documentation describes a delivery mode in which
`.agents/scripts/Invoke-SubagentStopHook.ps1` would judge a subagent's closing
text instead of its report. The gap is documented, not reproduced, so this
record sits here. It earns a Plan once the reproduction below succeeds, by the
move [`Documents/Investigations/AGENTS.md`](../AGENTS.md) describes.

## Documented gap

- Claude Code's tools reference
  (https://code.claude.com/docs/en/tools-reference, `SubagentHandback` row):
  "Provided only in auto mode, to subagents that the Agent tool runs locally
  other than forks ... Requires Claude Code v2.1.271 or later".
- Claude Code's hooks reference
  (https://code.claude.com/docs/en/hooks#subagentstop): under SubagentHandback
  the subagent delivers its report through that tool before it stops, and
  SubagentStop's `last_assistant_message` holds only the closing text.
  SubagentHandback is a tool PreToolUse and PostToolUse hooks can match, not a
  hook event; the same reference owns how a PreToolUse deny on it is handled
  (https://code.claude.com/docs/en/hooks#pretooluse-ask-decisions-in-auto-mode).

`Invoke-SubagentStopHook.ps1` reads `stop_hook_active`, `agent_type`, and
`last_assistant_message`. Past its repeat-stop allowance, its form check
(non-exempt agent types) and its length check against
`$script:HandoffCharacterCap` (every agent type, `locator` included) would judge
the closing text, not the delivered report. A malformed or over-cap report
would then reach main, and closing text without the form from a non-exempt
subagent could send that subagent back after its report was already delivered.

## Status

Documented, not reproduced in this repository's sessions;
`.claude/settings.json` sets no permission mode.

Open questions:

- Whether a SubagentStop block after a handback re-delivers the report.
- Whether this repository's sessions run in auto mode.

## Reproduction that earns a Plan

In auto mode, dispatch a local, non-fork Agent subagent, capture the input of
its SubagentHandback call and the SubagentStop input that follows, and show an
over-cap or malformed report reaching main.

## Constraints a Plan keeps

- The text-mode SubagentStop checks stay (user decision).
- The checks keep the character cap and `locator` form exception of
  [`subagent-handoff.md`](../../../.agents/references/subagent-handoff.md)
  `## Handoffs`.
- A below-cap `locator` report is delivered with no send-back on its closing
  text.
- Report delivery and the stop verdict are separate outcomes.
