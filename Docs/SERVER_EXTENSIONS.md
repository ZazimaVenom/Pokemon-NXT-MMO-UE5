# Native trusted server extensions

The plugin provides the standalone server's five notification hooks through
native C++ or Blueprint classes: `Login`, `Logout`, `Move`, `BattleEnd` and
`TradeComplete`. Classes derive from `UNXTServerExtension`. The host explicitly
chooses them in **Project Settings > Plugins > Pokemon NXT > Extensions**.
The list is empty by default; no example or third-party code runs automatically.

The native design replaces the Python module loader. It does not execute Python,
accept uploaded extension files or load classes supplied by a connected player.
The hook subsystem has no RPC or network listener. It exists for each game world
and loads configured classes only on the authoritative Pokemon NXT world; the
main menu and remote clients do not instantiate or invoke extensions.

## Use the included example

Add **Pokemon NXT Extension Audit Example** to `Server Extension Classes`, or
use its native class path `/Script/PokemonNXTRuntime.NXTExtensionAuditExample`.
Restart the host. It logs a trainer's successful world entry and committed
trades. It does not change gameplay and does not log credentials or account
contents. Remove it from the configured list and restart to disable it.

## Create a Blueprint extension

1. Create a Blueprint Class with **NXTServerExtension** as its parent. Save it
   under `/Game/PokemonNXT/Extensions/`, which is included by the supplied cooking
   workflow. An extension stored elsewhere must be explicitly included in the
   project's cook rules; a soft reference in configuration alone is not a
   guarantee that its package is cooked.
2. In Class Defaults, select the desired `Events`. The five event kinds are the
   default. Override **Handle Event**, break the `NXTExtensionEvent` struct, and
   branch on `Type` to handle the notifications you need.
3. If overriding **Initialize Extension**, call the parent implementation to
   subscribe the class-default `Events`, or explicitly call **Subscribe** for
   each desired kind. A duplicate subscription never duplicates delivery.
   **Unsubscribe** removes a subscription immediately. **Shutdown Extension**
   is the place to release any timers/delegates owned by your extension.
4. Add the Blueprint class to `Server Extension Classes`, cook it with the game,
   and restart the host. `Get Extension Status` reports loaded/rejected entries.

Callbacks receive detached read-only notification fields. They do not receive a
mutable saved profile or player-supplied state. Callbacks are observation-only:
do not synchronously change gameplay, write accounts, perform world travel,
start blocking I/O or run long/latent operations. Controller/admin mutation
entrypoints reject notification reentry. If an extension needs gameplay work,
schedule validated intents for a later active-play tick and preserve the normal
ownership, transaction and validation rules. Check `IsWorldShuttingDown()` before
scheduling or executing them; cancel them in `ShutdownExtension`. This is trusted
host code, not a sandbox. Native C++ must honor the same rules rather than
bypassing the public entrypoints.

## Native extension class

Derive a project class from `UNXTServerExtension` and override
`HandleEvent_Implementation(const FNXTExtensionEvent& Event)`. Its constructor can
set the protected `Events` array. Override `InitializeExtension_Implementation()`
only if registration needs custom logic; call the base implementation if using
the `Events` list. `UNXTExtensionAuditExample` in `NXTExtension.cpp` is a complete
compiled-in example. A separate C++ module must depend on `PokemonNXTRuntime`.

## Notification contract

`PlayerName`, optional `OtherPlayerName`, current/previous map and tile,
`BattleKind`, `Outcome`, `bWon` and `bCaptured` describe the event without exposing
passwords, keys, session IDs, network addresses or full inventories. Sequence and
UTC time are assigned by the host subsystem. They identify notifications within
the current world; they are not persisted history or durable business IDs.

`bPersistenceConfirmed` distinguishes a verified save from accepted in-memory
movement and a logout whose final save failed. Login means joining the world,
not merely completing authentication. Movement is emitted after the accepted
authoritative movement/transition, including applicable Surf/travel changes.
Battle notifications describe authoritative completed results; failed
transactions must not claim committed rewards. `TradeComplete` is emitted only
after the native two-account commit point. The integration sites in the player
controller and social subsystem determine each event's precise outcome.

After a successful administrative account/rival checkpoint, the subsystem enters
shutdown-notification mode. Only logout events remain admissible and carry
`bWorldShuttingDown=true`. Observe these events without creating new intents or
writes; the host is exiting immediately after releasing its sessions. A failed
checkpoint does not enter this mode, so normal play and recovery remain active.

The hooks are notifications, not transaction vetoes. An extension cannot cancel
an already committed trade by returning from a handler. The old server passed
live Python objects; the native API intentionally supplies bounded detached
data and retains account authority in the normal native services.

## Bounds and lifecycle

- At most 32 configured, distinct non-abstract extension classes are loaded per
  world. Invalid, missing, duplicate and excess entries are reported and skipped.
- Each instance can subscribe once to each of five kinds. Instances are retained
  through reflected references and a callback lifetime guard.
- Pending notifications are capped at 256. Payload text and coordinate bounds
  are checked before enqueue. Overflow drops the new notification and increments
  a bounded diagnostic counter; it cannot roll back the original game action.
- Callbacks are synchronous but never recursively entered. Nested native
  publications queue their notifications behind the current event. Causal depth
  is capped at eight even if processing continues on a later tick. At most 64
  queued events are processed per drain (configurable from 1 to 64).
- A callback exceeding the configured warning threshold (default 50 ms) has its
  future subscriptions disabled for that world. This checks elapsed time after
  returning; it cannot preempt a blocked or crashing callback. Unreal C++ builds
  do not provide Python-style exception isolation. Only install trusted code.
- World teardown clears pending notifications, disables subscriptions and calls
  `ShutdownExtension`. A newly hosted world creates new instances. No extension
  object, queue or hook history is added to account `.sav` or rival JSON files.

`Tools/test_extension_rules.py` executes the actual queue and policy with
GCC/UndefinedBehaviorSanitizer. It checks FIFO/copy behavior, masks, authority,
overflow, recursive publication across multiple ticks and cancellation during
teardown. It does not load a Blueprint or execute Unreal callbacks. UHT, native
compilation and packaged host/client extension behavior still require Unreal.

API references: Epic's [UWorldSubsystem](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/UWorldSubsystem),
[UFunctions](https://dev.epicgames.com/documentation/en-us/unreal-engine/ufunctions-in-unreal-engine?application_version=5.8),
and [object pointer](https://dev.epicgames.com/documentation/en-us/unreal-engine/object-pointers-in-unreal-engine) documentation.
