# 0.4.2 — host-and-play account fix

Historical release note. Version 0.4.3 also repairs existing generated map/material assets; follow [UPDATE_0_4_3.md](UPDATE_0_4_3.md) and the current README when installing.

## Fixed

- Removed the “Encrypted networking is not configured” prerequisite for hosting
  or account creation. Old mandatory AES settings are migrated automatically.
- Removed the fingerprint input and public-key configuration requirement.
- Local hosting ignores the remote `PublicHost` setting and no longer depends
  on generating a public join code before opening the world.
- Joining uses the IP/domain and port from Project Settings. The menu displays
  this server read-only; no editable IP or join-code field is present.
- The menu presents **Host & create account** and **Host & play** first, with
  separate **Join & create account** and **Join & log in** actions.
- Registration is enabled by default. The player setting defaults to and is
  capped at 100, including the listen host.

## Preserved

Accounts and progress stay in the host's native `.sav` files. Existing save
formats are unchanged. Password hashing, RSA-protected account responses,
one-use challenges, rate limits, duplicate-login rejection, host-only admin
controls and save/trade recovery remain enabled. No SQL or external account
service is introduced.

The account key exchange is automatic and is not independently pinned. The
plugin uses ordinary Unreal gameplay packets without mandatory AES encryption.

## Install

Close the editor/game, copy this plugin over `<Project>/Plugins/PokemonNXT`, and
run `RebuildPlugin.cmd` in the installed plugin folder to rebuild the Development
Editor / Win64 target using UE5.8. The helper removes old plugin-local `Binaries`
and `Intermediate` folders before building. Keep the
project's `Saved` and `Content` folders. Existing imported maps/assets do not need
reimporting for this fix. Update the host and all clients together.

## Validation boundary

The supplied multipart archive was extracted and all 18,933 files listed in its
original manifest matched their SHA-256 checksums. These checks were executed on
the updated source in the Linux workspace:

| Check | Result |
| --- | --- |
| Account write and save-existence policy | 22 cases passed |
| Independent credential/envelope protocol | 6 tests passed |
| Content identity and authentication-rate policy | 1,138 checks passed |
| Host controls and administration journal | 4,432 checks passed |
| Administration parser/registry/bounds | 1,275 checks passed |
| Trade journal ordering and intent policy | 25 cases passed |
| Asset bytes, maps, collision, paths and catalog identity | 8 tests passed |
| Native declaration/definition and source contracts | 522 methods, 55 contracts; no issues reported |

These portable and static checks do not execute Unreal gameplay or networking.
Native regression tests for automatic account challenges, configured-server
selection and stale transport settings are included for the target-machine run.
Historical JSON reports remain evidence for their original revisions only.

Unreal Engine 5.8, UnrealHeaderTool, UnrealBuildTool and Windows are not installed
in this authoring workspace. The updated plugin has not been compiled or played
in Unreal here. Native regression tests and the real host/two-client runner are
included for target-machine validation. A 100-player setting is not a measured
100-player performance guarantee.
