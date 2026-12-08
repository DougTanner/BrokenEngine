# Client Compatibility

Read this reference when a skill adds or changes client-specific metadata,
prompt substitutions, interaction tools, delegation, or invocation policy. Keep
the main `SKILL.md` workflow portable and place client-only mechanics here or in
another focused reference.

## Shared Package

`.agents/skills/` holds user- or model-discovered skills consumed by Claude
Code, Codex, and Antigravity CLI; place internal non-user-triggered workflow
helpers in `.agents/references/` and `.agents/scripts/` instead. Claude Code and
Codex have independent policy surfaces; Antigravity CLI reads a subset of Claude
frontmatter (`## Antigravity CLI`). Write portable instructions, then configure
Claude Code and Codex explicitly; never infer invocation behavior from an
`external-` name.

Repository frontmatter follows [`frontmatter-schema.md`](frontmatter-schema.md).
The repository validator, not a client installation, owns its accepted fields
and relationships.

## Behavior Map

| Concern | Claude Code owner below | Codex owner below | Antigravity CLI owner below |
| --- | --- | --- | --- |
| Invocation and activation | Frontmatter controls in `## Claude Code` | Companion policy in `## Codex` | Frontmatter subset in `## Antigravity CLI` |
| Tool and prompt behavior | Claude-only controls and syntax in `## Claude Code` | Native host mechanisms in `## Codex` | Undocumented |

Repository schema acceptance, client loader acceptance, documented behavior, and
observed runtime behavior are separate evidence. A loader accepting a field does
not establish that the client enforces it.

## Claude Code

Claude Code reads the repository frontmatter controls. For a genuinely user-only
skill, set `disable-model-invocation: true`; this prevents automatic use and
native skill-to-skill invocation. Omit it when a documented workflow must invoke
the skill, and make the description state the exact automatic or chaining
contexts. Set `user-invocable: false` only for a model-only skill: by
documentation it prevents explicit `/skill-name` invocation; verified on
2026-11-21 in Claude Code 2.1.330, it omits the skill from `slash_commands`
while retaining the model `Skill` entry, and Claude Code ignores
`disable-slash-command: true` without error. `when_to_use` is appended to
`description` within their combined 1,536-character cap, `paths` gates
activation by matching files, and `shell` selects Bash or PowerShell for
commands. This package permits automatic validate-mode selection while author
mode remains explicitly requested.

Users invoke a listed Claude skill explicitly as `/skill-name`; `.claude/skills`
exposes the repository package.

The `external-architecture-review`, `external-refactor-clean`, and `next-plan`
skills are native-chain exceptions: they omit `disable-model-invocation: true`
and restrict triggers in `description` to explicit requests or a documented
parent workflow. Model the exception with client policy, not the `external-`
prefix.

Claude-only prompt features belong in a compatibility reference:

- `$ARGUMENTS` is the full invocation argument string; `$ARGUMENTS[N]` and `$N`
  select zero-based positional arguments; `$name` selects a named argument
  declared by the `arguments` field, which this repository schema does not
  accept. Claude appends supplied arguments only when no argument placeholder
  receives them. Escape a literal argument substitution with one backslash, for
  example `\$ARGUMENTS`.
- `${CLAUDE_SESSION_ID}`, `${CLAUDE_SKILL_DIR}`, `${CLAUDE_PROJECT_DIR}`, and
  `${CLAUDE_EFFORT}` expose session, package-directory, project-directory, and
  effort values.
- Inline shell injection uses a backtick-delimited command prefixed by `!`; its
  output replaces the placeholder before the prompt loads. The multiline form
  uses a fenced block whose info string is `!`. Describe that form in prose
  inside skills because a literal multiline opener can be executed by the
  loader. Managed policy can disable this feature.
- `AskUserQuestion` is Claude's structured choice prompt, and `Agent` is its
  delegation tool. State the human interaction or delegation outcome in shared
  instructions; name these tools only in Claude-specific guidance.
- The word `ultrathink` enables Claude Code extended thinking. Do not include it
  in portable instructions unless that client behavior is intentional.

Use `allowed-tools` only for tools the workflow actually needs; it preapproves
those tools for the invoking turn. This repository bans `disallowed-tools`,
which removes tools for that turn; follow the schema's body-instruction
alternative.

## Codex

Users invoke a Codex skill explicitly as `$skill-name`. By documentation, Codex
reads optional `agents/openai.yaml` metadata independently of Claude frontmatter
(whose Codex runtime effect is unverified), where
`policy.allow_implicit_invocation: false` disables implicit invocation while
leaving explicit `$skill-name` invocable. Verified on 2026-11-21 in
`codex-cli 0.170.0`, project `.codex/config.toml` parses `[[skills.config]]`
without applying it to skill enablement even for an exact absolute `path`,
whereas user `$CODEX_HOME/config.toml` and CLI `-c skills.config=...` disable a
skill. The minimal companion file is:

```yaml
policy:
  allow_implicit_invocation: false
```

Codex does not interpret Claude substitutions, shell injection,
`AskUserQuestion`, `Agent`, or the Claude extended-thinking keyword as portable
skill behavior. Express the intended outcome in the shared workflow and use
Codex-native interaction, collaboration, shell, and permission mechanisms at
execution time.

## Antigravity CLI

Antigravity CLI reads `.agents/skills` directly, exposes each skill as
`/skill-name` by default, and by documentation honors
`disable-model-invocation: true` (manual-only, absent from the model's skill
list). Verified on 2026-11-21 in `agy 1.5.14`, it ignores
`user-invocable: false` (still exposing `/skill-name`) and uses
`disable-slash-command: true` (not in the repository schema) to hide a skill
from `/` commands while keeping it visible in the model's skill catalog (the
official changelog documents retained model invocation).

## Cross-Client Check

Before claiming support across every supported client, verify:

1. shared instructions do not require one client's syntax;
2. Claude frontmatter matches Claude automatic, manual, and chaining behavior;
3. `agents/openai.yaml` matches Codex implicit and explicit behavior;
4. Claude `disable-model-invocation` matches the intended Antigravity CLI
   behavior;
5. every referenced resource exists and is linked from `SKILL.md` when needed;
6. `/external-skill-creator` validate mode passes for frontmatter and bundled
   links.

Use [`validation.md`](validation.md) to record those checks by evidence class.
The current client semantics above are documented by
[Anthropic's skills reference](https://code.claude.com/docs/en/skills), while
Codex companion policy and loader mechanics are documented by
[OpenAI's skill guide](https://learn.chatgpt.com/docs/build-skills) and
[App Server guide](https://learn.chatgpt.com/docs/app-server). Record the
installed client versions and observation dates when runtime behavior matters.
