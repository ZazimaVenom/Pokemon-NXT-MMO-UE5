# Native gameplay implementation and validation boundary

The native combat implementation now dispatches all **361 published moves and
198 effect IDs** from the supplied Pokemon NXT 0.6.12-alpha source. This replaces
the earlier limited 148-move implementation. A dispatcher count is not proof of
complete interaction parity. The accompanying tests compare actual compiled
native behavior with frozen results produced by the original Python engine.

This remains a **source-stage Unreal port**. Unreal Editor, UHT, UnrealBuildTool,
packaged multiplayer, rendering, UI and 100-player/5,000-rival load testing have
not run in this environment. These are required acceptance gates before calling
the game production-ready or verified for UE5.8.

## Battle implementation

`NXTNativeBattle.h/.cpp` is a portable C++17 implementation of the supplied
singles combat engine. It has no Python, HTTP or external gameplay service at
runtime. `NXTBattle.cpp` converts the authoritative Unreal profile and content
catalogue to this engine and returns bounded owner views.

Implemented families include:

- PP, priority, accuracy, critical hits, STAB, type/ability immunity, physical and
  special damage, multihit, fixed damage, recoil, drain and conditional power.
- Major status, confusion, attraction, flinch, disable, encore, torment, taunt,
  choice lock, trapping, Leech Seed, Curse, Perish Song and residual effects.
- Weather, screens, Safeguard, Mist, spikes, delayed damage, Wish, Protect,
  Endure, Substitute, stockpile, charge/recharge, repeat and two-turn moves.
- Transform, Mimic, Sketch, Metronome, Mirror Move, Assist, Sleep Talk and other
  called moves; temporary moves and PP remain in the battle view, not the save.
- Source-supported ability and held-item behavior, entry effects, contact
  effects, berries, source-specific held namespaces, item theft and Trick.
- Battle medicine, revival, PP restoration, X items, Guard Spec, Dire Hit,
  Poke Flute, escape items, capture-ball rules, Safari bait/rock/flee and the
  baseline's Terastallization behavior.

The baseline is a singles implementation. Doubles-only actions that fail in the
original engine retain that behavior. Modern moves use the published baseline
records and effects, not assumed behavior from newer commercial games.

`Tools/test_native_battle.py` compiles the actual shipped implementation with
GCC C++17 and UndefinedBehaviorSanitizer. Its frozen fixtures are produced by
original `combat.py`, `content.py`, `items.py`, `growth.py` and `varieties.py`, whose
hashes are retained. The final 847-case run passed all 361 moves across two
turns with ordinary and forced-secondary draws, plus focused status, weather,
ability, held item, called move, switching and Baton Pass cases. Consult
`native_battle_test_results.json` for the final executed count and source hashes;
the suite includes 20 capture catch/fail cases and eight battle-item cases. Tests check gameplay state and ordered structured audio events against the
original engine. English log wording and actual Unreal audio playback are not
validated by this portable suite. They do not prove every possible
combination or compile the Unreal adapter.

## Structured battle audio

The native engine emits the original cue timeline with revision and sequence
identifiers: start/sendout/shiny, moves, hits and effectiveness, critical hits,
major status, recovery, stat changes, protection, damage, fainting, captures,
escape and battle end. Each revision contains at most 128 events and is replaced
on the next turn. Event metadata includes the relevant species/UID/variety,
move/type, item, status and numeric payload where the original supplies it.
Owner views translate sides and final result; no event is inferred from English
battle logs. Human EXP and level gains append structured events in the adapter.

The 847 original-baseline fixtures now compare audio revisions and the complete
ordered native event payload alongside gameplay state, including focused shiny,
Safari, Terastallization and concession cases. The native playback scheduler is
verified separately against the original browser scheduler; see the audio test
report. Unreal sound playback, timing, device behavior and listening quality
still require an editor/packaged session.

## Authoritative integration

