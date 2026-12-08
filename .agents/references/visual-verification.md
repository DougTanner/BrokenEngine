# Visual and Rendering Verification

Human-in-the-loop verification workflow for features whose primary acceptance
criterion is visual quality.

## When to use

Use this workflow for visual, rendering, shader, lighting, water, smoke,
particle, material, or UI-appearance features where human visual judgment
decides acceptance.

## Verification loop

1. Implement the approved change and run `/compile` for the affected targets,
   including DataPacker export when shaders or assets changed.
2. Leave visual acceptance to the user (steps 3-6); use `/agent-harness` only
   as `## Boundary with /agent-harness` allows.
3. Pause before `/finalize-changes` preparation, once the review rounds and
   their final static checks and builds are done.
4. In that message, write the absolute paths of the active project's client
   and server Visual Studio solution files in the session worktree, and leave
   them unopened; the user runs the game only from these solutions with F5 in
   Visual Studio, never by a command-line launch:
   - Game project:
     `Projects/<Project>/Platforms/VisualStudio2026/<Project>.sln` and
     `Projects/<Project>/Platforms/VisualStudio2026/<Project>Server.sln`
     (for example, `BrokenEngineSandbox.sln` and
     `BrokenEngineSandboxServer.sln`).
   - ModelViewer:
     `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.sln`.
5. Concisely explain which system changed and how to examine it: what to look
   at and which camera view shows it, and each relevant Tweaks slider with the
   Tweaks section that holds it.
6. Wait for user feedback. Iterate on requested adjustments through this same
   loop, and prepare landing only after the user signs off.

## Boundary with `/agent-harness`

Keep [`/agent-harness`](../skills/agent-harness/SKILL.md) for non-visual
runtime checks (replay determinism, state queries, crash or startup tests) and
for explicit user requests (screenshots or RenderDoc captures). Use this
workflow instead of `/agent-harness` for human visual sign-off.
