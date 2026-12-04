// Kiwi - macOS implementation of platform.h.

#include "platform.h"

#import <Cocoa/Cocoa.h>
#include <dispatch/dispatch.h>

#include <algorithm>
#include <atomic>
#include <cmath>

namespace {

std::atomic<bool> g_memory_low{false};
dispatch_source_t g_memory_pressure_source = nil;

}  // namespace

// Full screen: when the pointer reaches the top of the screen, macOS slides
// the menu bar and the window's title strip (with the red/yellow/green
// buttons) down over the top of the window, which would cover Kiwi's
// toolbar. Like Safari and Chrome, push the window's content down by the
// covered height instead, so the toolbar moves down with the menu bar and
// stays usable.
//
// AppKit has no notification for this reveal (contentLayoutRect does not
// change), so while the window is in full screen a light timer follows the
// window that holds the title strip and its buttons, and the content is
// inset by how far that strip reaches into the window.
@interface KiwiFullScreenRevealObserver : NSObject
- (instancetype)initWithWindow:(NSWindow*)window
                     cefWindow:(CefRefPtr<CefWindow>)cefWindow;
@end

@implementation KiwiFullScreenRevealObserver {
  __weak NSWindow* window_;
  CefRefPtr<CefWindow> cef_window_;
  NSTimer* timer_;
  int top_inset_;
  KiwiFullScreenRevealObserver* keep_alive_;  // until the window closes
}

- (instancetype)initWithWindow:(NSWindow*)window
                     cefWindow:(CefRefPtr<CefWindow>)cefWindow {
  if ((self = [super init])) {
    window_ = window;
    cef_window_ = cefWindow;
    top_inset_ = 0;
    keep_alive_ = self;
    NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
    [center addObserver:self
               selector:@selector(didEnterFullScreen:)
                   name:NSWindowDidEnterFullScreenNotification
                 object:window];
    [center addObserver:self
               selector:@selector(willExitFullScreen:)
                   name:NSWindowWillExitFullScreenNotification
                 object:window];
    [center addObserver:self
               selector:@selector(windowWillClose:)
                   name:NSWindowWillCloseNotification
                 object:window];
  }
  return self;
}

- (void)didEnterFullScreen:(NSNotification*)notification {
  if (!timer_) {
    // 60 Hz, so the toolbar follows the slide animation smoothly.
    __weak KiwiFullScreenRevealObserver* weak_self = self;
    timer_ = [NSTimer timerWithTimeInterval:1.0 / 60.0
                                    repeats:YES
                                      block:^(NSTimer* timer) {
                                        [weak_self update];
                                      }];
    timer_.tolerance = 0.004;
    [[NSRunLoop mainRunLoop] addTimer:timer_ forMode:NSRunLoopCommonModes];
  }
  [self update];
}

- (void)willExitFullScreen:(NSNotification*)notification {
  [timer_ invalidate];
  timer_ = nil;
  [self setTopInset:0];
}

- (void)update {
  NSWindow* window = window_;
  if (!window || !(window.styleMask & NSWindowStyleMaskFullScreen)) {
    [self setTopInset:0];
    return;
  }
  // In full screen the buttons live in a separate window that slides down
  // from above the screen together with the menu bar.
  NSWindow* strip = [window standardWindowButton:NSWindowCloseButton].window;
  int inset = 0;
  if (strip && strip != window && strip.isVisible) {
    const CGFloat covered = NSMaxY(window.frame) - NSMinY(strip.frame);
    const CGFloat limit = NSHeight(window.frame) / 3;
    inset = static_cast<int>(lround(std::clamp<CGFloat>(covered, 0, limit)));
  }
  [self setTopInset:inset];
}

- (void)setTopInset:(int)inset {
  if (inset == top_inset_ || !cef_window_ || !cef_window_->IsValid()) {
    return;
  }
  top_inset_ = inset;
  cef_window_->SetInsets(CefInsets(inset, 0, 0, 0));
  cef_window_->Layout();
}

- (void)windowWillClose:(NSNotification*)notification {
  [timer_ invalidate];
  timer_ = nil;
  [[NSNotificationCenter defaultCenter] removeObserver:self];
  cef_window_ = nullptr;
  keep_alive_ = nil;
}

@end

std::filesystem::path PlatformProfileRoot() {
  NSArray<NSString*>* dirs = NSSearchPathForDirectoriesInDomains(
      NSApplicationSupportDirectory, NSUserDomainMask, YES);
  if (dirs.count == 0) {
    return {};
  }
  return std::filesystem::path([dirs[0] fileSystemRepresentation]) / "Kiwi" /
         "User Data";
}

std::filesystem::path PlatformUiDirectory() {
  NSString* resources = [[NSBundle mainBundle] resourcePath];
  return std::filesystem::path([resources fileSystemRepresentation]) / "ui";
}

void PlatformStartMemoryMonitor() {
  // macOS memory pressure: "warn" or "critical" means the system is short of
  // memory, "normal" that it recovered.
  if (g_memory_pressure_source) {
    return;
  }
  g_memory_pressure_source = dispatch_source_create(
      DISPATCH_SOURCE_TYPE_MEMORYPRESSURE, 0,
      DISPATCH_MEMORYPRESSURE_NORMAL | DISPATCH_MEMORYPRESSURE_WARN |
          DISPATCH_MEMORYPRESSURE_CRITICAL,
      dispatch_get_global_queue(QOS_CLASS_UTILITY, 0));
  if (!g_memory_pressure_source) {
    return;
  }
  dispatch_source_set_event_handler(g_memory_pressure_source, ^{
    const uintptr_t level = dispatch_source_get_data(g_memory_pressure_source);
    g_memory_low = (level & (DISPATCH_MEMORYPRESSURE_WARN |
                             DISPATCH_MEMORYPRESSURE_CRITICAL)) != 0;
  });
  dispatch_resume(g_memory_pressure_source);
}

bool PlatformIsMemoryLow() {
  return g_memory_low;
}

void PlatformSetWindowIcons(CefRefPtr<CefWindow> window) {
  // The Dock and app switcher use the bundle icon (Resources/kiwi.icns).
}

void PlatformStyleWindow(CefRefPtr<CefWindow> window) {
  // Dark appearance for the window buttons, menus and scrollbars, matching
  // Kiwi's dark glass theme.
  NSView* view = CAST_CEF_WINDOW_HANDLE_TO_NSVIEW(window->GetWindowHandle());
  NSWindow* ns_window = view.window;
  if (ns_window) {
    ns_window.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    (void)[[KiwiFullScreenRevealObserver alloc] initWithWindow:ns_window
                                               cefWindow:window];
  }
}
