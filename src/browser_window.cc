// Kiwi - the main window: tab strip/address bar UI + tab browsers.

#include "browser_window.h"

#include <algorithm>
#include <string>

#include "include/base/cef_callback.h"
#include "include/cef_app.h"
#include "include/cef_parser.h"
#include "include/views/cef_box_layout.h"
#include "include/views/cef_fill_layout.h"
#include "include/wrapper/cef_closure_task.h"
#include "include/wrapper/cef_helpers.h"
#include "platform.h"

namespace {

// Key codes (Windows virtual-key values; CEF reports these on every OS).
constexpr int kKeyTab = 0x09;
#if defined(OS_MAC)
constexpr int kKeyOpenBracket = 0xDB;   // [
constexpr int kKeyCloseBracket = 0xDD;  // ]
#else
constexpr int kKeyLeft = 0x25;
constexpr int kKeyRight = 0x27;
constexpr int kKeyF5 = 0x74;
#endif

const char kNewTabUrl[] = "https://www.google.com";

// Height of the HTML UI strip (one row: navigation, address bar, tabs), in
// DIP. Keep in sync with --ui-height in src/ui/style.css.
const int kUiHeight = 46;

// Main menu command ids.
enum MenuCommand {
  kCmdNewTab = 1,
  kCmdCloseTab,
  kCmdExit,
  kCmdSaverSubmenu,
  kCmdSaverOff,
  kCmdSaverBalanced,
  kCmdSaverMaximum,
};
// Gap between the window edge and the page content, in DIP.
const int kContentInset = 6;
// Window frame color. Keep in sync with --frame in src/ui/style.css.
const cef_color_t kFrameColor = CefColorSetARGB(255, 0x0f, 0x0f, 0x10);
const cef_color_t kContentColor = CefColorSetARGB(255, 0x18, 0x18, 0x19);

BrowserWindow* g_instance = nullptr;

// file:///.../ui/index.html (next to Kiwi.exe, or in Kiwi.app's Resources).
std::string BuildUiUrl() {
  const std::filesystem::path index = PlatformUiDirectory() / "index.html";
  const std::string file = CefString(index.native()).ToString();  // UTF-8

  // "file://" + "/C:/..." on Windows, "file://" + "/Applications/..." on Mac.
  std::string url = (!file.empty() && file[0] == '/') ? "file://" : "file:///";
  for (char c : file) {
    switch (c) {
      case '\\': url += '/'; break;
      case ' ': url += "%20"; break;
      case '#': url += "%23"; break;
      case '%': url += "%25"; break;
      default: url += c;
    }
  }
  return url;
}

std::string Origin(const std::string& url) {
  size_t scheme = url.find("://");
  if (scheme == std::string::npos) {
    return url;
  }
  size_t end = url.find('/', scheme + 3);
  return end == std::string::npos ? url : url.substr(0, end);
}

std::string HtmlEscape(const std::string& in) {
  std::string out;
  for (char c : in) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      default: out += c;
    }
  }
  return out;
}

std::string ErrorPageUri(const std::string& url, const std::string& error) {
  const std::string html =
      "<!doctype html><html><head><meta charset='utf-8'><title>"
      "Can't reach this page</title><style>"
      "html{color-scheme:dark}body{margin:0;height:100vh;display:grid;"
      "place-items:center;background:#18181d;color:#e8e8ee;"
      "font:14px 'Segoe UI Variable Text','Segoe UI',system-ui,sans-serif}"
      "div{max-width:520px;padding:32px}h1{font-size:20px;font-weight:600;"
      "margin:0 0 8px}p{color:#9a9aa6;margin:4px 0;word-break:break-all}"
      "</style></head><body><div><h1>Can't reach this page</h1><p>" +
      HtmlEscape(url) + "</p><p>" + HtmlEscape(error) +
      "</p></div></body></html>";
  return "data:text/html;charset=utf-8;base64," +
         CefURIEncode(CefBase64Encode(html.data(), html.size()), false)
             .ToString();
}

// The frameless top-level window.
class MainWindowDelegate : public CefWindowDelegate {
 public:
  explicit MainWindowDelegate(CefRefPtr<BrowserWindow> owner)
      : owner_(owner) {}
  MainWindowDelegate(const MainWindowDelegate&) = delete;
  MainWindowDelegate& operator=(const MainWindowDelegate&) = delete;

  void OnWindowCreated(CefRefPtr<CefWindow> window) override {
    owner_->OnWindowCreated(window);
  }
  void OnWindowDestroyed(CefRefPtr<CefWindow> window) override {
    owner_->OnWindowDestroyed();
    owner_ = nullptr;
  }
  void OnWindowBoundsChanged(CefRefPtr<CefWindow> window,
                             const CefRect& new_bounds) override {
    if (owner_) {
      owner_->OnWindowBoundsChanged();
    }
  }
  // The UI mirrors the window's focus and fullscreen state (macOS dims the
  // toolbar like native apps when unfocused, and drops the gap reserved for
  // the traffic-light buttons in fullscreen, where macOS hides them).
  void OnWindowActivationChanged(CefRefPtr<CefWindow> window,
                                 bool active) override {
    if (owner_) {
      owner_->OnWindowBoundsChanged();
    }
  }
  void OnWindowFullscreenTransition(CefRefPtr<CefWindow> window,
                                    bool is_completed) override {
    if (owner_ && is_completed) {
      owner_->OnWindowBoundsChanged();
    }
  }
  bool IsFrameless(CefRefPtr<CefWindow> window) override { return true; }
  bool CanResize(CefRefPtr<CefWindow> window) override { return true; }
  bool CanMaximize(CefRefPtr<CefWindow> window) override { return true; }
  bool CanMinimize(CefRefPtr<CefWindow> window) override { return true; }
  CefSize GetPreferredSize(CefRefPtr<CefView> view) override {
    return CefSize(1280, 820);
  }
  CefSize GetMinimumSize(CefRefPtr<CefView> view) override {
    return CefSize(640, 380);  // keeps every control of the one-row bar visible
  }
  cef_runtime_style_t GetWindowRuntimeStyle() override {
    return CEF_RUNTIME_STYLE_ALLOY;
  }
#if defined(OS_MAC)
  // macOS keeps its standard red/yellow/green window buttons, vertically
  // centred in Kiwi's one-row toolbar (the UI leaves room for them).
  bool WithStandardWindowButtons(CefRefPtr<CefWindow> window) override {
    return true;
  }
  bool GetTitlebarHeight(CefRefPtr<CefWindow> window,
                         float* titlebar_height) override {
    *titlebar_height = static_cast<float>(kUiHeight);
    return true;
  }
#endif

