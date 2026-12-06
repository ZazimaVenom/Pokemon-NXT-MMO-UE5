# Windows source rebuild • Pokémon NXT 0.5.2

The launch dialog identified a failure to load `PokemonNXTRuntime`. The previous log showed an Editor build using the engine's UnrealEditor target. It did not capture the original Windows packaging run, so the exact cause of the earlier executable failure is unconfirmed.

## Using the source update

Close Unreal Editor and the game. For a complete 0.5.1 installation, extract the source update directly into the original project's `Plugins` folder and replace matching files. For a full install, merge both 0.5.2 ZIPs there. Use one installation method. Keep the project Content, Config and Saved directories.

Start `Plugins/PokemonNXT/PackageWindows.cmd` to rebuild from source. This uses UE 5.8 and the Windows C++ toolchain. If the installer cannot locate the engine, select the folder containing the Engine directory. The default configuration is Development. To build Shipping, run this in PowerShell from your project folder.

```powershell
.\Plugins\PokemonNXT\PackageWindows.cmd -Configuration Shipping
```

The command writes a fresh package into a new dated folder in `PokemonNXTBuilds` beside your project. It prints the launcher path after testing. Keep the whole Windows directory together. The old exported game is never opened or modified.

## Permanent changes to the project

A content-only project named PokemonNXT gains these source files under its own Source directory.

| File | Purpose |
| --- | --- |
| PokemonNXT.Target.cs | Native Game target for Win64 host-and-play |
| PokemonNXTEditor.Target.cs | Matching project Editor target |
| PokemonNXTGameHost/PokemonNXTGameHost.Build.cs | Declares the explicit dependency on PokemonNXTRuntime |
| PokemonNXTGameHost/PokemonNXTGameHost.cpp | Registers the primary game module |

The generator uses the actual project name. It enables the plugin in the project descriptor, adds the generated primary module when necessary, and moves any prior temporary rules out of Intermediate/Source when generating a host. Projects with an existing native Game target keep their own source. Conflicting target choices and explicit plugin exclusions stop setup with a diagnostic.

The setup selects the project's Game target and sets the packaging Build option to Always. Changed descriptors, temporary rules and the previous packaging configuration are backed up in timestamped or uniquely named directories under `Saved/PokemonNXTGameTarget`. Keep the new project Source directory, updated .uproject, Config and the updated plugin with the project. The repair step retains its own generated asset backups under `Saved/PokemonNXTRepairBackups`.

The Game build checks the required data catalogs before staging them. The native module registration and plugin descriptor continue to use the same case-sensitive module name. No editor DLL is copied into a game build.

## Packaging from the editor

You can run `RebuildPlugin.cmd` to generate the same permanent source and rebuild the project editor. Use Platforms > Windows > Package Project and choose a fresh empty folder. For an automatic test of the new game, use PackageWindows.cmd instead.

## What the launch test checks

The packaging command runs the newly cooked game binary with a one-time identifier. It waits for the configured menu world, a local controller, the login form in the viewport, the world data and asset manifest. The game writes a matching marker and closes automatically. The script requires a clean exit and matching marker. It removes that marker after verification. An ordinary launch has no test identifier and continues normally. The test does not log in or host a session.

A failed package leaves logs at `Saved/PokemonNXTWindows/<run>`. Check `WindowsPackage.json`, `GameBuild.*.log`, `Package.*.log` and `Win64-Startup.*` for the failed stage. Earlier editor build and content repair logs are under `Saved/PokemonNXTRebuild`. Shipping may omit engine log output. Keep saves and account files private.

## Verification scope

PowerShell fixtures tested project generation, backup, rollback, existing native targets, both configurations, settings preservation, package selection and rejection of missing or mismatched startup evidence. Simulated process tests exercised the build and cook command paths. Portable source and data checks are included. The authoring environment cannot execute Windows UE 5.8, so compilation, cooking, linking and a live packaged launch still need the Windows rebuild.
