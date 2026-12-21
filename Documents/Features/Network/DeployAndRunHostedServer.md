# Deploy the Release server to the Azure VM and run it unattended

Revisit When: the user decides to host the dedicated server on Azure; then move
this document and its two siblings back to `Documents/Plans/` with fresh
metadata.

Order: `CreateAzureServerVm.md`, then `ConnectClientToHostedServer.md`, then
`DeployAndRunHostedServer.md`.

## Context

The `/deploy-server` skill and its provisioning template under `assets/` define
the Azure VM. No VM is provisioned yet. `CreateAzureServerVm.md` owns
provisioning `brokenengine-server` in `brokenengine-server-rg`, including NSG
rules for UDP 27015 (any source) and TCP 3389, 22, and 27017 (the user's IP
only). `ConnectClientToHostedServer.md` owns the Main Menu Remote Server
button's static IP (`kRemoteServerAddress`,
`Projects/BrokenEngineSandbox/Source/Game.cpp`). The dependency chain requires
both before this Plan executes. `references/azure-facts.md` holds the prices and
billing facts.

The server's final-autosave shutdown and game-port bind failure handling are
runtime contracts. The separate Server Monitor connects over its authenticated
monitor channel; `Engine/Source/Server/AGENTS.md` `## Monitor Channel` owns that
contract. This Plan configures access to it without changing the protocol or the
server's secret/bind rules.

This Plan adds the scripts that configure the VM, copy the server to it, start
and stop it, and prove the whole path end to end.

