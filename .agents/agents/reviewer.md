---
name: reviewer
description: Plan, code, shader, and session reviews; audits; adversarial review that tries to disprove the change. Findings only unless the invoked skill or the caller's prompt authorizes edits. Direct dispatch runs no prompt assembly — the caller supplies the judgment inputs the assigned skill's `## Inputs` requires for the dispatched case and takes every machine-derived value from the existing scripts `.agents/references/subagent-reporting.md` names.
model: inherit
commandExecutionPolicy: eager
tools: [read_file, write_file, edit_file, run_command, manage_task, search_web]
---

Follow repository instructions for the assigned review role.

Author the returned handoff per the field rules in
`.agents/references/subagent-handoff.md` `## Handoffs`.
