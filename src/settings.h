// Kiwi - user settings (profile folder, Memory Saver).

#ifndef KIWI_SETTINGS_H_
#define KIWI_SETTINGS_H_

#include <filesystem>
#include <string>

#include "include/internal/cef_types.h"

enum class MemorySaverMode { kOff, kBalanced, kMaximum };

struct KiwiSettings {
  MemorySaverMode memory_saver = MemorySaverMode::kBalanced;
  // A background tab is frozen (JavaScript paused, page kept in memory) after
  // this many seconds hidden, and discarded (renderer released, reloaded on
  // return) after the longer period. 0 = never.
  int freeze_after_seconds = 0;
  int discard_after_seconds = 0;
};

// The per-user profile folder (see PlatformProfileRoot); empty if unavailable.
std::filesystem::path KiwiProfileRoot();

// <profile>/kiwi_settings.json; empty if the profile is unavailable.
std::filesystem::path KiwiSettingsFile();

// Points CEF at the per-user profile (cookies, history, caches) and keeps
// its log there too (warnings and errors only), never in the app folder.
// Shared by the Windows and macOS entry points.
void ApplyKiwiCefSettings(cef_settings_t& settings);

// Reads <profile>\kiwi_settings.json (creating it with defaults if missing),
// then applies command-line overrides:
//   --memory-saver=off|balanced|maximum
//   --freeze-after-seconds=N  --discard-after-seconds=N
// Must be called on the browser process UI thread after CefInitialize.
KiwiSettings LoadKiwiSettings();

const char* MemorySaverModeName(MemorySaverMode mode);

// Stores |mode| in kiwi_settings.json, keeping the file's other values.
void SaveMemorySaverMode(MemorySaverMode mode);

#endif  // KIWI_SETTINGS_H_
