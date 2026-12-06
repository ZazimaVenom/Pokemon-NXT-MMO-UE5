# Three-process native gameplay acceptance

**Execution status: NOT RUN in the authoring workspace.** Unreal Engine 5.8,
Windows and PowerShell are unavailable here. The driver and runner must be built
and run on the target machine before these scenarios can be called passing.
This is an automated native gameplay check, not a substitute for visual review,
public networking, packet capture, crash recovery or capacity testing.

## Run

Use a Windows UE 5.8 C++ project with this plugin installed at
`<Project>/Plugins/PokemonNXT`. First run `Tools/SetupProject.ps1` from this plugin
version to build the native code, run Automation tests and import both maps.
Close that project's editor. Run PowerShell 5.1 or newer:

```powershell
& 'D:\NXT\PokemonNXTGame\Plugins\PokemonNXT\Tools\RunLiveAcceptance.ps1' `
  -EngineRoot 'C:\Program Files\Epic Games\UE_5.8' `
  -Project 'D:\NXT\PokemonNXTGame\PokemonNXTGame.uproject' `
  -OutputRoot 'D:\NXT-Live-Acceptance'
if ($LASTEXITCODE -ne 0) { throw 'Native live acceptance failed; inspect its retained reports and logs.' }
```

| Option | Default | Meaning |
| --- | --- | --- |
| `EngineRoot` | Required | UE 5.8 installation with `UnrealEditor.exe` |
| `Project` | Required | Prepared C++ `.uproject`, with current Development Editor plugin DLL |
| `OutputRoot` | System temp directory, `PokemonNXTLiveAcceptance` | Parent for a unique evidence/disposable-project directory; must be outside the source project |
| `Port` | `17777` | Loopback UDP port, range 1024–65535; must be free |
| `RivalCount` | `0` | Native persistent-rival setting, range 0–5000; the driver verifies the configured population |
| `TimeoutSeconds` | `600` | Native role deadline, range 120–900; runner adds 30 seconds for shutdown |

The runner does not build or import. It requires both imported map packages under
`/Game`, respects their `MainMenuMap` and `OpenWorldMap` values from
`Config/DefaultGame.ini`, and fails if either `.umap` is missing. It does not
change firewall rules, configure a router or bind to a public interface. It starts
three real `UnrealEditor.exe -game` processes: a listen host, `client_a`, and
`client_b`. Each displays a small game window with native UI; gameplay actions
are driven through the same native session/controller APIs that the UI calls.
Sound is disabled for this run; this check does not audition playback.

## Isolation and authority

Every invocation creates `<OutputRoot>/<timestamp>_<run-id>/Project`, preserving
the original `.uproject` filename so existing Editor modules can load. It copies
the descriptor and Config, reuses Content, Plugins, Binaries and Source through
Windows junctions when those directories exist, and creates a new physical
`Saved` directory. The source project's Saved directory is never read, copied or
linked. Only the isolated config receives the test's loopback address, port,
registration and rival settings. The runner keeps the player cap at 100; this
three-process scenario does not establish 100-player capacity. All three processes
share this isolated Project/Saved location. The test does not attribute individual
disk writes to clients versus host and does not prove host-only account write
isolation; that remains a separate acceptance check.

The development-only driver verifies its run marker, isolated project and Saved
paths before starting account operations. It is excluded from Shipping builds.
The host uses the normal local-host connection path. Clients use the loopback
address from their isolated Project Settings and connect through ordinary Unreal
networking without a fingerprint. Registration,
login, movement, social messages, duel choices, trade, saves and reconnects all
use normal session/controller methods and server RPCs. There is no HTTP account
endpoint, test-only auth bypass or injected `.sav` profile. Test accounts are
unique to the random run ID. Rendezvous JSON files coordinate the three test
processes; they do not grant account or gameplay authority.

The driver is intentionally scoped to a disposable local test. It refuses an
unmarked project or a public bind. The runner never kills by process name. On
failure or timeout it terminates only processes it started and their children.
It retains the entire run directory for diagnosis, including failures.

## Required observations

A successful run requires every named native check, not merely a living process
or a zero exit code.

| Role | Required native checks |
| --- | --- |
| All three | Isolated Saved location, initial main-menu world, real account creation, joined world, starter creature, walkable spawn, active map renderer/trainer camera, visible scene pixels |
| Host | Loopback listen, two remote authenticated accounts (`authenticated_remote_connections`), configured rival population, both clients completed |
| Each remote client | Project Settings endpoint (`configured_address_join`), direct authenticated connection (`authenticated_remote_connection`), server-authoritative movement, peer replication, chat receipt, a real duel turn and concession, clean post-duel state, committed trade, manual save, reconnect preserving identity |

The renderer checks require the correct regional home map, a walkable starting
tile, actual registered map/trainer components and an active local camera. The
runner captures a scene-only viewport image without Slate UI and checks its
central region for sufficient lit/colorful terrain. A black image, uniform clear
color, checkerboard placeholder or tiny avatar on black cannot pass merely
because the HUD is visible. This check detects missing scene content; it does
not replace a visual review of correct tiles, layering, animation or navigation.

The native `duel_restored` check requires an inactive battle with empty battle ID
and result, audio revision zero and no queued audio events after the duel. It
checks replicated state cleanup, not sound playback. The completed-PvE-then-PvP
regression still requires its separate manual scenario.

The native checks cover a small coordinated duel and trade. They do not prove all
combat rules, every UI route, trade crash recovery or game-content parity. The
runner also requires all three processes to exit with code 0, fresh reports with
the current run ID and matching roles, no failed/duplicate/absent required check,
and no engine error, assertion, ensure or crash marker in their Unreal logs.
Malformed or missing evidence fails closed. A failure is never converted into a
pass because the host remained alive.

## Retained evidence

Each run contains:

- `nxt-live-acceptance.json`: isolation marker, run ID, prepared project path,
  selected port/rival count, source-project reference and junction targets.
- `host.ready.json`: host readiness and the advertised loopback address.
- `host.status.json`, `client_a.status.json`, `client_b.status.json`: latest native
  phase/check state for diagnosis.
- One `<role>.result.json` per process: schema 1, run ID, role, `passed` or `failed`,
  message and completed checks shaped as `{ "name": "...", "passed": true }`.
- Per-role scene PNGs and their pixel-check evidence, plus Unreal, stdout and stderr logs.
- `processes.json`: owned PIDs, start times, exit codes, sampled working/private
  memory and peak observations. These are process measurements, not frame-time
  or bandwidth acceptance.
- `summary.json`: the runner's final `passed`/`failed` result with scope
  `three-process-loopback-native-smoke`; success includes all native role reports.
- The isolated project's Saved state for account/rival diagnosis and the engine
  `Build.version` used for the run.

The script exits 0 only after all required observations and clean exits. It exits
1 on failure. The presence of this documentation, source code, a started window
or a partial report does not establish success.

**Cleanup:** no automatic directory deletion is performed. The retained Project
contains junctions to original content and build trees. Remove those junctions
themselves before deleting the disposable tree; do not use a cleanup tool that
recursively follows them into the source project. Preserve evidence until any
failure has been investigated.

## Remaining acceptance

Run the explicit gates in `ACCEPTANCE_TESTS.md` for polished rendering/UI input,
public IP/domain/subdomain access, credential-envelope checks, host restart/recovery,
trade crash injection, packaged client/server operation, 100 authenticated players
and at least six hours with 5000 rivals. `-RivalCount 5000` only exercises that
population during this bounded scenario; it is not a long-session or 100-player
load result. Shipping builds intentionally cannot run this development driver.
