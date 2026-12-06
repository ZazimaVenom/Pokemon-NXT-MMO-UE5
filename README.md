# Pokémon NXT for Unreal Engine 5.8

## Host your game

Enter an account name and password, then choose **Host & create account** the first time. Use **Host & play** for an existing account. Account names have 3–24 letters, numbers, underscores or hyphens; `nxtbot` names are reserved. Passwords have 10–128 characters. The host does not need to fill in a server address.

Choose Kanto/Johto, a starter and Red/Leaf appearance, then **Join public world**. Your computer runs the listen server while you play. Accounts, progress and administration remain on this computer. The host menu includes **Save host accounts** and the local administration panel. **Escape** closes the current panel or opens the world menu. The HUD keeps **Save & leave** for the host and **Leave game** for remote players available even while profile updates arrive.

## Screenshots

<img width="3840" height="2080" alt="PokemonInUnrealEngine5_2" src="https://github.com/user-attachments/assets/2c5a8ebe-502a-453b-9579-9101e2942ff1" />

<img width="3840" height="2080" alt="PokemonInUnrealEngine5" src="https://github.com/user-attachments/assets/780314fd-a812-4b3a-8434-29731c174751" />

<img width="3840" height="2080" alt="PokemonInUnrealEngine5_3" src="https://github.com/user-attachments/assets/09ec9e2e-c61d-477e-aa9b-790a4178cc3b" />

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

## Host saves and account verification

Accounts and characters use rotating Unreal `.sav` snapshots in the host's `Saved/SaveGames` directory. Keep that folder when updating. Existing account and rival save formats are unchanged. Native account validation, password hashing, one-use challenge responses, duplicate-login checks, host-only administration and trade recovery remain enabled. Account responses use an automatic RSA envelope; no manual key or fingerprint exchange is required.

Gameplay uses standard Unreal packet transport. The account-response envelope does not encrypt all gameplay packets or independently authenticate the server's identity. See `Docs/ACCOUNT_SECURITY_AND_PERSISTENCE.md` for the exact behavior. Clients submit actions and cannot replace authoritative profiles, inventory or money with their own save files.
