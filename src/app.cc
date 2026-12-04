// Kiwi - application-level callbacks (all processes).

#include "app.h"

#include <string>

#include "browser_window.h"
#include "include/cef_command_line.h"
#include "include/wrapper/cef_helpers.h"

namespace {

const char kDefaultUrl[] = "https://www.google.com";

std::string StartUrl(CefRefPtr<CefCommandLine> command_line) {
  std::string url = command_line->GetSwitchValue("url");
  return url.empty() ? kDefaultUrl : url;
}

}  // namespace

// ---------------------------------------------------------------------------
// Browser process

void App::OnContextInitialized() {
  CEF_REQUIRE_UI_THREAD();
  BrowserWindow::Create(StartUrl(CefCommandLine::GetGlobalCommandLine()));
}

bool App::OnAlreadyRunningAppRelaunch(CefRefPtr<CefCommandLine> command_line,
                                      const CefString& current_directory) {
  CEF_REQUIRE_UI_THREAD();
  // Kiwi was launched again while already running: open a new tab in
  // the existing window instead of starting a second instance.
  if (auto window = BrowserWindow::GetInstance()) {
    window->OpenTabFromRelaunch(StartUrl(command_line));
    return true;
  }
  return false;
}

// ---------------------------------------------------------------------------
// Renderer processes

void App::OnWebKitInitialized() {
  // Exposes window.cefQuery() to pages. The browser side only accepts
  // queries that come from Kiwi's own UI page.
  CefMessageRouterConfig config;
  renderer_router_ = CefMessageRouterRendererSide::Create(config);
}

void App::OnContextCreated(CefRefPtr<CefBrowser> browser,
                           CefRefPtr<CefFrame> frame,
                           CefRefPtr<CefV8Context> context) {
  if (renderer_router_) {
    renderer_router_->OnContextCreated(browser, frame, context);
  }
}

void App::OnContextReleased(CefRefPtr<CefBrowser> browser,
                            CefRefPtr<CefFrame> frame,
                            CefRefPtr<CefV8Context> context) {
  if (renderer_router_) {
    renderer_router_->OnContextReleased(browser, frame, context);
  }
}

bool App::OnProcessMessageReceived(CefRefPtr<CefBrowser> browser,
                                   CefRefPtr<CefFrame> frame,
                                   CefProcessId source_process,
                                   CefRefPtr<CefProcessMessage> message) {
  if (message->GetName() == "kiwi.sleep_check") {
    // Memory Saver asks whether this frame can be paused or released:
    // not if it plays audible media or holds text the user has typed.
    static const char kCheck[] =
        "(function(){try{"
        "var media=false,dirty=false;"
        "document.querySelectorAll('video,audio').forEach(function(e){"
        "if(!e.paused&&!e.ended&&!e.muted&&e.volume>0)media=true;});"
        "if(navigator.mediaSession&&"
        "navigator.mediaSession.playbackState==='playing')media=true;"
        "var skip={hidden:1,submit:1,button:1,reset:1,checkbox:1,radio:1,"
        "image:1,file:1,range:1,color:1};"
        "document.querySelectorAll('input,textarea').forEach(function(e){"
        "if(!skip[(e.type||'').toLowerCase()]&&e.value!==e.defaultValue)"
        "dirty=true;});"
        "var a=document.activeElement;"
        "if(a&&a.isContentEditable)dirty=true;"
        "return JSON.stringify({ok:true,media:media,dirty:dirty,"
        "scrollY:window.scrollY||0});"
        "}catch(e){return JSON.stringify({ok:false});}})()";
    std::string result = "{\"ok\":false}";
    CefRefPtr<CefV8Context> context = frame->GetV8Context();
    if (context && context->Enter()) {
      CefRefPtr<CefV8Value> retval;
      CefRefPtr<CefV8Exception> exception;
      if (context->Eval(kCheck, CefString(), 0, retval, exception) && retval &&
          retval->IsString()) {
        result = retval->GetStringValue();
      }
      context->Exit();
    }
    CefRefPtr<CefProcessMessage> reply =
        CefProcessMessage::Create("kiwi.sleep_check_result");
    reply->GetArgumentList()->SetInt(0,
                                     message->GetArgumentList()->GetInt(0));
    reply->GetArgumentList()->SetString(1, result);
    frame->SendProcessMessage(PID_BROWSER, reply);
    return true;
  }
  return renderer_router_ && renderer_router_->OnProcessMessageReceived(
                                 browser, frame, source_process, message);
}
