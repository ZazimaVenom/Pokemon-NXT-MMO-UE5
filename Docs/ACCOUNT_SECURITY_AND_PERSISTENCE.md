# Native account implementation and release checks

## Implemented source

Accounts use Unreal `USaveGame` objects serialized by `SaveGameToMemory` and written
through Unreal's native `ISaveGameSystem`. Account data is never sent to an HTTP
service, stored in JSON, or loaded from a client's save file. The client only
sends an authentication response and gameplay intentions through its owning
PlayerController. The authoritative game controller supplies profile mutations.

Each account has two rotating `NXT_Account_<SHA256(username)>_0.sav` / `_1.sav`
snapshots. There is no append-only archive. The host loads the valid snapshot
with the highest generation; a corrupt latest snapshot can fall back to the
previous one. If neither valid snapshot can be loaded, sign-in fails without
resetting or overwriting the account. A successful material action is saved
before success is returned; movement positions are dirty snapshots saved on a
configured timer or disconnect. A serialized account is limited to 8 MiB.

Each ordinary account write now reads back and compares the complete serialized
bytes before publishing its new generation. If the native write reports failure
but the complete bytes are present, the action is committed. If verification
fails, removing the candidate slot establishes rollback while the alternate
snapshot remains untouched. If neither exact commitment nor removal/absence can
be confirmed, sign-ins and mutations stop with an explicit uncertain-outcome
message; the host must preserve and inspect the save folder. An existence-check
I/O error is not treated as an absent file.

The host profile permits at most 32,768 finite progress flags, each nonempty and
at most 128 characters. This accommodates seen/caught records for all species and
varieties alongside trainer, visited-map, item and story state. The same 8 MiB
serialized-account cap still applies to the complete profile; larger aggregate
data is rejected before replacing its saved snapshot. Flags contain current
progress, not an appended event history, and clients cannot submit a saved flag
array through account RPCs.

Field counters allow at most 4,096 fixed keys, each nonempty and at most 96
characters, with values from 0 through 1,000,000,000. This includes one win count
and one latest-win time for each of the 1,294 trainers, plus finite field state.
Repeated victories update the same two trainer keys; they do not append battle
history. Win counts saturate at the value limit, and latest-win timestamps use
seconds since 2020-01-01 within that same bound. The full serialized profile
remains subject to the 8 MiB save cap.

Background saves operate on detached serialized bytes, not mutable UObjects.
Only one background account write runs at a time. An action on the same account
returns a retry message while that account's autosave is running. A failed write
does not advance its committed generation. Shutdown joins the retained save
future before saving the newest dirty state. Disk failures retain dirty state
for retry and produce a host log error. No software can promise survival of all
power failures or storage-device failures; rotating snapshots preserve a prior
copy while its replacement is being written.

An OS-owned exclusive lock on `Saved/SaveGames/NXT_Host.lock` prevents two host
processes from writing the same account directory concurrently. The lock file is
coordination only; all account and host-key content remains in `.sav` files. A
stale lock filename is harmless because the operating system releases its lock
when the process closes or crashes. A second host needs a separate Saved folder.

## Authentication

- Account names are normalized to lowercase ASCII and limited to 3–24 letters,
  digits, underscores or hyphens. The `nxtbot` namespace is reserved.
- Clients derive a 32-byte verifier using PBKDF2-HMAC-SHA256 with a random
  32-byte salt and 600,000 iterations. The client runs this work on a worker
  thread. Passwords are 10–128 characters and are not saved or transmitted.
- The host produces a cryptographically random, short-lived 32-byte challenge.
  A challenge is bound to one connection and consumed on the first response.
- Logins use HMAC-SHA256 over the protocol domain, canonical username, salt and
  nonce. Registration submits the verifier, not a plaintext password.
- Both response types are wrapped in RSA-3072 OAEP with SHA-256 and MGF1-SHA256.
  The payload binds version, operation, nonce and username hash. Login proofs
  and registration verifiers therefore are not exposed in unencrypted packets.
- The client validates the challenge shape, username, operation and public-key
  consistency automatically. No fingerprint is entered by the player. A key
  received from the host protects the response envelope, but does not establish
  an independently pinned server identity.
- The host private key is stored in `NXT_HostIdentity_v1.sav` on the host only.
  Preserve this file when updating/moving the host. Losing it changes the host
  identity but does not require players to enter a new fingerprint. It does not
  automatically reset existing accounts.
- Duplicate simultaneous account sign-ins are rejected. Challenge requests have
  configurable per-peer token buckets, per-connection delay, bounded pending state and a host-wide request budget. Peer identities come from the actual transport connection, not a client-supplied address.

The host administrator controls the save directory. Anyone with access to host
private-key/credential saves must be treated as having host-level access. The
`.sav` extension by itself is not an authentication or anti-cheat mechanism.

## Direct Unreal transport

Version 0.4.2 uses normal Unreal listen-server connections. It removes the
mandatory AES-GCM handler/ticket configuration and accepts a plain host address.
Previously generated encryption settings are cleared automatically before
connecting or listening. The native account challenge and RSA response envelope
remain in place, independently of packet encryption.

