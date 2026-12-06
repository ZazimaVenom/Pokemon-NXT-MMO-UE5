# Pokémon NXT for Unreal Engine 5.8

**Version 0.5.1** fixes the Unreal 5.8 layout test compile error and both field-coordinate warnings. See the [build fix notes](Docs/UPDATE_0_5_1.md) for details.

## Apply the hotfix to a complete 0.5.0 installation

Close Unreal and the game. Extract the hotfix ZIP directly into the project’s `Plugins` folder, merge `PokemonNXT`, and replace matching files. Keep the existing assets, project Content and Saved folders. Double-click `Plugins/PokemonNXT/RebuildPlugin.cmd` and let both compilation and world repair finish. The full source archives already include this fix.

## Presentation features

The 0.5.0 update brings upright trainer names, automatic colour correction for sprite imports, unlit map materials, a 60 FPS ceiling, redesigned native menus and a large, GBA-inspired battle screen. See [the release notes](Docs/UPDATE_0_5_0.md) for controls, verification steps and artwork limitations.

## Full source installation

Download **Part 1 and Part 2** of the full source package. Extract both ZIPs into the same destination and merge the two `PokemonNXT` folders. These are standard ZIPs and each needs to be extracted. Part 1 includes both C++ modules, configuration, data, tools, artwork and most audio files. Part 2 contains the Johto music collection. Both are required. No previous version or other asset packs are needed.

## Install the full source in an existing project

1. Close Unreal Editor and the running game. Move the old `Plugins/PokemonNXT` folder to a backup location outside the project. Leave the project’s `Content` and `Saved` folders in place.
2. Extract **both ZIPs** directly into the project's `Plugins` folder. Confirm the path is `Plugins/PokemonNXT/PokemonNXT.uplugin`. If you customised the plugin configuration, copy your settings across from the backup before building.
3. Double-click `Plugins/PokemonNXT/RebuildPlugin.cmd`. It builds the Win64 Development Editor target and then repairs generated content. A DLL rebuild alone skips the texture and material changes. Allow time and disk space for the first pass to back up and rewrite affected packages.
4. Wait for the success message and check the reported texture counts. The tool prints the path to `WorldRepair.json`. Backups go to `Saved/PokemonNXTRepairBackups`. If verification fails, review the report and the adjacent Unreal log before starting the game.
5. Open MainMenu and choose **Play > Standalone Game**. Host or log in and join the world. Update both hosts and clients before testing multiplayer.

This source release requires UE 5.8, Visual Studio C++ build tools and the Windows SDK. Local source, artwork and portable logic checks passed. The Windows build, Unreal import, live rendering and multiplayer tests still need to run in Unreal.

## Host your game

Enter an account name and password, then choose **Host & create account** the first time. Use **Host & play** for an existing account. Account names have 3–24 letters, numbers, underscores or hyphens; `nxtbot` names are reserved. Passwords have 10–128 characters. The host does not need to fill in a server address.

Choose Kanto/Johto, a starter and Red/Leaf appearance, then **Join public world**. Your computer runs the listen server while you play. Accounts, progress and administration remain on this computer. The host menu includes **Save host accounts** and the local administration panel. **Escape** closes the current panel or opens the world menu. The HUD keeps **Save & leave** for the host and **Leave game** for remote players available even while profile updates arrive.

## Join someone else's game

Set the server under **Project Settings > Plugins > Pokemon NXT > Network**: `PublicHost` is the IP/domain and `GamePort` is the port. The game menu shows this configured server as read-only text; players cannot edit the IP or paste a join code there. Choose **Join & create account** or **Join & log in**. Use an address such as `192.168.1.20` on the same LAN, or the host's reachable public IP/domain for an internet game. `127.0.0.1` works only on the same computer. Set the intended address before packaging a client for other players.

`PublicHost` selects the server for joining and the address copied by **Copy server address**; it does not control local hosting. `BindAddress` defaults to `0.0.0.0`, and `GamePort` defaults to UDP 7777. Internet players still need a route to that port through the host's firewall/router. The plugin does not include a relay, NAT traversal or a public server list. IPv6 notation is not implemented.

The default and maximum player setting is **100, including the host**. This is the configured limit, not a completed load test. Rival population remains configurable from 0 to 5,000, default 2,000.

## Set up a new project

Extract **both ZIPs** into the same staging folder. The merged `PokemonNXT` folder contains the plugin descriptor, Source, Tools, Content, Config and SourceAssets. Open PowerShell in the staging folder. Use an empty project destination outside the plugin, and adjust these paths for your machine.

```powershell
.\PokemonNXT\Tools\NewProject.ps1 -EngineRoot 'C:\Program Files\Epic Games\UE_5.8' -Destination 'D:\Games\PokemonNXTGame'
```

This creates the C++ project and targets, builds the Editor, runs native Automation tests, imports the bundled assets and creates MainMenu/OpenWorld. **Tools > Pokemon NXT > Import and Set Up** also repairs an existing imported project using the updated code. Valid imported textures/audio and existing map actors are retained; missing render references/actors are repaired and generated sprite-material graphs are refreshed with backups.