Human wild and authored trainer battles persist HP, PP, inventory, held items,
status, EXP and earned progression on the host. Capturing checks party/storage
capacity before the ball is consumed. Creature progression refreshes permanent
battle data while retaining volatile state. Defeat heals the party and restores
the recorded Pokemon Center and a validated interior return stack, falling back
to the regional home hub when a saved Center or its shared-interior return is
invalid. Story clearance
occurs only on victory or capture, not on fleeing or disconnecting.

Trainer teams use authored levels, IVs, move slots (including the source
catalogue's duplicate slots) and held IDs. Raw held source/ID pairs are resolved
to canonical catalogue keys without discarding mail metadata. Regional Gym order
is enforced. Last-win time and win count use fixed per-trainer keys, with the
source 60-second cooldown. Ordinary rematches award no repeat EXP or prize;
earned Vs. Seeker rematches award both. Badge refresh grants applicable story
items. These records are bounded by the finite trainer catalogue.

Human PvP and human-versus-rival ranked battles use cloned duel teams. Their
battle HP, PP and items do not overwrite the durable profile, and they award no
battle EXP or capture rewards. Both sides choose actions in PvP. Run/forfeit
concedes immediately; waiting and final winner are explicit view fields.
Competitive rating persistence is handled by the social/rival controller.

Autonomous wild training uses the same battle engine with validated effective
moves. Its capture/heal/switch/attack decisions use the baseline thresholds and
scoring. Its participant-only EXP allocation follows the original autonomous
path, which differs from human Exp Share allocation. Rival collection limits
and bounded snapshots are documented in `RIVALS.md`.

Battle contexts are memory-only and capped at 6,000. Checkpoints are capped at
1,000, duel contexts at 500, native log buffers at 22 entries and transmitted
logs at 12 entries of at most 512 characters. There is no accumulating battle
history in rival JSON. A checkpoint copies the engine, including RNG state, so
a failed host save rolls the gameplay context back with the profile and view.
No client supplies damage, rewards, HP, RNG results or replacement profiles.

## Other gameplay modules

Items and growth are implemented in `NXTItems.cpp`, with separate tested
arithmetic in `NXTItemMath.h`: source learnsets, EV awards, nature/personality,
friendship, held items, PP Ups, vitamins, Rare Candy, TMs, evolution choices,
trade evolution markers, deferred evolutions, party/storage and shop actions.
`item_math_test_results.json` records 4,304 original-baseline arithmetic cases.
`gameplay_math_test_results.json` records 25,116 XP/stat/type/damage checks.

`NXTFieldGameplay` owns story, gifts, objectives, field items, fishing, Safari,
obstacles, travel, services and the per-player world state. Source encounter
selection retains collision/behavior filtering, warp exclusion, encounter
zones, morning/day/night tables, weighted species and levels, Repel and flute
modifiers. See the field/world reports for their own coverage and limitations.

Native action, UI and persistence adapters still require testing in Unreal.
The remaining acceptance work includes editor import/cook, UHT compilation,
account-save failure rollback, all native screens, two-client battles/trades,
full story playthroughs and sustained configured host loads. Importing the
complete content catalogue and passing portable tests alone do not establish
these results.

## Adapter regression checks added during integration

The adapter now checkpoints encounter cooldowns with the complete battle engine,
including RNG, choices, item counts and audio. A failed host save can roll back a
new battle, a finishing battle or an existing turn without replaying rewards.
Eligible Repel-blocked manual searches retain their source cooldown; the final
protected movement step does not grant indefinite protection to later searches.
Battle completion and portal travel also restart the source encounter cooldown.
Final views reflect the committed party after capture or defeat recovery, and
world EXP/level audio precedes the existing battle-end event.

`PokemonNXT.Gameplay.CommitAndHeldIdentity` exercises the production checkpoint
and held-identity adapter code using transient objects. It needs no imported
textures, levels or running server. It is included in `ValidateUnreal.ps1`'s
required Automation tests, but has **not run here**. The portable 847-case report
continues to apply to the unchanged combat core; it does not validate these
Unreal adapter changes. The two-client sequencing, timeout and failure-injection
procedures in `ACCEPTANCE_TESTS.md` remain required.
