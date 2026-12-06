# Version 0.4.1 — UE5.8.4 compile corrections

Historical release note. For current hosting, installation and transport behavior, see [UPDATE_0_4_2.md](UPDATE_0_4_2.md).

This update corrects all 42 error diagnostics reported in the supplied Windows UE5.8.4 build log. Several diagnostics are repeated consequences of the same problem. The gameplay features, source assets, account persistence, protocol version 3 and twelve player replication registrations are retained. No compiler warning policy was disabled and no generated Unreal source was edited.

| Reported failure | Correction |
| --- | --- |
| OpenSSL `UI` type conflicts with Unreal's `UI` namespace in both authentication files | A shared private include wrapper scopes the OpenSSL typedef alias and restores the caller's macro state. Crypto operations remain unchanged. |
| Generated `ClientView` parameters hide `Profile` and `Battle` | Reflected declaration parameter names now match the implementation's `View` and `InBattle`; UHT will regenerate the wrappers. |
| Local `Pawn`, `Slot`, `Padding` and `Pending` hide inherited/class members | Renamed the affected locals without changing their use or behavior. |
| `DOREPLIFETIME` cannot find `OutLifetimeProps` | Corrected the declaration, definition and Super call to use the macro-required parameter name. All twelve registrations remain. |
| `auto*` cannot deduce a raw pointer from `TObjectPtr` | Explicit `.Get()` extraction in the battle presentation widget. |
| `else` becomes invalid after `UE_LOG` expansion | Braced both reported branches and every additional conditional logging site found. |
| Checked `FString::Printf` rejects a conditional format pointer | Kept one literal format and supplied Previous/Next as its string argument. Rendered labels are unchanged. |
| Journal header order and invalid shared-reference conversion | `NXTJournal.h` is first; serialization receives the existing `TSharedRef` directly. |

Related warnings were also addressed: explicit float color literals cover all logged UI C4305 sites; actor network frequency/cull writes use accessors; the two native battle shadowed locals are renamed; rival persistence includes Windows through `WindowsHWrapper.h`.

## Apply to the existing 0.4.0 installation

1. Close Unreal Editor and Visual Studio.
2. Extract `PokemonNXT_UE58_CompileFix_0_4_1.zip` into your project's **Plugins** folder. Merge/replace its `PokemonNXT` folder with the existing one. The patch requires the complete 0.4.0 assets already installed. Do not create a nested `PokemonNXT/PokemonNXT` folder.
3. Remove only the plugin's generated `Plugins/PokemonNXT/Binaries` and `Plugins/PokemonNXT/Intermediate` folders if present, then regenerate the project's Visual Studio files and rebuild its Editor target. Keep source, imported content and all `Saved` folders.

The refreshed three full ZIP parts are an alternative complete installation; extract all three into the same Plugins directory. They already contain this correction, so the small patch is unnecessary when using those files.

For the supplied automated validation flow, point `Tools/SetupProject.ps1` at the existing `.uproject` and your installed `UE_5.8` directory. `BuildGame.ps1` supports the full build/test/package workflow; see `BUILD_GAME.md` for resuming an existing project.

## Verification

- Independent source review mapped every one of the 42 diagnostics to a correction; `COMPILE_FIX_0_4_1.json` records each mapping and changed source hashes.
- The actual OpenSSL namespace conflict was reproduced with system headers. The production wrapper then compiled and ran in both macro-state cases with UBSan and a SHA-256 known-answer check. Reproduce with `python Tools/test_openssl_headers.py` on a machine with a C++17 compiler and OpenSSL development files.
- The native battle core passed all 847 original-reference fixtures after the local-name correction; twelve field content tests and 525 declaration/definition contracts also passed.
- Complete asset and archive verification accompanies packaging.

The corrected plugin has not been rebuilt with Unreal in the authoring environment. The user's original failed build is evidence of the reported failures, not evidence that the corrected build passes. A fresh UE5.8.4 Editor build is the next required validation.

Engine references: [Epic's third-party and Windows include guidance](https://dev.epicgames.com/documentation/unreal-engine/integrating-third-party-libraries-into-unreal-engine) and [FString API](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Core/FString).
