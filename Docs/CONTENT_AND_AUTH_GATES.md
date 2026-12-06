# Content compatibility and authentication controls

The native login RPC carries protocol version 3 and a SHA-256 content identity.
The host compares both before creating an authentication challenge. The client
checks the host's values again before deriving or sending a credential response.
An authenticated controller can only result from an accepted content exchange;
sending the credential-response RPC first cannot bypass it.

The identity is computed from the actual staged bytes of `world.json`,
`import_manifest.json`, `field_rules.json` and `audio_catalog.json`, with a domain,
protocol and explicit filename/size framing. These are all JSON inputs directly
loaded by runtime subsystems. The manifest includes the published source asset
digests. Reads use a 64 KiB buffer and a 64 MiB maximum per file. Missing/invalid
files fail closed. Identity is cached per game instance; content changes require
restarting both host and clients with the complete matching content pack.

This is compatibility checking, not anti-cheat attestation: a modified client
can report a known identity. Gameplay intents remain independently validated by
the authoritative host. It does not hash cooked graphics packages at login.

Project Settings > Plugins > Pokemon NXT > Authentication now provides:

| Setting | Default | Range |
| --- | --- | --- |
| Auth Attempts Per Peer Minute | 6 | 1–600 |
| Auth Attempts Global Minute | 600 | 1–60,000 |
| Auth Peer Cache Limit | 4,096 | 64–65,536 |
| Auth Peer Idle Seconds | 300 | 60–3,600 |
| Auth Minimum Request Seconds | 2 | 0.1–10 |

The peer allowance matches the standalone token-bucket behavior: an initial
burst equal to the configured minute capacity, replenishing continuously over
60 seconds. The key is the server's actual remote network address, without its
port. Reconnecting or changing account names does not reset it. Players sharing
one public address also share its allowance. The local listen owner has a
separate `local-host` bucket. No client RPC supplies the peer identity. A UDP
proxy shares its observed socket address's allowance; forwarded addresses and
client-provided headers are never used to bypass that limit.

The global bucket limits accepted challenge work across all sources. A rejected
peer cannot spend another peer's global allowance. The peer cache only removes
idle entries; a full cache refuses new sources rather than evicting an active
limit. Its maximum size and idle duration are configurable and clamped.

Inherited Unreal `ServerExecRPC` and AI logging RPCs reject remote controllers.
Their implementations repeat the local-authority check before forwarding to the
engine, so direct native calls cannot skip it. `AddCheats` and `EnableCheats` also
refuse remote/client controllers, including Development and editor games. The
listen owner's native administration panel and the real dedicated host console
remain available; a remote `ServerExec` command cannot enter that local path.

`Tools/test_auth_gate.py` compiles and executes the shared portable policy with
UBSan. `PokemonNXT.Network.ContentAndAuthLimits` additionally tests the real
Unreal streaming hash and file failure cases when run in the engine. The latter
has not been executed in the authoring environment. No network load or attack
test is implied by a portable policy pass.

Version 0.4.0 advances the wire protocol because its journal, inspection and rival presentation messages changed. Hosts and clients must use the same updated plugin; account `.sav` and current rival JSON formats are unchanged.