 private:
  CefRefPtr<BrowserWindow> owner_;
  IMPLEMENT_REFCOUNTING(MainWindowDelegate);
};

// Used for the UI view (fixed height) and the tab views (fill).
class ViewDelegate : public CefBrowserViewDelegate {
 public:
  explicit ViewDelegate(int preferred_height)
      : preferred_height_(preferred_height) {}
  ViewDelegate(const ViewDelegate&) = delete;
  ViewDelegate& operator=(const ViewDelegate&) = delete;

  CefSize GetPreferredSize(CefRefPtr<CefView> view) override {
    // Width must be non-zero or CEF treats the size as empty and ignores it;
    // the layout stretches the view to the window width anyway.
    return preferred_height_ > 0 ? CefSize(100, preferred_height_) : CefSize();
  }
  cef_runtime_style_t GetBrowserRuntimeStyle() override {
    // Alloy style: a bare browser with no Chrome UI, so ours is the only UI.
    return CEF_RUNTIME_STYLE_ALLOY;
  }

 private:
  const int preferred_height_;
  IMPLEMENT_REFCOUNTING(ViewDelegate);
};

}  // namespace

// ---------------------------------------------------------------------------
// Creation / window lifetime

// static
void BrowserWindow::Create(const std::string& start_url) {
  CEF_REQUIRE_UI_THREAD();
  CefRefPtr<BrowserWindow> self(new BrowserWindow(start_url));
  CefWindow::CreateTopLevelWindow(new MainWindowDelegate(self));
}

// static
CefRefPtr<BrowserWindow> BrowserWindow::GetInstance() {
  return g_instance;
}

BrowserWindow::BrowserWindow(const std::string& start_url)
    : start_url_(start_url), ui_url_(BuildUiUrl()) {
  g_instance = this;
  CefMessageRouterConfig config;
  router_ = CefMessageRouterBrowserSide::Create(config);
  router_->AddHandler(this, false);
  tab_view_delegate_ = new ViewDelegate(0);
  settings_ = LoadKiwiSettings();
  PlatformStartMemoryMonitor();  // low-memory signal for Memory Saver
}

BrowserWindow::~BrowserWindow() = default;

void BrowserWindow::RequestQuit() {
  CefPostTask(TID_UI, base::BindOnce(&BrowserWindow::CloseWindow, this));
}

void BrowserWindow::ShowWindow() {
  if (window_) {
    window_->Show();
    window_->Activate();
  }
}

void BrowserWindow::OnWindowCreated(CefRefPtr<CefWindow> window) {
  window_ = window;
  window->SetTitle("Kiwi");
  window->SetBackgroundColor(kFrameColor);
  PlatformSetWindowIcons(window);

  // Vertical stack: [UI strip][content area].
  CefBoxLayoutSettings layout_settings;
  layout_settings.horizontal = false;
  CefRefPtr<CefBoxLayout> layout = window->SetToBoxLayout(layout_settings);

  CefBrowserSettings ui_settings;
  ui_settings.background_color = kFrameColor;
  ui_view_ = CefBrowserView::CreateBrowserView(
      this, ui_url_, ui_settings, nullptr, nullptr, new ViewDelegate(kUiHeight));
  window->AddChildView(ui_view_);

  // Content area, inset from the window edges.
  CefRefPtr<CefPanel> frame = CefPanel::CreatePanel(nullptr);
  frame->SetBackgroundColor(kFrameColor);
  CefBoxLayoutSettings frame_settings;
  frame_settings.horizontal = false;
  frame_settings.inside_border_insets =
      CefInsets(0, kContentInset, kContentInset, kContentInset);
  CefRefPtr<CefBoxLayout> frame_layout = frame->SetToBoxLayout(frame_settings);

  content_panel_ = CefPanel::CreatePanel(nullptr);
  content_panel_->SetBackgroundColor(kContentColor);
  content_panel_->SetToFillLayout();
  frame->AddChildView(content_panel_);
  frame_layout->SetFlexForView(content_panel_, 1);

  window->AddChildView(frame);
  layout->SetFlexForView(frame, 1);

  NewTab(start_url_, true, false);

  window->CenterWindow(CefSize(1280, 820));
  window->Layout();
  window->Show();
  PlatformStyleWindow(window);
}

void BrowserWindow::OnWindowDestroyed() {
  // Destroying the window tears down every BrowserView; OnBeforeClose() then
  // runs for each browser and the app quits after the last one.
  window_destroyed_ = true;
  tabs_.clear();
  ui_view_ = nullptr;
  content_panel_ = nullptr;
  window_ = nullptr;
  if (live_browsers_ == 0) {
    CefQuitMessageLoop();
  }
}

