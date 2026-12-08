# Gaea 3 node conventions

Gaea 3 `.terrain` files extend the Gaea 2 JSON graph format with V3 node
namespaces, per-node directives, per-port display names, and restructured asset
blocks. Follow these rules when inspecting or authoring Gaea 3 nodes.

## Node IDs must be `>= 100`

Every node `Id` must be `>= 100` (observed range `100`–`990` in Gaea 3 graphs).
IDs below `100` load as deactivated and do not compute.

## `$type` namespace forms

Gaea 3 emits two assembly-qualified `$type` prefixes:

- `QuadSpinner.Gaea.Nodes.<Type>, Gaea.Nodes` (classic nodes, e.g. `Normals`)
- `QuadSpinner.Gaea.Nodes.Nodes.V3.<Type>, Gaea.Nodes` (V3 nodes, e.g.
  `Colorize`)

`Get-Gaea3ShortType` strips `QuadSpinner.Gaea.`, any leading `Nodes.` segments,
and an optional `V3.` segment so both forms display cleanly as `<Type>` in
Markdown while `source_terrain.Assets.$values[0].Terrain.Nodes` in the
`gaea3-passthrough-v2` sidecar preserves each node's exact `$type` string for
lossless round-trips.

## Per-node `Directives`

Gaea 3 nodes carry a `Directives` string array (for example
`["IgnoreColorSpace"]` on `Normals`). `Directives` is a structural key:
`Export-Gaea3TerrainView` surfaces non-empty arrays as a read-only
`directives:` line in Markdown, while
`source_terrain.Assets.$values[0].Terrain.Nodes` owns each node's `Directives`
array for round-trip preservation.

## Per-port `DisplayName`

Gaea 3 ports include a `DisplayName` string alongside `Name` and `Type`.
`source_terrain.Assets.$values[0].Terrain.Nodes` preserves each node's
`Ports.$values` entries verbatim under `gaea3-passthrough-v2`, retaining
`DisplayName` losslessly across in-place saves.

## Node catalog reference (`Nodes.json`)

Gaea 3 does not ship an `Examples\` directory. Verify available node names and
descriptions against the installed catalog at:

`C:\Program Files\QuadSpinner\Gaea 3\Resources\Documentation\Nodes.json`

Never execute `Gaea.exe` or `Gaea.Swarm.exe` to probe node types or versions.

## Generic extra and migrated node properties

Any node property outside `$script:NodeStructuralKeys` in
[`../scripts/Gaea3Common.psm1`](../scripts/Gaea3Common.psm1) — including future
migrated-node recovery metadata — is emitted verbatim into the node's Markdown
section in key order so no fields are silently dropped.
