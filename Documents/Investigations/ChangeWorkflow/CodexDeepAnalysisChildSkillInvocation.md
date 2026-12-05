# Codex deep-analysis child skill invocation policy

Under Codex, can an explicitly invoked `$external-deep-analysis` still load its
two child analysis skills when their `agents/openai.yaml` sidecars set
`allow_implicit_invocation: false`? The suspected failure is reported, not
reproduced, so this record sits here. It earns a Plan once the evidence below
proves the symptom, by the move
[`Documents/Investigations/AGENTS.md`](../AGENTS.md) describes.

## Recorded evidence

- `.agents/skills/external-deep-analysis/SKILL.md` `## Steps` step 12 invokes
  `external-architecture-review` "natively through the normal skill surface",
  and step 16 invokes `external-refactor-clean` the same way. Both children's
  Claude descriptions admit that parent chain (their `SKILL.md` frontmatter).
- `.agents/skills/external-architecture-review/agents/openai.yaml:2` and
  `.agents/skills/external-refactor-clean/agents/openai.yaml:2` set
  `allow_implicit_invocation: false`. The parent's own
  `.agents/skills/external-deep-analysis/agents/openai.yaml:2` also sets
  `false`, which is correct for a user-only entry skill.
- A `/external-skill-creator` validate review of `external-architecture-review`
  reported, as a High finding, that under Codex the `false` policy can block the
  native chain at step 12 when the user invokes only `$external-deep-analysis`.
  The finding predates the change that surfaced it.
- The OpenAI Codex "Build skills" documentation
  (https://learn.chatgpt.com/docs/build-skills, section "Optional metadata")
  states "When `false`, Codex won't implicitly invoke the skill based on user
  prompt; explicit `$skill` invocation still works", and upstream `openai/codex`
  `codex-rs/ext/skills/src/provider/host.rs` `catalog_entry_from_skill` hides a
  non-implicit skill from the prompt catalog. The repository's summary of that
  behavior is
  `.agents/skills/external-skill-creator/references/client-compatibility.md`
  `## Codex`.
- 17 of the 21 `.agents/skills/*/agents/openai.yaml` sidecars set `false` and 4
  set `true` (`code-quality-metrics`, `external-diagnose-bug`,
  `external-skill-creator`, `next-plan-review`). `code-quality-metrics` is the
  Phase-0 skill the same parent dispatches, and it is `true`.

## Open question

No official or pinned source establishes whether a skill-body step in an
explicitly invoked parent can still load a child whose policy is `false`: the
child is absent from the catalog, but the parent names it and the main context
can open its `SKILL.md`. No live run of the chain on a named `codex-cli`
version is recorded. The symptom may be real (the chain silently degrades or
fails under Codex) or absent (the explicit parent reference loads the child
regardless).

## Evidence that would settle it

Either of these, recording the `codex-cli` version or source revision:

- A live run: on a named `codex-cli` version, explicitly invoke
  `$external-deep-analysis` on a small exact-file C++ target and record whether
  step 12 loads `external-architecture-review` and step 16 loads
  `external-refactor-clean` through the normal skill surface while their
  sidecars are `false`. Claude Code skill selection does not exercise the Codex
  sidecar policy.
- A pinned upstream `openai/codex` source reading that shows whether a
  non-implicit skill named by an explicitly invoked skill's body can be loaded.

If both children load, the finding is disproven and only the verified behavior
belongs in `client-compatibility.md` `## Codex`. The symptom is proven only by a
reproducible load failure at step 12 or step 16 after the run reached that step;
a run stopped earlier, such as by a Phase 0 blocker, settles nothing. A proven
symptom makes the question a Plan with an investigation portion bounded to the
two child sidecars.
