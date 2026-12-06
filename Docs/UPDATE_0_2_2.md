# 0.2.2 native source update

Historical release note. For current hosting, installation and transport behavior, see [UPDATE_0_4_2.md](UPDATE_0_4_2.md).

This update closes confirmed persistence and duel restoration defects and adds
an executable Windows path through the remaining build/import/multiplayer smoke
steps. Complete source and all original supplied assets remain included.

## Changes

- Account, host identity and trade-journal loading now distinguish a definitely
  absent save slot from corrupt or unavailable storage. An ambiguous existence
  result cannot authorize an account/key replacement or discard an unresolved
  trade. Trade intent writes use readback and the shared uncertain-outcome policy.
- Ending a player duel clears the cached adventure battle before restoring the
  normal profile, preventing an earlier battle's ID and audio events from being
  replayed over the duel result.
- Missing rival `current.json` has a bounded offline inspection/recovery tool.
  It requires a reviewed explicit record count, fingerprints and validates every
  present shard and the deployed catalog, obtains the host lease, and publishes
  only an absent index. It never rewrites shards or guesses the lost committed
  count. See `RIVALS.md` for recovery commands and limitations.
- `BuildGame.ps1` creates or resumes a project, builds/tests/imports with Unreal,
  runs the three-process smoke runner, and packages a Development client with an
  optional dedicated server. Unique reports and stage logs are kept on failures.
- `RunLiveAcceptance.ps1` and its development-only native driver exercise the
  normal encrypted account and gameplay APIs in a listen host and two separate
  clients. Required assertions cover starter identity, movement/peer replication,
  chat, a resolved duel turn/restoration, a two-owner money trade, manual saving
  and relogin state. No authentication bypass or injected account save is used.
  The driver is compiled out of Shipping builds and inactive without its test
  arguments in Development builds.

## Validation

Executed here: 47 portable C++ account/trade policy checks, 19 filesystem recovery
tests, seven rival validator tests, native source contracts, and the complete
source-asset integrity check. These are source/portable checks, not engine runs.
The previously executed unchanged battle, item, world, UI, audio and rival-rule
reports remain included with their stated scope and source hashes.

**Not executed:** Windows PowerShell, UE5.8 compilation/UHT/UBT, the new live
runner, asset import, cook/package, rendered UI/audio, public networking, full
playthrough parity, native storage fault injection, or the six-hour capacity
soak. No ready-to-play or production-performance certification is claimed.
