Kiwi for macOS (Apple Silicon)
==============================

Requirements: a Mac with Apple Silicon (M1 or newer), macOS 13 Ventura or
later. Kiwi runs natively on arm64; it does not use Rosetta.

Installing
----------
1. Open Kiwi-<version>-macOS-arm64.dmg.
2. Drag Kiwi onto the Applications folder.
3. Eject the "Kiwi" disk.

Opening Kiwi the first time
---------------------------
If this copy of Kiwi is not signed with an Apple Developer ID, macOS blocks it
the first time ("Apple could not verify Kiwi..."). To allow it:

  macOS 15 Sequoia and later:
    Open Kiwi once (it is blocked), then go to System Settings > Privacy &
    Security, scroll down to the message about Kiwi and click "Open Anyway".

  macOS 13-14:
    Right-click (or Control-click) Kiwi in Applications, choose Open, then
    click Open in the dialog.

You only need to do this once.

Your data
---------
Kiwi keeps your profile (cookies, history, site data, settings) in:
  ~/Library/Application Support/Kiwi/User Data
Nothing is stored inside Kiwi.app. Each macOS user account has its own
profile. Cookies are encrypted with a key kept in your macOS Keychain (macOS
may ask once whether Kiwi may use it - choose "Always Allow").

Memory Saver: Kiwi menu (the "..." button) > Memory Saver: Off, Balanced or
Maximum. The setting is stored in kiwi_settings.json in the profile folder.

Keyboard shortcuts
------------------
  Cmd+T            New tab
  Cmd+W            Close tab
  Cmd+L            Address bar
  Cmd+R            Reload
  Cmd+[ / Cmd+]    Back / Forward
  Cmd+Shift+[ / ]  Previous / next tab   (also Ctrl+Tab / Ctrl+Shift+Tab)
  Ctrl+Cmd+F       Enter / exit full screen
  Cmd+Q            Quit

Uninstalling
------------
Drag Kiwi from Applications to the Bin. To also delete your browsing data,
delete the folder ~/Library/Application Support/Kiwi.

Licenses
--------
Kiwi includes the Chromium Embedded Framework (BSD license) and Chromium and
its third-party components. Their notices are inside the app: right-click
Kiwi in Applications, choose Show Package Contents, then open
Contents/Resources/licenses (CEF-LICENSE.txt and Chromium-CREDITS.html).
