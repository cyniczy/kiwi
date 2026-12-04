// Kiwi - user settings (profile folder, Memory Saver).

#include "settings.h"

#include <cstdlib>
#include <fstream>
#include <sstream>

#include "include/cef_command_line.h"
#include "include/cef_parser.h"
#include "platform.h"

namespace {

// Defaults per mode: {freeze after, discard after} in seconds.
//  - Balanced: pause tabs unused for 5 minutes, release them after 30.
//  - Maximum:  pause after 30 seconds, release after 5 minutes.
void ApplyModeDefaults(KiwiSettings& s) {
  switch (s.memory_saver) {
    case MemorySaverMode::kOff:
      s.freeze_after_seconds = 0;
      s.discard_after_seconds = 0;
      break;
    case MemorySaverMode::kBalanced:
      s.freeze_after_seconds = 5 * 60;
      s.discard_after_seconds = 30 * 60;
      break;
    case MemorySaverMode::kMaximum:
      s.freeze_after_seconds = 30;
      s.discard_after_seconds = 5 * 60;
      break;
  }
}

bool ParseMode(const std::string& name, MemorySaverMode* mode) {
  if (name == "off") { *mode = MemorySaverMode::kOff; return true; }
  if (name == "balanced") { *mode = MemorySaverMode::kBalanced; return true; }
  if (name == "maximum") { *mode = MemorySaverMode::kMaximum; return true; }
  return false;
}

const char kDefaultSettingsJson[] =
    "{\n"
    "  \"memory_saver\": \"balanced\",\n"
    "  \"_help\": \"memory_saver: off | balanced (pause background tabs after"
    " 5 min, release after 30 min) | maximum (pause after 30 s, release after"
    " 5 min). Optional: freeze_after_minutes, discard_after_minutes.\"\n"
    "}\n";

}  // namespace

std::filesystem::path KiwiProfileRoot() {
  return PlatformProfileRoot();
}

void ApplyKiwiCefSettings(cef_settings_t& settings) {
  const std::filesystem::path root = KiwiProfileRoot();
  if (root.empty()) {
    settings.log_severity = LOGSEVERITY_DISABLE;
    return;
  }
  CefString(&settings.root_cache_path) = root.native();
  CefString(&settings.cache_path) = (root / "Default").native();
  // CEF's default is debug.log next to the executable, at INFO level.
  CefString(&settings.log_file) = (root / "kiwi_debug.log").native();
  settings.log_severity = LOGSEVERITY_WARNING;
}

std::filesystem::path KiwiSettingsFile() {
  const std::filesystem::path root = KiwiProfileRoot();
  return root.empty() ? root : root / "kiwi_settings.json";
}

const char* MemorySaverModeName(MemorySaverMode mode) {
  switch (mode) {
    case MemorySaverMode::kOff: return "off";
    case MemorySaverMode::kBalanced: return "balanced";
    case MemorySaverMode::kMaximum: return "maximum";
  }
  return "balanced";
}

void SaveMemorySaverMode(MemorySaverMode mode) {
  const std::filesystem::path path = KiwiSettingsFile();
  if (path.empty()) {
    return;
  }
  CefRefPtr<CefDictionaryValue> d;
  {
    std::ifstream in(path, std::ios::binary);
    if (in) {
      std::stringstream text;
      text << in.rdbuf();
      CefRefPtr<CefValue> v = CefParseJSON(text.str(), JSON_PARSER_RFC);
      if (v && v->GetType() == VTYPE_DICTIONARY) {
        d = v->GetDictionary()->Copy(false);
      }
    }
  }
  if (!d) {
    d = CefDictionaryValue::Create();
  }
  d->SetString("memory_saver", MemorySaverModeName(mode));
  CefRefPtr<CefValue> v = CefValue::Create();
  v->SetDictionary(d);
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out << CefWriteJSON(v, JSON_WRITER_PRETTY_PRINT).ToString();
}

KiwiSettings LoadKiwiSettings() {
  KiwiSettings s;
  ApplyModeDefaults(s);

  // Settings file.
  const std::filesystem::path path = KiwiSettingsFile();
  if (!path.empty()) {
    std::ifstream in(path, std::ios::binary);
    if (in) {
      std::stringstream text;
      text << in.rdbuf();
      CefRefPtr<CefValue> v = CefParseJSON(text.str(), JSON_PARSER_RFC);
      if (v && v->GetType() == VTYPE_DICTIONARY) {
        CefRefPtr<CefDictionaryValue> d = v->GetDictionary();
        MemorySaverMode mode;
        if (d->HasKey("memory_saver") &&
            ParseMode(d->GetString("memory_saver"), &mode)) {
          s.memory_saver = mode;
          ApplyModeDefaults(s);
        }
        if (s.memory_saver != MemorySaverMode::kOff) {
          if (d->GetType("freeze_after_minutes") == VTYPE_INT) {
            s.freeze_after_seconds = d->GetInt("freeze_after_minutes") * 60;
          }
          if (d->GetType("discard_after_minutes") == VTYPE_INT) {
            s.discard_after_seconds = d->GetInt("discard_after_minutes") * 60;
          }
        }
      }
    } else {
      // First run: write the defaults so the file is easy to find and edit.
      std::ofstream out(path, std::ios::binary);
      out << kDefaultSettingsJson;
    }
  }

  // Command-line overrides (handy for testing).
  CefRefPtr<CefCommandLine> cmd = CefCommandLine::GetGlobalCommandLine();
  MemorySaverMode mode;
  if (cmd->HasSwitch("memory-saver") &&
      ParseMode(cmd->GetSwitchValue("memory-saver"), &mode)) {
    s.memory_saver = mode;
    ApplyModeDefaults(s);
  }
  if (cmd->HasSwitch("freeze-after-seconds")) {
    s.freeze_after_seconds =
        std::atoi(cmd->GetSwitchValue("freeze-after-seconds").ToString().c_str());
  }
  if (cmd->HasSwitch("discard-after-seconds")) {
    s.discard_after_seconds = std::atoi(
        cmd->GetSwitchValue("discard-after-seconds").ToString().c_str());
  }
  if (s.memory_saver == MemorySaverMode::kOff) {
    s.freeze_after_seconds = 0;
    s.discard_after_seconds = 0;
  }
  return s;
}