The server posts crash reports as GitHub issues to the private
`DougTanner/Coretide` repository only when its app-data game folder holds
`GitHubCrashReportToken.txt`. The file holds a fine-grained GitHub token for
that repository with Issues read/write access. Without the file, nothing is
posted (`CrashReportPoster`'s constructor, `Engine/Source/CrashReport.cpp`). The
user creates the token. This Plan copies it to the VM.

This Plan's scripts keep their generic parts in the `/deploy-server` skill and
their project-specific parts under the project folder
(`Projects/<Name>/DeployServer/`).

Required startup behavior:

- Server start is automatic on boot: Windows auto-logon plus a logon-triggered
  scheduled task runs the server launch. Starting the VM from Azure therefore
  brings the server up with no RDP. Keep this startup choice with the console
  server; its hidden shutdown-message window has no monitoring UI.

Deployment choices:

- Deploy only the Release server, `BrokenEngineSandboxServer.exe`, never Debug.
  Debug exposes save, load, reset, pause, and time-speed controls to every
  client (gap G11; `Documents/Architecture/Network.md` `kbDebugInput` gate).
- Visual Studio remote debugging is out of scope for this chain.
- Unattended dialogs (gap G2) get no new flag. The server build shows no dialog
  (`Main.cpp:76-85,897-902,937-946`, `Engine/Source/CrashReport.cpp:169-192`).
  The deployed launch passes `--agent-port <port>`, which binds loopback only
  (`Engine/Source/Agent/AgentCommandServer.cpp:23`).
- The operational scripts go in the `/deploy-server` skill.

## Design

This Plan adds to `/deploy-server`: package and copy, the VM-side launch,
auto-logon and scheduled-task setup, start, and clean stop. Its acceptance is
end to end, because only a client on the user's PC crossing the internet
exercises the NSG, the Windows Firewall rule, and the auto-logon start together:
a Release client built with `ConnectClientToHostedServer.md`'s IP connects
through the Remote Server button and plays, then the scripts stop and restart
the server and the world resumes from the autosave.

### How the server reaches its final autosave

What Microsoft documents:

- The Deallocate REST operation (behind `az vm deallocate`) says only that it
  "Shuts down the virtual machine and releases the compute resources"
  (https://learn.microsoft.com/en-us/rest/api/compute/virtual-machines/deallocate).
  It offers `forceDeallocate` but documents no guest notification and no time
  limit.
- Power Off documents `skipShutdown`, "The parameter to request non-graceful VM
  shutdown ... Default value for this flag is false"
  (https://learn.microsoft.com/en-us/rest/api/compute/virtual-machines/power-off).
  That describes Power Off, not Deallocate.
- The auto-shutdown page says only that it can "reduce costs by shutting down
  the VMs"
  (https://learn.microsoft.com/en-us/azure/virtual-machines/auto-shutdown-vm).

No Microsoft primary source states that deallocation or auto-shutdown delivers
`WM_ENDSESSION` to the interactive session, or within what time. `WM_ENDSESSION`
itself allows termination as soon as the handler returns
(https://learn.microsoft.com/en-us/windows/win32/shutdown/wm-endsession). This
Plan therefore does not rely on the guest shutdown for a scripted stop:

- Scripted stop: `Stop-ServerVm.ps1` first sends the agent `quit` command over
  loopback on the VM. It waits for the server process to exit, which happens
  after its post-loop `FinalAutosave()` in `Engine/Source/Main.cpp`. Only then
  does it deallocate.
- Nightly 23:00 US Eastern scheduled deallocate (the `/deploy-server` schedule
  workflow): no script runs. The server's `WM_ENDSESSION` handler saves if
  Windows delivers that message. Otherwise the loss is bounded by the hourly
  periodic autosave (`kAutosaveInterval`,
  `Engine/Source/File/ServerSaveLoad.h:20`). The acceptance below observes which
  case happens once, and records it.

Agent wire format, from `Engine/Source/Agent/AgentCommandServer.cpp`:

- A request is a 4-byte little-endian length followed by that many bytes of
  UTF-8 JSON (`:193-208`). The response uses the same framing (`:539-541`).
- The envelope keys are `cmd`, `params`, and `id`; any other key is rejected
  (`:361-368`). The response carries `ok` and `result` (`:318-319`).
- `quit` takes no parameters and sets `gbQuit`
  (`Engine/Source/Agent/AgentCommandsShared.cpp:107-111`).

The VM-side stop script speaks this framing with `System.Net.Sockets.TcpClient`.
Deploying `Tools/AgentHarness` is not an option: its socket commands require
repository harness-ownership tokens (`Tools/AgentHarness/AGENTS.md`), which do
not exist on the VM.

### VM layout and launch

| Path on the VM | Holds | Writable by `beserver` |
| --- | --- | --- |
| `C:\BrokenEngine\Server\BrokenEngineSandboxServer.exe` | Release server | no |
| `C:\BrokenEngine\Server\Data\Islands.manifest`, `Islands.pack`, `Model.manifest`, `Model.pack`, `HitShape.manifest`, `HitShape.pack` | the only data the server opens (`Engine/Source/File/PackChunks.cpp:89-98,312-330`) | no |
| `C:\BrokenEngine\State\` | `--app-data-directory`. The server appends `Broken Engine Sandbox Server\`, giving `ServerAutosave.save`, its timestamped backups, crash reports, and `GitHubCrashReportToken.txt` | yes (Modify), except the token file, which `beserver` can only read |
| `C:\BrokenEngine\Logs\` | one log per launch, `server-<yyyyMMdd-HHmmss UTC>.log` | yes (Modify) |
| `C:\BrokenEngine\Scripts\` | the VM-side scripts | no |

The deploy set is the exe plus `Data\Islands.manifest`, `Data\Islands.pack`,
`Data\Model.manifest`, `Data\Model.pack`, `Data\HitShape.manifest`, and
`Data\HitShape.pack`, nothing else, because those six are the only data files
the server opens. The launch pins `--app-data-directory`
to a fixed VM path, because by default the server writes its saves and crash
reports under the launching account's roaming AppData (gap G5,
`Engine/Source/File/FileManager.cpp:132-152`).

`Start-Server.ps1` creates `C:\BrokenEngine\Logs` if it is absent and names each
log per launch, because `--log-file` does not create its parent and truncates an
existing file (gap G7, `Common/Log/Log.cpp:72-81`). It then starts the server
with `Start-Process`, working directory `C:\BrokenEngine\Server`, and this
command line:

`BrokenEngineSandboxServer.exe --data-directory C:\BrokenEngine\Server\Data --app-data-directory C:\BrokenEngine\State --log-file C:\BrokenEngine\Logs\server-<stamp>.log --agent-port 27100`

`Start-Server.ps1` exits without waiting on the server process. Not waiting is
the simplest consistent choice: the scheduled task then ends at once, so no task
setting acts on the running server, and a repeated start reaches the server's
own single-instance check, which exits without a dialog under `--agent-port`
(`Main.cpp:897-902`).

- `--data-directory` and `--app-data-directory` must be absolute existing
  directories (`Engine/Source/LaunchOptions.cpp:68-140`).
  `Initialize-ServerHost.ps1` creates both.
- `--loopback-only` is omitted, so the game port binds all IPv4 interfaces
  (`Engine/Source/Network/Server/Server.cpp:37`).
- The game port is fixed at UDP 27015 (`kiDefaultPort`,
  `Engine/Source/Network/NetworkProtocol.h:69`).
- This Plan chooses agent port 27100. `Start-Server.ps1` and `Stop-Server.ps1`
  each name it, and `SKILL.md` documents it.
- The deployed launch keeps the `HIGH_PRIORITY_CLASS` the server sets on itself
  (`Main.cpp:905`), with no override.

### Accounts, auto-logon, and the scheduled task

- `beadmin` is the administrator from `CreateAzureServerVm.md`, used by SSH and
  the user's RDP.
- `beserver` is a dedicated local non-administrator account, a member of
  `Users`. `Initialize-ServerHost.ps1` creates it with a random 32-character
  password from `System.Security.Cryptography.RandomNumberGenerator` that meets
  Windows complexity rules. The password never leaves the VM and is never
  printed.
- Auto-logon: set `AutoAdminLogon` `1`, `DefaultUserName` `beserver`, and
  `DefaultPassword` under
  `HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon`
  (https://learn.microsoft.com/en-us/troubleshoot/windows-server/user-profiles-and-logon/turn-on-automatic-logon).
  That page warns that the password "is stored in the registry in plain text",
  remotely readable by Authenticated Users. This Plan accepts that because the
  account is non-administrative and used only for this, and because the NSG
  admits remote-administration ports only from the user's IP. The same page
  notes that an interactive console logon by a different user rewrites
  `DefaultUserName`, so `SKILL.md` tells the user to RDP as `beadmin` in a
  normal session, never `mstsc /admin`.
- Scheduled task `BrokenEngineServer`:
  - Trigger `New-ScheduledTaskTrigger -AtLogOn -User beserver`.
  - Principal
    `New-ScheduledTaskPrincipal -UserId beserver -LogonType Interactive`, so it
    runs in the auto-logon desktop session.
  - Action
    `powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File C:\BrokenEngine\Scripts\Start-Server.ps1`.
    `Bypass` appears only in this VM task action, never in a repository
    invocation. The reason is that `about_Execution_Policies` warns "during sign
    on, a PowerShell logon script could start execution before the Windows
    Desktop is ready", which fails the `RemoteSigned` zone check, and "Using an
    execution policy of **ByPass** or **AllSigned** doesn't require a Zone
    check".
  - Default settings, with no `New-ScheduledTaskSettingsSet` overrides. The task
    ends when `Start-Server.ps1` returns, so neither the default three-day
    execution time limit nor the multiple-instances policy applies to the
    running server.
  - `Publish-Server.ps1` also starts the task on demand, after it has stopped
    any running server.
- Windows Firewall: create `BrokenEngine-Game-UDP`, an inbound Allow rule for
  UDP local port 27015,
  `-Program C:\BrokenEngine\Server\BrokenEngineSandboxServer.exe`,
  `-Profile Any`. Remove any existing rule of that name first. The rule must
  exist before the first launch, because when no allow rule exists the user is
  prompted, and "If the user isn't a local admin and they are prompted, block
  rules are created. It doesn't matter what option is selected"
  (https://learn.microsoft.com/en-us/windows/security/operating-system-security/network-security/windows-firewall/rules).
  `beserver` is not an admin. The NSG remains the outer filter.
- Also create `BrokenEngine-Monitor-TCP`, an inbound Allow rule for TCP local
  port 27017 with the same server `-Program` and `-Profile Any`; remove any
  existing rule of that name before recreation. The NSG admits this port only
  from the user's current public IPv4. Do not expose agent port 27100 through
  either filter.

### Channels to the VM

- Bootstrap through `az vm run-command invoke --command-id RunPowerShellScript`,
  which needs no inbound port. Per
  https://learn.microsoft.com/en-us/azure/virtual-machines/windows/run-command
  it runs "as System", one script at a time, with output limited to the last
  4,096 bytes.
- Everything after bootstrap, including the file copy, uses the user's PC's
  built-in OpenSSH client (`ssh`, `scp`) against the OpenSSH Server. This Plan
  chooses that transport because it installs nothing on either side and the NSG
  already admits TCP 22 from the user's IP. Microsoft documents that OpenSSH
  Server, "Beginning with Windows Server 2025 ... is now installed by default"
  and is enabled with `Start-Service sshd` and
  `Set-Service -Name sshd -StartupType 'Automatic'`
  (https://learn.microsoft.com/en-us/windows-server/administration/openssh/openssh_install_firstuse).
- Key authentication: the local scripts run unattended and cannot type a
  password. `Initialize-ServerVm.ps1` therefore creates
  `$HOME\.ssh\brokenengine-server` (`ssh-keygen -t ed25519 -N ""`) when absent.
  The bootstrap writes its public key to
  `C:\ProgramData\ssh\administrators_authorized_keys` and sets that file's ACL
  with `icacls ... /inheritance:r /grant "*S-1-5-32-544:F" /grant "SYSTEM:F"`,
  as
  https://learn.microsoft.com/en-us/windows-server/administration/openssh/openssh_keymanagement
  prescribes for administrator accounts.
- Every `ssh`/`scp` call passes
  `-i <key> -o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=accept-new -o UserKnownHostsFile=$HOME\.ssh\brokenengine-server_known_hosts`.
  The remote shell is `cmd.exe`, so remote steps run as
  `powershell -NoProfile -File C:\BrokenEngine\Scripts\<script>.ps1`.
- Each local script reads the VM's address from Azure:
  `az network public-ip show -g brokenengine-server-rg -n brokenengine-server-ip --query ipAddress -o tsv`.
  No script stores a copy.

### Script set

Local scripts run on the user's PC in PowerShell 7 with
`pwsh -NoProfile -NonInteractive -File .agents/skills/deploy-server/scripts/<name>.ps1`.
Each prints one JSON result object in the repository's script result envelope
(`schemaVersion`, `status`, `code`, `message`), and each first requires
`az account show` to succeed, otherwise its message tells the user to run
`! az login`.

- `Initialize-ServerVm.ps1`, one-time and safe to rerun:
  1. If the VM is deallocated, run the `/deploy-server` `SKILL.md` turn-back-on
     `az rest` call that enables the schedule workflow, then `az vm start`.
  2. Create the SSH key.
  3. Run `scripts/vm/Initialize-ServerHost.ps1` through run-command, with the
     public key as a parameter.
  4. `az vm restart`, so auto-logon takes effect.
  5. Poll over SSH, for up to 10 minutes, until `query user` lists an active
     `beserver` session.
- `Publish-Server.ps1`:
  1. Require the VM to be running.
  2. Resolve `BrokenEngineSandboxServer.exe` from the session worktree's
     `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/Output/`. Resolve
     `Islands.manifest`, `Islands.pack`, `Model.manifest`, `Model.pack`,
     `HitShape.manifest`, and `HitShape.pack` from the primary checkout's
     `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/Output/Data/`,
     which is the Shared data both Release builds consume
     (`.agents/skills/compile/references/runtime-data-mode.md`
     `## Mode selection`). The primary root is the parent of
     `git rev-parse --path-format=absolute --git-common-dir`.
  3. If `BrokenEngineSandboxServer` is running on the VM, run `Stop-Server.ps1`
     over SSH and fail if it fails.
  4. `scp` the VM-side scripts to `C:\BrokenEngine\Scripts\`, the exe to
     `C:\BrokenEngine\Server\`, and the six data files to
     `C:\BrokenEngine\Server\Data\`.
  5. Copy the GitHub token. This mirrors the `admin-password.txt` handling in
     `/deploy-server` `SKILL.md` `## Inputs`. The token file is
     `%LOCALAPPDATA%\BrokenEngine\DeployServer\GitHubCrashReportToken.txt`,
     which the user creates on their PC.
     - When the file is absent, skip this step. Report that no token was copied
       and that any token already on the VM is unchanged.
     - Otherwise, over SSH, create
       `C:\BrokenEngine\State\Broken Engine Sandbox Server\` when it is absent,
       then `scp` the file into it.
     - Then set the copy's ACL over SSH. Author's recommendation:
       `icacls <file> /inheritance:r /grant "beserver:R" /grant "*S-1-5-32-544:F" /grant "SYSTEM:F"`.
       With that ACL, `beserver` is the only non-administrator account that can
       read the file, and administrators can still replace it on a later
       publish.
     - Only after the copy and the ACL both succeed, delete the local file
       (`Remove-Item -LiteralPath`). Never print the token.
     - The step runs before the start below, because the server reads the token
       once, at startup.
  6. Copy the monitor secret from
     `%APPDATA%\ServerMonitor\ServerMonitorSecret.txt` on the user's PC to
     `C:\BrokenEngine\State\Broken Engine Sandbox Server\ServerMonitorSecret.txt`
     over SSH/scp, creating the destination folder when absent. Apply the same
     token-file ACL: `beserver` read, Administrators and SYSTEM full control,
     with inherited access removed. Never print the secret, and keep the local
     file because the PC's monitor reads it. If the local file is absent, skip
     only this copy and report that no secret was copied and any existing VM
     secret is unchanged. Complete the copy and ACL before starting the server,
     which reads the secret once at startup.
  7. Run `schtasks /Run /TN BrokenEngineServer` over SSH.
  8. Poll for up to 5 minutes until `Get-NetUDPEndpoint -LocalPort 27015` is
     owned by the server process.
- `Start-ServerVm.ps1`: the `/deploy-server` `SKILL.md` turn-back-on `az rest`
  call that enables the schedule workflow, then `az vm start`, then poll over
  SSH for up to 10 minutes, retrying while `sshd` comes up, until the server
  process owns UDP 27015. It reports the newest log file name.
- `Stop-ServerVm.ps1`:
  1. If the VM is already deallocated, report that and exit successfully.
  2. Otherwise run `Stop-Server.ps1` over SSH, then `az vm deallocate`.
  3. If `Stop-Server.ps1` fails, do not deallocate. Exit with a code whose
     message gives the raw `az vm deallocate` command from `SKILL.md` for the
     user to choose.
  4. Report `ServerAutosave.save`'s `LastWriteTimeUtc` and the final power
     state.

VM-side scripts are copied to `C:\BrokenEngine\Scripts\` and run by Windows
PowerShell 5.1, "the version of PowerShell that ships in Windows"
(https://learn.microsoft.com/en-us/powershell/scripting/what-is-windows-powershell).
PowerShell 7 is not on the image, and installing it would add a download step
for three short scripts. They must therefore use only Windows PowerShell 5.1
syntax and cmdlets. That is a deliberate exception to the repository's
PowerShell 7 default, and `SKILL.md` states it. Over SSH, Windows Server's
default `RemoteSigned` execution policy runs them, because only downloads marked
as coming from the internet need a signature and scp adds no such mark
(https://learn.microsoft.com/en-us/powershell/module/microsoft.powershell.core/about/about_execution_policies).
The logon task is the one exception, explained above.

- `vm/Initialize-ServerHost.ps1` runs as SYSTEM through run-command and is safe
  to rerun. It:
  - enables `sshd` and installs the administrator key;
  - creates the five directories and their `beserver` ACLs;
  - creates or resets `beserver` and adds it to `Users`;
  - writes the Winlogon values;
  - recreates both firewall rules;
  - registers the scheduled task with `-Force`.
- `vm/Start-Server.ps1`: the launch above.
- `vm/Stop-Server.ps1`:
  1. If no `BrokenEngineSandboxServer` process exists, exit `0`.
  2. Otherwise connect to `127.0.0.1:27100`, send
     `{"cmd":"quit","params":{},"id":1}` in the framing above, and read the
     response for up to 10 s. The response is informative only.
  3. `Wait-Process` for up to 120 s. Exit `0` when the process has exited,
     otherwise `1`.
  4. Print `ServerAutosave.save`'s `LastWriteTimeUtc`.

`SKILL.md` gains these operations, the optional token and monitor-secret files
in `## Inputs`, the explicit user confirmation before any step that starts the
VM (it bills $0.193/hour while running, `references/azure-facts.md`), the RDP
note, and the agent port. It states that the monitor secret is retained locally
and never printed. `references/azure-facts.md` gains a
`## Nightly scheduled deallocate` section stating the verified shutdown behavior
and loss bound below, without a dated execution narrative.

Risk tier: Tier 2. This is tool behavior inside one skill. No repository runtime
surface changes: no C++, wire, save, determinism, or threading change, and the
server's trust rules are untouched. `CreateAzureServerVm.md` owns public UDP
27015 and user-IP-only TCP 27017 exposure. This Plan adds the matching VM-side
firewall rules and secret copy; the secret/bind contract and ENet protocol
remain unchanged.

## Critical files

- `.agents/skills/deploy-server/SKILL.md`, `references/azure-facts.md`
- `.agents/skills/deploy-server/scripts/Initialize-ServerVm.ps1`,
  `Publish-Server.ps1`, `Start-ServerVm.ps1`, `Stop-ServerVm.ps1` (new)
- `.agents/skills/deploy-server/scripts/vm/Initialize-ServerHost.ps1`,
  `Start-Server.ps1`, `Stop-Server.ps1` (new)

## In scope

- The seven new scripts above, including both firewall rules and monitor-secret
  copy/ACL handling, and the `SKILL.md` and `references/azure-facts.md`
  additions named in the Design.
- Configuring the existing VM, deploying to it, starting it, and stopping it,
  all after the user's explicit confirmation.

## Out of scope

- Any C++ change, any change to the `/deploy-server` provisioning template under
  `assets/` or the Azure resources it created, and any other Plan.
- A Debug or Profile server deployment, PDB deployment, and Visual Studio remote
  debugging.
- Running the server as a Windows service. A non-interactive "run whether user
  is logged on or not" task. Re-asserting `DefaultUserName` after a console
  logon.
- Creating or rotating the GitHub token or monitor secret, and posting a test
  issue.
- Minidumps (gap G10), pruning autosave backups (gap G6) or logs, and copying
  autosaves off the VM.
- Deploying Local-mode (changed) island data. Changed islands invalidate the
  autosave, and the server then starts a fresh world
  (`Projects/BrokenEngineSandbox/Source/Game.cpp:28-31`).
- Installing PowerShell 7 on the VM, changing the Azure guest patch mode, IPv6,
  DNS names, Dev/Test pricing, Azure Bastion, and load testing.

## Acceptance criteria

1. `/external-skill-creator` validation of `.agents/skills/deploy-server/`
   passes.
2. `/compile` builds `BrokenEngineSandbox` client and server `Release|x64` with
   Shared data.
3. The executor confirms sign-in (`az account show`, otherwise asks the user for
   `! az login`). The executor tells the user that the next steps start the VM
   at $0.193/hour, and proceeds only on an explicit yes.
4. `Initialize-ServerVm.ps1` succeeds, and `query user` over SSH shows an active
   `beserver` session after the restart.
5. `Publish-Server.ps1` succeeds, and over SSH:
   - `Get-NetUDPEndpoint -LocalPort 27015` is owned by
     `BrokenEngineSandboxServer`;
   - `C:\BrokenEngine\Server` holds exactly the exe and `Data\Islands.manifest`,
     `Data\Islands.pack`, `Data\Model.manifest`, `Data\Model.pack`,
     `Data\HitShape.manifest`, and `Data\HitShape.pack`;
   - `Get-NetFirewallRule -Name BrokenEngine-Game-UDP` is enabled with action
     Allow;
   - `Get-NetFirewallRule -Name BrokenEngine-Monitor-TCP` is enabled with action
     Allow, TCP local port 27017, the server program, and every profile;
   - no enabled inbound Block rule names the server exe;
   - a `server-*.log` exists;
   - when the user supplied the token file,
     `C:\BrokenEngine\State\Broken Engine Sandbox Server\GitHubCrashReportToken.txt`
     exists, `icacls` lists only `beserver` (read), Administrators, and SYSTEM,
     the local file is gone, and the newest `server-*.log` has the
     `CrashReportPoster` posting-enabled line.
   - when the user supplied the monitor secret, the VM's
     `ServerMonitorSecret.txt` exists with only `beserver` (read),
     Administrators, and SYSTEM in its ACL, the local secret still exists, no
     output reveals its contents, and the newest `server-*.log` contains
     `ServerMonitorHost listening on 0.0.0.0:27017 (secret required)`; when
     absent, the publish result reports the skipped copy and any existing VM
     secret remains unchanged.
6. The executor gives the user the exact command to start the Release client:
   the session worktree's
   `Projects\BrokenEngineSandbox\Platforms\VisualStudio2026\Output\BrokenEngineSandbox.exe`
   with `--data-directory` set to the primary checkout's `...\Output\Data`. The
   user starts it on their PC, clicks `REMOTE SERVER`, connects, plays for at
   least a few minutes (spawn, move a fleet), and confirms in their own message.
7. `Stop-ServerVm.ps1` succeeds. It reports the server process exited after
   `quit`, a `ServerAutosave.save` `LastWriteTimeUtc` later than the moment it
   sent `quit`, and `PowerState/deallocated`.
8. `Start-ServerVm.ps1` succeeds with no RDP session and no manual step on the
   VM. It reports a new log file while the previous one still exists. The user
   reconnects through `REMOTE SERVER` and confirms the world resumed where they
   left it (their units where they were).
9. Scheduled deallocate observation (the 23:00 US Eastern schedule calls the
   same Deallocate operation as `az vm deallocate`):
   1. With the server running, run the raw `az vm deallocate` command from
      `SKILL.md` without `Stop-Server.ps1`, and record the final power state
      from `az vm get-instance-view`.
   2. Start the VM with `Start-ServerVm.ps1`. Record whether
      `ServerAutosave.save`'s `LastWriteTimeUtc` falls within the deallocate
      window, and whether the previous log contains
      `WM_ENDSESSION: final autosave`.
   3. Write the resulting shutdown guarantee in `references/azure-facts.md`
      `## Nightly scheduled deallocate`. Either outcome is acceptable. State the
      resulting loss bound: none, or up to one `kAutosaveInterval`; keep
      execution observations as verification evidence rather than repository
      history.
10. The VM ends deallocated, by `Stop-ServerVm.ps1`.
