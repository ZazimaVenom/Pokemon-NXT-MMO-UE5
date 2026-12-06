# Native host administration

The standalone local administration catalog now has a native command dispatcher:
**81 canonical commands and 21 aliases** in `NXTAdminRules.h`, with handlers in
`NXTAdminSubsystem.cpp`. Administration is available in the local listen host's
native Admin panel and through `nxtadmin <command>` in the local host/dedicated
server console. It has no player chat route, HTTP endpoint or administrator RPC.
Remote player controllers are not authorized to invoke it.

Enter `help`, `help <category>` or `help <command>` for syntax. Account targets
are exact case-insensitive native usernames. Pokémon targets are their stable ID
or `party:1` through `party:6`. Quote catalog names containing spaces. Catalog
commands resolve exact IDs or unambiguous names; guesses and ambiguous matches
are refused. Numeric SQL account IDs from the old server are not native account
identities.

## Implemented command groups

| Group | Native commands |
| --- | --- |
| Console | `help`, `confirm`, `cancel` |
| Host information | `serverinfo`, `who`, `online`, `version`, `uptime`, `time` |
| Player inspection | `playerinfo`, `where`, `team`, `collection`, `pokemoninfo`, `bag`, `money` |
| Catalog | `species`, `items`, `moves`, `maps`, `iteminfo` |
| Pokémon administration | `givepokemon`, `removepokemon`, `heal`, `healall`, `evolve`, `setlevel`, `setexp`, `learn`, `forget`, `setnature`, `setivs`, `setvariety`, `setshiny` |
| Inventory/economy | `giveitem`, `removeitem`, `setitem`, `clearinventory`, `givemoney`, `removemoney`, `setmoney`, `economy` |
| World | `teleport`, `goto`, `unstuck` |
| Trading | `tradecancel`, `tradehistory`, `blocktrade` |
| Moderation/access | `warn`, `warnings`, `kick`, `ban`, `unban`, `lockaccount`, `unlockaccount`, `resetpassword`, `freeze`, `unfreeze`, `history` |
| Diagnostics | `connections`, `ipinfo`, `gc`, `memory`, `threads`, `logs` |
| Maintenance | `save`, `saveall`, `reloadconfig`, `shutdown`, `restart`, `cancelshutdown` |
| Developer controls, disabled by default | `createaccount`, `clonepokemon`, `testbattle`, `win`, `lose`, `endbattle`, `sethp`, `setstatus`, `addmove`, `clearmoves` |

Aliases preserve the supplied catalog, including `status`, `players`, `profile`,
`stats`, `location`, `pokemon`, `balance`, `gp`, `rp`, `gi`, `tp`, `teleportplayer`,
`setlocation`, `bring`, `dbsave`, `reload`, `stop`, `quit`, `battle`, `spawnwild`
and `commands`.

## Authority, previews and durable changes

Project Settings exposes console enablement, developer enablement, disabled
commands and the confirmation lifetime (15–300 seconds, default 60). Developer
controls are off by default. `reloadconfig` reloads only these administration
settings and registration enablement; it rejects changes to unrelated game
settings until a normal host restart.

Destructive commands prepare a detached candidate and return a one-use
`confirm <token>` instruction. At most 16 previews can exist. Tokens expire and
belong to the originating local host session. Confirmation prepares the command
again and checks target generations/revisions, exact sessions, busy state,
configuration and schedule fingerprints. A changed target requires a new
preview. Confirmation cannot kick a replacement login session accidentally.

Profile and moderation changes use the account store's durable administrative
transaction, including a success audit in the same account snapshots. Batch
healing/checkpointing uses the bounded multi-account recovery journal; a batch
that cannot fit is refused as a whole. Committed data is published to connected
players after the commit point. A pending recovery is reported as committed and
must not be retried as a new grant. Online busy players are refused for profile
editing; `healall` lists and skips busy players.

Timed/permanent bans, independent account locks, freezes and trade restrictions
persist on the host. Ban/lock/password reset invalidates the current credentials
or admission session and disconnects the selected connection. A freeze leaves
chat and login available while rejecting gameplay. Blocking trade cancels an
uncommitted offer. Unban does not remove an independent account lock.

Warnings, administrative history and committed trade history retain the most
recent 100 events per account. A separate host-only console ledger retains at
most 512 records in a `.sav` capped at 2 MiB. It contains bounded command/target
summaries, never generated passwords. This administrative history is separate
from rival JSON; no bot battle/travel history is added.

Password resets and developer account creation generate a new strong password.
The native host panel shows it only in the current result. For console execution,
the plugin verifies an interactive Windows terminal and writes the secret
directly to that terminal. It never sends the secret through Unreal's generic
logging output. Redirected/log-only console password commands are refused before
mutation; use the native host panel instead. Copy the one-time result before
leaving the panel.

## Gameplay-safe administration

Grants retain species/variety validation, unique ownership, collection and item
stack limits. Removals preserve a viable party. Normal `learn` and `evolve`
commands use authored earned-move/evolution handlers and consume a required
evolution item. `addmove` is a separate developer command. Level/EXP edits
preserve chosen moves and use the source growth curves/pending-learning rules.
IV input order is HP, ATK, DEF, SPA, SPD, SPE; the native storage mapping is applied
explicitly. Teleports check playable maps, personal object collision, land and
warp exclusion, then use the normal relocation/return-state logic.

`testbattle` uses a cloned native duel against a generated opponent. Player moves
go through the native battle engine and the opponent submits legal choices.
Its HP, items and outcomes do not overwrite the adventure party or award captures,
EXP, badges or money. `win`, `lose` and `endbattle` only control these marked
console test duels. They refuse ordinary wild, trainer, rival and player battles.

The native shared currency cap remains 999,999,999. It deliberately replaces the
standalone console's 2,000,000,000 ceiling so administrative values remain valid
for the same native account/trade rules as normal play.

## Shutdown and restart

`shutdown [seconds]` and `restart [seconds]` require confirmation and accept a
delay up to 3600 seconds. `cancelshutdown` cancels an unstarted schedule. Shutdown
checks persistence state and uses normal engine teardown. Unresolved account or
rival save errors block the administrative exit.
Account checkpoints and the final rival save are verified while all sessions
remain open. Any failure displays the save error and cancels shutdown while
preserving the live world, sessions and unsaved rival state for recovery.
Only after both checkpoints succeed are ephemeral interactions and sessions
released, without another profile write, immediately before normal engine exit.

Launch a packaged client/listen host or dedicated server with `Tools/RunHost.ps1`
when using `restart`. This supervisor inherits the interactive console and
relaunches only for the explicit native restart exit code 75. Ordinary exit or a
crash code does not cause an automatic restart loop. It does not alter firewall,
DNS, accounts or server settings.

```powershell
.\PokemonNXT\Tools\RunHost.ps1 -Executable 'D:\NXT\Build\PokemonNXTGameServer.exe' -log
```

## Validation scope

`python Tools/test_admin_rules.py` compiles and executes the actual shared
registry/parser/bounds implementation with GCC and undefined-behavior checks.
It covers all command/alias identities, quoting, escapes, malformed/control input,
argument bounds, number parsing and ban duration limits. The account-policy suite
covers the shared persistence decision rules separately. These do not execute
Unreal command handlers or `.sav` platform I/O; native command execution remains
an explicit engine acceptance step.
