# Visual and Rendering Verification

Human-in-the-loop verification workflow for features whose primary acceptance
criterion is visual quality.

## When to use

Use this workflow for visual, rendering, shader, lighting, water, smoke,
particle, material, or UI-appearance features where human visual judgment
decides acceptance.

## Verification loop

1. Have an `implementer` make the approved change and a `builder` run
   `/compile` for the affected targets, including DataPacker export when
   shaders or assets changed.
2. Leave visual acceptance to the user (steps 3-6); use `/agent-harness` only
   as `## Boundary with /agent-harness` allows.
3. Pause before `/finalize-changes` preparation, once the review rounds and
   their final static checks and builds are done.
4. End that message, and every later turn of the session, with the paths of
   the active project's Visual Studio solution files listed below in a single
   fenced `text` block, one path per line, and leave them unopened; the user
   runs the game only from these solutions with F5 in Visual Studio, never by a
   command-line launch:
   - Game project:
     `<absolute session worktree>/Projects/<Project>/Platforms/VisualStudio2026/<Project>.sln`
     and
     `<absolute session worktree>/Projects/<Project>/Platforms/VisualStudio2026/<Project>Server.sln`
     (for example, `BrokenEngineSandbox.sln` and
     `BrokenEngineSandboxServer.sln`).
   - ModelViewer:
     `<absolute session worktree>/Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.sln`.
5. Concisely explain which system changed and how to examine it: what to look
   at and which camera view shows it, and each relevant Tweaks slider with the
   Tweaks section that holds it.
6. Wait for user feedback. For each user-requested adjustment, dispatch an
   `implementer` (`/resolve-findings`, or `/implement-plan` if the user
   expanded scope), rerun `.agents/scripts/Get-ChangeWorkflowSteps.ps1`, and
   re-enter the review rounds and final static checks and builds before
   returning to steps 3-5 for user sign-off. Prepare landing only after the
   user signs off.

## Boundary with `/agent-harness`

Keep [`/agent-harness`](../skills/agent-harness/SKILL.md) for non-visual
runtime checks (replay determinism, state queries, crash or startup tests) and
for explicit user requests (screenshots or RenderDoc captures). Use this
workflow instead of `/agent-harness` for human visual sign-off.
