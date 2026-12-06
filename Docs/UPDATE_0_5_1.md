# Pokémon NXT 0.5.1 • UE 5.8 build fix

## Install

If you have both parts of 0.5.0 installed, close Unreal and the game, then extract the hotfix into the project's `Plugins` directory. Merge the `PokemonNXT` folder and replace matching files. Confirm that the descriptor is at `Plugins/PokemonNXT/PokemonNXT.uplugin` and shows version 0.5.1. Double-click `Plugins/PokemonNXT/RebuildPlugin.cmd` and let compilation and the automatic content repair finish.

For a complete installation, extract both 0.5.1 full source ZIPs into the same destination. They already include the fix. Follow the [README](../README.md) for an existing or new project.

## Changes

- The UE 5.8 Slate renderer forward-declares a global `struct Rect`. The presentation automation test imported another type with the same name. The test now uses `NXTNameplateRules::Rect` and `NXTNameplateRules::Place` explicitly and includes the JSON value header directly. This addresses C2872 and the dependent C2079, C2664 and C2661 diagnostics. The test remains enabled.
- Escape Rope destination and Surf recovery coordinates now have explicit initial values to address both MSVC C4701 warnings. Valid destination checks and map selection are unchanged.
- No assets, gameplay data, account formats or project settings changed.

## Verification

The portable regression in `Tools/test_slate_layout_compile.py` compiles the six non-engine assertions directly from the automation test with Slate's global forward declaration present. The 0.5.0 code reproduced the ambiguity. The corrected code compiled and passed all six assertions. The larger presentation suite also passed 1,740 label placements across 36 display and DPI combinations. See [presentation checks](PRESENTATION_TESTS_0_5_1.json) and [source verification](STATIC_VERIFICATION.json).

This environment lacks UE 5.8 and MSVC. The Windows Editor build, DLL linking, native automation, and content repair remain to be verified in Unreal. After building, run `PokemonNXT.Interface.PresentationLayout` in the Session Frontend automation panel to exercise the full test, including sprite data loading.
