# 0.4.3 — world sprites and menu recovery

## What changed

The world can remain black when an already-generated level lacks usable map
render references, or when an old generated material graph does not produce a
valid sprite shader. This update repairs those paths rather than treating the
presence of a map package or a logged-in account as proof that the map is visible.

- Existing MainMenu/OpenWorld levels are repaired in place: missing map actors
  and render references are filled from the source catalog. Existing generated
  packages are backed up before modification.
- Both generated sprite material graphs are refreshed with explicit UV component
  wiring, white tint defaults and shader validation. A compiler error stops
  repair instead of accepting the material as ready.
- Runtime rendering can recreate the active local map actor from staged data,
  retry missing render resources and report the problem in the game UI.
- The local trainer explicitly selects its overhead camera after possession;
  world entry restores viewport input focus.
- Escape/Close navigation and persistent Save & leave/Leave game actions remain
  usable during profile refreshes. Gameplay actions still retain revision checks.
- The live host/two-client runner now requires actual scene-only PNG evidence
  with visible terrain, alongside account/gameplay checks.

The previous host-and-play fixes remain: `.sav` account/progress storage on the
host, no manual fingerprint, and a read-only game-menu server selected through
Project Settings (`PublicHost` and `GamePort`). Existing account save formats are
unchanged.

## Install: rebuild and repair

1. Close the editor and game. Copy the complete updated PokemonNXT plugin into
   the existing project's `Plugins/PokemonNXT` folder.
2. Run `RebuildPlugin.cmd` there. Let the Editor build and `NXTSetup` repair finish.
   The helper checks its repair report before reopening the editor.
3. Keep the project's Content and Saved folders. Account saves are not deleted.
   Previous generated packages are backed up under
   `Saved/PokemonNXTRepairBackups` before repair.
4. Open MainMenu, select Play > Standalone Game, host/log in, then Join public
   world. Confirm the starting map sprites, trainer and movement are visible.

Replacing source files or rebuilding only the DLL does not alter old generated
`.uasset`/`.umap` files. Existing projects must run the updated repair. The same
repair can be run manually through Tools > Pokemon NXT > Import and Set Up after
the new module has been built.

## Validation

The following portable checks passed during this update:

| Check | Executed result |
| --- | --- |
| UI rules | 10 target, 6 stale-view, 10 navigation and 360 viewport cases |
| Scene pixel policy | 9 black/uniform/placeholder/tiny-avatar/terrain cases |
| World movement policy | 59,832 checks |
| Full asset/content checks | 8 tests |
| Local audio policy | 514 checks |

See `WORLD_SPRITES_TEST_RESULTS.json` and `WORLD_SPRITES_STATIC_VERIFICATION.json`
for the final source-check reports. These tests do not render Unreal. The live
runner supplies map/camera checks and real scene capture for the target Windows
machine. A passing pixel-policy test is not evidence that a game screenshot was
captured in this workspace.

Unreal Engine 5.8, UnrealHeaderTool, UnrealBuildTool, the Windows toolchain and a
running game viewport are unavailable in this authoring environment. The new
materials have not been compiled by Unreal here and the world has not been
rendered or played here. Use the target-machine rebuild/repair and native runner
to obtain that evidence. No 100-player capacity measurement is claimed.
