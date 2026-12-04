#!/usr/bin/env bash
# Kiwi for macOS - build Kiwi.app for Apple Silicon (arm64) and package a .dmg.
#
# Run on an Apple Silicon Mac, from anywhere:
#   bash tools/mac/build_mac.sh
#
# What it does:
#   1. Checks the Mac: Apple Silicon, native (not Rosetta), Xcode tools, CMake.
#   2. Downloads CEF for macOS arm64 (once) and verifies its checksum.
#   3. Checks that every CEF library is arm64.
#   4. Builds Kiwi.app (arm64 only).
#   5. Checks that every executable and library in Kiwi.app is arm64.
#   6. Signs the app (ad-hoc by default; Developer ID if configured).
#   7. Makes release/Kiwi-<version>/Kiwi-<version>-macOS-arm64.dmg.
#
# Optional settings (environment variables):
#   KIWI_SIGN_IDENTITY="Developer ID Application: Your Name (TEAMID)"
#       Sign with your Apple Developer ID (hardened runtime) instead of ad-hoc.
#   KIWI_NOTARY_PROFILE=<profile>
#       Also notarize and staple the .dmg. Create the profile once with:
#       xcrun notarytool store-credentials <profile> --apple-id ... --team-id ...
#   KIWI_BUNDLE_ID=com.example.kiwi
#       Bundle identifier (default local.kiwi.browser).
#   KIWI_SKIP_DMG=1
#       Build and verify Kiwi.app only.

set -euo pipefail

# --------------------------------------------------------------- Constants

CEF_VERSION="158.0.7+g8900448+chromium-158.0.8127.108"
CEF_PLATFORM="macosarm64"
CEF_NAME="cef_binary_${CEF_VERSION}_${CEF_PLATFORM}"
CEF_URL="https://cef-builds.spotifycdn.com/cef_binary_158.0.7%2Bg8900448%2Bchromium-158.0.8127.108_macosarm64.tar.bz2"
# Published by the CEF build server for this exact file.
CEF_SHA1="2f7c88edad247ca465a96e1521fd48fdeb6ba677"

ARCH="arm64"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
SRC="${ROOT}/src"
BUILD="${ROOT}/out-mac"
CEF_ROOT="${ROOT}/${CEF_NAME}"
APP="${BUILD}/Release/Kiwi.app"
BUNDLE_ID="${KIWI_BUNDLE_ID:-local.kiwi.browser}"

step() { printf '\n\033[1;32m==> %s\033[0m\n' "$*"; }
info() { printf '    %s\n' "$*"; }
fail() { printf '\n\033[1;31mERROR: %s\033[0m\n' "$*" >&2; exit 1; }

# ------------------------------------------------------------ 1. The Mac

step "Checking this Mac"

[[ "$(uname -s)" == "Darwin" ]] || fail "This script must run on macOS."

# Apple Silicon hardware, and this shell running natively (not under Rosetta,
# which would make the tools default to Intel code).
[[ "$(sysctl -n hw.optional.arm64 2>/dev/null || echo 0)" == "1" ]] ||
  fail "This Mac is not Apple Silicon. Kiwi's macOS build targets arm64 (M1 or newer)."
if [[ "$(sysctl -n sysctl.proc_translated 2>/dev/null || echo 0)" == "1" ]]; then
  fail "This Terminal is running under Rosetta (Intel mode). Open Terminal natively
       (Finder > Applications > Utilities > Terminal > Get Info > untick
       'Open using Rosetta') and run the script again."
fi
[[ "$(uname -m)" == "arm64" ]] || fail "uname -m reports $(uname -m), expected arm64."
info "Apple Silicon, native arm64 shell: OK  (macOS $(sw_vers -productVersion))"

xcode-select -p >/dev/null 2>&1 ||
  fail "Apple's command line tools are missing. Install them with:  xcode-select --install"
command -v clang++ >/dev/null || fail "clang++ not found. Run:  xcode-select --install"
info "Xcode tools: $(xcode-select -p)"

