# Native field gameplay status

The supplied 0.6.12-alpha data drives `UNXTFieldGameplay`. Actions operate on the
authenticated host profile and commit through the controller's account save
transaction. Personal map changes are sent only to that character's client;
other players retain their own progression. No runtime Python or HTTP service
is required.

| Area | Implemented native behavior |
| --- | --- |
| Travel | Reviewed source portal-access descriptors, edge offsets, ledges, elevations, bounded nested shared-room returns, Rocket lift destinations, all 206 outdoor destinations as visited waypoints after two badges, Escape Rope with a saved entrance and conservative legacy recovery, and return home. The optional host Alpha Atlas setting opens all 951 playable destinations and positive-price buyable shop items as in the source. |
| Obstacles | Regional Cut licences; Kanto Strength and Rock Smash; moved boulders reset on leaving the map; three authored Sudowoodo/Snorlax encounters clear only on victory or capture. |
| Surf | Regional badge plus owned Water-type partner, native shoreline elevation, object/water collision, dismount on land, launch encounter roll. Live changes cannot remove the last eligible partner on water. Detached saves recover to a validated launch shore, reachable shoreline or safe home tile. |
| Puzzles | Personal Silph Card Key doors, required-trainer gates, mansion switches, source portal key checks, Saffron Tea gates and authored handovers. Tile art, foreground and local collision follow the same personal state. |
| Field rewards | Visible and hidden pickups, Itemfinder rules, all 52 approved native gift definitions, exclusive gift groups, source receipts, dex/badge/trainer requirements and all 11 journal goals. |
| Encounters | Source rod encounter tables and level weights, Safari fishing, encounter flutes and Repel protection including the final protected step. Battle resolution belongs to the native battle module. |
| Safari | Fuchsia admission, 500 money, 30 balls, 600 steps, authored Safari maps and reception return; source battle actions integrate with the battle module. |
| Services | Bicycle, source VS Seeker charge/rematch eligibility, Cinnabar fossil revival, Celadon coin purchase and all source prizes, Berry Powder exchange, Kurt's White Apricorn craft, legacy NXT coin exchange, Pokeblock blend/feed, nurse healing and saved return context. |
| Collection/UI | Full seen/caught species and six-variety bitmasks, plus visited-map IDs, nearby contextual commands with explicit pages, 64-entry held-item reserve pages and mail count. Independent owner Journal state supplies both badge panels, next Gyms, progress counts, Cut/Surf licences, all story gates and all 11 objectives, including claimed rewards. |
| NPC interaction | Contextual interaction resolves mansion switches, then eligible hidden pickups, before the ordinary NPC fallback. Hidden pickups prioritize underfoot over ahead and apply Itemfinder, elevation, collection and source-flag rules. Source NPC dialogue substitutes player, party, version and trade-context tokens without recursively processing player text. |

Kanto native rewards use the exported approved source definitions in
`Content/Data/field_rules.json`; its source copy is byte-identical. The optional
`Tools/prepare_field_rules.py` exporter is used only during development. The
editor imports the included data and assets directly. Neither players nor hosts
need Python.

Field state stores finite flags, counters, current object positions and bounded
return stacks. It does not append an action history. The held reserve is
paginated, and command pages are partitioned by both count and serialized
UTF-8 byte budget. All 877 seen/caught species, 959 visited maps, a full reserve
page, complete six-variety bitmasks and the largest union of personal map
variants total at most 56,127 bytes with the supplied catalog, including the host Alpha Atlas flag. Menu pages have at most 32 actions plus navigation;
critical puzzle commands are paginated rather than silently removed.
The action list has a 2,048-entry bound; a conservative full alpha catalog
envelope totals 1,632 commands. The Journal uses an independent, owner-only
32,768-byte UTF-8 message rather than expanding the field message. A source
content envelope including all descriptions, badges, rewards and redundant
padding totals 11,881 bytes. The native builder refuses an oversized result.

The player pawn replicates Red/Leaf appearance, bicycle state, lead follower
identity/variety, follower tile and Surf partner identity/variety. Authored
trainer sheets use the source standing/walking frames and mirrored facing.
Followers trail the server's accepted previous tile. Source front art carries
the Surf partner with a cropped rider, bounded wake rings and variety stars.
Cosmetic interpolation moves separate visual components; gameplay coordinates
remain the host's grid position. Project Settings can reduce motion, hide
followers/nameplates or disable variety effects. These visuals require engine
play tests; their animation and depth have not been rendered here.

Validation completed in the build workspace:

- Eight `Tools/test_assets.py` tests verify source checksums, map art, exact
  authored collision coverage, layout, Unreal paths, varieties and audio.
- Twelve `Tools/test_field_content.py` tests verify all 52 gift bindings, exclusive
  fossils, three story encounters, every door/switch tile art reference, lift
  arrivals, all objectives, byte-identical field data and owner-view payload
  headroom, all authored trainer/follower texture crop bounds, Escape Rope item rules, the complete outdoor/alpha waypoint catalogs and independent Journal payload bounds.
- `Tools/test_dialogue.py` executes 5,639 C++/UBSan checks, including 5,631 frozen
  original-source cases for every shipped NPC entry, contextual party/trade
  tokens, malformed/unknown tokens, regional filtering and output limits.
- `Tools/test_field_interaction.py` executes 4,376 C++/UBSan checks, including
  4,375 original-source hidden-pickup selection cases and distant-coordinate
  overflow resistance. These execute the portable policy used by production.
- Native automation `PokemonNXT.Interface.JournalAndDialogue` covers the actual
  Unreal JSON adapters, complete Journal serialization, claimed goals,
  source-region validation and rejection without an authoritative world.
  It is implemented but has not been executed in this workspace.
- Source review corrected Rock Smash collision-one tiles and moved boulder
  origin collision, and replaced foreground patch layering with exact cropping.

These tests validate data bindings and bounds; they do not execute native field
C++ inside Unreal. Unreal 5.8 compilation, import/cook, authenticated two-client
sessions, portal/puzzle play tests, save/reload and prolonged populated-server
runs remain release gates. Test the same obstacle simultaneously with two
accounts at different progression, all nested shared-room returns, Safari exit
on its final step/ball, and loss of an eligible Surf partner during live party
changes. The original server also omits Berry Crush and an authored Move
Deleter service; this port does not invent those services.