Gameplay packets are not encrypted by this plugin, and the automatic challenge
key does not independently authenticate the host. See
[NATIVE_ENCRYPTED_TRANSPORT.md](NATIVE_ENCRYPTED_TRANSPORT.md) for the current
transport behavior and regression scenarios. No Unreal runtime or packet-capture
validation was available in the authoring environment.

## Two-account trade commits

Player trades use a bounded native `.sav` intent journal containing both complete
post-trade account snapshots and their expected generations. The complete journal
is byte-verified before the transaction is accepted. The post-trade state must be written and byte-verified into both rotating slots
for both accounts before the journal is removed. This prevents an independent
backup fallback from resurrecting a transferred Pokemon on its previous owner. Recovery runs before sign-in or
profile mutation, is idempotent, and refuses to overwrite conflicting newer
account generations. This is one in-progress transaction, not a growing archive.

If the intent is committed but an account write fails, the trade remains committed
and account actions pause until recovery completes. If storage failure prevents
confirmation or cleanup of an incomplete intent, the host stops account writes
and reports that the outcome needs recovery. Operators must preserve and recover
the save folder as one set; copying only one participant's old snapshot can break
transaction consistency. The journal is capped at 17 MiB, with each account still
subject to its 8 MiB limit.

## Checks provided

`Tools/test_auth_protocol.py` independently verifies six protocol properties
using Python cryptographic primitives and the OpenSSL command-line tool:
PBKDF2/HMAC known-answer vectors, username/nonce binding, wrong-password proof
mismatch, RSA-OAEP round trip and ciphertext tamper rejection. These passed in
the preparation environment. They are not a compile or execution of Unreal C++.

`Tools/test_trade_journal.py` compiled and executed the shared C++ journal
completion policy with simulated storage: 14 ordering fault cases and 11 intent-write fault cases passed, including every
write failure, crashes between writes, and post-trade backup corruption without
ownership duplication. These test the production ordering helper, not Unreal
serialization or real-disk failures.

`Tools/test_account_write.py` compiles the shared ordinary-account write policy
with simulated storage. Its 17 write fault cases and five save-existence classifications cover misleading write return codes,
partial data, read failures, cleanup failures, and existence-check errors while
preserving the alternate snapshot. These are native C++ policy tests, not an
execution of Unreal save APIs or an actual disk-fault test.

`PokemonNXT.Accounts.*` Unreal automation tests cover the C++ crypto wrappers,
RSA envelope, username policy and profile bounds. Run them after compiling in
Unreal 5.8. They have not been executed here because Unreal is unavailable.

Required packaged-host tests include concurrent registration races, duplicate
sign-in, expired/replayed challenges, malformed challenge keys, packet loss, disconnect
while autosaving, immediate restart, disk-full save rollback, corrupt latest
snapshot fallback, corrupt-both fail-closed behavior, second-host lease rejection,
client attempts to mutate another account, direct host/client connection, and
completed trade followed by one-owner latest-slot corruption (which must never
resurrect the transferred creature).
Test `.sav` compatibility and deliberately malformed saves in a disposable save
folder; server-local file corruption is not equivalent to a remote input test.


## Native host administration and moderation

Account snapshots now carry independent bans (permanent or UTC-expiring), login
locks, gameplay freezes and trading restrictions. Bans and locks are checked
both before the authentication challenge and when its response completes.
Password resets invalidate pending authentication and active account sessions;
ban/lock commits do likewise. The owning controller is disconnected by the host
administrator integration. Unban does not clear an independent login lock.
Freeze permits chat/login but gameplay guards reject movement and actions.

Host administration reads detached account views without password material and
uses both durable generation and in-memory revision as confirmation guards.
A character change between preview and confirmation rejects that stale plan.
Online and offline accounts use the same validated `.sav` transaction path.
Every account retains at most 100 current warning entries, 100 administrative
audit entries and 100 trade entries, each with bounded timestamp, command and
detail fields. The rings replace oldest entries; they do not grow forever.
These administrative records are human account metadata, not rival bot history.
Generated or reset passwords never enter those records.

Administrative edits and password resets use one `NXT_AdminIntent_v1.sav`
recovery journal, capped at **32 MiB** and **1,000 accounts** per batch. The host
validates the complete batch, including every generation/revision guard and
per-account **8 MiB** bound, before publishing a verified durable intent. The
intent is the commit point. Both rotating slots for every affected account are
then written and read back before the intent is deleted. A failure after that
point pauses account activity and replays the same desired snapshots; it never
reapplies a grant or reports a committed mutation as rolled back. A batch that
exceeds its bound is refused as a whole, never silently split into transactions.
This also prevents fallback to an old password or old moderation flags when a
single slot is subsequently corrupted. A damaged/ambiguous journal fails closed.

The account inspection directory is a bounded index of existing hashed snapshot
filenames. Listing loads at most 32 validated account pairs per page. It never
sends the directory or raw account saves to remote players. A damaged identity
or unreadable snapshot produces an explicit failure instead of silently dropping
an account from administration or the combined ladder.

`Tools/test_host_controls.py` executes the production shared moderation expiry,
generation/revision and journal-write ordering policy under C++/UBSan. Its 4,432
checks include failure at every slot boundary for 1, 2, 100 and 1,000-account
batches and idempotent replay. This is policy execution; actual Unreal SaveGame
serialization, Windows disk faults and administration UI still require their
native acceptance runs.
