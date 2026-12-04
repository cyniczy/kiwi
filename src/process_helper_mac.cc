// Kiwi - entry point of the macOS helper apps ("Kiwi Helper", "Kiwi Helper
// (Renderer)", "(GPU)", "(Plugin)", "(Alerts)"), which run Chromium's
// sub-processes.

#include "app.h"
#include "include/cef_app.h"
#include "include/wrapper/cef_library_loader.h"

#if defined(CEF_USE_SANDBOX)
#include "include/cef_sandbox_mac.h"
#endif

int main(int argc, char* argv[]) {
#if defined(CEF_USE_SANDBOX)
  // Enter the macOS sandbox before loading anything else.
  CefScopedSandboxContext sandbox_context;
  if (!sandbox_context.Initialize(argc, argv)) {
    return 1;
  }
#endif

  // The CEF framework is loaded at runtime (required by the macOS sandbox).
  CefScopedLibraryLoader library_loader;
  if (!library_loader.LoadInHelper()) {
    return 1;
  }

  CefMainArgs main_args(argc, argv);
  // Kiwi's App supplies the renderer-side handlers (toolbar messaging and the
  // Memory Saver safety check).
  CefRefPtr<App> app(new App);
  return CefExecuteProcess(main_args, app.get(), nullptr);
}