void BrowserWindow::OnWindowBoundsChanged() {
  // Maximize/restore icon, window focus and fullscreen state (coalesced).
  PushStateToUi();
}

void BrowserWindow::OpenTabFromRelaunch(const std::string& url) {
  NewTab(url, true, false);
  if (window_) {
    window_->Show();
    window_->Activate();
  }
}

// ---------------------------------------------------------------------------
// Tabs

void BrowserWindow::NewTab(const std::string& url,
                           bool activate,
                           bool focus_address) {
  if (!content_panel_) {
    return;
  }
  Tab tab;
  tab.id = next_tab_id_++;
  tab.url = url;
  tab.loading = true;
  tab.view = CreateTabView(url);
  tabs_.push_back(tab);
  content_panel_->AddChildView(tab.view);

  if (activate || active_id_ == 0) {
    ActivateTab(tab.id);
  } else {
    tabs_.back().hidden_since = PlatformNowMs();
    tab.view->SetVisible(false);
    content_panel_->Layout();
    PushStateToUi();
  }
  if (focus_address) {
    FocusAddressBar();
  }
  ScheduleMemorySaver();
}

CefRefPtr<CefBrowserView> BrowserWindow::CreateTabView(const std::string& url) {
  CefBrowserSettings settings;
  return CefBrowserView::CreateBrowserView(this, url, settings, nullptr,
                                           nullptr, tab_view_delegate_);
}

void BrowserWindow::CloseTab(int id) {
  auto it = std::find_if(tabs_.begin(), tabs_.end(),
                         [id](const Tab& t) { return t.id == id; });
  if (it == tabs_.end() || !content_panel_) {
    return;
  }
  const size_t index = static_cast<size_t>(it - tabs_.begin());
  const bool was_active = (id == active_id_);
  CefRefPtr<CefBrowserView> view = it->view;
  tabs_.erase(it);

  // Removing the view from the hierarchy destroys it and its browser, which
  // ends the tab's renderer process if no other tab shares it.
  if (view) {
    content_panel_->RemoveChildView(view);
    view = nullptr;
  }

  if (tabs_.empty()) {
    CloseWindow();  // closing the last tab closes the browser
    return;
  }
  if (was_active) {
    ActivateTab(tabs_[std::min(index, tabs_.size() - 1)].id);
  } else {
    PushStateToUi();
  }
}

void BrowserWindow::ActivateTab(int id) {
  Tab* next = FindTab(id);
  if (!next) {
    return;
  }
  const uint64_t now = PlatformNowMs();
  if (Tab* previous = ActiveTab(); previous && previous->id != id) {
    previous->hidden_since = now;  // starts its Memory Saver clock
  }
  active_id_ = id;
  next->hidden_since = 0;
  next->pending = SleepAction::kNone;
  WakeTab(*next);  // resumes a frozen tab, reloads a discarded one
  ScheduleMemorySaver();

  for (auto& tab : tabs_) {
    if (tab.view) {
      tab.view->SetVisible(tab.id == id);
    }
  }
  content_panel_->Layout();
  next->view->RequestFocus();
  UpdateWindowTitle();
  PushStateToUi();
}

void BrowserWindow::ActivateRelative(int delta) {
  if (tabs_.size() < 2) {
    return;
  }
  const int n = static_cast<int>(tabs_.size());
  for (int i = 0; i < n; ++i) {
    if (tabs_[i].id == active_id_) {
      ActivateTab(tabs_[((i + delta) % n + n) % n].id);
      return;
    }
  }
}

BrowserWindow::Tab* BrowserWindow::FindTab(int id) {
  for (auto& tab : tabs_) {
    if (tab.id == id) {
      return &tab;
    }
  }
  return nullptr;
}

BrowserWindow::Tab* BrowserWindow::FindTab(CefRefPtr<CefBrowser> browser) {
  CefRefPtr<CefBrowserView> view = CefBrowserView::GetForBrowser(browser);
  if (!view) {
    return nullptr;
  }
  for (auto& tab : tabs_) {
    if (tab.view && tab.view->IsSame(view)) {
      return &tab;
    }
  }
  return nullptr;
}

CefRefPtr<CefBrowser> BrowserWindow::ActiveBrowser() {
  Tab* tab = ActiveTab();
  return (tab && tab->view) ? tab->view->GetBrowser() : nullptr;
}

// ---------------------------------------------------------------------------
// Memory Saver
//
// Background tabs go through two stages:
//   frozen    - Page.setWebLifecycleState("frozen"): timers, JavaScript and
//               network tasks stop, the page stays in memory and resumes
//               instantly. Saves CPU, battery and some heap growth.
//   discarded - the tab's browser is destroyed, which releases its renderer
//               process (the largest share of a tab's RAM). The tab keeps its
//               URL, title, favicon and scroll position and reloads when shown.
// Before either step the page is asked (in every frame, including
// cross-origin iframes) whether it plays audible media or holds unsaved form
// input; such tabs are left alone. Loading tabs and the active tab are never
// touched. If Windows reports low physical memory, the least recently used
// background tab is discarded early (in Maximum mode, all of them).

namespace {
constexpr uint64_t kSleepCheckTimeoutMs = 10000;
}  // namespace

void BrowserWindow::ScheduleMemorySaver() {
  if (memory_saver_scheduled_ || window_destroyed_ ||
      settings_.memory_saver == MemorySaverMode::kOff) {
    return;
  }
  // Tick often enough for the shortest configured period, but never more
  // than every 5 s: one tick is a short loop over the tab list.
  int shortest = 15;
  for (int s : {settings_.freeze_after_seconds, settings_.discard_after_seconds}) {
    if (s > 0) {
      shortest = std::min(shortest, std::max(5, s / 2));
    }
  }
  memory_saver_scheduled_ = true;
  CefPostDelayedTask(TID_UI,
                     base::BindOnce(&BrowserWindow::RunMemorySaver, this),
                     static_cast<int64_t>(shortest) * 1000);
}

