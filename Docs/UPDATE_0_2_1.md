# 0.2.1 native source integration update

This is an updated source candidate. Unreal compilation, UHT, actual native
Automation, editor import, cooking, multiplayer and load tests remain unexecuted
in this environment. The portable test reports cover only their stated modules.

- **Setup:** the new-project script now invokes a build/test/import/verification
  pipeline. Native setup verifies loaded texture/sound types, map identities,
  game modes and persisted configuration. Existing imports remain resumable.
- **UE5.8 APIs:** JSON object keys use the documented shared-string interface.
  Windows arguments use Unreal's value-quoting rules. No engine ABI compatibility
  macro override is used.
- **Accounts and reconnects:** unfinished joins are cancelled before retrying or
  hosting, failure callbacks are scoped to their own game instance, and old
  authentication attempts cannot consume a new attempt's credentials. Account
  write outcomes require readback; uncertain outcomes freeze further writes.
- **Duels:** simultaneous choices use battle identity and turn sequencing, so a
  peer's queued choice does not invalidate the other player. Stale actions resend
  the duel view. Queuing the first choice does not extend the turn deadline;
  client request throttling cannot suppress an authoritative timeout.
- **Field replication:** initial/full recovery views still carry complete current
  state. Subsequent reliable updates contain only changed top-level fields, with
  base revisions and bounded resynchronization. Walking counters do not resend an
  unchanged Pokédex. Map geometry rebuilds only for visual field changes.
- **World:** map identity scopes actor visibility and relevance. Host tile scale
  and step timing are sent to clients without changing global settings. Portal
  arrivals reset encounter cooldowns rather than rolling arrival encounters.
- **Gameplay:** repaired raw held-item identity lookup, preserved duplicate
  authored trainer move slots, restored encounter cooldowns on failed commits,
  and refreshed final parties after battle healing/capture. Defeat recovery and
  final audio ordering follow the source behavior more closely.
- **Rivals:** busy rivals no longer starve the ranked queue. Scheduling uses a
  monotonic clock; JSON stream bounds include whitespace. Interrupted population
  changes preserve the committed record prefix. No bot history archives are added.
- **Native UI:** login details, choices, drafts and focus survive refreshes;
  listen-host chat avoids synchronous-refresh pointer reuse; panels adapt to the
  viewport; item targets follow creature identities through party reordering.

New executed portable coverage includes 59,832 original-server movement cases,
370 UI-rule cases and 13 account-write fault cases. Rival coverage is now 15,528
C++ checks plus seven Python inspection tests. The native battle core still
matches the previously executed 847 gameplay/audio fixtures. These checks do not
substitute for the nine included Unreal Automation tests or a real playthrough.
