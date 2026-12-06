# Unreal Engine 5.8 acceptance procedure

**Status: NOT EXECUTED in Unreal.** This distribution was authored without an
installed Unreal Engine toolchain. Source/data checks are recorded separately in
`STATIC_VERIFICATION.json`. Passing that Python check does not establish a
working editor build, packaged game, secure public deployment, mechanical parity,
100-player capacity, or 5,000-rival performance. Do not mark this build production
ready until the applicable gates below have actual evidence.

Keep each run's engine `Build.version`, Git/source ZIP hashes, machine CPU/RAM/GPU,
compiler version, configuration, logs, screenshots and failures together. Use a
fresh test world; never run corruption or failure injection against live accounts.
Do not include account `.sav` files, host private keys, passwords or auth responses
in publicly shared test evidence.

`Tools/BuildGame.ps1` now automates creation/resume, the real engine build/native tests, import, three-process loopback smoke and Development packaging. See `BUILD_GAME.md`. The automation is supplied but has not run here; all remaining manual/extended gates below still apply.

## 1. Validate the distribution

Extract the complete plugin ZIP, including its `PokemonNXT` folder.
From PowerShell in that plugin directory:

```powershell
py -3 .\Tools\verify_package.py --report .\Docs\STATIC_VERIFICATION.json
if ($LASTEXITCODE -ne 0) { throw 'Distribution integrity failed.' }
```

Required result: every supplied source asset is present and matches its recorded
SHA-256; all 959 map masks have matching dimensions; the imported collision
rectangle union exactly equals the source collision mask; asset references and
package names resolve; module rules and reflected-header include ordering pass.
The 959 catalog records include **951 maps marked playable by the original
source**. Catalog coverage must not be mistaken for unrestricted gameplay access.

## 0.4.3 existing-project repair

After replacing the plugin, run `RebuildPlugin.cmd` and let both the Editor build
and world-content repair succeed before play. This regenerates the sprite-material
graphs and repairs existing map render references; a source/DLL update alone does
not alter old generated assets. Retain the repair report and its package backup
path. Do not delete account saves or the project's Content folder.

For the reported black-world regression, enter each region's home as a new and
existing trainer, verify ground/overlay/object sprites and the trainer are visible,
walk through a map transition, reopen/close a panel with Escape, then save/leave
and relog. Run the live scene-only screenshot checks in `LiveAcceptance.md` as
well as human visual inspection; a visible HUD alone is insufficient evidence.

## 2. Compile with the real engine

Install UE 5.8 and its supported Windows C++ toolchain first. A dedicated server
target normally requires an engine distribution/source build that supports server
targets. The scripts do not download Unreal or accept its license for you.

Use an empty project destination. Adjust these three paths for the machine:

```powershell
$NxtEngine = 'C:\Program Files\Epic Games\UE_5.8'
$NxtPlugin = 'D:\NXT\PokemonNXT'
$NxtProjectDir = 'D:\NXT\PokemonNXTGame'
& "$NxtPlugin\Tools\NewProject.ps1" -EngineRoot $NxtEngine -Destination $NxtProjectDir
```

The generated project is `PokemonNXTGame.uproject`. To rerun an editor build after
fixes, without trying to recreate that project:

```powershell
$NxtProject = "$NxtProjectDir\PokemonNXTGame.uproject"
& "$NxtEngine\Engine\Build\BatchFiles\Build.bat" PokemonNXTGameEditor Win64 Development $NxtProject -WaitMutex
if ($LASTEXITCODE -ne 0) { throw 'Editor compilation failed.' }
& "$NxtEngine\Engine\Binaries\Win64\UnrealEditor.exe" $NxtProject
```

Required evidence: successful UHT and C++ compilation with no missing module,
OpenSSL, generated-header, unresolved-symbol or dependency errors. A source tree
inspection is not a substitute. Record and repair compiler diagnostics before
continuing.

The automated build/native-test wrapper is `Tools/ValidateUnreal.ps1`; see
`UNREAL_VALIDATION.md`. Its script is supplied but was not executed here.

## 3. Import and configure once, then reimport

1. In the editor run **Tools > Pokemon NXT > Import and Set Up**.
2. Wait for import/shader work to finish. Save all generated content. Capture the
   Output Log and count generated assets. Check failure messages individually;
   a completed menu action does not mean every texture or audio clip imported.
