// Kiwi - program entry point (Windows).

#include <windows.h>

#include <string>

#include "app.h"
#include "settings.h"
#include "include/cef_command_line.h"
#include "include/cef_sandbox_win.h"
#include "include/cef_version_info.h"

namespace {

int RunMain(HINSTANCE hInstance, void* sandbox_info) {
  CefMainArgs main_args(hInstance);
  CefRefPtr<App> app(new App);

  // Sub-processes (renderer, GPU, ...) run this same code and exit here.
  int exit_code = CefExecuteProcess(main_args, app.get(), sandbox_info);
  if (exit_code >= 0) {
    return exit_code;
  }

  CefSettings settings;
  if (!sandbox_info) {
    settings.no_sandbox = true;
  }

  // All per-user data (cookies, history, logins, caches, settings, logs) lives
  // in the user's own profile, never in the install folder, which may be
  // shared and is replaced on update.
  ApplyKiwiCefSettings(settings);

  // Returns false on failure, or when Kiwi is already running (the
  // running instance then opens a new tab - see App::OnAlreadyRunningAppRelaunch).
  if (!CefInitialize(main_args, settings, app.get(), sandbox_info)) {
    return CefGetExitCode();
  }

  CefRunMessageLoop();
  CefShutdown();
  return 0;
}

}  // namespace

#if defined(CEF_USE_BOOTSTRAP)

// Entry point called by bootstrap.exe (Kiwi.exe) when built as a DLL.
CEF_BOOTSTRAP_EXPORT int RunWinMain(HINSTANCE hInstance,
                                    LPWSTR /*lpCmdLine*/,
                                    int /*nCmdShow*/,
                                    void* sandbox_info,
                                    cef_version_info_t* /*version_info*/) {
  return RunMain(hInstance, sandbox_info);
}

#else  // !defined(CEF_USE_BOOTSTRAP)

int APIENTRY wWinMain(HINSTANCE hInstance,
                      HINSTANCE /*hPrevInstance*/,
                      LPWSTR /*lpCmdLine*/,
                      int /*nCmdShow*/) {
  void* sandbox_info = nullptr;
#if defined(CEF_USE_SANDBOX)
  CefScopedSandboxInfo scoped_sandbox;
  sandbox_info = scoped_sandbox.sandbox_info();
#endif
  return RunMain(hInstance, sandbox_info);
}

#endif  // !defined(CEF_USE_BOOTSTRAP)
