# Automated Unreal setup

**Not executed in the authoring environment:** Unreal Engine and PowerShell are
not installed here. These are real engine commands and success checks for your
Windows UE5.8 installation, not pre-generated Unreal assets or test results.

For a new project, run the command in the README. `NewProject.ps1` creates the
project and targets, then calls `SetupProject.ps1`. Setup builds the Editor target,
runs all required native Automation tests, invokes `-run=NXTSetup`, and opens
a fresh editor after successful verification. A separate editor process picks up
the generated startup map and game-mode configuration.

For the 0.4.3 world-sprite repair, install the update and run `RebuildPlugin.cmd`
inside the installed plugin. It builds the new code and runs `NXTSetup` before
opening the editor. This repair is required even if the project was imported by
an earlier version; old generated material/map packages are not repaired merely
by replacing source files. Accounts remain untouched.

For explicit setup paths, or to resume an interrupted import, close the editor and
run:

```powershell
.\PokemonNXT\Tools\SetupProject.ps1 `
  -EngineRoot 'C:\Program Files\Epic Games\UE_5.8' `
  -Project 'D:\Games\PokemonNXTGame\PokemonNXTGame.uproject' `
  -OpenEditor
```

Install the complete updated plugin under that project's `Plugins/PokemonNXT` first.
Do not rerun `NewProject.ps1` against an existing populated project; use
`SetupProject.ps1` to resume it. Existing map actors and valid imported assets
are retained; the repair fills missing map actors/references and refreshes both
generated sprite-material graphs. Existing generated packages are backed up
under `Saved/PokemonNXTRepairBackups` before replacement. Verification checks
loaded assets rather than treating a matching filename as a usable asset. Missing
or invalid imports are restored from the bundled source with a backup before
replacing an existing generated package.

The commandlet uses the same importer as **Tools > Pokemon NXT > Import and Set
Up**. It imports source assets, builds the sprite material, creates MainMenu and
OpenWorld, and writes startup, direct-networking and cooking configuration. It requires
two distinct map package paths. It reads the configuration back from disk, loads
every expected texture/sound in bounded batches, and verifies the 959 unique map
actors and both game modes. It also validates sprite-material connections and
compiled shader resources. A material compilation failure stops setup with the
compiler diagnostics. It never reports content verification from package
filenames alone.

Each invocation writes fresh engine evidence under `Saved/PokemonNXTSetup` and
`Saved/Automation/PokemonNXT`. A failed process, missing report, missing native test,
wrong asset type, incomplete map set or mismatched counts stops the script.
`-SetupTimeoutMinutes` defaults to 240 because the first import can be lengthy.
The command-line helper quotes Unreal option values after `=` so paths with spaces
and Automation commands are parsed as intended. Its 14 PowerShell regression cases
are in `Tools/TestUnrealCommandLine.ps1`; they have not run here either.

Successful setup does not establish gameplay, audible/rendered correctness,
network security, crash durability or server capacity. Continue with
`ACCEPTANCE_TESTS.md`, then use `PackageGame.ps1` for a Development client/server
package. Dedicated server builds require an engine installation supporting server
targets. The importer does not install UE, Visual Studio, DNS or router rules.
