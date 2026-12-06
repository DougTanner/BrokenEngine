---
name: external-show-me
description: >-
  Explain complex Broken Engine architecture, flows, or option comparisons with
  an inline text diagram or one self-contained HTML+SVG page opened in the
  browser. Use on explicit `/external-show-me` invocation or when the user asks
  to "show me", "diagram", "visualize", or "how does X flow". In the main
  session, also use inline to explain a multi-step flow, ownership, or
  structurally different options, and as an HTML page for high-complexity 2D or
  side-by-side comparisons and trade-offs, such as Tier-3
  `/external-grill-plan`, `/external-design-interface`, or multi-option
  `/plan-alternatives`. Do not use for routine Tier-1/2 turns unless the user
  asks, inside subagents, under standing landing confirmation, or for rendered
  engine visual sign-off.
allowed-tools: [Read, Write, PowerShell]
---

# Show Me

## Purpose

Explain complex engine architecture, flows, or option comparisons in plain
prose with the smallest clear visual: an inline text diagram or a
self-contained HTML page.

Adapted from an external MIT-licensed skill; see [LICENSE](LICENSE).

## When to use

- Explicit `/external-show-me` invocation, or a user request to "show me",
  "diagram", "visualize", or explain "how does X flow" or "how does X work".
- Inline visual, auto-allowed in the main session: explaining a multi-step
  flow, ownership, or structurally different options without opening a
  browser.
- HTML artifact, guarded auto-trigger in the main session only: a
  high-complexity 2D, spatial, or side-by-side comparison terminal text cannot
  carry, such as Tier-3 `/external-grill-plan` trade-offs,
  `/external-design-interface` comparisons, or `/plan-alternatives` with three
  or more structurally distinct mechanisms.
- Exclusions: never inside a subagent; never under standing confirmation
  (`/finalize-changes` `### Landing confirmation`); never for routine Tier-1/2
  updates, single-file fixes, or status or landing reports unless the user asks;
  never for rendered engine visual sign-off, which
  [`visual-verification.md`](../../references/visual-verification.md) owns.

## Steps

1. Confirm no `## When to use` exclusion applies. Done when none applies;
   otherwise stop without a visual.
2. Pick the smallest visual: inline text (pseudocode, call tree, shallow file
   tree, structural `diff` sketch, or compact box flow diagram, preferred over
   raw Mermaid since CLI hosts show plain text), or an HTML artifact only when
   2D or side-by-side layout materially helps. Done when one form is chosen.
3. Author the visual under the language rules of `change-workflow.md`
   `### User Interaction`, in engine terms (SOA `Collection<T>`,
   `PostRender`/`Interpolate` phases, `BT_CLIENT`/`BT_SERVER`, Vulkan passes,
   cell-local coordinates), omitting unrelated detail. Done when every shown
   element serves the explanation.
4. For an HTML artifact, write one self-contained HTML+SVG file (inline CSS and
   SVG; no CDN URL, Node/npm, build step, or local server) to gitignored
   `Temp/show-me-<slug>.html`, overwriting it on follow-ups for the same topic.
   Done when the file references no external resource.
5. When that file is new for the topic, open it from the worktree root without
   changing directory:
   `pwsh -NoProfile -NonInteractive -Command "Start-Process 'Temp/show-me-<slug>.html'"`;
   on a revision, skip the launch and note for the reply to reload the open
   tab. Done when the page is open or that note is made.
6. Deliver a reply that stands on its own per `### User Interaction`, placing
   each inline visual beside the prose it supports or citing the opened
   `Temp/show-me-<slug>.html` path as supplemental. Done when the reply is
   complete without the HTML page.

## References

- [`change-workflow.md`](../../references/change-workflow.md)
  `### User Interaction` — the language and self-contained message rules.
- [`visual-verification.md`](../../references/visual-verification.md) —
  rendered engine visual sign-off, outside this skill.
