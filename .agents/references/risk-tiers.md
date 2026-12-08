This file, `.agents/references/risk-tiers.md`, defines the Change Workflow risk
tiers; a worker that must classify a change reads it.

### Risk tiers

Classify the whole change at the highest applicable tier before implementing:

- Tier 1 — mechanical: documentation, style, project membership, or local
  behavior-preserving work with no public signature or invariant exposure.
- Tier 2 — scoped behavior: covers one subsystem's runtime or tool behavior,
  plus edits to instruction files covered by root `AGENTS.md`
  `Instruction changes` that change agent behavior rather than only rewording,
  reordering, formatting, or clarifying unchanged behavior with no net text
  added. Excludes changes to determinism/CRC, wire/protocol, serialization or
  data layout, save/replay compatibility, threading, or trust boundaries (a
  change to one of those surfaces alters what it computes, carries, or trusts;
  adding or tightening checks inside one unit at an existing boundary, with the
  format and trust unchanged, stays Tier 2), build/bootstrap coordination that
  can block other sessions, and changes spanning independently owned subsystems.
- Tier 3 — invariant/integration: any surface Tier 2 excludes.

After classification, main records work the user directs into the change, such
as a proven leftover or a design suggestion, as approved scope (on the
execution card when one exists). For such work, and for a reviewer's
tier-escalation finding (`.agents/references/subagent-handoff.md`
`## Handoffs`) that main accepts, main reclassifies the whole change at the
highest applicable tier and runs every step that tier triggers for the touched
regions (plan review included).
