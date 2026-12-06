# Native items, creatures, party and growth

`NXTItems.cpp` implements these systems on the authoritative host, using the supplied 0.6.12-alpha `content.py`, `growth.py`, `items.py` and published content records as its reference. It does not start or call Python during play. Account actions operate on the controller's detached transaction candidate and are published only after the account save succeeds.

## Implemented behavior

- Species and varieties are validated against the supplied registry. New creatures preserve native initial learnset order, personality, IVs, EVs, nature, friendship, regular ability slot, original trainer and source-specific wild held-item probabilities. Missing native moves are never replaced with invented Tackle.
- Native six-stat arithmetic, six growth curves, level 100 limit, HP preservation, EV stat/total limits, held training modifiers, friendship changes and participant/Exp. Share distribution. Host Experience Rate applies to total battle EXP; its default is 1.
- Durable queued move choices record exact source species and source level. Accepting or declining validates earned provenance. Reminders expose only the current species' earned moves; they do not invent ancestral progression. Teaching/resetting a slot clears PP upgrades. TM/HM compatibility uses the published machine list, including the source Kanto HM replacement restriction.
- Medicine, status cures, revival, PP recovery/upgrades, vitamins, Rare Candy including fainted recovery, Skill Capsule, Sacred Ash, Poke Flute, Repel and evolution-item use. Failed or no-effect actions do not consume inventory. Battle item use is delegated to the native battle adapter so it participates in turn order and rollback.
- Level, friendship, stone, trade and held-item trade evolution; pause/resume choices; source-approved fractional EXP migration when growth curves differ. Unsupported source evolution methods are not silently converted into level evolutions. Trade flags are added only to transferred copies in the host's atomic two-account transaction.
- Native held rules retain their Kanto/Johto namespace. Equip swaps return the former held item atomically, preserve written mail, and preserve unindexed native held items in a source-specific reserve. Inventory/reserve counts are capped at 999. Human mail records are current inventory only, are pruned on sale, and are capped at 1,024 entries of 144 characters each. They are not an activity history.
- Center healing and PC checks require proximity to authored nurses/PCs; healing retains PP upgrades and stores the authored respawn/return route. Party order, deposit and withdrawal enforce party/storage capacity and keep a healthy party member. Storage capacity remains configurable.
- Kanto marts use the particular clerk's authored stock and reviewed legacy aliases. Johto shops use the original clerk classification and buyable-item rules. Sale prices come from the item mechanics records. Bag capacity and the port's shared 999,999,999 money limit are checked before mutation.

## Native UI routes

The Party panel presents current party and a paginated PC slice with named moves, PP, stats, IVs/EVs, nature, ability, gender, friendship, held item/mail, pending learning, reminders, and available evolution pause/resume controls. Stored summaries retain the same owner-authorized progression controls. The Bag provides party/PC targets, named move slots, compatible evolution choices, written mail, held-item exchange, and paginated source-specific reserves. The Shop shows the nearby clerk's stock and quantity controls for buying and selling. Field services remain accessible from the item's field-action button. These UMG routes are implemented source; visual layout and packaged input still need engine verification.

## RPC action contract

All indices are zero-based. Creature targets use a party index or `s` followed by a storage index where that source item allows storage. UI-facing commands are server validated; prices, effects, stats, move compatibility and evolution eligibility are never accepted from the client.

| Action | Argument |
| --- | --- |
| `use_item` | `item:target[:moveSlot or evolutionTarget]` |
| `give_item` | `item:target[:mail text]` |
| `take_item` | `target` |
| `give_reserve` | `kanto:sourceId:target` or `johto:sourceId:target` |
| `buy`, `sell` | `item:quantity` |
| `learn` | `target:moveSlot` or `target:skip` |
| `remember` | `target:moveId:moveSlot` |
| `evolve` | `target:targetSpecies` |
| `defer_evolution`, `resume_evolution` | `target:targetSpecies` |
| `deposit`, `withdraw` | party/storage index |
| `swap` | `partyIndex:partyIndex` |
| `swap_storage` | `partyIndex:storageIndex` (atomic exchange at PC, including full storage) |
| `switch` outside battle | party index to move to the front while retaining the other party order |
| `heal` | empty |

Field services such as bicycle, fishing, fossils, prizes, apricorn crafting and Pokeblocks belong to `NXTFieldGameplay.cpp`. Battle captures, X-items, escape items and Tera behavior belong to the native battle adapter. An item definition is not, by itself, evidence that every associated world event has been runtime tested.

Raw held-item records resolve their authoritative source namespace and source ID to a catalog key when one exists. This covers authored Johto trainer holders, reserve equipment, taking an item back into the Bag, and trade-item evolution eligibility. A missing or mismatched saved key cannot suppress the native held role; unmapped native IDs remain bounded reserve entries. Kanto raw holders retain their exact FireRed legacy rules. The native adapter and Unreal persistence path still require engine execution to validate this integration.

## Verification and remaining gates

`Tools/test_item_math.py` compiles the shipped `NXTItemMath.h` using C++17 and undefined-behavior sanitization. Its 4,304 immutable expected results were generated by executing the original Python content/items/growth classes, independently of the new C++ implementation. They cover every published move's PP upgrades, friendship modifiers, vitamin limits, EV limits, approved growth-curve migrations and healthy/fainted HP preservation. The test report records reference source and header SHA-256 hashes. Regenerate fixtures only against a reviewed baseline:

```text
python Tools/test_item_math.py --refresh-baseline ORIGINAL_ROOT --baseline ORIGINAL_ROOT
python Tools/test_item_math.py
```

This arithmetic test does **not** compile Unreal reflection code, run the native transaction adapter, prove UI accessibility, validate packaged networking, or establish complete game parity. A UE 5.8 editor/server/client build and interactive account/save/trade/item/evolution tests remain required on an installed engine.

Source limitations remain visible: the supplied server has no Move Deleter action even though its Kanto TM rejection mentions that service; its free native reminder can replace an HM. Evolution methods outside level/stone/trade/tradeItem/friendship remain unsupported in the supplied source. The original and the port also require actual valid species variety artwork rather than synthesizing missing variants.
