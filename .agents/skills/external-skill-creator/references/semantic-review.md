# Skill Validation Procedure

Steps and rules for the fresh reviewer selected by [`worker.md`](worker.md).
Public contract, inputs, and handoff form: [`../SKILL.md`](../SKILL.md).

## Steps

1. Read [`frontmatter-schema.md`](frontmatter-schema.md) completely before
   interpreting frontmatter or a mechanical diagnostic. It is the authoritative
   repository schema; do not substitute a client-installed validator or a
   reduced prose check. Done when the whole schema has been read.
2. Bootstrap the validation boundary by running the mechanical command against
   this `external-skill-creator` directory:

   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/skills/external-skill-creator/scripts/Validate-Skill.ps1 -Path .agents/skills/external-skill-creator
   ```

   Require `VALID` and exit `0`. Report `BLOCKED` if the command cannot run,
   returns `SETUP_ERROR`/2, or the validator does not validate its own skill. Do
   not continue with a weaker check.
3. Run the same command once for the target, using `-AllowOutsideSkills` only
   for a deliberately disposable test package outside `.agents/skills/`. Done
   when the exact command, exit status, and complete output are captured.
4. Classify the target result. `INVALID`/1 is a mechanical Critical finding;
   `SETUP_ERROR`/2, an unrecognized result class, or a result/exit mismatch is
   `BLOCKED`.
5. Review semantic behavior from `SKILL.md`, directly referenced resources, and
   a present Codex companion file. When `Baseline` is supplied, derive
   session-changed regions within `Path` via
   `.agents/scripts/SessionChangeInventory.psm1` (`-Baseline`, `-Head` when
   present), read file text at `Head` per
   [`subagent-reporting.md`](../../../references/subagent-reporting.md)
   `## Delegated execution context`, and judge only bytes changed since
   `Baseline` against any supplied `Fixed decisions` (under
   [`authority-order.md`](../../../references/authority-order.md)) and the
   supplied authorization source ([`../SKILL.md`](../SKILL.md) `## Inputs`).
   Classify each compatibility conclusion as structural acceptance,
   loader acceptance, documented behavior, or observed runtime behavior. Done
   when each surface has a verdict and every compatibility claim names the
   evidence class that supports it. When the target adds a skill or changes its
   `description`, When-to-use surface, or invocation policy, also exercise the
   changed trigger boundary; skip this contrast exercise when those surfaces
   are unchanged. Derive one intended invocation and one nearby non-invocation
   from the declared purpose, and add a third case only when the change affects
   an explicitly documented chaining exception. For an executable-Plan
   boundary, for example, an explicit request to claim and execute `/next-plan`
   is the intended invocation, while a request merely to explain `/next-plan` is
   the nearby non-invocation. Check that the description, body, and client
   policy agree. Record each concrete case and its reasoning under shared
   `Decisive checks` and `Evidence`, applying the shared
   [`Handoffs`](../../../references/subagent-handoff.md#handoffs) retention
   rule. Report contradictions as evidence-backed findings. If intended trigger
   intent cannot be resolved, follow the public [`Handoff`](../SKILL.md#handoff)
   rule. Classify these cases as static semantic evidence under
   [`Rules`](#rules). Run the Focused Host Checks only when
   [`validation.md`](validation.md) `## Focused Host Checks` requires them.
6. Collect inbound references by running
   `pwsh -NoProfile -NonInteractive -File .agents/skills/external-skill-creator/scripts/Find-SkillInboundReferences.ps1 -SkillName <name>`,
   which sweeps the documented root set (excluding the skill's own directory,
   non-`AGENTS.md` planning trees, and non-reference lines) and returns all
   matching `{path, line, text}` records with per-root hit counts; never
   reconstruct that sweep inline. Report the blocker on error (exit `1`). When
   an inbound workflow requirement has a worker run the target inside that
   worker's own task, rather than as a separate dispatch, as evidence for that
   task, a target `## Handoff` that lacks the run-as-evidence sentence of
   [`skill-skeleton.md`](../../../references/skill-skeleton.md)
   `## Section order` item 5 is a High finding citing that item. Done when the
   run-as-evidence check has a verdict for the target and every collected
   reference is classified: model invocation or chaining is a workflow
   requirement, and a command only the user types is an example.
7. Return the handoff form in [`../SKILL.md`](../SKILL.md). Done when every
   declared field is filled and returned.

## Rules

- When `Baseline` is supplied, report pre-existing semantic issues in untouched
  bytes and items out of scope under the supplied authorization source as
  `Residuals`, not `Findings` (leaving unauthorized-diff findings and `Scope:`
  reporting to `/coherence-review`); keep `Validate-Skill.ps1` mechanical
  validation on the package directory, and run whole-package semantic review
  when `Baseline` is absent.
- Treat Claude `disable-model-invocation` and Codex
  `policy.allow_implicit_invocation` as independent controls. Never require a
  Codex companion file merely because the Claude flag is true. A
  platform-neutral or Codex-specific manual-only promise requires Codex policy
  `false`; a Claude-only promise requires the Claude flag. A disabled policy
  that conflicts with an inbound workflow requirement is High for that client.
- High: `description` lacks meaningful trigger contexts. Codex discovery
  sees `name` and `description`, not `when_to_use` or the body; package listing
  or loader acceptance does not prove implicit invocation.
- Treat structural validation as evidence of repository-schema acceptance
  only, and loader validation as evidence that a client parsed and listed the
  package only. Use current authoritative documentation for documented client
  semantics and direct host observation for claims about actual invocation or
  tool behavior. Record unsupported compatibility claims as findings; record
  unavailable runtime behavior as unverified when the target makes no claim
  that depends on it. Do not require a runtime check merely because a package
  contains client-specific metadata.
- Low: remove unused Claude pre-approvals and add those needed by
  prescribed commands. Keep body tool and delegation bounds authoritative; Codex
  dependencies wire external tools and grant no execution authority.
- Low: keep instructions imperative, general, and concise; include an
  example for a non-trivial required output format.
- Low: plain wording — apply the one-term-per-concept and plain-words
  rules in root `AGENTS.md` `## Directives`, and name concrete actions instead
  of abstract noun-stacks unless the stack is an established term or code
  identifier. Report a reintroduced synonym for an established term as a
  finding.
- Low: end each workflow step on a checkable done-condition, so the
  agent can tell done from not-done.
- Do not promote ordinary quality advice to High unless discovery or
  invocation is concretely incorrect, or the finding is the step 6
  run-as-evidence check.
- Progressive disclosure, the root `Instruction changes` directive, and
  body/reference size belong to `/progressive-disclosure-review`; report none
  of them here.
- For validator changes, run the disposable `VALID`/`INVALID`/`SETUP_ERROR`
  matrix in [`frontmatter-schema.md`](frontmatter-schema.md). Do not commit
  test packages.
