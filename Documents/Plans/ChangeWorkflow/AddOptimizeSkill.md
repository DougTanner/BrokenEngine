<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T20:22:52.830Z","dependsOn":["Documents/Plans/ChangeWorkflow/AddModernizeSkill.md"],"tier":2} -->
# Add the /optimize Skill

## Context

The user wants `/optimize <topic>` as a sibling or alias of `/modernize`: the
same research phase, aimed at performance sources, and then faster approaches at
the same or similar quality. As with `/modernize`, all approaches are built on
one shared branch and evaluated together, the agent looks at each result itself
before showing it, and the user gets a toggle between techniques and good
sliders.

`/modernize` exists when this Plan runs. Its order of work is in
`.agents/skills/modernize/SKILL.md`; `.agents/references/technique-research.md`
holds the search, the shortlist, and the Plan series, and
`.agents/references/technique-polish.md` holds the polish loop. This Plan adds
only what is different when speed is the goal.

Measuring already has rules. `.agents/skills/agent-harness/references/worker.md`
`### Performance investigations` asks for a fullscreen 4K client for GPU work
and the `Profile` build for CPU work. `command-reference.md` in the same folder,
`## Durable caveats`, asks for at least five equal cohorts of samples per side,
alternating between the sides with a runtime toggle, and reports medians and
ranges. The technique selector is such a toggle.

One statement stands in the way. The `set_slider` entry of
`command-reference.md` says the Tweaks overlay opens only in Debug clients. The
code disagrees: `kbDebugInput`, which gates the Ctrl+F3 shortcut and
`TweaksScreen::Render`, is also true under `BT_PROFILE` in
`Engine/Source/EngineSwitches.h`. A `runner` that follows the document would
refuse to switch techniques in the build CPU timings need. This was read from
the code, not run.

## Design

First check, before any edit: in a `Profile` client, press `Ctrl+F3`, open the
Water section, and `click` `Water Disable Beach Waves`. When it answers and the
picture changes, correct the `set_slider` entry. When it does not, leave the
entry alone and let the skill compare CPU timings between two builds instead.

`.agents/skills/optimize/SKILL.md` is a main-session skill
(`.agents/references/skill-skeleton.md`). It follows the steps of `/modernize`
by pointer and states only the differences:

- **Search.** The sources are about speed: profiling case studies, vendor
  guides, papers and talks that report timings, and cheaper versions of the
  technique in use.
- **Baseline first.** The first Plan of the series also records what today's
  version costs in the topic's views, on the GPU, the CPU, or both. When the
  cost is too small to matter, the skill says so after this measurement and asks
  whether to go on.
- **Each approach** reports its cost beside the baseline's, measured by the
  harness rules above, in the same views.
- **Quality.** In the polish loop, the fresh `reviewer` compares the approach
  with today's version and lists every difference visible at play height. The
  loop works to remove those differences. The ones that stay go into the
  approach's `Evaluate:` lines beside the time saved, and the user decides
  whether the trade is good.
- **No gain.** An approach whose gain lies inside the measured spread is
  reported as such, is not offered to the user, and is removed.
- **Code the server also runs** gets no runtime selector, because client and
  server must take the same path. There the switch is a compile-time constant,
  the timings come from two builds, and the harness replay determinism check
  must pass.

Both shared references are written so that they serve both skills. Change a
sentence in them only where it is wrong for `/optimize`.

The skill takes its invocation policy, its stop at the shortlist, and its rule
to run only in a shared session from `/modernize` as landed.

The change is Tier 2 (`.agents/references/risk-tiers.md`): it adds and edits
instruction files that change what agents do, and touches no script or C++.

## Critical files

- `.agents/skills/optimize/SKILL.md` (new)
- `.agents/skills/optimize/agents/openai.yaml` (new)
- `.agents/skills/modernize/SKILL.md` (read only)
- `.agents/references/technique-research.md`
- `.agents/references/technique-polish.md`
- `.agents/skills/agent-harness/references/command-reference.md`

## In scope

- The skill package, with the differences `## Design` lists.
- In the two `technique-` references, only a sentence that is wrong for
  `/optimize`.
- `command-reference.md`: the statement in the `set_slider` entry about which
  clients can open the Tweaks overlay, when the first check disproves it.
- Together at most +800 tokens in the `instruction-size` check. Cut text above
  the limit instead of accepting it.

## Out of scope

- A real topic: no note, technique, or measurement lands with this Plan.
- The harness's own measuring rules, new commands, C++, shaders, and scripts.
- `/optimize-build-time`, which is about build times, `/analyze-diagsession`,
  and `/analyze-gpu-stall`.
- What `/modernize` does.
- Creating a real shared branch, and pushing anything.

## Risk triggers and invariants

- A claimed gain is always a measured one, larger than the measured spread.
- The user alone accepts a visible loss of quality.
- Simulation results stay identical on client and server.
- What `/modernize` promises about libraries, spending, copied text, and private
  content holds here too.

## Acceptance criteria

Everything the trials produce stays in `Temp/`.

- The result of the first check in `## Design` was on record before the first
  edit, and `command-reference.md` agrees with it.
- `Validate-Skill.ps1` returns `VALID` for `optimize`.
- Measuring trial: with `Water Disable Beach Waves` standing in for the
  selector, one client launch gives five alternating cohorts per side of GPU
  times at 4K, reported as median and range for each side.
- Quality trial: a fresh `reviewer` gets two pairs of pictures without being
  told which is which: beach waves on against off, and two pictures of the same
  state. It names the missing waves in the first pair and no difference a player
  would notice in the second.
- By reading: the skill repeats no step or rule that `/modernize` or the two
  references hold, and every item the user asked for in `## Context` has a place
  in one of them.
- `Invoke-StaticChecks.ps1` reports no failure, and `instruction-size` stays
  within the limit.
- The message after landing tells the user, in plain words, that the first
  `/optimize` needs the same start as `/modernize`: main pushed to GitHub by the
  user, then a session on a shared branch.

## Notes

- Choices of the authoring agent, not the user's words: a separate short skill
  instead of an alias; measuring the baseline before building; and dropping an
  approach without a measured gain.
- Exposure: no game code, determinism, network protocol, or save data.
