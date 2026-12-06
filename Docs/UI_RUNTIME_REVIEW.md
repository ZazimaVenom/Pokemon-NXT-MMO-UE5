# Native UI integration review

The current source includes these concrete interaction corrections:

- Login notices update status without destroying the username or password controls. Host creation/play are presented first; remote joining shows the Project Settings server as read-only text with separate join buttons. No fingerprint field is shown. Submit clears the password control after a valid connection request and clears its temporary secret copy afterwards.
- Lobby refreshes retain the chosen trainer appearance, region, and starter.
- Escape closes the current panel or opens the world menu. The HUD provides a persistent host **Save & leave** or remote **Leave game** action. Navigation/exit buttons remain usable when newer profile revisions invalidate older item/action controls.
- Entering the world restores viewport focus and explicitly activates the trainer camera. Missing map/trainer resources are retried and reported in the game status.
- Text inputs and combobox descendants participate in the movement-input focus check. Refresh restores their focus; text restoration does not select the entire draft for replacement by the next keystroke. Chat sends capture and clear the draft before calling the server, including synchronous listen-host execution.
- Bag, party-exchange, and battle targets retain a creature ID. Reordering a party or temporarily clearing a storage page no longer silently selects a different creature. If the former target is unavailable, the picker requires a new selection and blocks target-dependent dispatch. Battle targets come from the published battle roster.
- Target changes rebuild the Bag after the selection delegate has returned.
- Main-menu and game-card bounds use the widget's local viewport geometry. The HUD action strip wraps, and the card reserves space for the header and HUD. Text fields no longer enforce a 400-unit minimum width inside a smaller panel.

`python Tools/test_ui_rules.py` compiles the actual shipped `NXTUIRules.h` with C++17, warnings-as-errors and undefined-behavior sanitization. It covers 10 target-identity cases, 6 stale-view cases, 10 navigation cases and 360 viewport/layout cases. This verifies the shared target lookup and layout calculations. It does not execute UMG, cursor placement, a network session, UHT, or an Unreal build.

The following still require an Unreal Editor or packaged-build check:

1. Type a partial login form and deliver a notice; verify the same controls, cursor, and values remain.
2. Type chat, mail, and trade-money drafts while receiving another player's message or a profile refresh. Check focus, text retention, keyboard movement suppression, and scrolling.
3. Select a stored target, use an item, and observe the owner-profile then storage-page RPCs. Confirm the same creature is selected when the page returns. Repeat after party reorder and after changing storage pages.
4. Exercise the HUD and scrollable menu at 640×480, 1280×720, and 1920×1080, including the project's DPI scaling.
5. Send chat as a listen host and as a remote client. Choose every starter in both regions after a lobby notice.
6. Close every menu with Escape/Close while receiving profile updates, reopen it, then use Save & leave/Leave game. Verify fresh WASD input moves the trainer after entering the world.

API signatures were checked against Epic's current primary reference:

- [UWidget focus APIs](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/UMG/UWidget)
- [UEditableTextBox setters](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/UMG/UEditableTextBox)
- [UComboBoxString selection APIs](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/UMG/UComboBoxString)
- [UWrapBox layout APIs](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/UMG/UWrapBox)