3. Open `/Game/PokemonNXT/Maps/MainMenu` and
   `/Game/PokemonNXT/Maps/OpenWorld`; confirm their assigned native GameModes.
4. Check Project Settings > Plugins > Pokemon NXT. Record server name, public
   hostname, UDP game port, bind address, direct host address, player cap,
   rival count, save intervals, world scale/camera and gameplay settings.
5. Confirm the default playable map is MainMenu, with login, account creation,
   join and host/admin controls in native Unreal UI. A browser or HTTP account
   endpoint fails this requirement.
6. Run setup again. Confirm no duplicate actors, imported asset name changes,
   source corruption or lost unrelated project settings. Restart the editor and
   confirm generated content/settings persist.

Check source-art transparency, nearest-neighbor pixel appearance, orientation,
player/follower draw order and overlay occlusion in towns, caves, interiors and
water maps. Verify native UI at 1280×720, 1920×1080 and 3840×2160 with UI scaling.

## 4. Cook and package

After successful import and Save All:

```powershell
& "$NxtPlugin\Tools\PackageGame.ps1" -EngineRoot $NxtEngine -Project $NxtProject -Output 'D:\NXT\BuildClient'
if ($LASTEXITCODE -ne 0) { throw 'Client packaging failed.' }
& "$NxtPlugin\Tools\PackageGame.ps1" -EngineRoot $NxtEngine -Project $NxtProject -Output 'D:\NXT\BuildServer' -DedicatedServer
if ($LASTEXITCODE -ne 0) { throw 'Server packaging failed.' }
```

Inspect cook/stage logs for missing asset references, dropped maps, unsupported
audio, lost JSON data or developer-only dependencies. Copy the packaged client
to a second Windows machine that has neither the source tree nor Unreal Editor.
It must start from MainMenu without Python, the old NXT HTTP/WebSocket server,
MySQL, source-only assets, absolute development paths or an original ROM.

## 5. Separate-process host and two clients

For an already built/imported project, `Tools/RunLiveAcceptance.ps1 -EngineRoot $NxtEngine -Project $NxtProject` exercises a real listen host and two clients in an isolated disposable project. See `LiveAcceptance.md` for asserted scenarios and exclusions. The following two-machine, dedicated and adversarial cases extend that smoke run.

Use separate processes; a single-process PIE test does not cover network travel
or independent filesystem isolation. These commands start uncooked development
instances after the editor build and import:

