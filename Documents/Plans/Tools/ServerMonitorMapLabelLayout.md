<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:38:09.146Z","dependsOn":[],"tier":2} -->
# Make Server Monitor map labels readable

## Context

A review of `Tools/ServerMonitor` found that the Map tab draws a cell's client
count over that cell's coordinate, confirmed in the source at commit
`b31158fc7`. The unmet criterion: on an active cell that has clients, the client
count and the cell coordinate must both be readable. The overlap occurs at every
hex size that shows labels, including the largest, so enlarging the window does
not help.

The root cause is that `PaintMap` (`Tools/ServerMonitor/ServerMonitor.cpp`)
places labels at fixed offsets and never measures the text:

- The apothem (hex centre to flat edge) is capped at 30 pixels (`:328`), and
  labels appear once the hex is 24 pixels high (`:404`).
- The coordinate starts 2 pixels right of the hex's top-left corner (`:407`,
  `:413`). The client count starts 20 pixels left of the top-right corner, on
  the same row (`:422`).
- The two starting points are at most about 13 pixels apart, at the largest
  hex. In an 800 by 161 client area with one active cell they are the same
  pixel.
- In the monitor's font (Consolas height 28, `:271`), GDI measures `1` as 13
  pixels wide, `(0,0)` as 65, and `(-10,12)` as 104, all 28 pixels high. The
  count therefore always lands on the coordinate.

The same cause hides labels in two more ways, both read from the code:

- At the largest hex, `(0,0)` ends about 50 pixels right of the hex centre,
  while the hex's rightmost point is about 35 pixels from it. Columns are
  painted west to east (`:349`), each hex filled as it is drawn, so the
  neighbours to the east then cover the end of the coordinate. This happens
  with or without clients.
- The entity count is drawn 28 pixels below the hex top (`:416`), so on the
  smallest labelled hexes it falls wholly in the cell below.

The offsets were carried over from the earlier square cells: commit `236811401`
kept the 2, 20, and 28 pixel offsets and moved them to the narrower flat top
edge of the hex. The overlap already existed on the square cells.

## Design

Place each map label from its measured size (`GetTextExtentPoint32A`), inside
its own hex and clear of the cell's other labels.

Moving the labels is not enough. At the current cap and font, a 28-pixel row
centred in the largest hex has about 53 pixels of width, less than `(0,0)`
needs, and three rows need 84 pixels of a 60-pixel hex. The labels must also get
smaller, or the largest hex must get bigger.

The recommendation is a smaller font used only for map labels, because it
leaves the hex sizes and all other text alone. Raising the apothem cap is the
alternative. The executing session chooses between them, and chooses the row
order, the font size, and when a hex is too small for labels.

When a label cannot fit at a readable size, omit it rather than draw it over
something else. The recommended priority is coordinate, then client count, then
entity count; the blue fill still marks a cell with clients.

Risk trigger: Tier 2. This changes what one tool displays. It does not touch the
monitor protocol, threading, or a trust boundary, so Tier 3 does not apply.

## Critical files

- `Tools/ServerMonitor/ServerMonitor.cpp`
- `Tools/ServerMonitor/AGENTS.md`

## In scope

- The label block in `PaintMap` (`:404-424`): coordinate, entity count, and
  client count.
- Only as the chosen layout needs: the apothem cap in `PaintMap`, and a map
  label font created in `EnsureCachedGraphicsDeviceInterfaceObjects`.
- `Tools/ServerMonitor/AGENTS.md` `## Presentation`, only where the change makes
  it incorrect.

## Out of scope

- The geometry `Tools/ServerMonitor/AGENTS.md` `## Presentation` lists for the
  capture recipe: tab bar, tabs, Copy button, line heights, and the Consolas
  height 28 font for text outside the map.
- Hex shape, orientation, map bounds, fill colours, and the subscription
  outline.
- The Profile tab, the statistics column, the monitor protocol, and server code.

## Acceptance criteria

- At the largest hex, an active cell with clients shows its whole coordinate and
  its client count, with neither touching the other. Check `(0,0)` and a longer
  coordinate such as `(-10,12)`, with one-digit and two-digit client counts.
- At every hex size, each label that is drawn lies inside its own hex, does not
  overlap another label, and is not covered by a neighbouring cell. A label that
  does not fit is omitted.
- An 800 by 600 client area with one active cell reaches the largest hex; 800 by
  161 gives a smaller labelled hex. Both meet the two criteria above.
- ServerMonitor builds, and the capture recipe in
  `.agents/skills/agent-harness/references/server-monitor.md` still works
  unchanged.
- The user confirms the labels are readable, per
  `.agents/references/visual-verification.md`.

## Notes

- The finding comes from source reading and a separate text measurement. The
  supplied evidence records no live run, so there is no recorded harness setup.
- The recipe's `-Target Map` captures the Map tab. It keeps the window's size,
  so set the client area before capturing.
