<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T14:57:47.079Z","dependsOn":[],"tier":1} -->
# Wait for the ship and module models

## Context

The user asked for TestGame and Sandbox ships whose weapons are separate models
bolted onto hardpoints and swapped during play: a Frigate, a new Fighter, a
Bomber, and a flying saucer that replaces the Omni. The user also said that the
models are made elsewhere and copied into TestGame, and that the first Plan of
the series only checks whether they are there and stops when they are not.

This is that Plan. It changes nothing. Every other Plan of the series depends on
it, directly or through another Plan, so none of them can start before it
completes.

## Design

### The models

Hulls: `Frigate`, `Fighter`, `Bomber`, `Saucer`. Modules: `TwinBlasterTurret`,
`BeamTurret`, `FixedBlaster`, `MissileLauncher`, `RearTurret`, `RapidTurret`.
Each has three files under `Projects/TestGame/Data/Models/<Name>/`:

| File | Available means |
| --- | --- |
| `<Name>.glb` | Committed, and a whole binary glTF 2 file: the length in its header is its size on disk |
| `<Name>.glb.model.json` | Committed, valid JSON, with the `version` that `common::ReadModelMetadata` accepts, a `hitbox` key, and a `hardpoints` key |
| `license.txt` | Committed and not blank |

Committed means present at `HEAD` of the session branch, which the claim has
just brought to the primary tip. A copy that is only in somebody's working
folder does not count, because the later Plans could not see it. An empty
`hardpoints` list is expected: the next Plan writes the entries.

### The check

Run this in one PowerShell call from the worktree root. It only reads.

```powershell
$version = [regex]::Match((Get-Content -Raw 'Common/ModelMetadata.h'), 'at\("version"\) != (\d+)').Groups[1].Value
foreach ($name in 'Frigate','Fighter','Bomber','Saucer','TwinBlasterTurret','BeamTurret','FixedBlaster','MissileLauncher','RearTurret','RapidTurret') {
	$model = "Projects/TestGame/Data/Models/$name/$name.glb"
	$sidecar = "$model.model.json"
	$license = "Projects/TestGame/Data/Models/$name/license.txt"
	foreach ($path in $model, $sidecar, $license) {
		if (-not (git ls-tree --name-only HEAD -- $path)) { "$path : not committed" }
	}
	if (Test-Path -LiteralPath $model) {
		$header = [byte[]](Get-Content -LiteralPath $model -AsByteStream -TotalCount 12)
		if ($header.Count -lt 12 -or [Text.Encoding]::ASCII.GetString($header, 0, 4) -cne 'glTF' -or [BitConverter]::ToUInt32($header, 4) -ne 2 -or [BitConverter]::ToUInt32($header, 8) -ne (Get-Item -LiteralPath $model).Length) { "$model : not a whole glTF 2 binary" }
	}
	if (Test-Path -LiteralPath $sidecar) {
		$json = try { Get-Content -Raw -LiteralPath $sidecar | ConvertFrom-Json -AsHashtable } catch { $null }
		if ($null -eq $json -or "$($json.version)" -cne $version -or -not $json.ContainsKey('hitbox') -or -not $json.ContainsKey('hardpoints')) { "$sidecar : not a version $version sidecar" }
	}
	if ((Test-Path -LiteralPath $license) -and [string]::IsNullOrWhiteSpace((Get-Content -Raw -LiteralPath $license))) { "$license : blank" }
}
```

No output means every file is available. Each output line names one file that is
not. Confirm that `$version` is a number; when it is empty, the pattern no
longer matches `Common/ModelMetadata.h`, so read the accepted version there
instead.

### When the check prints anything: stop

1. Change no file. Never make, download, convert, or repair a model, and never
   start a later Plan of the series.
2. Report every printed line to the user, and say what a bare `/next-plan` does
   next: this is the newest Plan that can be claimed, so it is picked again
   until the models are committed. `/next-plan tier2`, `/next-plan tier3`, and
   `/next-plan` with a Plan path skip it, because it is Tier 1.
3. Put the one question of `## Unresolved decisions` to the user. On a yes,
   release the claim through
   `.agents/skills/next-plan/references/claim-exceptions.md` `## Deferral`. The
   workflow allows that release only on the user's own answer, so without one
   the claim stays held.
4. Never run the completion step: this Plan is not finished.

### When the check prints nothing: complete with no change

Follow the empty-realized-change route in `.agents/skills/next-plan/SKILL.md`
`## Rules`. The landing holds only the deletion of this Plan and of its name
from the Plans that depend on it, and the next Plans become claimable.

## Critical files

- `Projects/TestGame/Data/Models/`
- `Common/ModelMetadata.h`

## In scope

- Running the check, reporting its result, and either releasing the claim on the
  user's answer or completing with an empty change. No tracked file is edited.

## Out of scope

- Making, copying, improving, or judging the look of any model.
- Writing hardpoint entries, running DataPacker, and any code.
- Removing the models the new ones replace.

## Unresolved decisions

Only when the check prints something: release this Plan until the models are
committed?

- **Yes (recommended).** The claim is free at once. Nothing else changes.
- **No.** This session keeps the claim, so other sessions' bare `/next-plan`
  runs skip the Plan until the claim expires or the session's worktree is
  removed.

## Risk triggers and invariants

Tier 1: no file changes, so nothing is built, reviewed, or run.

- A stop leaves the worktree exactly as the claim found it.
- The Plan completes only when all thirty files pass.

## Acceptance criteria

1. The check's output is quoted in the report to the user, or is empty.
2. After a stop, `git status --porcelain` is empty and this Plan still exists.
3. After a completion, the landing's only changes are this Plan's deletion and
   the dependency edits the landing makes itself.
