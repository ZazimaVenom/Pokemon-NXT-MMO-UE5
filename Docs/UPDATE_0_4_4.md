# 0.4.4 — UE5.8 material-check build correction

The supplied `Log(4).txt` reports one compiler error: C2665 at line 89 of `PokemonNXTEditorModule.cpp`. UE5.8's `UMaterial::GetMaterialResource` overloads take `EShaderPlatform`; the previous shader validation passed `GMaxRHIFeatureLevel`, an `ERHIFeatureLevel::Type`.

The call now passes `GMaxRHIShaderPlatform`, the active RHI shader platform. This selects the correct material resource without casting unrelated enum values. The compiled-shader check remains enabled, so setup still rejects missing or failed sprite shaders.

This cumulative update preserves the 0.4.3 map-sprite/material repairs, automatic world-content repair, menu/exit controls, host `.sav` accounts and read-only Project Settings server address.

## Install

1. Close Unreal Editor and the game.
2. Merge the ZIP's `PokemonNXT` folder into your project's `Plugins` folder and replace existing files. Keep existing `Content`, `SourceAssets` and project `Saved` folders.
3. Run `Plugins/PokemonNXT/RebuildPlugin.cmd`. Allow both the C++ build and the automatic map/material repair to finish.

The script clears only the plugin's generated `Binaries` and `Intermediate` folders. Account saves are not reset. Build and repair logs are saved under `<Project>/Saved/PokemonNXTRebuild`.

## Validation limits

The correction was checked against the exact function declarations printed by the user's UE5.8 compiler. Source-contract and package-integrity checks are recorded in `UE58_BUILD_FIX_VERIFICATION.json`. The Linux authoring environment has no Unreal Engine installation; a complete Windows UE5.8 build and rendered Kanto/Johto play session have not been run here.
