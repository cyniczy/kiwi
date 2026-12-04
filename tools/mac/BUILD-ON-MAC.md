# Building Kiwi for macOS (Apple Silicon)

This builds a native **arm64** `Kiwi.app` and a `.dmg` installer on an Apple
Silicon Mac (M1 or newer). It never produces Intel (x86_64) code: the script
refuses to run under Rosetta, builds with `PROJECT_ARCH=arm64`, and checks the
architecture of every CEF library before building and of every executable and
library in `Kiwi.app` afterwards. It stops with an error if any file is not
arm64.

## 1. One-time setup on the Mac

1. Install Apple's command line tools (Terminal):

       xcode-select --install

2. Install CMake and Ninja. With [Homebrew](https://brew.sh):

       brew install cmake ninja

Make sure Terminal is not set to "Open using Rosetta" (Finder > Applications >
Utilities > Terminal > Get Info).

## 2. Copy the project

Copy `Kiwi-<version>-mac-source.zip` (made on Windows by
`tools\make_mac_source.ps1`) to the Mac and double-click it to unzip. It
contains only source code and build scripts (no CEF, no build output, no
personal data). The CEF distribution for macOS arm64 (about 300 MB) is
downloaded and checksum-verified by the build script.

## 3. Build

    cd ~/Downloads/Kiwi-<version>-src
    bash tools/mac/build_mac.sh

The first build takes a few minutes. The result:

| What | Where |
| --- | --- |
| App | `out-mac/Release/Kiwi.app` |
| Installer | `release/Kiwi-<version>/Kiwi-<version>-macOS-arm64.dmg` |
| Checksum | `release/Kiwi-<version>/SHA256SUMS-macOS.txt` |
| User guide | `release/Kiwi-<version>/README-macOS.txt` |

To try it without installing: `open out-mac/Release/Kiwi.app`

You can check the architecture yourself at any time:

    lipo -archs out-mac/Release/Kiwi.app/Contents/MacOS/Kiwi
    lipo -archs "out-mac/Release/Kiwi.app/Contents/Frameworks/Chromium Embedded Framework.framework/Chromium Embedded Framework"

Both print `arm64`.

### Quick check after the first build

Open the app and check:

- The red/yellow/green buttons sit at the top left, vertically centred in
  Kiwi's toolbar, clear of the Back button. Close, minimize and zoom work;
  green (or double-click on empty toolbar space) behaves like other Mac apps.
- Green button > Enter Full Screen: the buttons disappear and the toolbar
  moves left into the free space; leaving full screen restores the gap.
- Click another app: Kiwi's toolbar dims slightly, like native apps; it
  brightens again when Kiwi is in front.
- The toolbar shows the glossy macOS look (frosted address bar with a light
  sheen, kiwi-green focus ring when typing an address).
- Tabs, the address bar, new tab, the menu and dragging the window by empty
  toolbar space all work.

## 4. Signing (for sharing with other people)

By default the app is signed **ad-hoc**. That is enough for your own Mac. On
other Macs, Gatekeeper blocks it the first time and the user has to allow it
once in System Settings > Privacy & Security (see `README-macOS.txt`).

To ship it without that warning you need an Apple Developer Program membership
(paid), a "Developer ID Application" certificate in your keychain, and
notarization:

    xcrun notarytool store-credentials kiwi-notary \
        --apple-id you@example.com --team-id TEAMID
    KIWI_SIGN_IDENTITY="Developer ID Application: Your Name (TEAMID)" \
    KIWI_NOTARY_PROFILE=kiwi-notary \
    KIWI_BUNDLE_ID=com.yourname.kiwi \
        bash tools/mac/build_mac.sh

This signs with the hardened runtime and the entitlements in
`tools/mac/entitlements/` (the same JIT rights Chromium uses for its helpers),
then notarizes and staples the `.dmg`.

## Security and privacy

* Chromium's sandbox is on (renderer, GPU and other helper processes are
  sandboxed); site isolation is unchanged from the Windows build.
* The profile lives in `~/Library/Application Support/Kiwi/User Data`, per
  macOS user. Nothing is written inside `Kiwi.app`, and the build contains no
  profile data.

## Universal binary (later)

A universal (arm64 + x86_64) build would need the `macosx64` CEF
distribution as well: build a second app with `-DPROJECT_ARCH=x86_64` in a
separate build folder, then merge each pair of executables and libraries with
`lipo -create` and re-sign. The CMake files already select the right CEF
distribution from `PROJECT_ARCH`. The build script currently allows arm64
only.
