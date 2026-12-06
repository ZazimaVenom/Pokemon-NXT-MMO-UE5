# Dialogue, Journal and host setup completion

The bundled standalone build supplies the behavior and definitions used here.
This implementation does not require a Python server, browser account flow or
HTTP endpoint. Accounts and their progression continue through the host's
existing SaveGame transaction.

## Implemented behavior

- NPC dialogue renders the original player/version/rival/team/legendary,
  six party-slot and trade-context tokens. Unknown tokens use the original
  fallback. Invalid source regions are rejected, replacement text is not
  recursively expanded, and rendering has a 32 KiB UTF-8 limit.
- Contextual interaction checks a faced mansion switch, then hidden items
  underfoot and ahead, before looking for an NPC. The host derives location and
  facing. Source Itemfinder-only, underfoot-only, elevation and collection
  restrictions remain effective. The selector does not mutate a profile;
  its selected action uses the ordinary saved action transaction.
- The Journal publishes original badge/leader names and next Gym for both
  regions, visit/seen/caught/trainer/storage counts, earned unlocks, Cut/Surf
  licences, three story gates and all eleven objectives with progress,
  completion, claimed state and exact money/item rewards. Claiming uses the
  existing authoritative `field_claim` action. Claimed goals remain visible.
- `StartingMoney`, `StartingPokeballs` and `StartingPotions` are configurable
  host Project Settings with source defaults 3000, 20 and 5. They apply to new
  profiles only. Any of the six source starters may be selected in either
  starting region. `WelcomeMessage` supplies the source welcome text and is
  sent from the host when a player joins.
- `bAllowAlphaAtlas` defaults to false, matching source configuration. When
  enabled by the host it allows travel to every playable map without badge,
  outdoor or discovery requirements, and purchases of all positive-price
  buyable items without a local clerk. Destination safety, funds, inventory
  space and item buyability remain validated. The host transmits the flag to
  the UI, so a client's local Project Settings cannot determine access.

## Protocol and validation

`UNXTFieldGameplay::ResolveContextAction(Profile, OutAction)` returns only an
authoritative `field_switch`/`field_hidden` action or false. The controller
supplies the accepted pawn facing before calling it. World-less and client
contexts are rejected.

`UNXTFieldGameplay::BuildJournalState(Profile)` produces a separate owner
message capped at 32,768 UTF-8 bytes. It includes bounded definition counts,
labels and rewards, and returns no partial Journal on overflow. It does not
copy full Pokédex, visited-map, defeated-trainer or personal map arrays already
supplied by other owner state. No additional account fields or history logs
are stored.

The full owner field-state envelope is 56,127 bytes with the shipped catalog.
The conservative separate Journal envelope is 11,881 bytes, including extra
source fields and 4 KiB padding. Field actions remain limited to 32 per page
and partitioned by UTF-8 budget. The list cap of 2,048 exceeds the conservative
1,632-entry full alpha catalog envelope.

Executed checks: 5,639 portable dialogue checks; 4,376 portable hidden-item
selection checks; twelve field content/budget tests; native declaration and
view-contract validation. Portable fixtures come from executing the original
standalone functions, not from the port's expected outputs.

`PokemonNXT.Interface.JournalAndDialogue` native automation is implemented for
actual Unreal serialization/adapters and authority guards. Unreal compilation,
that automation test, live UI, network/save behavior and interaction play tests
still require execution with the target engine. Portable results do not claim
that those engine checks have run.