bool BrowserWindow::IsSystemLowOnMemory() const {
  return PlatformIsMemoryLow();
}

void BrowserWindow::RunMemorySaver() {
  memory_saver_scheduled_ = false;
  if (window_destroyed_ || !content_panel_) {
    return;
  }
  const uint64_t now = PlatformNowMs();
  const uint64_t freeze_ms =
      static_cast<uint64_t>(settings_.freeze_after_seconds) * 1000;
  const uint64_t discard_ms =
      static_cast<uint64_t>(settings_.discard_after_seconds) * 1000;
  const bool low_memory = IsSystemLowOnMemory();

  Tab* lru = nullptr;  // longest-hidden tab that could still be discarded
  bool background_tabs = false;
  for (auto& tab : tabs_) {
    if (tab.id == active_id_ || tab.life == TabLife::kDiscarded) {
      continue;
    }
    background_tabs = true;
    if (tab.pending != SleepAction::kNone) {
      if (now - tab.check_started > kSleepCheckTimeoutMs) {
        tab.pending = SleepAction::kNone;  // a frame never answered; retry
      }
      continue;
    }
    if (tab.loading || tab.hidden_since == 0) {
      continue;
    }
    const uint64_t hidden = now - tab.hidden_since;
    if (discard_ms && hidden >= discard_ms) {
      RequestSleep(tab, SleepAction::kDiscard);
    } else if (freeze_ms && hidden >= freeze_ms &&
               tab.life == TabLife::kLive) {
      RequestSleep(tab, SleepAction::kFreeze);
    } else if (low_memory) {
      if (settings_.memory_saver == MemorySaverMode::kMaximum) {
        RequestSleep(tab, SleepAction::kDiscard);
      } else if (!lru || tab.hidden_since < lru->hidden_since) {
        lru = &tab;
      }
    }
  }
  if (lru) {
    RequestSleep(*lru, SleepAction::kDiscard);
  }
  if (background_tabs) {
    ScheduleMemorySaver();
  }
  // With no background tabs the timer stops; NewTab/ActivateTab restart it.
}

void BrowserWindow::RequestSleep(Tab& tab, SleepAction action) {
  if (!tab.view) {
    return;
  }
  if (tab.life == TabLife::kFrozen) {
    // A frozen page cannot run the check, and cannot have changed since it
    // passed the one that froze it.
    if (action == SleepAction::kDiscard && tab.safe_to_sleep) {
      DiscardTab(tab);
    }
    return;
  }
  CefRefPtr<CefBrowser> browser = tab.view->GetBrowser();
  if (!browser) {
    return;
  }
  std::vector<CefString> frame_ids;
  browser->GetFrameIdentifiers(frame_ids);
  if (frame_ids.empty()) {
    return;
  }
  tab.pending = action;
  tab.check_seq = next_check_seq_++;
  tab.checks_left = 0;
  tab.check_blocked = false;
  tab.check_started = PlatformNowMs();
  for (const CefString& id : frame_ids) {
    CefRefPtr<CefFrame> frame = browser->GetFrameByIdentifier(id);
    if (!frame || !frame->IsValid()) {
      continue;
    }
    CefRefPtr<CefProcessMessage> msg =
        CefProcessMessage::Create("kiwi.sleep_check");
    msg->GetArgumentList()->SetInt(0, tab.check_seq);
    frame->SendProcessMessage(PID_RENDERER, msg);
    ++tab.checks_left;
  }
  if (tab.checks_left == 0) {
    tab.pending = SleepAction::kNone;
  }
}

void BrowserWindow::OnSleepCheckResult(CefRefPtr<CefBrowser> browser,
                                       CefRefPtr<CefFrame> frame,
                                       int seq,
                                       const std::string& json) {
  Tab* tab = FindTab(browser);
  if (!tab || tab->pending == SleepAction::kNone || seq != tab->check_seq) {
    return;  // stale answer (tab shown or check restarted meanwhile)
  }
  bool ok = false;
  CefRefPtr<CefValue> value = CefParseJSON(json, JSON_PARSER_RFC);
  if (value && value->GetType() == VTYPE_DICTIONARY) {
    CefRefPtr<CefDictionaryValue> d = value->GetDictionary();
    ok = d->GetBool("ok");
    if (ok && (d->GetBool("media") || d->GetBool("dirty"))) {
      tab->check_blocked = true;
    }
    if (ok && frame && frame->IsMain()) {
      // Whole numbers parse as ints, fractional ones as doubles.
      tab->scroll_y = d->GetType("scrollY") == VTYPE_INT
                          ? d->GetInt("scrollY")
                          : d->GetDouble("scrollY");
    }
  }
  if (!ok && frame && frame->IsMain()) {
    tab->check_blocked = true;  // could not inspect the page: play safe
  }
  if (--tab->checks_left > 0) {
    return;
  }

  const SleepAction action = tab->pending;
  tab->pending = SleepAction::kNone;
  tab->safe_to_sleep = !tab->check_blocked;
  if (!tab->safe_to_sleep) {
    return;  // retried on a later tick
  }
  if (action == SleepAction::kDiscard) {
    DiscardTab(*tab);
  } else {
    FreezeTab(*tab);
  }
}

