# Native rival trainers

The plugin contains host-owned autonomous rival trainers and a bounded replicated visual cohort. The portable rules and streaming reader have executable C++ tests. Unreal 5.8 compilation, native UObject save tests, packaged multiplayer, and a five-hour server soak have not run in this workspace; they remain required release checks.

## Gameplay and settings

Project Settings → Plugins → Pokemon NXT controls population **0–5000**, default **2000**, and the collection limit **1–120**, default **120**. A rival can own a full six-member party plus 114 stored Pokémon. There is no artificial 12,000-creature limit across the population. The theoretical full population owns at most 600,000 detailed creatures.

Stable identities are `NXTBot0001` through `NXTBot5000`. Each starts with one persistent starter using the supplied game's selection rule independently of home region. A reduced active population retains inactive records, so increasing it again preserves prior identities and collections.

| Mechanism | Native implementation |
| --- | --- |
| Wild encounters | Same native battle engine as humans; exact authored map/tile/time/zone encounter selection. |
| Wild decisions | Capture at ≤48% target HP with source personality chance; owned medicine below 25% HP; legal switch below 14%; attack scores use the current temporary move list, type matchup and STAB. |
| Collection | Actual captured individuals only, up to 120; stable UID, variety, personality, IVs/EVs, nature, experience, moves/PP/PP Ups, ability slot, friendship, condition and current item provenance. |
| Party selection | Six strongest owned creatures by level, stat sum, then UID, matching the source ordering. |
| Growth | Shared authoritative experience, move-learning and level-evolution functions; party identity survives reordering and evolution. |
| Supplies | Rivals spend their own money to restock six Poké Balls and three Potions; no free infinite supplies. |
| Autonomous ranked matchmaking | Due trainers, nearest 24 rating candidates within ±350, engagement exclusion, bounded recent-opponent preference, and original rating-jitter selection. |
| Autonomous ranked result | The supplied game's logistic team-strength probability, K=24 Elo, win/loss counters and source development XP. This source mechanic is a statistical ranked simulation, not a claim that a full turn-by-turn battle was played. |
| Human ranked challenge | A player may challenge any available ranked ID remotely. The rival roster is healed as a detached copy; engagement ownership prevents overlapping or stale settlement. Human results use K=32 Elo. The controller commits account progression before settling the rival. |
| Ladder | Rating-descending, ID-tiebroken pages of up to 25 rivals, plus a nearby list. |
| Regional travel | Authored route/cave training tiles, regional boundaries, weighted mean/Q90 encounter difficulty, level safety, population pressure, recent-map preference, progression and retreat decisions. |
| Recovery | Unfinished transient battles are discarded on host restart. Current identity/progression remains; no offline battle rewards are invented. |

World clients and menu worlds do not load or write rival state. Only the authoritative OpenWorld mode runs the scheduler. The host represents the population as data records. Observed maps retain stable cohorts of actual replicated actors: the new per-map default is eight, bounded by the retained per-observer cap (12) and global actor cap (128). Cohorts are independent of player distance, preserve remaining members when one leaves, and fill only vacancies. Previously admitted observed maps retain priority when the global budget fills. Actor relevance and local visibility still follow the player's map. Visibility radius controls nearby queries; it no longer chooses/churns the visible cohort.

Newly materialized cohorts are spaced on real sampled encounter terrain, including human positions as anchors. These are authoritative tile changes, not decorative offsets. A visible rival avoids occupied tiles, stays near its roaming anchor where a legal option exists, follows a bounded path toward training terrain, and uses the standalone grass/heading/anchor movement weights. Every authored object and warp is excluded from its walking path; ordinary elevation/collision rules still apply. Active battles are preserved during a cohort refill. Followers trail accepted tiles and the replicated view carries lead species/variety/level, walking cadence and wild-battle activity.

Normal travel preserves a map's resident floor and throttles observed-map departures. Repair/unsafe travel can bypass the resident floor. Travel timing, level margins, win/loss thresholds, minimum and retreat dwell, resident floor, departure interval, spacing and roaming radius are now Project Settings. Movement cadence, background interval, visible wild-start budget and path-search budget are configurable as well. Training anchors are sampled to 128 points, as in the source; a path search is capped at 16,384 cells (every shipped map fits). Paths and cohort metadata remain transient and bounded. These budgets may delay simulation under load and require native performance testing.

The Activity tab has a recent in-memory feed for travel, real wild outcomes/captures, evolution/level development and ranked results. It retains 100 entries by default, with a configurable hard maximum of 256 (zero disables it), 384-character summaries and 25-row pages. It clears on world restart. No activity rows or presentation timers are serialized to rival JSON.

