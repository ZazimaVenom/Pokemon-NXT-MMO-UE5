# Native audio routing and validation boundary

The runtime reads the supplied `audio_catalog.json` and resolves imported native
Unreal sound assets. All 2,366 catalogued clips are included in the import
manifest. `Tools/test_assets.py` checks source paths/SHA-256, map/cry bindings and
regional cue references. Epic's [Unreal Engine 5.8 import documentation](https://dev.epicgames.com/documentation/unreal-engine/importing-audio-files?lang=en-US) lists OGG as supported. No HTTP audio service or browser runs in the game.

## Implemented native routes

`PlayTitle`, `PlayMap` and `SetSurf` select exact regional catalogue cues, including
silent maps, inherited music and first-entry regional fallback. Battles take
priority over Surf and map music. `PlayBattleView` accepts authoritative typed
events, keyed by battle identity, audio revision and sequence. Duplicate waiting
views do not replay sounds; older revisions are ignored. A replacement battle or
disconnect clears stale effects. A completed duel's immediate profile-restoration
view preserves its final queued impacts, cries and result fanfare.

Wild/trainer music and won/lost/caught results use the published cue IDs. A result
fanfare plays once before current map/Surf music resumes. This native transition
is explicit; the original browser retains its result selection while the result
view remains open. Music and low-HP loops restart at authored loopStart. The
provided clips' loopEnd values match their file duration within 20ms. Callback
loop restart still needs audible testing for gaps on the target platform.

Battle audio includes ordered move, hit/immunity/effectiveness, send-out, cry,
shiny, stat, status, healing, residual damage, protection, faint, capture, escape
and result events. Growth/item adapters also emit their structured events.
Playback never parses English battle logs. Move sequences preserve clip identity,
relative pan, repetition, pitch, forward/reverse attacker or defender cries,
after-previous-cry timing, note-off and release envelopes. Native source-effect
panning uses Unreal's Synthesis plugin. Release gain follows the source
exponential curve on the native ticker; sample-level audible equivalence remains
an Unreal acceptance test. Fanfare effects duck music while active.

The scheduling policy matches the source: move 600ms, hit 360ms, send-out/cry 300ms,
other events 180ms; long script delays compress into the first 400ms of a move.
At most 24 battle events from one revision enter playback, matching the original
client's explicit slice. The bounded queue holds 64 cues, one move holds at most 48
scheduled sounds, and at most 24 components play including music and the low-HP
loop. A new move retires the previous battle effects. Late sounds are discarded
when their beat expires. Current state is retained without an event-history file.

Low-HP warnings activate only for the live player's active creature at positive
HP <=20% maximum, and stop after healing, fainting, battle end or mute. Project
settings expose Master, Music, Effects and Cry volume plus the low-HP toggle.
Inspection cries replace the prior inspection voice. UI/world cues use their
explicit controller/widget routes through `PlayCue`.

## Executed portable verification

`Tools/test_native_battle.py` compiles the shipped combat engine under GCC C++17
and UndefinedBehaviorSanitizer. The final 847 fixtures compare 2,476 state snapshots
and 7,629 ordered structured audio events against the original Python engine.
They include every 361 move, ordinary/secondary draws, capture/item actions,
shiny send-out, Safari capture/failure/escape, duel concession and Terastallization.
Random battle IDs and region selection are omitted from core comparison; owner
side conversion and map-region assignment remain Unreal adapter acceptance.

`Tools/test_audio_timeline.py` compiles the actual shared `NXTAudioTimeline.h` used
by native playback. It matches 1,444 original-JavaScript plans: every 361 move in
both regions, from both sides. The comparison covers 5,984 scheduled sounds,
including order, delay, pan, rate, gain, note-off and release parameters. Original
source/catalogue hashes and fixture hashes are retained. This verifies scheduling
arithmetic, not Unreal's audio device or panner DSP output.

Reports: `native_battle_test_results.json`, `audio_timeline_test_results.json`.

## Required Unreal acceptance — NOT EXECUTED

1. Run UHT/C++ build with the Synthesis plugin, import all native sound assets,
   and cook client/server without missing assets.
2. Test title, normal/inherited/silent maps, region changes and Surf. Check no
   duplicate voices during repeated replication updates and travel.
3. Play both sides of wild/trainer/PvP battles, Safari, capture and escape.
   Replay an identical view and inject an older revision; neither may replay
   effects or rewind current music/low-HP state. Immediately restore the duel
   profile after its final view; final effects must still complete.
4. Check multi-event move order, panning direction, reversed cries, pitch,
   note-off envelope and fanfare ducking with headphones. Check authored loop
   boundaries for audible gaps. A portable timing PASS does not prove sound.
5. Test positive HP at 20%, above 20%, healing, fainting and battle end; toggle
   low-HP and all volumes live. Verify no playback on dedicated servers.
6. Flood cue requests, rapidly switch battles/maps and disconnect mid-sequence.
   Measure 24-component/64-queue/48-scheduled limits and confirm retired presets,
   chains and components are garbage-collected without accumulated history.

Primary API references: [source panner preset](https://dev.epicgames.com/documentation/unreal-engine/API/Plugins/Synthesis/USourceEffectPannerPreset), [pan/spread settings](https://dev.epicgames.com/documentation/unreal-engine/API/Plugins/Synthesis/FSourceEffectPannerSettings), [audio component](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/UAudioComponent), [source-effect chain](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/USoundEffectSourcePresetChain).
