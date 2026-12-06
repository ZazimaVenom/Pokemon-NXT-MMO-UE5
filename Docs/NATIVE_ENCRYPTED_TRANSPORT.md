# Direct Unreal networking (0.4.2)

This file keeps its earlier name so existing documentation links still work.
Version 0.4.2 replaces the mandatory encrypted-transport setup with ordinary
Unreal listen-server networking.

## Host and join

- The host enters its account name/password and chooses **Host & create account**
  or **Host & play**. The local host path ignores remote-address input.
- Joining reads `PublicHost` and `GamePort` from Project Settings. The menu shows
  that server as read-only text, then offers account creation/login. It has no
  editable IP or join-code field. No public-key setting, fingerprint or ticket
  is required.
- The compatibility transport parser can still decode old `NXTJOIN1:` endpoint
  data, but the user-facing session path always uses Project Settings.
- Setup and runtime initialization remove the legacy encryption packet handler
  and set `net.AllowEncryption=0`. An already imported project can receive this
  fix without running the asset import again.
- Existing `NXTSecureGameInstance` references remain valid as a compatibility
  class; standard `UGameInstance` also works.

Passwords are not sent in travel URLs or saved as plaintext. The account store
still derives password verifiers and encrypts one-use responses with an automatic
RSA envelope. This is separate from gameplay packet transport: packets are not
AES-GCM encrypted, and the challenge key is not an independently pinned identity.

## Connection lifecycle

A replacement join or a local-host request cancels the owning world's pending
connection first. Network/travel failure delegates check game-instance ownership.
Each sign-in attempt has a generation; worker callbacks from a canceled attempt
are discarded. A challenge must match the requested account and registration
operation before the response is derived. No session packet keys need provisioning.

## Regression checks

Native Automation tests cover direct endpoint preparation, a normal GameInstance,
legacy-code parsing, stale encryption-setting migration and session isolation.
They are supplied for the Windows Unreal build and were not executed in this
Linux workspace.

Real host/client checks must include:

1. Start from an existing project with the old AES handler and
   `net.AllowEncryption=2`; create a host account without rerunning import.
2. Start a host with `PublicHost` empty or invalid; local hosting must still
   start. Configure the correct IP/port in a second client's Project Settings and
   join without a pin. The menu must not allow editing that endpoint.
3. Create accounts, select starters, enter the world, save, disconnect, restart
   the host and log back into the same accounts.
4. Attempt a wrong password, duplicate sign-in and malformed/expired/replayed
   challenge responses; account validation must still reject them.
5. Start a join to an unreachable address and then host locally. Cancel during
   password derivation; retry a different account. Fail one of two PIE instances
   and verify the other instance's attempt is unaffected.
6. Test a second computer over LAN and a reachable internet address separately.
   Address sharing does not supply NAT traversal or open firewall/router ports.

No Unreal build, packaged run, packet-loss test or 100-player load test was
available in the authoring environment.
