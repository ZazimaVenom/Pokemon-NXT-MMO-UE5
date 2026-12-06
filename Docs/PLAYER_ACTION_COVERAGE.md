# Player action coverage audit

This is a source-contract audit against `Server/nxt/world.py::dispatch` and the supplied browser client's action buttons in 0.6.12-alpha. It confirms native handlers and UI routes exist. It is not an Unreal build, packaged-play test, or proof of complete game parity.

| Original player operation | Native route |
| --- | --- |
| `move` | Authoritative `ServerStep`, collision/transition validation, replicated pawn |
| `chat` | General/Trade chat through social RPC |
| `invite`, `invite.answer` | Nearby trainer trade/duel invitations and acceptance/decline |
| `ai.dashboard`, `ai.challenge` | Nearby rivals, ranked rival pages and challenge action |
| `trade` | Offer, lock, confirm and cancel with two-account durable commit |
| `battle` | Native battle action dispatcher and battle UMG controls |
| `encounter` | Search button; host validates encounter terrain, party, Safari and Repel |
| `npc`, `interact` | Interact button/key, trainer preview and field action pages |
| `heal` | Source bare operation rejects; native healing also requires a nearby authored nurse |
| `journal.claim` | Field/Journal objective claim buttons |
| `pc` | Deposit/withdraw at authored PC/nurse services |
| `pokemon.learn`, `pokemon.remember` | Party and paginated PC summaries, pending choices and reminders |
| `pokemon.evolve`, defer/resume | Party/PC growth controls and explicit Bag stone targets |
| `party` | Stable move-to-front, adjacent reorder, PC deposit/withdraw and atomic party/storage exchange |
| `buy`, `sell` | Nearby-clerk Shop with quantity controls |
| `use` | Targeted Bag actions, battle items and dedicated field actions |
| `item.give`, `item.take` | Held-item/mail controls and source-specific held reserve pages |
| `item.service` | Native apricorn, coins, prizes, powder and Pokeblock actions; Bag can feed stored targets |
| `travel` | Discovered outdoor waypoints and home hubs after the travel unlock |
| `surf` | Native shoreline/partner/badge validation and replicated Surf presentation |
| `unstuck` | Field menu Return home |
| `ping` | Unreal networking/connection management replaces the WebSocket ping operation |
| `save` | World menu Save my character; native actions also save on the host |

The supplied player dispatcher has no creature release, nickname or Move Deleter operation. These were not invented for the port. Its Kanto TM error mentions a Move Deleter despite that absent service; the supplied free move reminder can replace an HM.

The audit corrected stable party order, atomic exchanges when both party and storage are full, stored-Pokemon Pokeblock feeding, native Bag Poke Flute story priority, Escape Rope access, Kanto key-item dispatch, and waypoint UI exposure. Server view revisions reject stale party/inventory actions, and committed profiles republish the requested bounded PC page.

Intentional transport/UI differences include native server-owned `.sav` accounts instead of the original HTTP/WebSocket account stack, bounded network pages, the shared 999,999,999 money cap, and manual saving from the world menu outside battle. Battle state changes already use the host transaction path. A full UE editor/server/client validation remains necessary to confirm all visual routes and end-to-end behavior.
