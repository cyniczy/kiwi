// Kiwi - application-level callbacks (all processes).

#ifndef KIWI_APP_H_
#define KIWI_APP_H_

#include "include/cef_app.h"
#include "include/wrapper/cef_message_router.h"

// Shared by the browser process (window/tab setup) and the renderer processes
// (JavaScript bridge used by the UI page: window.cefQuery).
class App : public CefApp,
            public CefBrowserProcessHandler,
            public CefRenderProcessHandler {
 public:
  App() = default;
  App(const App&) = delete;
  App& operator=(const App&) = delete;

  // CefApp
  CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override {
    return this;
  }
  CefRefPtr<CefRenderProcessHandler> GetRenderProcessHandler() override {
    return this;
  }

  // CefBrowserProcessHandler
  void OnContextInitialized() override;
  bool OnAlreadyRunningAppRelaunch(CefRefPtr<CefCommandLine> command_line,
                                   const CefString& current_directory) override;

  // CefRenderProcessHandler
  void OnWebKitInitialized() override;
  void OnContextCreated(CefRefPtr<CefBrowser> browser,
                        CefRefPtr<CefFrame> frame,
                        CefRefPtr<CefV8Context> context) override;
  void OnContextReleased(CefRefPtr<CefBrowser> browser,
                         CefRefPtr<CefFrame> frame,
                         CefRefPtr<CefV8Context> context) override;
  bool OnProcessMessageReceived(CefRefPtr<CefBrowser> browser,
                                CefRefPtr<CefFrame> frame,
                                CefProcessId source_process,
                                CefRefPtr<CefProcessMessage> message) override;

 private:
  CefRefPtr<CefMessageRouterRendererSide> renderer_router_;

  IMPLEMENT_REFCOUNTING(App);
};

#endif  // KIWI_APP_H_
