<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T16:04:54.366Z","dependsOn":[],"tier":2} -->
# Name TestGame in the optimize-build-time warm-up and builds

## Context

`/optimize-build-time` measures TestGame's client and server, and deletes only
`Projects/TestGame` intermediates, but never names the project to the tools it
calls. Two steps of `.agents/skills/optimize-build-time/SKILL.md` `## Steps`
step 2 go wrong as soon as the checkout holds a second game project, which
every worktree with a private game project does:

- Sub-step 1 runs `Resolve-CompileContext.ps1` with no `-Project` and requires
  `dataBuildMode` `Shared`. With several projects and none named, the script
  leaves `project` null (its "With several game projects and none named"
  comment). Run in a worktree holding `CoretideSurvivors` and `TestGame`, it
  exited 0 with `project` and `dataBuildMode` both null and the message "data
  mode unresolved without a game project". Null is neither `Shared` nor `Local`,
  so the step cannot be completed as written. With `-Project TestGame` the same
  worktree reported a mode.
- Sub-step 4 has the `builder` run `/compile` for Client then Server without a
  project. `/compile` `## Inputs` then builds every game project in turn, so the
  trace also measures a project the skill does not report on. Sub-step 1's
  warm-up reuses the same brief.

## Design

Add `-Project TestGame` to the sub-step 1 command, and name the game project
TestGame in the sub-step 4 brief. Recommended over choosing a project from the
script's `projects` list, because the skill's description, delete commands, and
`Measure-BuildTrace.ps1` already fix the project to TestGame.

## Critical files

- `.agents/skills/optimize-build-time/SKILL.md`

## In scope

- `## Steps` step 2, sub-step 1's command and sub-step 4's brief.

## Out of scope

- `Resolve-CompileContext.ps1` and `/compile`, whose handling of an unnamed
  project is intended.
- Making the skill work for other game projects.

## Risk triggers and invariants

Tier 2: an instruction edit that changes what an agent runs. Both measures keep
the same targets and configurations.

## Acceptance criteria

1. In a worktree holding at least two game projects, the sub-step 1 command as
   written reports `project` `TestGame` and a `dataBuildMode` of `Shared` or
   `Local`, never null.
2. The sub-step 4 brief names TestGame as the game project.
