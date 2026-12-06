# Build, validate and package on Windows

`Tools/BuildGame.ps1` connects the supplied project generator, real Unreal build
and Automation tests, content importer, separate-process multiplayer smoke test,
and Development packaging into one fail-fast command. **This pipeline has not
been executed in the authoring environment.** Unreal Engine 5.8, Windows and its
supported C++ toolchain must already be installed.

For an existing project, see [Windows source rebuild](UPDATE_0_5_2.md) for the direct packaging command. For a new project, extract both full source ZIPs to the same folder, then run the following command.

```powershell
.\PokemonNXT\Tools\BuildGame.ps1 -EngineRoot 'C:\Program Files\Epic Games\UE_5.8' -Destination 'D:\Games\PokemonNXTGame'
```

The destination must be empty. The pipeline creates Game, Editor and Server
targets, copies the plugin, then runs:

1. Editor compilation and all required native Automation tests.
2. The unattended NXTSetup commandlet, which imports and verifies the bundled
   content and generated MainMenu/OpenWorld levels.
3. A loopback listen host plus two separate game clients, with fresh disposable
   accounts and real authentication, movement, replication, chat, duel, trade,
   save and relogin operations. See `LiveAcceptance.md` for exact assertions.
4. A cooked Development game package followed by a launch check. The matching game executable must create the login form, load the world data, return the unique marker and exit successfully.

Add `-DedicatedServer` to package the server too. The selected Unreal installation
must support server targets. This does not start a public host or change network
settings. `-RivalCount 5000` runs the short multiplayer test with that configured
rival population; it does not turn a short test into a capacity or soak result.
The default smoke count is zero so it isolates basic network/gameplay failures.

If a stage fails, fix its reported problem and resume the existing project:

```powershell
.\PokemonNXT\Tools\BuildGame.ps1 -EngineRoot 'C:\Program Files\Epic Games\UE_5.8' -Project 'D:\Games\PokemonNXTGame\PokemonNXTGame.uproject'
```

The existing-project path uses the plugin already installed in that project. It
uses the existing project plugin and prepares permanent Game and Editor targets for a content-only project. To install this update first, close the
editor and copy the updated plugin into that project's `Plugins/PokemonNXT` folder.
Remove the plugin's old `Binaries` and `Intermediate` folders before rebuilding.
Setup preserves valid imported assets/maps and verifies them again.
For this update, `RebuildPlugin.cmd` in the installed plugin builds the Editor
then runs `NXTSetup` to repair existing sprite materials and map references. It
detects the containing project and UE5.8 and cleans only plugin-generated build
folders. Account saves remain untouched. Existing generated map/material
packages are backed up before repair under `Saved/PokemonNXTRepairBackups`.
The old generated content must be repaired before playing; a DLL rebuild alone
cannot fix an already-saved material graph.

Each invocation creates a unique folder under the project's sibling
`PokemonNXTBuilds` directory. Use `-OutputRoot` to choose another location outside
both the project and plugin. The folder contains stage logs, engine/plugin
versions, the live test's evidence, package folders, and `build-summary.json`.
The pipeline returns a nonzero exit code on failure. No old result is reused as a
pass. Use `-TestPort` if the default loopback test port 17777 is occupied.

The live test retains a disposable project and its test accounts/host private
identity. Keep these local. Do not upload the whole output tree as diagnostics.
For a failed build, share only the failing stage log and `build-summary.json`
after checking them for private paths/data. Never share SaveGames or credentials.

A passing pipeline establishes only the listed build/import/smoke/package steps.
It does not judge UI/art/audio quality,
test public DNS or a second machine, prove all source gameplay paths, perform
adversarial security/crash injection, or establish 100-player/5,000-rival
six-hour capacity. Those remaining gates are in `ACCEPTANCE_TESTS.md`.