void BrowserWindow::SetLifecycleState(Tab& tab, const char* state) {
  if (!tab.view) {
    return;
  }
  CefRefPtr<CefBrowser> browser = tab.view->GetBrowser();
  if (!browser) {
    return;
  }
  CefRefPtr<CefDictionaryValue> params = CefDictionaryValue::Create();
  params->SetString("state", state);
  browser->GetHost()->ExecuteDevToolsMethod(0, "Page.setWebLifecycleState",
                                            params);
}

void BrowserWindow::FreezeTab(Tab& tab) {
  if (tab.id == active_id_ || tab.life != TabLife::kLive) {
    return;
  }
  SetLifecycleState(tab, "frozen");
  tab.life = TabLife::kFrozen;
}

void BrowserWindow::DiscardTab(Tab& tab) {
  if (tab.id == active_id_ || !tab.view || !content_panel_) {
    return;
  }
  // Removing the view destroys the browser; its renderer process exits once
  // no other tab of the same site uses it.
  CefRefPtr<CefBrowserView> view = tab.view;
  tab.view = nullptr;
  tab.life = TabLife::kDiscarded;
  tab.loading = false;
  tab.restore_scroll = tab.scroll_y > 0;
  content_panel_->RemoveChildView(view);
  PushStateToUi();
}

void BrowserWindow::WakeTab(Tab& tab) {
  switch (tab.life) {
    case TabLife::kLive:
      break;
    case TabLife::kFrozen:
      SetLifecycleState(tab, "active");
      tab.life = TabLife::kLive;
      break;
    case TabLife::kDiscarded:
      tab.view = CreateTabView(tab.url);
      content_panel_->AddChildView(tab.view);
      tab.life = TabLife::kLive;
      tab.loading = true;
      tab.showing_error = false;
      tab.can_go_back = false;  // history is not kept across a discard
      tab.can_go_forward = false;
      break;
  }
  tab.safe_to_sleep = false;
}

// ---------------------------------------------------------------------------
// Main menu (the button at the right end of the bar)

void BrowserWindow::ShowMainMenu(CefPoint anchor) {
  if (!window_ || !ui_view_) {
    return;
  }
  CefRefPtr<CefMenuModel> menu = CefMenuModel::CreateMenuModel(this);
  menu->AddItem(kCmdNewTab, "New tab");
  menu->SetAcceleratorAt(0, 'T', false, true, false);
  menu->AddItem(kCmdCloseTab, "Close tab");
  menu->SetAcceleratorAt(1, 'W', false, true, false);
  menu->AddSeparator();
  CefRefPtr<CefMenuModel> saver =
      menu->AddSubMenu(kCmdSaverSubmenu, "Memory Saver");
  saver->AddRadioItem(kCmdSaverOff, "Off", 1);
  saver->AddRadioItem(kCmdSaverBalanced,
                      "Balanced (pause after 5 min, release after 30)", 1);
  saver->AddRadioItem(kCmdSaverMaximum,
                      "Maximum (pause after 30 s, release after 5 min)", 1);
  switch (settings_.memory_saver) {
    case MemorySaverMode::kOff: saver->SetChecked(kCmdSaverOff, true); break;
    case MemorySaverMode::kBalanced:
      saver->SetChecked(kCmdSaverBalanced, true);
      break;
    case MemorySaverMode::kMaximum:
      saver->SetChecked(kCmdSaverMaximum, true);
      break;
  }
  menu->AddSeparator();
  menu->AddItem(kCmdExit, "Exit");

  // |anchor| is the button's bottom-right corner in UI page coordinates.
  // ShowMenu() places the menu's top-left corner at the point (with a point
  // anchor, TOPRIGHT means "to the right of it"), so shift left by the menu's
  // width (DIP, measured) to right-align it with the button.
  constexpr int kMenuWidth = 164;
  anchor.x -= kMenuWidth;
  if (!ui_view_->ConvertPointToScreen(anchor)) {
    return;
  }
  window_->ShowMenu(menu, anchor, CEF_MENU_ANCHOR_TOPLEFT);
}

void BrowserWindow::ExecuteCommand(CefRefPtr<CefMenuModel> menu_model,
                                   int command_id,
                                   cef_event_flags_t event_flags) {
  switch (command_id) {
    case kCmdNewTab:
      NewTab(kNewTabUrl, true, true);
      break;
    case kCmdCloseTab:
      CefPostTask(TID_UI,
                  base::BindOnce(&BrowserWindow::CloseTab, this, active_id_));
      break;
    case kCmdExit:
      CefPostTask(TID_UI, base::BindOnce(&BrowserWindow::CloseWindow, this));
      break;
    case kCmdSaverOff:
      SetMemorySaverMode(MemorySaverMode::kOff);
      break;
    case kCmdSaverBalanced:
      SetMemorySaverMode(MemorySaverMode::kBalanced);
      break;
    case kCmdSaverMaximum:
      SetMemorySaverMode(MemorySaverMode::kMaximum);
      break;
  }
}

void BrowserWindow::SetMemorySaverMode(MemorySaverMode mode) {
  SaveMemorySaverMode(mode);
  settings_ = LoadKiwiSettings();
  if (settings_.memory_saver == MemorySaverMode::kOff) {
    // Resume paused tabs; released tabs simply reload when selected.
    for (auto& tab : tabs_) {
      if (tab.life == TabLife::kFrozen) {
        WakeTab(tab);
      }
    }
  }
  ScheduleMemorySaver();
}

// ---------------------------------------------------------------------------
// Commands

void BrowserWindow::Navigate(const std::string& url) {
  Tab* tab = ActiveTab();
  CefRefPtr<CefBrowser> browser = ActiveBrowser();
  if (!tab || !browser || url.empty()) {
    return;
  }
  browser->GetMainFrame()->LoadURL(url);
  tab->view->RequestFocus();
}

