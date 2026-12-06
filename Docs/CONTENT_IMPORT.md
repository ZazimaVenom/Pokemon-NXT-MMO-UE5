# Bundled content and editor setup

The plugin contains the source bytes from the supplied 0.6.12-alpha archives:
959 maps (425 Kanto and 534 Johto/Sigma), 877 species records, 361 move
records, 428 item records, all six published variety definitions and 18,642
source asset files. The importer does not require the original Python server,
a browser, a ROM, or an asset download.

Place `PokemonNXT` under a C++ project's `Plugins` folder, build the plugin,
then choose **Tools > Pokemon NXT > Import and Set Up**. Importing this complete
asset corpus is substantial work for the editor; allow texture/audio import,
shader compilation, and asset saving to finish. The progress dialog supports
cancellation. Valid completed imports are retained on the next run. Missing or
unreadable/invalid imports are restored from the bundled source, with a backup
before replacing an existing generated package.

The action creates native texture and audio assets under
`/Game/PokemonNXT/Imported`, creates the unlit masked sprite material, and
generates MainMenu and OpenWorld levels. It configures startup/server maps,
game modes, the compatible native game instance, direct-networking defaults,
maps to cook, and the generated content cook directory. Restart the editor after
setup so the updated assets and startup settings are loaded. In 0.4.3, repeat
setup also repairs existing levels: it adds missing map actors and fills absent
render references while retaining existing actors. The two plugin-generated
sprite material graphs are rebuilt with explicit two-component UV wiring and
validated compiled shaders. Previous generated packages are backed up under
`Saved/PokemonNXTRepairBackups`; account saves are not changed. Do not delete the
project Content or Saved folder to perform this repair.

The world contains one map actor for every source map. The 959 maps occupy
non-overlapping cells in one shared Unreal 3D level. Normal travel uses source
warps and regional connection records; the grid placement itself is not a
replacement for those connections. Ground, foreground, and object art remain
flat, preserving the supplied game's appearance under the top-down camera.
This is not a set of modeled three-dimensional trees and buildings.

All 414,972 nonzero authored collision tiles are preserved exactly by 47,179
merged invisible rectangles. Additional environmental obstacle sprites receive
blocking tiles. Local geometry activates around the camera; the dedicated
host validates movement against the authoritative tile data without creating
thousands of invisible component objects. Runtime rendering repairs a missing
active-map actor from the staged catalog, retries unavailable sprite resources,
and reports missing render assets instead of permanently marking an empty map
as displayed. The native field service validates personal Cut, Rock Smash, Strength, story,
Card Key doors, trainer gates and mansion switches on the host. Each client
receives its own current-map overrides for sprites, tile variants and invisible
collision. Cleared objects and moved boulders clear their authored blocking tile;
foreground variants replace original pixels even when the replacement is
transparent. Shared catalog data remains unchanged. Collision has not been
visually walk-tested in Unreal.

The source/import directory is `SourceAssets`. Packaged runtime reads only the
staged `Content/Data` catalog and cooked Unreal assets. `prepare_assets.py` is
a development tool, and is not required on players' computers. The runtime
has no Python dependency. Every imported source path is deterministic and
recorded with size and SHA-256 in `Content/Data/import_manifest.json`.

`python Tools/test_assets.py` checks each source asset checksum, every map
reference, every collision tile, non-overlapping placement, asset package-name
uniqueness, and source/runtime catalog identity. All eight asset tests passed.
`python Tools/test_field_content.py` passed ten additional checks of approved
gifts, story bindings, puzzle art, lift arrivals, objectives, trainer/follower
texture crops and worst-case owner-view payload size. These are data/protocol
checks; Unreal compilation, import, map rendering, cooking, and
packaged client execution still require Unreal 5.8 validation.

All assets and metadata being present does not imply that every original
battle effect, item, NPC service, puzzle, or rival behavior is implemented in
the new runtime. Consult the package's parity/status documentation.

Native audio uses the published catalog for all map music and species cries.
Map silence and inherit modes are respected; music repeats from its authored
loop start after the first pass. The subsystem owns separate music/cry audio
components and applies the Project Settings master volume. It does not mutate
shared sound assets. Audio transitions and playback still require an Unreal
play test; sample-perfect gapless looping is not claimed.