The default background cursor visits all 5000 IDs in 100 work passes at a budget of 50. Visible actors receive additional bounded movement work. Up to 256 wild contexts are active by default, and a separate turn budget prevents the full population from executing complete 64-turn battles in one frame. Budget pressure changes wall-clock cadence but never fabricates a battle outcome. No unbounded deferred-work queue is built after a long frame or downtime.

Ranked dispatch filters busy rivals before applying its batch limit; busy oldest entries cannot starve later eligible IDs. Active timing advances from a monotonic clock anchored to an epoch value for persistence. Restart deadlines are rebased within the source scheduling range, avoiding prolonged stalls after a host clock correction. Evolution-chain moves are resolved before transient history is cleared, preserving the shared move-learning eligibility checks without saving history.

## Bounded current-state JSON

The host directory is `Saved/PokemonNXT/Rivals`:

- `current.json`: a small schema-3 index, at most 1024 bytes.
- `rivals_00.json` through `rivals_49.json`: at most 50 current shards, each containing at most 100 rival records and capped at **25 MiB**.
- One in-progress `.tmp` replacement at a time during normal live saving, plus the empty OS lease file `current.json.lock`.

A shard holds current state only and is overwritten. There are **no saved activity feeds, match logs, replay receipts, evolution histories, archived generations, or growing history arrays**. Scalar counters saturate. Fixed runtime recent-opponent and recent-map lists contain at most eight IDs and five map IDs per trainer; they are not written to disk.

Each detailed creature is a fixed-order JSON tuple capped at 2048 UTF-8 bytes. Each rival has at most 120 such creatures and 1024 bytes of metadata. The actual portable code contains a compile-time proof that 100 fully populated records fit below the 25 MiB shard ceiling. A full 5000×120 collection necessarily contains substantial current data: the hard aggregate file ceiling is 50×25 MiB, about 1.22 GiB. This is a fixed maximum for current owned creatures, not accumulated play history. Normal early collections are much smaller.

Live autosaving copies only **one 100-rival shard per work item**. A single worker serializes and writes it; the next shard starts only after the previous one completes. Serialization and parsing retain one bounded JSON record at a time instead of constructing a JSON DOM for the entire population. No full 600,000-creature snapshot is duplicated on the game thread. The host still needs enough memory to own the configured live population and its collections.

The save interval is clamped to 15–60 seconds. Changes during a save cycle are coalesced for the next cycle; a slow disk cannot create a growing queue of old snapshots. A cycle can take longer than the interval on slow storage or a fully populated server. Shutdown waits for the active write and flushes current records. Disk/write errors are reported and leave changes dirty for retry. Failure before atomic replacement preserves the previous affected file. A directory-flush failure after replacement reports failure even though the valid replacement may already be visible; it does not falsely report durable success.

Windows writes flush the temporary file and use `MoveFileExW(REPLACE_EXISTING | WRITE_THROUGH)`. Unix writes use same-directory `rename` and a directory flush. The OS lease prevents two live hosts from sharing the same save directory. Atomicity applies to each shard; all 50 shards are not one cross-file database transaction. An abrupt host failure can leave different shards at different recent save points, including the two sides of a ranked pair. Human `.sav` accounts and rival JSON likewise are not a single distributed transaction. This limitation must be assessed in the native recovery tests.

## Migration and validation

Existing single-file native schema-1 and schema-2 saves remain readable. Records and creature IDs are retained; new shard files are completed before the old `current.json` is replaced with the index. Shrinking the active population does not discard inactive records. The original main-build SQL database is not automatically imported by this native-save migration.

The small index is the population commit point. If expansion is interrupted after replacing its last partial shard but before updating the index, the reader validates every ordered record in the shard and keeps the indexed prefix. Only an intact uncommitted suffix is ignored; missing indexed identities, out-of-order IDs or malformed extra records still fail. Explicit smaller codec snapshots commit the reduced index before truncating a shard, making that interruption recoverable by the same rule. Changing the live population setting continues to retain inactive records instead of shrinking saved population.

Invalid JSON, duplicate/out-of-order IDs, bad content references, invalid state, oversized files, missing committed shards or missing committed records stop rival startup without resetting the files. A missing entire index with existing shards still requires operator recovery; it is not treated as a fresh empty population. In-progress battle state and historical feeds are intentionally absent from saves. Newly added current creature fields have explicit defaults when migrating the older native schema that did not store them.

`Tools/validate_rival_save.py PATH_TO_CURRENT_JSON` inspects either the current index/shards or a legacy file without modification. Its reads are bounded even if a file grows after the size check, and duplicate JSON keys and non-finite numbers are rejected. The seven validator tests cover malformed input, identities, maximum population bounds, prohibited history fields, 120-creature/sharded layouts and interrupted population commits. They test the inspection utility, not Unreal execution.

