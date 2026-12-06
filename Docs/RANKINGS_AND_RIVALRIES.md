# Personal rivalries and the mixed ladder

The native ranking implementation now includes the standalone build's personal
human-versus-bot counters and a combined human/bot leaderboard. This replaces
the earlier bot-only ladder and aggregate-only human rating display.

Each human account owns a map keyed by rival ID, bounded to the fixed 1–5000
population range. A row contains current battle count, human wins, bot wins,
rivalry score and latest battle timestamp. Winning or losing a ranked rival
battle updates that row in the same host account `.sav` commit as the human
rating and aggregate counters. Failed account commits roll back the candidate.
Forfeits count as defeats, matching the original ranked-result path. Counters
saturate instead of overflowing. There is no per-battle event list or archive.

The custom row codec uses 25 bytes plus the map key and container overhead: all
5000 identities add approximately 145 KiB of current data, rather than repeating
tagged property metadata for every field. An account's existing overall save
byte limit remains independently enforced. Bot JSON does not gain any personal
rivalry or human history fields.

Opening the dashboard registers the human competitive profile with the host.
Older native accounts with an existing non-default rating or win/loss count are
included automatically. The combined ladder orders by rating descending, wins
descending, case-insensitive name and stable identity. The player's competition
rank follows the source rule: one plus the number of humans and bots with a
strictly greater rating, so equal ratings share that rank. Personal rivalries
sort by rivalry count and then the opponent's current rating. Both views use
25-row owner-only pages. Inactive rivals remain visible in personal records but
cannot be challenged.

Offline humans are included. The host incrementally enumerates and validates its
account snapshots in batches of at most 32 before publishing a complete ladder.
Registration, ranking results, administrator edits, completed trade recovery and
other durable account commits update the derived index through the account
store's commit event. A late scan cannot overwrite a newer committed row. After
a restart or restore, verified account data takes precedence over any stale
cache generation. Changing account populations during a scan triggers a bounded
retry; an incomplete scan is never shown as a complete empty ranking.

The derived public index uses two rotating Unreal `.sav` cache slots named
`NXT_Rankings_v1_0` and `NXT_Rankings_v1_1`, each capped at 32 MiB, with a maximum
of 100,000 account identities in the scan. Human cache rows use compact bounded
strings and fixed numeric fields. Cache saves are debounced and read back before
success is recorded. A cache failure does not reverse an already committed
account action: authoritative account saves remain the source for reconstruction.
The host scans those saves before exposing any loaded cache. Neither credentials,
private inventories nor the whole personal rivalry map are replicated.

The dashboard also reports rival population, mean/top rival rating and aggregate
rival wins/losses. Its mixed list is shared and refreshed at most once per second;
an actual human ranking change invalidates it immediately. Bot challenges use
the existing authority and availability checks; human rows are informational.

`Tools/test_ranking_rules.py` executes the shared C++ counter, ordering, paging,
migration and cache-observation rules under UBSan. The included native Automation
test `PokemonNXT.Rankings.PersistenceAndCounters` covers a real SaveGame memory
round trip with all 5000 records, compact size and unknown-codec rejection.
That Unreal test has not run in this environment. Source implementation and
portable results are separate from actual Unreal persistence/network execution.

The existing lack of a single atomic transaction across a human `.sav` and rival
JSON shards still applies. Personal human counters and human rating commit
together, but an abrupt host failure between that commit and a rival shard save
can leave the bot's aggregate rating at its previous save point. No growing bot
activity feed was reintroduced; the user explicitly requested current-state-only
bot persistence.
