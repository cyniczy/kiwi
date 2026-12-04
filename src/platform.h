// Kiwi - the few things that differ between operating systems.
//
// Implemented in platform_win.cc (Windows) and platform_mac.mm (macOS); the
// rest of Kiwi is shared.

#ifndef KIWI_PLATFORM_H_
#define KIWI_PLATFORM_H_

#include <chrono>
#include <cstdint>
#include <filesystem>

#include "include/views/cef_window.h"

// Monotonic clock in milliseconds (for Memory Saver timing).
inline uint64_t PlatformNowMs() {
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

// Per-user browser profile (cookies, history, settings, logs):
//   Windows: %LOCALAPPDATA%\Kiwi\User Data
//   macOS:   ~/Library/Application Support/Kiwi/User Data
// Empty if it cannot be determined.
std::filesystem::path PlatformProfileRoot();

// Folder holding the toolbar UI (index.html, style.css, app.js):
//   Windows: <folder of Kiwi.exe>\ui
//   macOS:   Kiwi.app/Contents/Resources/ui
std::filesystem::path PlatformUiDirectory();

// Low-memory signal from the operating system, used by Memory Saver.
void PlatformStartMemoryMonitor();
bool PlatformIsMemoryLow();

// Window decoration: icons (before the window is shown) and native styling
// such as dark mode and rounded corners (after it is shown).
void PlatformSetWindowIcons(CefRefPtr<CefWindow> window);
void PlatformStyleWindow(CefRefPtr<CefWindow> window);

#endif  // KIWI_PLATFORM_H_