```powershell
$NxtEditor = "$NxtEngine\Engine\Binaries\Win64\UnrealEditor.exe"
Start-Process $NxtEditor -ArgumentList @("`"$NxtProject`"", '/Game/PokemonNXT/Maps/OpenWorld', '-server', '-log', '-port=7777', '-MULTIHOME=0.0.0.0', '-abslog=D:\NXT\ServerTest.log')
Start-Process $NxtEditor -ArgumentList @("`"$NxtProject`"", '/Game/PokemonNXT/Maps/MainMenu', '-game', '-windowed', '-ResX=1280', '-ResY=720', '-log', '-abslog=D:\NXT\ClientATest.log')
Start-Process $NxtEditor -ArgumentList @("`"$NxtProject`"", '/Game/PokemonNXT/Maps/MainMenu', '-game', '-windowed', '-ResX=1280', '-ResY=720', '-log', '-abslog=D:\NXT\ClientBTest.log')
```

Then repeat with the packaged executables on distinct machines. Test listen-host
creation through the native main menu separately from dedicated-server startup.

| Test | Required observation |
|---|---|
| Fresh registration | Create two distinct accounts inside the game window; both appear at valid starter positions and receive only their own starter/state. |
| Host-only storage | Only the host's SaveGames directory gains authoritative account `.sav` files. Client folders contain no password verifier, host key or authoritative profile. |
| Relog/restart | Move and change legitimate state, save, disconnect, restart host and reconnect; identity/progress survive. |
| Simultaneous account login | Second login to an already active identity cannot duplicate the character or silently take over. |
| Invalid credentials | Wrong password, unknown username, malformed name and invalid registration fail without creating or overwriting saves. |
| Case handling | Name case variants resolve to the same account identity, with no duplicate files or traversal. |
| Authentication gate | Unauthenticated clients cannot move, battle, mutate inventory, read private profile data or become an admitted player. |
| Two-player replication | Players observe each other's validated position and appearance; private party/inventory/auth data remain owner-only. |
| Map transition | Walking through supported connections/warps changes the authoritative location and both clients' relevance correctly. |
| Join failures | Invalid host, DNS failure, wrong password, full server and disconnect return readable native UI errors without a hung menu. |

For domain/subdomain acceptance, configure a DNS A record that resolves to
the reachable host and use the same name in the client join setting. Forward or
permit the chosen **UDP game port** as required by the host's network. A DNS
record does not open NAT/firewall ports or create a public server directory.
Test one client outside the host LAN. Record successful IP, domain and subdomain
connections separately.

## 6. Authentication and authority adversarial acceptance

`.sav` is a persistence format, not an authentication or encryption guarantee.
The authoritative host must validate every gameplay intent. Distributing a
client never makes the host's private key trusted automatically.

Before remote registration/login, set the host address and port in Project
Settings; the game menu shows this server read-only. No host
fingerprint or encryption configuration is required. Test:

1. A direct join succeeds with no pin/key settings, including after migration
   from the old forced AES configuration. A malformed account challenge/key
   must be rejected before submitting an account response.
2. Capture an authentication response in an isolated test, replay it after
   success, after expiry and on another connection. Each replay must fail.
3. Modified-client calls with a forged username, account ID, save slot/path,
   inventory, money, creature result, map coordinates or host/admin action must
   not gain authority. The server must derive owner/session identity itself.
4. Attempt unauthenticated, out-of-sequence and high-frequency RPC calls. Record
   bounded pending authentication, CPU, memory and rejection behavior.
5. Corrupt, truncate and oversize *test copies* of account save files. Restart the
   host. It must reject invalid data or recover an explicitly validated bounded
   backup; it must not reset the account, report a successful login with empty
   state or overwrite the only recoverable copy.
6. Alter client-local files/profile variables. Reconnect. The host's actual
   authoritative state must be unchanged. Repeat while both clients are online.
7. Inspect server/client logs and packets for plaintext passwords, reusable
   verifiers, private host keys or inappropriate profile replication. Verify
   the account RSA envelope still protects credential responses. Standard
   gameplay packets are not encrypted by this plugin, and no packet-encryption
   handshake is required. Use the cases in NATIVE_ENCRYPTED_TRANSPORT.md.

These cases require an instrumented test client or debugger; no completed
penetration test is implied by this document.

## 7. Persistence failure and recovery

Use a disposable world copy and record the precise action and save generation.
Exercise permission-denied and full-disk failures, process termination during a
save, corrupt latest generation, interrupted registration and simultaneous
logout/shutdown while an asynchronous save is active. Perform faults at both
serialization and write-completion boundaries using a debugger/test harness.

Required outcomes: failed writes are visible to the operator; older durable state
is not overwritten by a stale async completion; failed registration is not
reported as successful; save failure cannot duplicate rewards; account writes
remain host-only; restart either recovers a validated durable state or fails
closed with a readable diagnostic. Record the actual data-loss window. Do not
claim atomic multi-account trade until its durable two-owner commit/recovery
protocol passes interruption tests before intent write, after intent durability,
after each account slot write, and before/after journal removal. A durable intent
represents a committed transaction: failures afterwards must block affected
accounts until idempotent replay completes, never let either owner trade again
from an old snapshot. Recovery must reject conflicting newer generations.

For rivals verify both record and global limits: at most 5,000 identities,
six active party members and at most 120 owned creatures per rival, with four
moves/PP entries per creature. All 5,000 rivals may retain their full individual
ownership allowance. Stable shards contain at most 100 rival identities each;
there are at most 50 current shard files. The native portable budget uses 2,048
UTF-8 bytes per creature, 1,024 bytes of rival metadata, a 246,904-byte maximum
individual record and a 25 MiB maximum shard file. The 32 MiB limit applies to
legacy single-file import, not the current complete population. Confirm the
native writer enforces per-record/per-shard bounds before treating them as proven
save limits. Restart while each shard/index replacement is interrupted; loading
must preserve valid current identities and fail closed on invalid records.
Only current state/cumulative scalar counters may persist. No battle logs,
activity feed, growing travel history or archived snapshots may accumulate.
Check that repeated successful saves overwrite each current shard and that
temporary files remain bounded. Corrupt data must not silently reset rivals.

## 8. Gameplay parity matrix

`BASELINE_INVENTORY.json` lists the source game's feature contracts and explicit
limits. Test each feature against the original accepted 0.6.12 build, using the
same input data and controlled RNG where possible. Imported catalogs are not
evidence that their executable mechanics were ported.

At minimum cover all 361 moves/effect families, status/PP/turn ordering,
Transform/Mimic temporary moves, experience/EVs/natures/evolution/learnsets,
capture balls, all supported item effects and source namespaces, owned
collections/PC, inventory trade atomicity, duels, 16 Gyms, regional encounters,
all six varieties, NPC services/dialogue, pickups, journal, Cut, Surf,
Sudowoodo, Kanto doors/lifts/fossils/Safari adaptations and dynamic portal returns.
Run per-character obstacle tests with two owners having different progression.

The rival comparison must include genuine wild battles, captures, party
identity, training/evolution, level-safe home-region travel, visible cohort
stability, autonomous progress with zero humans, ranked matches and persistent
human rivalry. Do not call a cosmetic roaming actor or a simplified simulator
equivalent to that baseline.

## 9. Capacity and six-hour bounded-save soak

Set PlayerCap to **100** and RivalCount to **5,000** in Project Settings. Save,
restart and verify the authoritative runtime reports those values. Separately
test rival counts 0, 1, 2,000 and 5,000, rejected values outside the range,
reduction/re-expansion and restart identity preservation.

Run 100 authenticated Unreal clients (or a real network-equivalent harness) for
at least six hours. A data generator or 100 fake in-memory player structs does
not establish multiplayer capacity. Include dense and dispersed populations,
active movement, battle, reconnection and idle periods; include a period with
zero humans to verify off-screen progress. Attempt a 101st admitted player.

Capture at one-minute intervals: host CPU/RSS, game-thread frame time, network
bandwidth, admitted/pending connections, active bot count, dirty/save queue
length, save duration, current shard/index bytes and file count. Use Unreal Insights
or Unreal's CSV profiler on the tested host. Record hardware and the agreed frame
time/network budget before the run; report measured results instead of assuming
a universal acceptable number.

At hours 1, 3 and 6 restart from the durable state and compare bot IDs, party IDs,
locations, levels, rating and cumulative counters. Account snapshots must remain
isolated. Delay a test save beyond five hours through instrumentation, resume it,
and confirm that only the bounded current snapshot is serialized—no accumulated
five-hour event archive. Also test normal short-interval autosave throughout.

Pass only when capacity admission is correct, memory/queue/file counts stabilize,
the explicit file bounds are never exceeded, save failures are handled, and no
host crash, identity loss, reward duplication, corruption or unbounded history
growth occurs. Preserve the six-hour trace; a short smoke test is insufficient.

## Results record

| Gate | Current status |
|---|---|
| Source/data integrity | See generated STATIC_VERIFICATION.json; rerun after merging ZIPs |
| UE5.8 UHT and C++ compilation | NOT EXECUTED |
| Editor import and reimport | NOT EXECUTED |
| Client/server cook and package | NOT EXECUTED |
| Two-machine network play and DNS join | NOT EXECUTED |
| Auth/authority adversarial tests | NOT EXECUTED |
| Persistence fault injection | NOT EXECUTED |
| Full 0.6.12 gameplay parity | NOT ESTABLISHED |
| 100 players / 5,000 rivals / six-hour soak | NOT EXECUTED |

## Portable regression checks (separate from Unreal acceptance)

These commands run on a host with Python 3 and GCC C++17:

```text
python3 Tools/test_gameplay_math.py
python3 Tools/test_native_battle.py
python3 Tools/test_audio_timeline.py
python3 Tools/test_rival_rules.py
python3 Tools/check_native_contracts.py
```

The battle test compiles the actual `NXTNativeBattle.cpp` and compares state
transitions with frozen outcomes produced by the original Python `Battle` class.
The immutable reference records include original source SHA-256 digests. Refresh
them only after a deliberate baseline review, using
`python3 Tools/test_native_battle.py --refresh-baseline PATH_TO_ORIGINAL_SOURCE`.
A changed expected result is not a fix for a native mismatch.

The rival test compiles the actual shared scheduler/ranking/stream-framing
header and tests fairness across 5,000 rivals, byte/chunk boundaries, escapes,
truncation, population/depth/size limits and capture reservations. It does not
execute Unreal's JSON object parser, filesystem replacement, SaveGame system,
replication or the game thread. The result files identify the tested source hashes
and preserve failures; only a PASS report for the delivered source counts.

The authoring workspace was checked on 2026-11-05: Linux x86_64, GCC 13.3 and
OpenSSL 3.0.13 were available; Unreal Editor, UnrealBuildTool, UHT, .NET, Windows
PowerShell and a Windows execution host were not available. No engine compilation,
import, cook, native Unreal automation, packaged play or multiplayer soak result
is implied by these portable checks.

Native audio import, routing, battle/result transitions and loop-boundary checks
are listed in `AUDIO_RUNTIME.md`; their Unreal execution is also NOT EXECUTED.


## Battle commit and two-client sequencing regressions

These checks are required in real UE 5.8 Editor or packaged sessions and are not
claimed as executed by the portable combat fixture suite. Run
`PokemonNXT.Gameplay.CommitAndHeldIdentity` before asset import; it uses transient
objects and has no dependency on imported textures or generated levels.

1. Connect two authenticated clients and start a trainer duel. Capture the same
   `BattleId` and `Turn` on both, queue both legal choices before either receives
   the peer's waiting view, and verify exactly one turn resolves. The second
   request must remain valid even if the first waiting view advanced its ordinary
   inventory revision. Each owner sees its own waiting state and relative winner.
2. Repeat with a deliberately stale turn or previous duel ID. The request must
   not spend PP, advance a turn or update a deadline; the requester receives the
   current duel view. Queue a duplicate choice for the same side and verify no
   second turn or reward is applied.
3. Let one player choose early and the other wait. Measure from the original
   turn deadline: the first choice must not grant extra time. At expiry the host
   fills only missing choices according to the source timeout rules. Repeat while
   sending invalid requests at the action-rate limit; this must not postpone the
   server timer. Verify the lock is cleared and the unchanged adventure party is
   restored after completion or disconnect.
4. Force a host profile-write failure for a wild turn, a final trainer victory
   and a newly started encounter. Verify durable and live HP, PP, Bag, prizes,
   badges, cooldown and engine RNG/choices return to their checkpoint. After the
   storage fault is removed, retry once and confirm no duplicate capture, EXP,
   prize or audio cue. This complements the in-memory Automation regression.
5. Test Repel's last protected movement step, then manual Search while standing
   still after Repel expires. Only that movement step is protected. A blocked
   manual search during an active Repel still starts the three-second encounter
   cooldown. Winning, fleeing and portal travel also start that cooldown.
6. Defeat the party after visiting a shared-interior Pokemon Center, then test an
   invalid saved Center and a missing shared-interior return entry. Recovery must
   preserve a usable exit in the valid case and fall back to the regional home in
   invalid cases. Final owner views show the healed party and correct location.
7. Challenge authored trainers with raw Johto held IDs and duplicate move slots
   (for example `johto_14_2:15`, member index 4). Verify all four authored slots,
   held effects, first-victory progression, ordinary rematch suppression and
   earned Vs. Seeker rewards. Check that EXP/level cues precede the single
   battle-end cue and a captured party member appears in the final owner view.

## Automated setup integrity regression — NOT EXECUTED

Run `Tools/SetupProject.ps1` against a disposable imported project. Replace one
expected texture asset with an asset of a different class at the same package
path, then rerun setup. It must return nonzero and its fresh report must show
`content_verified=false`; package-file existence alone must not pass. Repeat with
a truncated asset file. Restore the valid asset, rerun, and require the full typed
asset count plus all map actors. Verify an intentionally edited valid texture is
preserved. Perform asset replacements only in the disposable test copy.

Run `Tools/TestUnrealCommandLine.ps1` in Windows PowerShell 5.1 and PowerShell 7.
Then run actual build/tests/setup from a project path containing spaces and
parentheses. Confirm full ExecCmds execution and fresh reports at the exact paths.
Both PowerShell execution and Unreal command-line parsing remain unexecuted in
the authoring workspace.

## Post-duel audio restoration regression — NOT EXECUTED

Complete an ordinary wild or trainer battle, then complete a player duel. Verify the restored adventure profile has an inactive, empty battle identity and no stale adventure audio events. The duel result sound sequence must finish once without replaying the earlier adventure battle. Repeat with duel disconnect/cancellation. The live smoke harness checks empty post-duel battle state but does not set up the preceding adventure battle or verify audible playback.