The plugin bundles all **18,642 original asset files**, including **15,312 PNGs** and **2,366 audio files**. It retains **959 map records (951 source-playable), 877 species, 361 moves, 428 items, 1,294 trainers and 16 gyms**. Unreal creates the `.uasset`/`.umap` files locally. Players need no Python server, SQL database, external account service or original ROMs.

## Native game systems

- Server-owned grid movement and map transitions in one shared 3D world, top-down camera, source sprite art, authored invisible collision, per-character obstacle/puzzle state and bounded interior return stacks.
- Complete published move/effect dispatch in portable native C++: PP, status, abilities, held items, weather/screens, temporary/copied moves, multihit/two-turn/delayed actions, captures, Safari and source Terastallization rules.
- Original creature stats/XP curves, personality/nature/IV/EV, friendship, move learning/reminders, source evolution choices, deferred and trade evolutions, held items/mail, PC storage and quantity-aware shops.
- Authored trainers, preview/confirmation, gym progression, ordinary/Vs. Seeker rematches, personal pickups, gifts, field actions, Surf, story blockers, elevators, Safari, objectives and travel services.
- Native party/Bag/storage/Pokédex/field/journal screens, General/Trade chat, nearby trainer invitations, two-confirmation trades, player duels and ranked rival browsing/challenges. Manual encounter search and character saving are available in the game UI.
- Bag pockets/search/sorting, full-storage server search with identity-safe selection, discovered Pokédex filters, atlas search/region views, guide and locally muted chat channels/trainers.
- Mixed human/rival rankings include offline human accounts. Personal rivalry records persist fixed-size counters for up to 5,000 rivals in the human account; no battle history accumulates in rival JSON.
- Regional music and Surf themes, typed battle sound events, move-specific clip sequences, cries, capture/status cues and low-HP warnings, with separately adjustable music/effects/cry volumes.
- A saved local Sound panel adds master volume, mute, unfocused mute and notification toggles. Native battle sprites present attacks, impact feedback, faint/send-out animation and bounded text effects, with reduced-motion support.
- Real autonomous wild battles/captures/progression and the original statistical bot-versus-bot ranked simulation, including source matchmaking, Elo, growth, restocking and regional travel decisions. Stable visible cohorts, spacing, bounded pathfinding, anchor roaming, encounter pursuit and resident/departure rules implement the remaining source field behavior.
- Rival walk animation, interpolated lead followers, variety effects and wild-battle indicators; a paged recent activity feed retains at most 256 entries in RAM and writes no history files.
- Full Adventure Journal with regional badges/next Gyms, progress counts, licences, story gates, eleven objectives, exact reward previews and persistent claimed states. Pokémon detail includes EXP/next-level progress and the complete paged learnset with known, pending, upcoming and reminder states.
- Contextual NPC token replacement; E selects eligible switches/hidden items before nearby NPC interaction. Click a visible trainer to inspect the first partner and use the existing social actions. P/B/M/J/G/H open Party/Bag/Atlas/Journal/Dex/Help, Enter opens chat, +/- changes zoom and F11 switches window mode.
- Host-selected C++/Blueprint server extensions receive bounded Login, Logout, Move, BattleEnd and TradeComplete notifications. No third-party extension runs by default; see `Docs/SERVER_EXTENSIONS.md`.

See `Docs/GAMEPLAY_PARITY.md`, `Docs/ITEM_GROWTH_PARITY.md`, `Docs/FIELD_PARITY.md`, `Docs/NATIVE_BATTLE_PARITY.md` and `Docs/RIVALS.md` for precise implementation scope. Log wording, native screen layout and transport/persistence intentionally differ from the former browser/SQL implementation. Original SQL accounts are not automatically migrated into native `.sav` accounts.

## Host saves and account verification

Accounts and characters use rotating Unreal `.sav` snapshots in the host's `Saved/SaveGames` directory. Keep that folder when updating. Existing account and rival save formats are unchanged. Native account validation, password hashing, one-use challenge responses, duplicate-login checks, host-only administration and trade recovery remain enabled. Account responses use an automatic RSA envelope; no manual key or fingerprint exchange is required.

Gameplay uses standard Unreal packet transport. The account-response envelope does not encrypt all gameplay packets or independently authenticate the server's identity. See `Docs/ACCOUNT_SECURITY_AND_PERSISTENCE.md` for the exact behavior. Clients submit actions and cannot replace authoritative profiles, inventory or money with their own save files.

Rivals retain current state only in `Saved/PokemonNXT/Rivals/current.json` and up to 50 bounded shard files. This update does not change those saves or the simulation settings.

## Build and validate

To run the complete Windows build, setup, two-client smoke test and Development packaging pipeline:

```powershell
.\PokemonNXT\Tools\BuildGame.ps1 -EngineRoot 'C:\Program Files\Epic Games\UE_5.8' -Project 'D:\Games\PokemonNXTGame\PokemonNXTGame.uproject'
```

The existing-project path uses the plugin already installed in that project. Use `-Destination` instead of `-Project` for a new empty project. A dedicated server target is optional and requires an engine installation that supports it; host-and-play does not require a dedicated server.

See `Docs/BUILD_GAME.md`, `Docs/LiveAcceptance.md` and `Docs/ACCEPTANCE_TESTS.md`. The supplied older JSON reports and versioned update notes record earlier source checks; they are not proof that this update was built or played in Unreal. Run fresh native tests and host/client checks on Windows.
