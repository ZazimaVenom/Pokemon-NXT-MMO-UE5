# Run the actual Unreal build and Automation tests

**Execution status: NOT RUN here.** The authoring workspace has no Unreal Engine
installation or PowerShell runtime. This script is supplied for execution on a
Windows machine with UE 5.8 and its supported C++ toolchain; its existence is not
a successful engine build or test result.

Install and enable this plugin in an existing C++ project. Close that project's
editor, then run from PowerShell 5.1 or newer:

```powershell
& 'D:\NXT\PokemonNXT\Tools\ValidateUnreal.ps1' `
  -EngineRoot 'C:\Program Files\Epic Games\UE_5.8' `
  -Project 'D:\NXT\PokemonNXTGame\PokemonNXTGame.uproject'
if ($LASTEXITCODE -ne 0) { throw 'Unreal build or Automation validation failed.' }
```

The default target is the project filename plus `Editor`. Supply
`-EditorTarget MyCustomEditor` when the existing project has a different editor
target. Optional `-OutputRoot 'D:\NXT Validation'` changes the evidence location;
`-BuildTimeoutMinutes 120` and `-TestTimeoutMinutes 30` set process deadlines.
Paths with spaces are supported. Because Epic's build entry point is a batch
file, engine/project paths containing cmd.exe expansion or control characters
(`% ! ^ & | < > "` or newlines) are rejected before invoking the build.

The script builds **Win64 Development Editor**, then launches
`UnrealEditor-Cmd.exe` with unattended/NullRHI flags and one
`Automation RunTest PokemonNXT;Quit` request. It also supplies the requested
`-TestExit="Automation Test Queue Empty"`. It never invokes the importer, changes
project configuration, cooks, or packages content. Building writes normal project
build artifacts; the rival persistence test writes and cleans up uniquely named
test data under the project's Saved/Automation directory. Use a test project.

Each invocation creates a unique evidence directory under
`<Project>/Saved/Automation/PokemonNXT/` containing the engine `Build.version`,
build stdout/stderr, editor stdout/stderr, the Unreal log, and `Report/index.json`.
The build and editor must both exit successfully. A missing or malformed report,
failure/error entry, incomplete/skipped test, duplicate test, inconsistent count,
or any missing required test makes the script exit 1. It requires these actual
registered native tests to report `Success`:

| Test | Coverage |
| --- | --- |
| `PokemonNXT.Accounts.CryptoVectors` | Native KDF/HMAC vectors |
| `PokemonNXT.Accounts.OAEPEnvelope` | Native RSA envelope operations |
| `PokemonNXT.Accounts.SaveBounds` | Account/profile validation bounds and moderation SaveGame round-trip |
| `PokemonNXT.Network.JoinCodeValidation` | Join-code parsing and trust inputs |
| `PokemonNXT.Network.SessionIsolation` | Failure-delegate ownership and stale authentication-attempt invalidation |
| `PokemonNXT.Rivals.Persistence` | Native bounded rival codec and replacement I/O |
| `PokemonNXT.Gameplay.CommitAndHeldIdentity` | Battle/cooldown rollback and held-item identity conversion |
| `PokemonNXT.Network.FieldDeltas` | Partial view merge, unchanged collection omission and full replacement |
| `PokemonNXT.Setup.EngineCompatibility` | UE argument parsing and shared JSON key serialization |
| `PokemonNXT.Interface.CollectionQueries` | Full-storage filtering, pagination and absolute mutation indices |
| `PokemonNXT.Rankings.PersistenceAndCounters` | Compact rivalry/human row serialization, counter limits and ranking rules |
| `PokemonNXT.Network.ContentAndAuthLimits` | Content identity, host-console admission and bounded authentication limits |
| `PokemonNXT.Interface.JournalAndDialogue` | Native bounded journal construction, contextual dialogue and authority checks |

Additional tests registered under `PokemonNXT` must also succeed. Warnings remain
visible in the report and are counted in the success message. A zero process exit
code with no tests is never accepted. Unknown report schema changes fail closed.
The script does not create a substitute test report or infer passes from source
inspection. NullRHI is suitable for these data/crypto tests, not visual acceptance.

After a successful real run, continue with `ACCEPTANCE_TESTS.md` for imported
levels, host/client handshake and packet capture, account recovery and trade
crash injection, actual gameplay, packaging, and population/long-session load
tests. This automation run cannot establish those separate properties.

Epic references used for the invocation and report fields:

- [Run Automation Tests](https://dev.epicgames.com/documentation/unreal-engine/run-automation-tests-in-unreal-engine)
- [Review Test Results](https://dev.epicgames.com/documentation/unreal-engine/review-test-results-in-unreal-engine)
- [Automation queue and legacy TestExit guidance, UE-170942](https://issues.unrealengine.com/issue/UE-170942)

Reflection review: `FNXTClientProfile` contains reflected primitives, `FIntPoint`,
and arrays of reflected structs/strings. Its inventory uses `FNXTBagEntry` arrays;
the host-only `FNXTProfile` maps are not included in that RPC structure. This is a
source review; the Editor build above must provide the actual UHT result.
