# 0.3.0 native feature implementation

Historical release note. For current hosting, installation and transport behavior, see [UPDATE_0_4_2.md](UPDATE_0_4_2.md).

This update adds native handlers, persistence and player controls for features
from the supplied standalone 0.6.12-alpha Regional Surf source. Existing maps,
catalogs, battle mechanics and all original source assets remain included.

## Implemented features

- **Host administration:** 81 canonical commands and 21 aliases, exposed through
  the listen host's native Admin panel and local console. Account/Pokémon/item
  editing, catalog lookup, economy inspection, teleportation, moderation,
  diagnostics, save operations and scheduled shutdown/restart have handlers.
  Developer-only cloned test battles and edits are separately disabled by default.
  Destructive changes use expiring, target-bound confirmation tokens.
- **Durable moderation:** bans, timed bans, account locks, freezes, trade blocks,
  password reset, warnings and bounded account audit/trade records persist in
  host `.sav` files. Administrative batch edits use a bounded recovery journal.
  Revoked sessions are checked before joining and during play. Generated passwords
  stay in the current local UI response or an interactive terminal, never generic
  Unreal log output.
- **Rankings and rivalries:** the mixed leaderboard includes verified offline
  human accounts and persistent rival bots, with ranking statistics and pages.
  Personal rivalry records retain battle/win/loss/rivalry counters in each human
  account. Each rival record is a fixed 25-byte serialized entry, bounded to
  5,000 IDs. The derived ranking cache is bounded and rebuilt from host accounts.
  A requested page refreshes automatically when that rebuild completes.
- **Bag, collection and discovery:** Bag search, pockets and sorting; searches
  across the entire paged reserve and owned storage; six variety filters;
  absolute host storage indices and identity-based selection; Pokédex search,
  discovered/caught/seen-only filters and cries; atlas search/region/featured
  views; native guide and relevant key-item routes.
- **Chat and local sound:** All/General/Trade views and local trainer mute controls.
  A saved native Sound panel provides four volume sliders, mute, focus mute,
  low-HP/chat switches and reset. Sound preferences are presentation-only local
  JSON, separate from host account `.sav` files.
- **Battle presentation:** retained native sprites and event-driven attack,
  impact, faint and send-out animations; move/damage/recovery feedback;
  reduced motion; bounded popup/timeline lifetime and terminal duel playback.
- **Content and authentication controls:** exact staged content/protocol identity
  before authentication, configurable per-peer/global rate limits with bounded
  reconnect-aware state, and explicit denial of remote inherited console RPCs.
  All account operations still use native encrypted game traffic and host saves.

## Integration behavior

Account metadata updates preserve an active cloned duel's separate view. Stale
collection controls require a refreshed deliberate click after owner revision
or storage-page changes, preventing an old index from targeting another creature. Trade
blocking/cancellation only closes trades and trade invitations. Administrative
shutdown verifies account and rival saves while sessions remain open. A failed
save keeps the world and sessions alive for recovery. After both saves succeed,
it releases transient sessions without a redundant write and requests exit. `Tools/RunHost.ps1` relaunches only after a clean requested restart.

Administration, auth limits and sound defaults are in Project Settings. Local
sound changes are available in the login/lobby/world/battle UI. The default player
cap remains 100 and persistent rival population remains configurable from 0 to
5,000. No rival history archives have been introduced.

## Validation and limits

Executed portable C++ checks cover administration parsing/bounds, moderation and
batch recovery policy, ranking/counters, auth limits, filters, mixer gains and
battle transforms. Source-derived UI fixtures, field content, native declaration
contracts and all source-asset hashes are also checked. Reports identify their
precise execution scope. New Unreal tests cover moderation serialization,
collection queries, ranking serialization and auth gates; the validator now
requires twelve native tests.

Unreal compilation, UHT, Windows PowerShell, native command execution, UMG/audio,
import/cook, separate-process networking and the capacity soak have not run here.
This is an updated source implementation, not a verified ready-to-play build or
a claim of complete frame-for-frame standalone parity. The exact native command
and persistence constraints are documented in `ADMINISTRATION.md`; local audio
and visual differences are in `LOCAL_AUDIO_AND_BATTLE_VISUALS.md`.