void BrowserWindow::GoBack() {
  if (auto browser = ActiveBrowser(); browser && browser->CanGoBack()) {
    browser->GoBack();
  }
}

void BrowserWindow::GoForward() {
  if (auto browser = ActiveBrowser(); browser && browser->CanGoForward()) {
    browser->GoForward();
  }
}

void BrowserWindow::Reload() {
  if (auto browser = ActiveBrowser()) {
    browser->Reload();
  }
}

void BrowserWindow::ReloadOrStop() {
  Tab* tab = ActiveTab();
  CefRefPtr<CefBrowser> browser = ActiveBrowser();
  if (!tab || !browser) {
    return;
  }
  if (tab->loading) {
    browser->StopLoad();
  } else {
    browser->Reload();
  }
}

void BrowserWindow::ToggleMaximize() {
  if (!window_) {
    return;
  }
  if (window_->IsMaximized()) {
    window_->Restore();
  } else {
    window_->Maximize();
  }
}

void BrowserWindow::CloseWindow() {
  if (window_) {
    window_->Close();
  }
}

void BrowserWindow::FocusAddressBar() {
  if (ui_view_) {
    ui_view_->RequestFocus();
  }
  if (ui_browser_) {
    ui_browser_->GetMainFrame()->ExecuteJavaScript(
        "window.mb && mb.focusAddress();", "", 0);
  }
}

// ---------------------------------------------------------------------------
// UI page bridge

bool BrowserWindow::IsUiBrowser(CefRefPtr<CefBrowser> browser) const {
  return ui_browser_ && browser && ui_browser_->IsSame(browser);
}

bool BrowserWindow::OnQuery(CefRefPtr<CefBrowser> browser,
                            CefRefPtr<CefFrame> frame,
                            int64_t query_id,
                            const CefString& request,
                            bool persistent,
                            CefRefPtr<Callback> callback) {
  CEF_REQUIRE_UI_THREAD();
  // Only Kiwi's own UI page may send commands; web pages may not.
  if (!IsUiBrowser(browser) || !frame->IsMain()) {
    return false;
  }

  CefRefPtr<CefValue> value = CefParseJSON(request, JSON_PARSER_RFC);
  if (!value || value->GetType() != VTYPE_DICTIONARY) {
    callback->Failure(1, "invalid request");
    return true;
  }
  CefRefPtr<CefDictionaryValue> msg = value->GetDictionary();
  const std::string cmd = msg->GetString("cmd");

  // Commands that may destroy views run as separate tasks.
  if (cmd == "ready") {
    ui_ready_ = true;
    FlushStateToUi();
  } else if (cmd == "newTab") {
    NewTab(kNewTabUrl, true, true);
  } else if (cmd == "selectTab") {
    ActivateTab(msg->GetInt("id"));
  } else if (cmd == "closeTab") {
    CefPostTask(TID_UI, base::BindOnce(&BrowserWindow::CloseTab, this,
                                       msg->GetInt("id")));
  } else if (cmd == "navigate") {
    Navigate(msg->GetString("url"));
  } else if (cmd == "back") {
    GoBack();
  } else if (cmd == "forward") {
    GoForward();
  } else if (cmd == "reload") {
    ReloadOrStop();
  } else if (cmd == "minimize") {
    if (window_) {
      window_->Minimize();
    }
  } else if (cmd == "maximize") {
    ToggleMaximize();
  } else if (cmd == "menu") {
    CefPoint anchor(msg->GetInt("x"), msg->GetInt("y"));
    CefPostTask(TID_UI, base::BindOnce(&BrowserWindow::ShowMainMenu, this,
                                       anchor));
  } else if (cmd == "close") {
    CefPostTask(TID_UI, base::BindOnce(&BrowserWindow::CloseWindow, this));
  } else {
    callback->Failure(2, "unknown command");
    return true;
  }
  callback->Success("");
  return true;
}

void BrowserWindow::PushStateToUi() {
  // A navigation fires address, title, loading and favicon events in a quick
  // burst; send the UI one update per frame instead of one per event.
  if (ui_update_pending_ || !ui_browser_ || !ui_ready_) {
    return;
  }
  ui_update_pending_ = true;
  CefPostDelayedTask(TID_UI,
                     base::BindOnce(&BrowserWindow::FlushStateToUi, this), 16);
}

void BrowserWindow::FlushStateToUi() {
  ui_update_pending_ = false;
  if (!ui_browser_ || !ui_ready_) {
    return;
  }
  CefRefPtr<CefListValue> list = CefListValue::Create();
  for (size_t i = 0; i < tabs_.size(); ++i) {
    const Tab& tab = tabs_[i];
    CefRefPtr<CefDictionaryValue> t = CefDictionaryValue::Create();
    t->SetInt("id", tab.id);
    t->SetString("title", tab.title);
    t->SetString("url", tab.url);
    t->SetString("favicon", tab.favicon);
    t->SetBool("loading", tab.loading);
    t->SetBool("sleeping", tab.life == TabLife::kDiscarded);
    list->SetDictionary(i, t);
  }

  CefRefPtr<CefDictionaryValue> state = CefDictionaryValue::Create();
  state->SetList("tabs", list);
  state->SetInt("active", active_id_);
  state->SetBool("maximized", window_ && window_->IsMaximized());
  state->SetBool("fullscreen", window_ && window_->IsFullscreen());
  state->SetBool("focused", window_ && window_->IsActive());
  if (const Tab* tab = ActiveTab()) {
    state->SetString("url", tab->url);
    state->SetBool("loading", tab->loading);
    state->SetBool("canGoBack", tab->can_go_back);
    state->SetBool("canGoForward", tab->can_go_forward);
  }

  CefRefPtr<CefValue> value = CefValue::Create();
  value->SetDictionary(state);
  const std::string json = CefWriteJSON(value, JSON_WRITER_DEFAULT).ToString();
  ui_browser_->GetMainFrame()->ExecuteJavaScript(
      "window.mb && mb.update(" + json + ");", "", 0);
}

