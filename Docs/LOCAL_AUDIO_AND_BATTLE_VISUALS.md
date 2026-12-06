# Local sound preferences and native battle presentation

The native Sound panel now controls master, music, effects and cry volume, mute,
mute while the application is unfocused, low-HP warning and chat cue toggles.
Fresh clients use the project's audio defaults; Reset returns to those defaults.
Applying a mix changes the currently playing components as well as future cues.
These presentation preferences are local to the game installation on the PC.
They never change host authority or account data.

The mixer stores one bounded `Saved/Config/PokemonNXTClientAudio.json` file,
schema 1, with eight primitive preferences. Loading reads at most 4096 bytes and
requires finite volume values in 0..1 and the expected typed fields. An invalid
file leaves defaults active and a readable status. Saving writes one fixed
temporary, replaces the destination, and verifies the resulting text. A save
failure leaves the selected mix active for the session and reports that it could
not persist. Dedicated servers do not load or write these client preferences.

`UNXTBattlePresentationWidget` implements the standalone battle presentation
features using committed battle events: attack movement, impact flash/shake,
send-out and faint transforms, move-name/damage/critical/effectiveness/recovery
feedback, and source species/variety artwork. Normal and shiny partners use
their native back sprites. Forms with only front artwork retain their special
colours and turn toward the opponent. A Poké Ball marks unavailable artwork,
including the transparent images supplied for sg_942, sg_943, sg_954, sg_969
and sg_971.
The widget does not calculate damage or mutate gameplay. Event timing uses the
same shared move/hit/send-out beats as native battle audio. Linear interpolation
between the original keyframe values replaces browser easing; this is a native
presentation port, not a frame-identical browser renderer.

The widget retains its identity across owner-view refreshes, deduplicates by
battle ID and audio revision, and processes at most 24 events per snapshot.
Sequence IDs are local to each revision. Eight reusable popup widgets and a
15-second maximum timeline prevent accumulating transient presentation objects.
The immediate empty adventure view after a duel retains its terminal animation
until completion. Disconnect/new-session cleanup explicitly resets presentation.
Reduced-motion mode suppresses sprite motion and popup movement while retaining
the textual feedback. Native gameplay controls are gated by the UI while a
committed event sequence is playing.

Executed checks: `Tools/test_local_audio.py` compiles the actual mixer gain rules
and passed 514 normalization, mute and foreground cases. `Tools/test_battle_visual.py`
compiles the actual native visual transform rules and passed 61,241 keyframe,
mirroring, reduced-motion, finite-value and lifetime boundary checks. Both use
GCC C++17 with undefined-behavior sanitization. Their JSON reports identify the
tested headers. These checks do not execute Unreal audio devices, native
preference filesystem code, UMG rendering, or network-driven widget lifecycle.


## Battle screen and art checks

The 1280 × 720 board scales as a unit to fit the player's viewport. A 320 × 112
original pixel meadow fills the central 1280 × 448 stage. The stage stays in
place while the trainer opens Fight, Bag, Pokémon, or the log. Longer lists
scroll separately. Back returns to the main commands. Move selection shows
type and remaining PP, and offers Terastallization when allowed. A Baton Pass
page lists available targets. Safari encounters show the remaining balls.

The runtime uses the bundled `Content/Data/battle_sprite_bounds.json` to align
visible pixels with the grass platforms. After changing source PNGs, run
`python Tools/build_battle_bounds.py` with Pillow installed, then reimport the
changed art. Playing the game requires neither Python nor Pillow.

`python Tools/test_battle_framing.py` checks the native pixel painter and
framing function with GCC and UBSan. The shipped catalogue passed 25,724
position and clearance cases, and all 35,840 background pixels were covered.
For visual acceptance, try a small partner and a large one at 1280 × 720,
1920 × 1080, a 4:3 window and an ultrawide resolution. Verify that the
artwork stays on its platform, the HP cards remain readable, and the command
buttons stay clickable after resizing. Check wild, trainer, Safari and duel
encounters, including the terminal event sequence and reduced motion.