if ! command -v cmake >/dev/null; then
  fail "CMake is missing. Install it with Homebrew:  brew install cmake ninja
       (Homebrew: https://brew.sh)  or download CMake from https://cmake.org/download/"
fi
info "CMake: $(cmake --version | head -n1)"

if command -v ninja >/dev/null; then
  GENERATOR="Ninja"
else
  GENERATOR="Unix Makefiles"
  info "Ninja not found, using make (slower). Optional:  brew install ninja"
fi

VERSION="$(sed -n 's/^#define KIWI_VERSION_STR "\([0-9]*\.[0-9]*\.[0-9]*\).*/\1/p' "${SRC}/resource.h")"
[[ -n "${VERSION}" ]] || fail "Could not read KIWI_VERSION_STR from src/resource.h"
info "Kiwi version: ${VERSION}"

# ---------------------------------------------------------- 2. CEF (arm64)

step "CEF ${CEF_VERSION} for macOS arm64"

if [[ ! -f "${CEF_ROOT}/cmake/FindCEF.cmake" ]]; then
  ARCHIVE="${ROOT}/${CEF_NAME}.tar.bz2"
  if [[ ! -f "${ARCHIVE}" ]]; then
    info "Downloading (about 300 MB)..."
    curl -fL --retry 3 -o "${ARCHIVE}.part" "${CEF_URL}"
    mv "${ARCHIVE}.part" "${ARCHIVE}"
  fi
  info "Verifying checksum..."
  ACTUAL="$(shasum -a 1 "${ARCHIVE}" | awk '{print $1}')"
  if [[ "${ACTUAL}" != "${CEF_SHA1}" ]]; then
    rm -f "${ARCHIVE}"
    fail "CEF download checksum mismatch (got ${ACTUAL}). The file was deleted; run again."
  fi
  info "Extracting..."
  tar -xjf "${ARCHIVE}" -C "${ROOT}"
  [[ -f "${CEF_ROOT}/cmake/FindCEF.cmake" ]] || fail "CEF extraction failed."
  rm -f "${ARCHIVE}"
else
  info "Already present: ${CEF_ROOT}"
fi

# ---------------------------------------------- 3. CEF libraries are arm64

# Prints "<archs>" for a Mach-O file or static library, empty for anything else.
macho_archs() {
  if file -b "$1" | grep -qE 'Mach-O|ar archive'; then
    lipo -archs "$1" 2>/dev/null || echo "unknown"
  fi
}

# Checks every Mach-O file under $1: each must contain exactly arm64.
verify_arm64_tree() {
  local dir="$1" label="$2" count=0 bad=0
  while IFS= read -r -d '' f; do
    local archs
    archs="$(macho_archs "$f")"
    [[ -z "${archs}" ]] && continue
    count=$((count + 1))
    if [[ "${archs}" == "${ARCH}" ]]; then
      info "arm64   ${f#"${dir}/"}"
    else
      info "BAD (${archs})   ${f#"${dir}/"}"
      bad=$((bad + 1))
    fi
  done < <(find "${dir}" -type f -print0)
  [[ ${count} -gt 0 ]] || fail "No executables or libraries found in ${label}."
  [[ ${bad} -eq 0 ]] || fail "${bad} of ${count} files in ${label} are not arm64."
  info "${label}: all ${count} executables/libraries are arm64."
}

step "Checking the architecture of every CEF library"
verify_arm64_tree "${CEF_ROOT}/Release" "CEF Release"

# ------------------------------------------------------------- 4. Build

step "Building Kiwi.app (Release, arm64)"
# Assemble Kiwi.app from scratch every time. Copying the CEF framework over an
# existing copy (as happens after a relink) nests its symlinks
# (Versions/A/A, Resources/Resources, ...), which breaks code signing. Only
# the bundle is removed; compiled objects are kept, so this costs a relink.
# This must come before the configure step: CMake writes Kiwi.app's
# Info.plist when it configures, not when it builds.
if [[ -d "${APP}" ]]; then
  info "Removing the previous Kiwi.app"
  rm -rf "${APP}"
fi
cmake -S "${SRC}" -B "${BUILD}" -G "${GENERATOR}" \
  -DCMAKE_BUILD_TYPE=Release \
  -DPROJECT_ARCH="${ARCH}" \
  -DCMAKE_OSX_ARCHITECTURES="${ARCH}" \
  -DCEF_ROOT="${CEF_ROOT}" \
  -DKIWI_BUNDLE_ID="${BUNDLE_ID}"
cmake --build "${BUILD}" --config Release --parallel

[[ -d "${APP}" ]] || fail "Build finished but ${APP} is missing."

# Fresh UI copy (the bundle may predate UI-only edits).
rm -rf "${APP}/Contents/Resources/ui"
cp -R "${SRC}/ui" "${APP}/Contents/Resources/ui"

# License notices that must ship with the app: CEF (BSD) and Chromium's
# third-party credits, as in the Windows installer's "licenses" folder.
LICENSES="${APP}/Contents/Resources/licenses"
rm -rf "${LICENSES}"
mkdir -p "${LICENSES}"
cp "${CEF_ROOT}/LICENSE.txt" "${LICENSES}/CEF-LICENSE.txt"
cp "${CEF_ROOT}/CREDITS.html" "${LICENSES}/Chromium-CREDITS.html"

# Nothing from a development profile or build machine belongs in the app.
find "${APP}" \( -name '.DS_Store' -o -name '*.log' \) -delete

# ------------------------------------------- 5. Every Mach-O in Kiwi.app

step "Checking the architecture of every file in Kiwi.app"
verify_arm64_tree "${APP}" "Kiwi.app"

for helper in "Kiwi Helper" "Kiwi Helper (Alerts)" "Kiwi Helper (GPU)" \
              "Kiwi Helper (Plugin)" "Kiwi Helper (Renderer)"; do
  [[ -x "${APP}/Contents/Frameworks/${helper}.app/Contents/MacOS/${helper}" ]] ||
    fail "Missing helper app: ${helper}"
done
[[ -f "${APP}/Contents/Frameworks/Chromium Embedded Framework.framework/Chromium Embedded Framework" ]] ||
  fail "Missing Chromium Embedded Framework.framework"
[[ -f "${APP}/Contents/Resources/ui/index.html" ]] || fail "Missing UI files"
[[ -f "${APP}/Contents/Resources/kiwi.icns" ]] || fail "Missing kiwi.icns"
[[ "$(plutil -extract CFBundleIdentifier raw "${APP}/Contents/Info.plist" 2>/dev/null)" == "${BUNDLE_ID}" ]] ||
  fail "Missing or wrong Contents/Info.plist (expected bundle id ${BUNDLE_ID})"
[[ -s "${LICENSES}/CEF-LICENSE.txt" && -s "${LICENSES}/Chromium-CREDITS.html" ]] ||
  fail "Missing license notices"
info "Bundle layout: OK"

if strings "${APP}/Contents/MacOS/Kiwi" | grep -qF "${ROOT}"; then
  info "Note: the Kiwi binary contains the build folder path (${ROOT})."
fi

# --------------------------------------------------------------- 6. Sign

ENT="${SCRIPT_DIR}/entitlements"
sign() {  # sign <path> [entitlements]
  if [[ -n "${KIWI_SIGN_IDENTITY:-}" ]]; then
    local args=(--force --timestamp --options runtime --sign "${KIWI_SIGN_IDENTITY}")
    [[ -n "${2:-}" ]] && args+=(--entitlements "$2")
    codesign "${args[@]}" "$1"
  else
    codesign --force --sign - "$1"
  fi
}

if [[ -n "${KIWI_SIGN_IDENTITY:-}" ]]; then
  step "Signing with: ${KIWI_SIGN_IDENTITY}"
else
  step "Signing ad-hoc (no Apple Developer ID configured)"
fi

FW="${APP}/Contents/Frameworks/Chromium Embedded Framework.framework"
# Inside out: framework libraries, framework, helpers, then the app.
while IFS= read -r -d '' lib; do sign "${lib}"; done \
  < <(find "${FW}/Versions/A/Libraries" -type f -name '*.dylib' -print0)
sign "${FW}"
sign "${APP}/Contents/Frameworks/Kiwi Helper.app"            "${ENT}/helper.plist"
sign "${APP}/Contents/Frameworks/Kiwi Helper (Alerts).app"   "${ENT}/helper.plist"
sign "${APP}/Contents/Frameworks/Kiwi Helper (GPU).app"      "${ENT}/helper-gpu.plist"
sign "${APP}/Contents/Frameworks/Kiwi Helper (Plugin).app"   "${ENT}/helper-plugin.plist"
sign "${APP}/Contents/Frameworks/Kiwi Helper (Renderer).app" "${ENT}/helper-renderer.plist"
sign "${APP}" "${ENT}/app.plist"

codesign --verify --deep --strict "${APP}"
info "Signature: OK"

if [[ -n "${KIWI_SKIP_DMG:-}" ]]; then
  step "Done: ${APP}"
  exit 0
fi

# ---------------------------------------------------------------- 7. DMG

RELEASE="${ROOT}/release/Kiwi-${VERSION}"
DMG="${RELEASE}/Kiwi-${VERSION}-macOS-arm64.dmg"
step "Packaging ${DMG#"${ROOT}/"}"

mkdir -p "${RELEASE}"
STAGE="$(mktemp -d)"
trap 'rm -rf "${STAGE}"' EXIT
cp -R "${APP}" "${STAGE}/Kiwi.app"
ln -s /Applications "${STAGE}/Applications"
rm -f "${DMG}"
hdiutil create -volname "Kiwi ${VERSION}" -srcfolder "${STAGE}" \
  -fs HFS+ -format UDZO -imagekey zlib-level=9 -ov "${DMG}" >/dev/null

if [[ -n "${KIWI_SIGN_IDENTITY:-}" ]]; then
  codesign --force --timestamp --sign "${KIWI_SIGN_IDENTITY}" "${DMG}"
  if [[ -n "${KIWI_NOTARY_PROFILE:-}" ]]; then
    step "Notarizing (this can take a few minutes)"
    xcrun notarytool submit "${DMG}" --keychain-profile "${KIWI_NOTARY_PROFILE}" --wait
    xcrun stapler staple "${DMG}"
  fi
fi

(cd "${RELEASE}" && shasum -a 256 "$(basename "${DMG}")" > SHA256SUMS-macOS.txt)
cp "${SCRIPT_DIR}/README-macOS.txt" "${RELEASE}/README-macOS.txt"
rm -rf "${RELEASE}/licenses"
cp -R "${LICENSES}" "${RELEASE}/licenses"

step "Done"
info "App:       ${APP}"
info "Installer: ${DMG}  ($(du -h "${DMG}" | awk '{print $1}'))"
info "SHA-256:   $(awk '{print $1}' "${RELEASE}/SHA256SUMS-macOS.txt")"
if [[ -z "${KIWI_SIGN_IDENTITY:-}" ]]; then
  info ""
  info "Signed ad-hoc: fine on this Mac. On other Macs, macOS will block it the"
  info "first time - see README-macOS.txt ('Opening Kiwi the first time')."
fi
