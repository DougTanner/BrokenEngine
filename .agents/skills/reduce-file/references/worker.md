# Reduce File Worker

The qualification, boundary-analysis, and execution steps, and the judgment
rules the runner applies. Triggers, the mode input, and the returned formats
live in [`../SKILL.md`](../SKILL.md).

## Steps

1. Measure each target with one manifest run per file:

   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/scripts/Get-AnalysisManifest.ps1 -Path <path>
   ```

   Done when every target has that run's `tokens` and `reduceFileCandidate`.
2. Qualify each target solely by its step 1 run's `reduceFileCandidate`: when
   `false`, report the measurement and return no reduction plan; when `true`,
   flag the target. Done when each target is flagged or reported unflagged.
3. Record each target's run's `tokens` as its original size. Done when each
   target's original size is recorded.
4. Read applicable `AGENTS.md` files, the full target, its declaration or
   implementation counterpart, direct callers and dependencies, nearby helpers,
   and project membership. Done when each of those has been read.
5. Map:

   - declarations and definitions with line ranges and approximate sizes;
   - preprocessor affinity, templates, inline code, file-local items (`static`,
     or inside an anonymous namespace), constants, local types, and global
     definitions;
   - responsibility groups, call chains, and data each group reads or writes;
   - symbols shared across proposed boundaries and include/circular-dependency
     consequences.

   Done when each of those four is mapped.
6. In approved-plan execution, use this map only to verify the approved boundary
   and discover affected sites; do not choose a different design. Done when the
   approved boundary is verified.
7. Otherwise choose the least disruptive cohesive reduction:

   1. Move independent free functions, constants, or local types into an
      existing suitable utility pair, or a new `*Utils.h` / `*Utils.cpp` pair.
   2. Extract a cohesive stateful responsibility into a new class. A concrete,
      non-template class keeps one header, and its `.cpp` follows
      `Documents/C++StyleGuide.txt` rule 67. The original object owns it by
      value unless a concrete lifetime, polymorphism, ABI, or dependency reason
      requires a pointer. Never introduce global ownership.
   3. Split implementations by responsibility only when the declaration is a
      static-method struct. Keep its declarations in one header.

   Done when one of those three reductions is chosen.
8. In approved execution, do steps 8-13: make only the approved moves and
   required caller/include propagation. Done when the approved moves are
   complete.
9. For every added or removed `.cpp` or `.h`, return the project/filter
   membership change as an `/update-vcxproj` trigger; do not hand-edit project
   XML. Done when every membership change is present in the handoff.
10. Return exact `Build required` rows naming every affected target and that
    target's configuration/platform inline; when the field would push the
    handoff past the shared character cap, only the per-`.cpp` selected
    project-member path and each changed header's consuming targets move with
    the overflow, on the shared form's terms, and the rows stay executable
    without rediscovery wherever that detail sits. Return each
    runtime-observable acceptance criterion as a runtime request naming setup,
    action, observation, and required evidence. Main schedules `/compile` and
    runtime verification at their owning stages. Done when those requests are
    complete, or none apply.
11. Remeasure every changed and new C++ file with one step 1 manifest run each
    and record its `tokens`. Done when each has a recorded fresh measurement.
12. Run focused static checks. Done when they have run.
13. Report each file whose step 11 manifest run returns `reduceFileCandidate`
    true. Done when every such file is reported.

## Rules

- Never add a source marker declaring an oversized file accepted.
- Keep member definitions per `Documents/C++StyleGuide.txt` rule 67. Template
  definitions remain inline in headers unless an existing
  explicit-instantiation design proves otherwise.
- Prefer an existing suitable helper over a new abstraction. A proposed class
  must own meaningful data and behavior; do not wrap stateless functions in a
  class. Preserve narrow client/server guards and current public interfaces
  unless the approved design requires a change.
