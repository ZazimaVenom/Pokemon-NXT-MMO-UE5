# Version 0.4.0 — remaining audited standalone features

Historical release note. For current hosting, installation and transport behavior, see [UPDATE_0_4_2.md](UPDATE_0_4_2.md).

This release implements all ten items remaining in the previous standalone-feature audit against the supplied 0.6.12-alpha Regional Surf source. These are native runtime/editor changes and connected UI, not a test-only update. Full playthrough equivalence and production readiness still require the Unreal gates below.

| Audited feature | Implementation and player behavior |
| --- | --- |
| Rival field behavior | Stable per-map visible cohorts, occupied-tile and human/bot spacing, anchor/radius roaming, source heading/grass weighting, bounded collision-safe paths to encounters, travel/retreat thresholds, dwell times, resident floors and observed-map departure throttling. Budgets and timing are host settings. |
| Rival presentation | Walking frames and interpolated movement, actual lead Pokémon followers, variety stars, names and wild-battle indicators. Local visibility and reduced-motion preferences apply. Setup generates `M_NXTEffect` for translucent effects. |
| Full Adventure Journal | Regional badge/leader names and next Gym, visit/seen/caught/trainer/storage counts, field licences, story gates and all eleven objectives with progress, completion, exact rewards and claimed records. Claims use the existing authoritative saved transaction. |
| Pokémon progression detail | EXP and next-level progress plus the complete paged species learnset, with known, pending, upcoming and reminder availability. All pending move IDs remain visible; stable creature identities protect actions. |
| Contextual dialogue | Source player/version/rival/team/legendary, six party-slot and trade-context substitutions, including original fallback behavior. Rendering is bounded and rejects invalid source regions. |
| Controls and trainer menus | E routes eligible mansion switches and underfoot/ahead hidden items before NPCs, with host location/facing and normal commit rules. Clicking a visible trainer opens public first-partner inspection and existing social actions. Panel/chat, zoom and fullscreen shortcuts are connected. |
| Starter selection | Bulbasaur, Charmander, Squirtle, Chikorita, Cyndaquil or Totodile can start in either region; changing region does not replace the selected starter. |
| Host configuration | Project Settings exposes starting money/Poké Balls/Potions, welcome text, Alpha Atlas, additional rival policies, inspection and camera controls. Alpha Atlas access is transmitted by the host and checked by gameplay. |
| Rival activity | Paged recent wild wins/losses, captures, growth/evolution, travel and ranked results, with rating changes. The newest page refreshes while open. Default 100, hard maximum 256 entries, RAM only; zero disables retention. |
| Server extensions | Explicit host-selected C++/Blueprint classes replace the standalone Python loader. Login, Logout, Move, BattleEnd and TradeComplete notifications use detached bounded payloads, bounded dispatch and shutdown/reentry guards. No client extension loading or remote admin path is added. |

## Integrations and persistence

Journal and activity queries are owner-directed, bounded and rate-limited. Full Journal updates use a separate 32 KiB message so the existing field-state envelope remains bounded. Public inspection exposes only the trainer and first partner, never accounts or full profiles. Inspection is revalidated against host state and same-map distance.

Extension events follow actual outcomes: trade notifications occur after the durable commit and exchange cleanup; accepted movement identifies whether it has been persisted; logout identifies whether the final save succeeded. During administrative shutdown, both existing account and rival checkpoints must succeed before logout-only notification mode begins. Notification callbacks cannot reenter the sanctioned controller/admin mutation routes.

Account data remains in host Unreal `.sav` files with no HTTP account service. Existing account/rival save schemas are unchanged. Rival JSON still stores only current state; the recent activity ring is never serialized or archived. Default player cap remains 100, and rival population remains configurable from 0 to 5,000, default 2,000. These configuration limits are not load-test results.

## Update and build

Extract all three ZIPs into the same parent directory; they merge into one `PokemonNXT` plugin folder. Install the same version on the host and clients. Protocol 3 rejects the earlier protocol because replicated messages changed. Existing account and rival saves do not need conversion for this update.

Rerun **Tools > Pokemon NXT > Import and Set Up**, or the supplied `SetupProject.ps1`, on an existing project to generate the effect material. The automatic setup flow still creates MainMenu/OpenWorld and imports all bundled assets. A new project can use `Tools/BuildGame.ps1`; see `BUILD_GAME.md`.

## Validation evidence and remaining engine gates

Executed production portable C++/UBSan checks include 10,022 rival field cases, 14,364 rival presentation cases, 5,639 dialogue cases, 4,376 hidden-item selection cases, 10,125 extension queue/policy checks and 1,138 authentication policy checks. Progression UI checks cover 72 source status cases, 21 learnset/next-move cases and eight EXP cases. Twelve field-content tests and the native declaration/view contract checker pass. The reports describe their precise scope and source hashes; portable checks do not execute Unreal objects or render UMG.

The required Unreal Automation set now contains thirteen tests, including `PokemonNXT.Interface.JournalAndDialogue`. Unreal Editor, UHT, UBT and Windows are unavailable in the authoring environment. Editor compilation, all thirteen engine tests, import/material rendering, client/server cook, real multiplayer gameplay, native save-failure testing and the six-hour 100-player/5,000-rival soak remain unrun. This delivery is complete source for the audited features, not a verified ready-to-play or production-tested binary.

See `INTERFACE_FIELD_COMPLETION.md`, `NATIVE_UI_FEATURES.md`, `RIVALS.md`, `RIVAL_PRESENTATION.md`, `SERVER_EXTENSIONS.md` and `DELIVERY_STATUS.json` for details.
