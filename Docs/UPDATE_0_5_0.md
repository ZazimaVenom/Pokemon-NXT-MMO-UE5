# Pokémon NXT 0.5.0 • Presentation update

## Installing the update

The complete plugin is supplied in two standard ZIPs. Both parts are required. Close Unreal and the game. Back up the existing plugin outside your project, then extract both ZIPs into `Plugins` so their contents merge into one `PokemonNXT` folder. Carry over any customised configuration. Leave your project’s Content and Saved folders in place. Double-click `Plugins/PokemonNXT/RebuildPlugin.cmd` and let the build and content repair finish. For a clean project, follow the new project instructions in the [README](../README.md).

The first repair can take considerably longer than a regular build. It checks all 15,312 artwork textures and may rewrite thousands of generated Unreal packages. Keep free disk space for backups under `Saved/PokemonNXTRepairBackups`. The plugin leaves account saves, rival state and original PNG files in place. Back up any custom changes to generated content before upgrading.

## World artwork and frame rate

- The setup pass checks new and previously imported PNGs against the artwork manifest. It applies sRGB, UserInterface2D RGBA compression, the 2D pixel group, nearest sampling, clamped edges, no mipmaps and preserved alpha. This removes accidental normal-map settings, including green-channel inversion. These rules apply to Pokémon NXT artwork only.
- The generated sprite materials use unlit colour. Setup checks the material graphs and shaders, plus the ground, overlay and material references across 959 map records. The generated materials control lighting. The textures provide the artwork.
- The default camera uses neutral manual exposure. The game viewport disables effects that can recolour, blur or shade the pixel art, including temporal filtering, bloom, dynamic shadows and screen-space reflections. The profile is controlled under **Project Settings > Plugins > Pokemon NXT > Rendering > Pixel Art Rendering**.
- Local play sets a 60 FPS ceiling and respects any lower existing limit. The cap also affects other windows sharing the same editor process during play. The last local viewport releases it and restores the previous limit if it has not been changed elsewhere. The plugin leaves dedicated server timing alone. Frame rates still depend on the computer and scene.

## Trainer labels and menus

Rivals and players now use upright, screen-space nameplates anchored above their sprites. Text scales with display DPI. Plate placement avoids characters and other labels. Crowded or off-screen names are hidden when no clear position is available. Busy rivals retain their activity marker. The labels pass clicks through to the trainer inspection controls.

Native screens share a navy, ivory, coral and mint palette, rounded frames, clearer headings, highlighted actions and consistent spacing. The account and starter screens, field HUD, party, Bag, shops, Pokédex, journal, social screens, settings and other panels use the new styling. Party and item views include artwork where available.

## Battles

The battle screen fits a 1280 × 720 design to the viewport while preserving its aspect ratio. A pixel-art meadow fills the arena. Sprite sizing uses visible artwork bounds so transparent margins do not shrink the Pokémon. Player Pokémon use back views where available. Health, levels, status, turn information and the action grid have separate areas.

Click commands or, with game shortcuts enabled, use the arrow keys to highlight an action and Enter or Space to confirm. Escape backs out or opens the battle menu. Check the log for previous messages. Opening sound settings leaves the battle running. The game prevents new move choices during pending turns and battle animations.

The supplied art for `sg_942`, `sg_943`, `sg_954`, `sg_969` and `sg_971` contains 20 fully transparent images. These entries use a Poké Ball placeholder wherever the corresponding art would otherwise be blank.

## Checking the result on Windows

1. Inspect the printed `WorldRepair.json` path. Look for `status` of `PASS`, `verified_color_textures` equal to 15,312, `imported_packages` equal to 17,678 and `map_actors` equal to 959. The report separates `repaired_color_textures` from `corrected_normal_maps`. A zero correction count is expected when the settings already match.
2. Inspect a previously misclassified map texture in the editor. Confirm sRGB, UserInterface2D (RGBA) and nearest filtering. In Standalone Game, check an exterior, an interior and tree overlays under different lighting. Compare colours with the source PNGs.
3. Use `stat fps` in a Development game. Check the limit in the menu, world and battle. In a crowded area, walk between rivals, zoom with + and −, resize the window and inspect a trainer. Check that visible names stay horizontal.
4. Start a wild encounter and a trainer battle. Test moves, party switching, items, the log, sound settings, keyboard confirmation and returning to the field. Check a narrow window and a widescreen display. Try the reduced-motion setting.
5. Run the Windows validation workflow in [BUILD_GAME.md](BUILD_GAME.md) for the Unreal automation and multiplayer checks. New tests cover colour settings, the viewport profile and layout rules.

The [presentation checks](PRESENTATION_TESTS_0_5_0.json) and [static verification](STATIC_VERIFICATION.json) cover source artwork, portable rules, code contracts and data integrity. A Windows UE 5.8 build, shader compilation, live UMG rendering, multiplayer and frame-time measurements remain unverified in this release environment.
