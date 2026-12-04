# Kiwi

**A small, fast web browser for Windows and macOS, built on Chromium.**

Kiwi keeps everything in one compact row (back, forward, reload, the address bar, your tabs and a menu) and gives the rest of the window to the web page. It runs on the Chromium Embedded Framework (CEF), so pages work the way they do in Chrome, with Chromium's sandbox and site isolation switched on. yes its ai coded and also it takes up significantly less ram than other browsers

![Kiwi on macOS: one compact toolbar row above the web page](docs/kiwi-macos.jpg)

## Download

Get the latest version from the **[Releases page](https://github.com/cyniczy/kiwi/releases/latest)**.

| Your computer | Download |
| --- | --- |
| Windows 10 or 11 (64-bit) | `Kiwi-1.0.0-Setup-x64.exe` |
| Mac with Apple Silicon (M1 or newer), macOS 13 or later | `Kiwi-1.0.0-macOS-arm64.dmg` |


## Install

**Windows**

1. Run `Kiwi-1.0.0-Setup-x64.exe` and choose *Install for me only* (no administrator rights needed) or *Install for all users*.
2. Kiwi is not code-signed yet, so Windows may show *"Windows protected your PC"* the first time. Click **More info**, then **Run anyway**.

**macOS**

1. Open `Kiwi-1.0.0-macOS-arm64.dmg` and drag **Kiwi** onto **Applications**.
2. Kiwi is not notarized by Apple yet, so macOS blocks it the first time. Open it once, then go to **System Settings → Privacy & Security** and click **Open Anyway**. On macOS 13–14 you can instead right-click Kiwi, choose **Open**, then **Open**.
3. macOS may ask whether Kiwi may use its key in your Keychain (it encrypts your cookies). Choose **Always Allow**.

To check a download, compare its SHA-256 with `SHA256SUMS.txt` (Windows) or `SHA256SUMS-macOS.txt` (macOS) on the release page.

## Features

- **One-row toolbar.** Back, forward, reload, address bar, tabs, new tab and menu, all on a single line.
- **Address bar** that takes a web address or a search.
- **Tabs** that shrink as you open more, then scroll sideways. Middle-click closes a tab; links that would open a new window open as a tab.
- **Memory Saver** (menu → Memory Saver):
  - *Balanced* (default): pauses background tabs after 5 minutes and frees their memory after 30.
  - *Maximum*: pauses after 30 seconds and frees memory after 5 minutes.
  - *Off*.

  Tabs playing sound or holding text you've typed are left alone, and freed tabs reload where you left off.
- **Native feel on each system.** A dark glass design on both; on macOS, the standard red/yellow/green window buttons, full screen and a dimmed toolbar when Kiwi is in the background.

### Keyboard shortcuts

| Action | Windows | macOS |
| --- | --- | --- |
| New tab | Ctrl+T | Cmd+T |
| Close tab | Ctrl+W | Cmd+W |
| Next / previous tab | Ctrl+Tab / Ctrl+Shift+Tab | Cmd+Shift+] / Cmd+Shift+[ (or Ctrl+Tab) |
| Address bar | Ctrl+L | Cmd+L |
| Reload | F5 or Ctrl+R | Cmd+R |
| Back / forward | Alt+Left / Alt+Right | Cmd+[ / Cmd+] |
| Full screen | | Ctrl+Cmd+F |

## Your data

Kiwi has no accounts and no sync, and the installers contain no browsing data. Each user on the computer gets their own profile, created the first time they open Kiwi:

- Windows: `%LOCALAPPDATA%\Kiwi\User Data`
- macOS: `~/Library/Application Support/Kiwi/User Data`

Cookies are encrypted with a key protected by the system (Windows DPAPI, or the macOS Keychain). Nothing is written to the program folder.

## Not there yet

Kiwi 1.0 is a first release. It doesn't have bookmarks, saved passwords, extensions or file downloads yet, and neither installer is signed. Tabs freed by Memory Saver keep their address and scroll position but lose their back/forward history.

## Build it yourself

Kiwi uses CEF `158.0.7+g8900448+chromium-158.0.8127.108` (Chromium 158). The CEF download (about 300 MB) and all build output stay out of this repository.

**macOS (Apple Silicon)**: needs Xcode or its command line tools, and CMake and Ninja (`brew install cmake ninja`).

```bash
bash tools/mac/build_mac.sh
```

The script downloads and checks CEF, builds `out-mac/Release/Kiwi.app` (arm64 only, checked file by file), signs it and makes the `.dmg` in `release/`. Details, including signing with an Apple Developer ID: [tools/mac/BUILD-ON-MAC.md](tools/mac/BUILD-ON-MAC.md).

**Windows (64-bit)**: needs Visual Studio 2022 with the C++ desktop workload, and CMake.

1. Download the CEF *Standard Distribution* for **Windows 64-bit**, version above, from [cef-builds.spotifycdn.com](https://cef-builds.spotifycdn.com/index.html), and extract it into this folder (next to `src`), keeping its folder name `cef_binary_158.0.7+g8900448+chromium-158.0.8127.108_windows64`.
2. Build:

   ```powershell
   cmake -S src -B out -G "Visual Studio 17 2022" -A x64
   cmake --build out --config Release --target Kiwi
   ```

   The browser is `out\Release\Kiwi.exe`.
3. Optional, the installer: install [Inno Setup 6](https://jrsoftware.org/isinfo.php), then run

   ```powershell
   powershell -ExecutionPolicy Bypass -File tools\make_release.ps1
   ```

### What's where

| Folder | Contents |
| --- | --- |
| `src/` | The browser: shared C++ code, plus `*_win.cc` and `*_mac.mm` for each system |
| `src/ui/` | The toolbar and tabs, written in HTML, CSS and JavaScript |
| `src/branding/` | Icons |
| `tools/mac/` | macOS build script, signing entitlements and user guide |
| `tools/` | Windows release, icon and benchmark scripts |
| `installer/` | Windows installer (Inno Setup) and its readme and release notes |
| `bench/` | Performance report |

## Licenses

Kiwi includes the Chromium Embedded Framework (BSD license) and Chromium with its third-party components. Their notices ship with every installer: in the `licenses` folder where Kiwi is installed on Windows, and in `Kiwi.app/Contents/Resources/licenses` on macOS.