void BrowserWindow::UpdateWindowTitle() {
  if (!window_) {
    return;
  }
  const Tab* tab = ActiveTab();
  if (tab && !tab->title.empty()) {
    window_->SetTitle(tab->title + " - Kiwi");
  } else {
    window_->SetTitle("Kiwi");
  }
}

// ---------------------------------------------------------------------------
// CefClient

bool BrowserWindow::OnProcessMessageReceived(
    CefRefPtr<CefBrowser> browser,
    CefRefPtr<CefFrame> frame,
    CefProcessId source_process,
    CefRefPtr<CefProcessMessage> message) {
  if (message->GetName() == "kiwi.sleep_check_result") {
    CefRefPtr<CefListValue> args = message->GetArgumentList();
    OnSleepCheckResult(browser, frame, args->GetInt(0),
                       args->GetString(1).ToString());
    return true;
  }
  return router_->OnProcessMessageReceived(browser, frame, source_process,
                                           message);
}

// ---------------------------------------------------------------------------
// CefDisplayHandler

void BrowserWindow::OnTitleChange(CefRefPtr<CefBrowser> browser,
                                  const CefString& title) {
  Tab* tab = FindTab(browser);
  if (!tab) {
    return;
  }
  tab->title = title;
  if (tab->id == active_id_) {
    UpdateWindowTitle();
  }
  PushStateToUi();
}

void BrowserWindow::OnAddressChange(CefRefPtr<CefBrowser> browser,
                                    CefRefPtr<CefFrame> frame,
                                    const CefString& url) {
  Tab* tab = FindTab(browser);
  if (!tab || !frame->IsMain()) {
    return;
  }
  const std::string new_url = url;
  if (tab->showing_error && new_url.rfind("data:", 0) == 0) {
    return;  // keep showing the URL that failed to load
  }
  tab->showing_error = false;
  if (Origin(new_url) != Origin(tab->url)) {
    tab->favicon.clear();
  }
  tab->url = new_url;
  PushStateToUi();
}

void BrowserWindow::OnFaviconURLChange(
    CefRefPtr<CefBrowser> browser,
    const std::vector<CefString>& icon_urls) {
  Tab* tab = FindTab(browser);
  if (!tab) {
    return;
  }
  tab->favicon = icon_urls.empty() ? std::string() : icon_urls[0].ToString();
  PushStateToUi();
}

// ---------------------------------------------------------------------------
// CefDragHandler

bool BrowserWindow::OnDragEnter(CefRefPtr<CefBrowser> browser,
                                CefRefPtr<CefDragData> drag_data,
                                DragOperationsMask mask) {
  // Nothing can be dropped onto the UI strip.
  return IsUiBrowser(browser);
}

void BrowserWindow::OnDraggableRegionsChanged(
    CefRefPtr<CefBrowser> browser,
    CefRefPtr<CefFrame> frame,
    const std::vector<CefDraggableRegion>& regions) {
  // Areas marked "app-region: drag" in the UI page move the window. The UI
  // view sits at the window origin, so its coordinates are window coordinates.
  if (IsUiBrowser(browser) && window_) {
    window_->SetDraggableRegions(regions);
  }
}

// ---------------------------------------------------------------------------
// CefKeyboardHandler

bool BrowserWindow::OnPreKeyEvent(CefRefPtr<CefBrowser> browser,
                                  const CefKeyEvent& event,
                                  CefEventHandle os_event,
                                  bool* is_keyboard_shortcut) {
  if (event.type != KEYEVENT_RAWKEYDOWN) {
    return false;
  }
  const bool ctrl = (event.modifiers & EVENTFLAG_CONTROL_DOWN) != 0;
  const bool shift = (event.modifiers & EVENTFLAG_SHIFT_DOWN) != 0;
  const bool alt = (event.modifiers & EVENTFLAG_ALT_DOWN) != 0;
  const int key = event.windows_key_code;
#if defined(OS_MAC)
  // macOS: Cmd for commands; Ctrl+Tab still switches tabs, as in Safari and
  // Chrome. Back/forward: Cmd+[ and Cmd+]; tabs also Cmd+Shift+[ and ].
  const bool cmd = (event.modifiers & EVENTFLAG_COMMAND_DOWN) != 0;
  if (cmd && !ctrl && !alt &&
      (key == kKeyOpenBracket || key == kKeyCloseBracket)) {
    const bool next = key == kKeyCloseBracket;
    if (shift) {
      CefPostTask(TID_UI, base::BindOnce(&BrowserWindow::ActivateRelative,
                                         this, next ? 1 : -1));
    } else if (next) {
      CefPostTask(TID_UI, base::BindOnce(&BrowserWindow::GoForward, this));
    } else {
      CefPostTask(TID_UI, base::BindOnce(&BrowserWindow::GoBack, this));
    }
    return true;
  }
  if (ctrl && !cmd && !alt && key == kKeyTab) {
    CefPostTask(TID_UI, base::BindOnce(&BrowserWindow::ActivateRelative,
                                       this, shift ? -1 : 1));
    return true;
  }
  const bool primary = cmd && !ctrl;
#else
  const bool primary = ctrl;
#endif

  // Run as tasks: some commands destroy the browser this event came from.
  if (primary && !alt) {
    switch (key) {
      case 'T':
        CefPostTask(TID_UI, base::BindOnce(&BrowserWindow::NewTab, this,
                                           std::string(kNewTabUrl), true,
                                           true));
        return true;
      case 'W':
        CefPostTask(TID_UI,
                    base::BindOnce(&BrowserWindow::CloseTab, this, active_id_));
        return true;
      case 'L':
        CefPostTask(TID_UI,
                    base::BindOnce(&BrowserWindow::FocusAddressBar, this));
        return true;
      case 'R':
        CefPostTask(TID_UI, base::BindOnce(&BrowserWindow::Reload, this));
        return true;
#if !defined(OS_MAC)
      case kKeyTab:
        CefPostTask(TID_UI, base::BindOnce(&BrowserWindow::ActivateRelative,
                                           this, shift ? -1 : 1));
        return true;
#endif
    }
  }
#if !defined(OS_MAC)
  if (!ctrl && !alt && !shift && key == kKeyF5) {
    CefPostTask(TID_UI, base::BindOnce(&BrowserWindow::Reload, this));
    return true;
  }
  if (alt && !ctrl && key == kKeyLeft) {
    CefPostTask(TID_UI, base::BindOnce(&BrowserWindow::GoBack, this));
    return true;
  }
  if (alt && !ctrl && key == kKeyRight) {
    CefPostTask(TID_UI, base::BindOnce(&BrowserWindow::GoForward, this));
    return true;
  }
#endif
  return false;
}

