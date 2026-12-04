// Kiwi - the main window: tab strip/address bar UI + tab browsers.
//
// Layout (CEF Views, frameless window):
//   +------------------------------------------+
//   | ui_view_  (HTML: tabs, nav, address bar)  |  fixed height
//   +------------------------------------------+
//   | content_panel_ (one BrowserView per tab,  |  fills the rest;
//   |                 only the active is shown) |  only one visible
//   +------------------------------------------+
//
// The UI page (src/ui/) talks to this class with window.cefQuery(JSON) and
// receives state through mb.update(JSON).

#ifndef KIWI_BROWSER_WINDOW_H_
#define KIWI_BROWSER_WINDOW_H_

#include <string>
#include <vector>

#include "include/cef_client.h"
#include "include/cef_menu_model.h"
#include "include/cef_menu_model_delegate.h"
#include "include/views/cef_browser_view.h"
#include "include/views/cef_panel.h"
#include "include/views/cef_window.h"
#include "include/wrapper/cef_message_router.h"
#include "settings.h"

class BrowserWindow : public CefClient,
                      public CefDisplayHandler,
                      public CefDragHandler,
                      public CefKeyboardHandler,
                      public CefLifeSpanHandler,
                      public CefLoadHandler,
                      public CefRequestHandler,
                      public CefMenuModelDelegate,
                      public CefMessageRouterBrowserSide::Handler {
 public:
  // Creates and shows the main window with one tab at |start_url|.
  static void Create(const std::string& start_url);
  static CefRefPtr<BrowserWindow> GetInstance();

  void OpenTabFromRelaunch(const std::string& url);

  // For the macOS application menu / Dock: quit Kiwi (closes the window,
  // which shuts the browser down) and bring the window back to the front.
  void RequestQuit();
  void ShowWindow();

  // CefClient
  CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
  CefRefPtr<CefDragHandler> GetDragHandler() override { return this; }
  CefRefPtr<CefKeyboardHandler> GetKeyboardHandler() override { return this; }
  CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
  CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
  CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }
  bool OnProcessMessageReceived(CefRefPtr<CefBrowser> browser,
                                CefRefPtr<CefFrame> frame,
                                CefProcessId source_process,
                                CefRefPtr<CefProcessMessage> message) override;

  // CefDisplayHandler
  void OnTitleChange(CefRefPtr<CefBrowser> browser,
                     const CefString& title) override;
  void OnAddressChange(CefRefPtr<CefBrowser> browser,
                       CefRefPtr<CefFrame> frame,
                       const CefString& url) override;
  void OnFaviconURLChange(CefRefPtr<CefBrowser> browser,
                          const std::vector<CefString>& icon_urls) override;

  // CefDragHandler
  bool OnDragEnter(CefRefPtr<CefBrowser> browser,
                   CefRefPtr<CefDragData> drag_data,
                   DragOperationsMask mask) override;
  void OnDraggableRegionsChanged(
      CefRefPtr<CefBrowser> browser,
      CefRefPtr<CefFrame> frame,
      const std::vector<CefDraggableRegion>& regions) override;

  // CefKeyboardHandler
  bool OnPreKeyEvent(CefRefPtr<CefBrowser> browser,
                     const CefKeyEvent& event,
                     CefEventHandle os_event,
                     bool* is_keyboard_shortcut) override;

  // CefLifeSpanHandler
  bool OnBeforePopup(CefRefPtr<CefBrowser> browser,
                     CefRefPtr<CefFrame> frame,
                     int popup_id,
                     const CefString& target_url,
                     const CefString& target_frame_name,
                     cef_window_open_disposition_t target_disposition,
                     bool user_gesture,
                     const CefPopupFeatures& popup_features,
                     CefWindowInfo& window_info,
                     CefRefPtr<CefClient>& client,
                     CefBrowserSettings& settings,
                     CefRefPtr<CefDictionaryValue>& extra_info,
                     bool* no_javascript_access) override;
  void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
  void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;

  // CefLoadHandler
  void OnLoadingStateChange(CefRefPtr<CefBrowser> browser,
                            bool is_loading,
                            bool can_go_back,
                            bool can_go_forward) override;
  void OnLoadError(CefRefPtr<CefBrowser> browser,
                   CefRefPtr<CefFrame> frame,
                   ErrorCode error_code,
                   const CefString& error_text,
                   const CefString& failed_url) override;

  // CefRequestHandler
  bool OnBeforeBrowse(CefRefPtr<CefBrowser> browser,
                      CefRefPtr<CefFrame> frame,
                      CefRefPtr<CefRequest> request,
                      bool user_gesture,
                      bool is_redirect) override;
  void OnRenderProcessTerminated(CefRefPtr<CefBrowser> browser,
                                 TerminationStatus status,
                                 int error_code,
                                 const CefString& error_string) override;

  // CefMessageRouterBrowserSide::Handler (messages from the UI page)
  bool OnQuery(CefRefPtr<CefBrowser> browser,
               CefRefPtr<CefFrame> frame,
               int64_t query_id,
               const CefString& request,
               bool persistent,
               CefRefPtr<Callback> callback) override;

  // CefMenuModelDelegate (the main menu)
  void ExecuteCommand(CefRefPtr<CefMenuModel> menu_model,
                      int command_id,
                      cef_event_flags_t event_flags) override;

  // Called by the window delegate.
  void OnWindowCreated(CefRefPtr<CefWindow> window);
  void OnWindowDestroyed();
  void OnWindowBoundsChanged();

 private:
  // Memory Saver lifecycle of a tab.
  enum class TabLife {
    kLive,       // normal
    kFrozen,     // hidden, JavaScript paused; resumes instantly
    kDiscarded,  // browser released (view == nullptr); reloads on return
  };
  enum class SleepAction { kNone, kFreeze, kDiscard };

  struct Tab {
    int id = 0;
    CefRefPtr<CefBrowserView> view;  // nullptr while discarded
    std::string title;
    std::string url;
    std::string favicon;
    bool loading = false;
    bool can_go_back = false;
    bool can_go_forward = false;
    bool showing_error = false;  // error page shown; keep the failed URL

    // Memory Saver.
    TabLife life = TabLife::kLive;
    uint64_t hidden_since = 0;    // tick (ms) it went to the background; 0 = shown
    SleepAction pending = SleepAction::kNone;  // awaiting the page's safety check
    bool safe_to_sleep = false;   // last check: no media playing, no unsaved input
    int check_seq = 0;            // id of the safety check in flight
    int checks_left = 0;          // frames that have not answered it yet
    bool check_blocked = false;   // a frame answered "not safe"
    uint64_t check_started = 0;
    double scroll_y = 0;          // restored after a discarded tab reloads
    bool restore_scroll = false;
  };

  explicit BrowserWindow(const std::string& start_url);
  ~BrowserWindow() override;

  CefRefPtr<CefBrowserView> CreateTabView(const std::string& url);

  // Memory Saver.
  void ScheduleMemorySaver();
  void RunMemorySaver();
  bool IsSystemLowOnMemory() const;
  void RequestSleep(Tab& tab, SleepAction action);
  void OnSleepCheckResult(CefRefPtr<CefBrowser> browser,
                          CefRefPtr<CefFrame> frame,
                          int seq,
                          const std::string& json);
  void FreezeTab(Tab& tab);
  void DiscardTab(Tab& tab);
  void WakeTab(Tab& tab);
  void SetLifecycleState(Tab& tab, const char* state);
  void SetMemorySaverMode(MemorySaverMode mode);

  void ShowMainMenu(CefPoint anchor);

  // Tab management.
  void NewTab(const std::string& url, bool activate, bool focus_address);
  void CloseTab(int id);
  void ActivateTab(int id);
  void ActivateRelative(int delta);
  Tab* FindTab(CefRefPtr<CefBrowser> browser);
  Tab* FindTab(int id);
  Tab* ActiveTab() { return FindTab(active_id_); }
  CefRefPtr<CefBrowser> ActiveBrowser();

  // Commands (from the UI page or keyboard shortcuts).
  void Navigate(const std::string& url);
  void GoBack();
  void GoForward();
  void Reload();
  void ReloadOrStop();
  void CloseWindow();
  void ToggleMaximize();
  void FocusAddressBar();

  bool IsUiBrowser(CefRefPtr<CefBrowser> browser) const;
  // Coalesces UI updates (a navigation fires several events in a burst).
  void PushStateToUi();
  void FlushStateToUi();
  void UpdateWindowTitle();

  const std::string start_url_;
  std::string ui_url_;

  CefRefPtr<CefWindow> window_;
  CefRefPtr<CefBrowserView> ui_view_;
  CefRefPtr<CefPanel> content_panel_;
  CefRefPtr<CefBrowserViewDelegate> tab_view_delegate_;
  CefRefPtr<CefBrowser> ui_browser_;
  bool ui_ready_ = false;

  CefRefPtr<CefMessageRouterBrowserSide> router_;

  std::vector<Tab> tabs_;
  int active_id_ = 0;
  int next_tab_id_ = 1;

  int live_browsers_ = 0;
  bool window_destroyed_ = false;
  bool ui_update_pending_ = false;

  KiwiSettings settings_;
  bool memory_saver_scheduled_ = false;
  int next_check_seq_ = 1;

  IMPLEMENT_REFCOUNTING(BrowserWindow);
};

#endif  // KIWI_BROWSER_WINDOW_H_