### Recovering a missing index

`Tools/recover_rival_index.py` provides an offline inspection and reviewed repair path when **the entire `current.json` is absent**. Stop the host first. The tool acquires the same OS lease as the native subsystem, validates all present current shards (including unselected suffixes and old higher-numbered shards), checks ordered identities, creature bounds and map/species references against the supplied catalog, and records their SHA-256 fingerprints. It reads at most one 25 MiB shard at a time plus the bounded catalog; it does not collect a second full population in memory.

The shards do **not** record the last committed count. Their maximum contiguous population can include an unfinished expansion; intact higher shards can remain after a shrink. Choose `--count` from a verified previous index or independently recorded saved population. **The current RivalCount project setting is not evidence of the saved count**, because inactive records are retained. If no such evidence exists, the exact previous population cannot be proved; selecting a count is an explicit recovery decision. The tool never guesses it and refuses zero-count resets.

From the plugin folder, with Python 3.10 or newer:

```text
python Tools/recover_rival_index.py inspect PATH_TO_SAVED/PokemonNXT/Rivals
python Tools/recover_rival_index.py inspect PATH_TO_SAVED/PokemonNXT/Rivals --count VERIFIED_COUNT --plan rival-recovery-plan.json
python Tools/recover_rival_index.py apply PATH_TO_SAVED/PokemonNXT/Rivals --plan rival-recovery-plan.json
python Tools/validate_rival_save.py PATH_TO_SAVED/PokemonNXT/Rivals/current.json
```

Review the report before `apply`. It lists the chosen count, maximum contiguous count, records preserved outside that choice, catalog identity and every shard fingerprint. The plan belongs outside the live save directory. The default catalog is this plugin's `Content/Data/world.json`; use `--catalog PATH_TO_WORLD_JSON` when recovering another deployed content version. Apply rechecks the entire plan under the host lease. A changed, missing or newly added shard, changed catalog, corrupt suffix, missing committed record, existing index, or live host prevents the write. All shard bytes remain untouched. The index is published exclusively, so a concurrently appearing index is never overwritten.

The repair uses one fixed `current.json.recovery.tmp`; an interrupted repair cannot accumulate an unbounded series of temporary snapshots. If that file remains after an interrupted repair and the index is still absent, retain it for inspection, remove that repair temporary only after reviewing it with the host stopped, and regenerate the plan. A directory-flush failure after publication is reported as an index already visible with durability unconfirmed. Validate that index before restarting; do not delete it merely to rerun repair. This workflow restores index metadata only. It cannot reconstruct missing/corrupt shards, establish which cross-shard updates committed together, or reconcile a human account `.sav` with rival state.

`python -m unittest discover -s Tools -p test_rival_index_recovery.py -v` runs the offline recovery tests, including intact-prefix restoration, stale/changed plans, gaps, corrupt suffixes, unknown content, overflow, duplicate keys, host lease exclusion, symlinks, no-clobber publication and injected post-publication flush failure. The 19 recovery tests and seven validator tests passed on Linux; evidence and source fingerprints are in `Docs/rival_recovery_test_results.json`. The Windows lease/publication implementation follows the native sharing/write-through policy but still requires Windows execution, alongside the Unreal acceptance checks.

`Tools/test_rival_rules.py` compiles the actual `NXTRivalRules.h` with C++17 and UBSan. Its checks cover scheduler fairness and busy-entry starvation, source-frozen Elo values and tiers, probability boundaries, full 600,000-creature partition capacity, committed-prefix recovery policy, per-shard byte bounds, streaming chunk boundaries, escaping, malformed input and unbounded whitespace. The current executed count and evidence are in `Docs/rival_rules_test_results.json`.

`Tools/test_rival_field.py` passed 10,022 C++/UBSan checks for the new cohort,
spacing, movement-weight, travel and activity-page rules. Of these, 4,623 fixtures
come from executing the corresponding functions extracted from the supplied
standalone `ai_trainers.py`; hashes identify that baseline and the shipped
portable implementation. The remaining cases check bounds and malformed cohort
inputs. This does not execute Unreal actor replication, the native path adapter,
rendering, filesystem I/O or a populated server soak.

`PokemonNXT.Rivals.Persistence` exercises the real Unreal codec with 5000 records, repeated replacement, compact creature growth fields, 120 owned individuals, corruption, invalid-write preservation and expansion/shrink interruption fixtures. This automation test is included but has not executed here. Packaged 5000-rival performance, long-session memory, process-kill recovery, cross-map replication and concurrent human challenges still require the Unreal acceptance run.
