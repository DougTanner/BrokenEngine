<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T21:09:25.969Z","dependsOn":["Documents/Plans/ChangeWorkflow/FixPlanningStepContradictions.md"],"tier":2} -->
# Reconcile Codex implicit-invocation policy with external-deep-analysis native chaining

## Context

`.agents/skills/external-deep-analysis/SKILL.md` chains two child skills
natively: `### Phase 1: Architecture Shape` step 12 says "Invoke
`external-architecture-review` natively through the normal skill surface", and
`### Phase 2: In-Function Mechanics` step 16 does the same for
`external-refactor-clean`. Neither step lets the parent reproduce the child's
workflow.

Both children ship a Codex companion that disables implicit invocation:

- `.agents/skills/external-architecture-review/agents/openai.yaml:2`
  `allow_implicit_invocation: false`
- `.agents/skills/external-refactor-clean/agents/openai.yaml:2`
  `allow_implicit_invocation: false`

`.agents/skills/external-skill-creator/references/client-compatibility.md`
`## Codex` documents that this policy disables implicit invocation while
leaving explicit `$skill-name` invocable, and its Claude section names these two
skills as native-chain exceptions that omit `disable-model-invocation: true` on
Claude and "Model the exception with client policy". The Codex companions do
not carry that exception, so when a user invokes only `$external-deep-analysis`
under Codex, the parent's step 12 and step 16 may be unable to invoke the
children.

Observed: a 2026-12-06 `/external-skill-creator` validate-mode review of
`.agents/skills/external-architecture-review` raised this as a High finding
(the policy at `agents/openai.yaml:2` against the parent's native call); both
files were in this state before that review. Root cause is not confirmed: it
depends on whether Codex treats a skill invocation directed by another
skill's body as implicit (blocked by the policy) or as explicit, which neither
the repository nor the documented Codex behavior in `client-compatibility.md`
settles.

## Design

1. Confirm the Codex behavior first, with `/external-diagnose-bug`: under the
   installed Codex CLI, invoke `$external-deep-analysis` on a small target and
   record whether Phase 1 reaches `external-architecture-review` through the
   native skill surface with the current companion, and repeat with the
   policy flipped in a scratch copy if needed. Use
   `/verify-external-claims` for any documented Codex invocation semantics.
2. If the policy blocks the chained call, the recommended fix (author's
   recommendation) is to set `allow_implicit_invocation: true` (or delete the
   companion, whichever `client-compatibility.md` `## Codex` treats as the
   minimal form) in both child companions, keeping each `description`'s
   explicit-request and documented-parent trigger limits as the restriction,
   matching the Claude-side exception; then update the native-chain exception
   sentence in `client-compatibility.md` so it names the Codex policy too.
3. If the chained call already works with the policy as is, make no policy
   change; record the verified behavior in `client-compatibility.md` `## Codex`
   as the one-sentence fact that settles it.

A fix outside the regions in `## In scope` is surfaced for re-planning instead
of widening scope.

## Critical files

- `.agents/skills/external-architecture-review/agents/openai.yaml`
- `.agents/skills/external-refactor-clean/agents/openai.yaml`
- `.agents/skills/external-skill-creator/references/client-compatibility.md`
- `.agents/skills/external-deep-analysis/SKILL.md` (read only: the caller)

## In scope

- Root-cause investigation of Codex native chaining from
  `external-deep-analysis` steps 12 and 16.
- The `policy` block of the two child `agents/openai.yaml` files.
- The native-chain exception paragraph and the `## Codex` section of
  `client-compatibility.md`.

## Out of scope

- The `external-deep-analysis` workflow and its own `agents/openai.yaml`.
- Other skills' companions and Claude frontmatter.
- The children's `description` trigger wording, except where the confirmed fix
  shows it no longer limits implicit selection.

## Acceptance criteria

- The recorded symptom no longer reproduces: invoking only
  `$external-deep-analysis` under Codex reaches both child skills through the
  native skill surface, or the investigation shows it already does and
  `client-compatibility.md` records that verified fact.
- `/external-skill-creator` validate mode passes for each changed skill
  package.

## Notes

Risk trigger: Tier 2, one workflow tool's client invocation policy; no runtime,
determinism, wire, serialization, or build exposure. The live check needs a
Codex CLI on the machine; record its version with the result.
