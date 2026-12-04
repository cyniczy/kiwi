Kiwi {VERSION} for Windows (64-bit)
===================================

Kiwi is a fast, lightweight web browser built on Chromium (CEF {CEF}).


INSTALL
-------
1. Run Kiwi-{VERSION}-Setup-x64.exe.
2. Choose "Install for me only" (recommended, no administrator rights needed)
   or "Install for all users".
3. Kiwi appears in the Start menu, and on the desktop if you leave
   "Create a desktop shortcut" ticked.

Nothing else is required: Kiwi brings every Chromium runtime file it needs
and does not depend on Visual Studio, the Visual C++ Redistributable or any
other separately installed component.

System requirements: Windows 10 or Windows 11, 64-bit (x64).

Default install folders:
  Just for me:   %LOCALAPPDATA%\Programs\Kiwi
  All users:     C:\Program Files\Kiwi

Note: this build is not code-signed, so Windows SmartScreen may show
"Windows protected your PC" the first time. Choose "More info" -> "Run anyway"
only if you got the installer from a source you trust. Compare its SHA-256
with SHA256SUMS.txt (PowerShell: Get-FileHash .\Kiwi-{VERSION}-Setup-x64.exe).


YOUR DATA
---------
The installer contains no browsing data of any kind. The first time each
Windows user starts Kiwi, a fresh, empty profile is created for that user in:

  %LOCALAPPDATA%\Kiwi\User Data

Cookies, history, site data, caches and Kiwi's settings stay there, on your
computer, and are only accessible to your Windows account. Cookies and other
secrets are encrypted with a key protected by Windows (DPAPI), tied to your
Windows login. Uninstalling Kiwi asks whether to delete this folder (the
default is to keep it).


FEATURES
--------
- Tabs and address bar in one compact row: back, forward, reload, address
  bar (type a web address or a search), tabs, new tab (+), menu.
- Tabs shrink as you open more and scroll sideways when there are many.
- Memory Saver (menu > Memory Saver):
    Balanced (default) - pauses background tabs after 5 minutes and
                         releases their memory after 30 minutes.
    Maximum            - pauses after 30 seconds, releases after 5 minutes.
    Off.
  Tabs playing sound or holding text you have typed are never paused.
  Released tabs reload where you left off when you select them.
- Keyboard: Ctrl+T new tab, Ctrl+W close tab, Ctrl+Tab / Ctrl+Shift+Tab
  switch tabs, Ctrl+L address bar, F5 or Ctrl+R reload, Alt+Left /
  Alt+Right back / forward.


UNINSTALL
---------
Settings > Apps > Installed apps > Kiwi > Uninstall.


LICENSES
--------
Kiwi includes the Chromium Embedded Framework (BSD license, see
licenses\CEF-LICENSE.txt) and Chromium and its third-party components (see
licenses\Chromium-CREDITS.html). Both are also installed in the Kiwi
program folder under "licenses".