// ---------------------------------------------------------------------------
// CefLifeSpanHandler

bool BrowserWindow::OnBeforePopup(CefRefPtr<CefBrowser> browser,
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
                                  bool* no_javascript_access) {
  // Links that open a new window open in a new tab instead.
  if (!IsUiBrowser(browser) && !target_url.empty()) {
    const bool background =
        target_disposition == CEF_WOD_NEW_BACKGROUND_TAB;
    CefPostTask(TID_UI,
                base::BindOnce(&BrowserWindow::NewTab, this,
                               target_url.ToString(), !background, false));
  }
  return true;  // cancel the separate popup window
}

void BrowserWindow::OnAfterCreated(CefRefPtr<CefBrowser> browser) {
  ++live_browsers_;
  if (ui_view_ && ui_view_->IsSame(CefBrowserView::GetForBrowser(browser))) {
    ui_browser_ = browser;
  }
}

void BrowserWindow::OnBeforeClose(CefRefPtr<CefBrowser> browser) {
  router_->OnBeforeClose(browser);
  if (IsUiBrowser(browser)) {
    ui_browser_ = nullptr;
    ui_ready_ = false;
  }
  if (--live_browsers_ == 0 && window_destroyed_) {
    g_instance = nullptr;
    CefQuitMessageLoop();
  }
}

// ---------------------------------------------------------------------------
// CefLoadHandler

void BrowserWindow::OnLoadingStateChange(CefRefPtr<CefBrowser> browser,
                                         bool is_loading,
                                         bool can_go_back,
                                         bool can_go_forward) {
  Tab* tab = FindTab(browser);
  if (!tab) {
    return;
  }
  tab->loading = is_loading;
  tab->can_go_back = can_go_back;
  tab->can_go_forward = can_go_forward;
  if (!is_loading && tab->restore_scroll) {
    // A discarded tab came back: return to where the user was reading.
    // (Skip the new browser's initial about:blank "load".)
    CefRefPtr<CefFrame> main = browser->GetMainFrame();
    const std::string loaded = main ? main->GetURL().ToString() : "";
    if (!loaded.empty() && loaded.rfind("about:", 0) != 0) {
      tab->restore_scroll = false;
      main->ExecuteJavaScript(
          "requestAnimationFrame(function(){window.scrollTo(0," +
              std::to_string(static_cast<long long>(tab->scroll_y)) + ")})",
          "", 0);
    }
  }
  PushStateToUi();
}

void BrowserWindow::OnLoadError(CefRefPtr<CefBrowser> browser,
                                CefRefPtr<CefFrame> frame,
                                ErrorCode error_code,
                                const CefString& error_text,
                                const CefString& failed_url) {
  Tab* tab = FindTab(browser);
  if (!tab || !frame->IsMain() || error_code == ERR_ABORTED) {
    return;
  }
  tab->showing_error = true;
  tab->url = failed_url;
  frame->LoadURL(ErrorPageUri(failed_url, error_text));
  PushStateToUi();
}

// ---------------------------------------------------------------------------
// CefRequestHandler

bool BrowserWindow::OnBeforeBrowse(CefRefPtr<CefBrowser> browser,
                                   CefRefPtr<CefFrame> frame,
                                   CefRefPtr<CefRequest> request,
                                   bool user_gesture,
                                   bool is_redirect) {
  router_->OnBeforeBrowse(browser, frame);
  // The UI strip must never navigate away from the UI page.
  if (IsUiBrowser(browser) && frame->IsMain()) {
    const std::string url = request->GetURL();
    const std::string suffix = "/ui/index.html";
    const bool is_ui_page =
        url.rfind("file:", 0) == 0 && url.size() >= suffix.size() &&
        url.compare(url.size() - suffix.size(), suffix.size(), suffix) == 0;
    return !is_ui_page;
  }
  return false;
}

void BrowserWindow::OnRenderProcessTerminated(CefRefPtr<CefBrowser> browser,
                                              TerminationStatus status,
                                              int error_code,
                                              const CefString& error_string) {
  router_->OnRenderProcessTerminated(browser);
  if (IsUiBrowser(browser)) {
    ui_ready_ = false;
    browser->Reload();  // bring the UI back
  }
}
