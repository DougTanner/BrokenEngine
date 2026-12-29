<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T15:26:51.341Z","dependsOn":[],"tier":2} -->
# Repeat the shape pass's probe once after a lost connection

## Context

`.agents/skills/improve-model-shape/SKILL.md` `## Inputs` has main open a fresh
Blender window for each shape pass and close it after a pass that returned
`PASS` or `NEEDS_ACTION`. After one window is closed and another opened, the
first Blender MCP call to the new window fails, and the same call repeated
succeeds.

The pass's first call is the probe in
`.agents/skills/improve-model-shape/references/worker.md` `## Steps` step 1. A
failed probe returns `BLOCKED` as a tool error, so a later pass in the same
session can stop although its window is ready. No work is lost: the cost is one
extra dispatch.

**Observed.** Both window changes tried live with Blender 5.2.3 in one session,
with one MCP server process, failed this way. The first `execute_blender_code`
call returned:

```text
Error executing code: Connection to Blender lost: [WinError 10053] An established connection was aborted by the software in your host machine
```

The second call worked both times. At the second change it was the probe, which
printed `5.2.3 LTS '' False 0`. The new window's log showed only that one
command, so the failed call never reached it.

**Root cause, confirmed by reading the server's code.** The server is the
package `mcp-for-blender` 2.7.0, file `blender_mcp/server.py`, outside this
repository:

- `get_blender_connection` returns the stored connection whenever it still has a
  socket, without testing it. Its comment says that the next real command finds
  a dead socket. After a window closes, the stored socket is that closed
  window's.
- `BlenderConnection._send_command_locked` then fails on that socket, drops it
  through `disconnect`, and raises `Connection to Blender lost`. It does not
  send the command again.
- The next command finds no socket, connects to the new window, and works.

**Not checked:** whether a dispatched pass shares main's MCP server process. If
it has its own new one, that pass does not meet the fault. No shape pass has
been seen to return `BLOCKED` for this reason; the two failures were direct
calls.

## Design

Recommended: step 1 of `references/worker.md` has the pass run the probe once
more when the call fails because the connection was lost or closed, and judge
only the second reply. Possible text, after the step's first sentence:

```text
When the call fails because the connection was lost or closed, the server still
held a closed window's connection: run the same probe once more and judge that
reply.
```

- The probe only reads, so repeating it changes nothing in any window.
- A second failure returns `BLOCKED` as a tool error, as today.
- A reply that timed out is not repeated. `SKILL.md` `## Handoff` counts it as a
  window in use.
- The four "Done when" conditions stay, so a repeated probe that reaches another
  pass's window still returns `BLOCKED`.
- The import in step 3 is not repeated: the probe has already renewed the
  connection.

The other remedy considered is that main makes one MCP call after it opens the
window. It is not recommended: it is untested, and it helps only when the pass
shares main's server process. The pass's own repeat works in both cases.

## Critical files

- `.agents/skills/improve-model-shape/references/worker.md`

## In scope

- `references/worker.md` `## Steps` step 1: one repeat of the probe after a lost
  or closed connection.

## Out of scope

- The MCP server, the Blender add-on, their versions, port, and settings.
- `SKILL.md`, step 3, and the other pass steps.
- Repeating any call other than the probe, or repeating the probe more than
  once.
- When main opens or closes a window. Main never closes a window another pass
  may be using.

## Risk triggers and invariants

Tier 2: an edit to a skill instruction that changes what an agent does.

- A pass never clears the live window. This is the user's choice.
- A window that holds an object, or whose reply timed out, still returns
  `BLOCKED` as a window in use.

## Acceptance criteria

1. Live, in one session with one MCP server process, with no other live Blender
   window open and no listener on port 9876:
   1. Open a window as `SKILL.md` `## Inputs` says and run the probe with
      `execute_blender_code` until it answers.
   2. Close that window, wait until port 9876 has no listener, and open a second
      window the same way.
   3. Follow the edited step 1. The first call fails with
      `Connection to Blender lost`, and the one repeat prints the version, `''`,
      `False`, and `0`, so step 1 is done.
2. By reading the edited step 1: a second lost connection returns `BLOCKED`, a
   timed-out reply is not repeated, and all four conditions still apply to the
   reply that is judged.

## Notes

If the server's version has changed, read the two functions named in
`## Context` again first. If the server now renews a dead connection by itself
and criterion 1 shows no failed call, change nothing and report that to the
user, who decides whether to reject this Plan.
