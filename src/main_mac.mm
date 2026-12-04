// Kiwi - program entry point (macOS): the browser process in Kiwi.app.
//
// Sub-processes (renderer, GPU, ...) run in the "Kiwi Helper" apps inside
// Kiwi.app/Contents/Frameworks - see process_helper_mac.cc.

#import <Cocoa/Cocoa.h>

#include "app.h"
#include "browser_window.h"
#include "include/cef_application_mac.h"
#include "include/wrapper/cef_library_loader.h"
#include "settings.h"

// Receives application events (Dock clicks, quit requests).
@interface KiwiAppDelegate : NSObject <NSApplicationDelegate>
- (void)createApplication:(id)object;
- (void)tryToTerminateApplication:(NSApplication*)app;
@end

// CEF requires the NSApplication to implement CefAppProtocol.
@interface KiwiApplication : NSApplication <CefAppProtocol> {
 @private
  BOOL handlingSendEvent_;
}
@end

@implementation KiwiApplication
- (BOOL)isHandlingSendEvent {
  return handlingSendEvent_;
}

- (void)setHandlingSendEvent:(BOOL)handlingSendEvent {
  handlingSendEvent_ = handlingSendEvent;
}

- (void)sendEvent:(NSEvent*)event {
  CefScopedSendingEvent sendingEventScoper;
  [super sendEvent:event];
}

// Quit (Cmd+Q, Dock menu, logout) must leave the run loop in an orderly way:
// close Kiwi's window, which shuts CEF down and returns from main().
- (void)terminate:(id)sender {
  KiwiAppDelegate* delegate = static_cast<KiwiAppDelegate*>([NSApp delegate]);
  [delegate tryToTerminateApplication:self];
}

// Sent by Chromium's "leave page?" dialog when the user stays on the page.
- (void)cancelTerminate:(id)sender {
}
@end

namespace {

NSMenuItem* AddItem(NSMenu* menu,
                    NSString* title,
                    SEL action,
                    NSString* key,
                    NSEventModifierFlags modifiers) {
  NSMenuItem* item = [menu addItemWithTitle:title action:action keyEquivalent:key];
  item.keyEquivalentModifierMask = modifiers;
  return item;
}

// The macOS menu bar. Edit is required for Cmd+C/V/X/A/Z in the address bar
// and in web pages; tab commands (Cmd+T, Cmd+W, ...) are handled by Kiwi
// itself (BrowserWindow::OnPreKeyEvent) and by Kiwi's own menu button.
NSMenu* BuildMainMenu() {
  const NSEventModifierFlags cmd = NSEventModifierFlagCommand;
  NSMenu* bar = [[NSMenu alloc] initWithTitle:@""];

  NSMenuItem* app_item = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
  NSMenu* app_menu = [[NSMenu alloc] initWithTitle:@"Kiwi"];
  AddItem(app_menu, @"About Kiwi", @selector(orderFrontStandardAboutPanel:),
          @"", 0);
  [app_menu addItem:[NSMenuItem separatorItem]];
  AddItem(app_menu, @"Hide Kiwi", @selector(hide:), @"h", cmd);
  AddItem(app_menu, @"Hide Others", @selector(hideOtherApplications:), @"h",
          cmd | NSEventModifierFlagOption);
  AddItem(app_menu, @"Show All", @selector(unhideAllApplications:), @"", 0);
  [app_menu addItem:[NSMenuItem separatorItem]];
  AddItem(app_menu, @"Quit Kiwi", @selector(terminate:), @"q", cmd);
  app_item.submenu = app_menu;

  NSMenuItem* edit_item = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
  NSMenu* edit_menu = [[NSMenu alloc] initWithTitle:@"Edit"];
  AddItem(edit_menu, @"Undo", @selector(undo:), @"z", cmd);
  AddItem(edit_menu, @"Redo", @selector(redo:), @"z",
          cmd | NSEventModifierFlagShift);
  [edit_menu addItem:[NSMenuItem separatorItem]];
  AddItem(edit_menu, @"Cut", @selector(cut:), @"x", cmd);
  AddItem(edit_menu, @"Copy", @selector(copy:), @"c", cmd);
  AddItem(edit_menu, @"Paste", @selector(paste:), @"v", cmd);
  AddItem(edit_menu, @"Select All", @selector(selectAll:), @"a", cmd);
  edit_item.submenu = edit_menu;

  NSMenuItem* window_item = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
  NSMenu* window_menu = [[NSMenu alloc] initWithTitle:@"Window"];
  AddItem(window_menu, @"Minimize", @selector(performMiniaturize:), @"m", cmd);
  AddItem(window_menu, @"Zoom", @selector(performZoom:), @"", 0);
  [window_menu addItem:[NSMenuItem separatorItem]];
  // Ctrl+Cmd+F, as in other Mac apps. AppKit retitles it "Exit Full Screen"
  // while the window is in full screen.
  AddItem(window_menu, @"Enter Full Screen", @selector(toggleFullScreen:),
          @"f", cmd | NSEventModifierFlagControl);
  window_item.submenu = window_menu;
  [NSApp setWindowsMenu:window_menu];

  return bar;
}

}  // namespace

@implementation KiwiAppDelegate

// Runs on the UI thread once the message loop is up.
- (void)createApplication:(id)object {
  NSApp.mainMenu = BuildMainMenu();
  [NSApp setDelegate:self];
}

- (void)tryToTerminateApplication:(NSApplication*)app {
  CefRefPtr<BrowserWindow> window = BrowserWindow::GetInstance();
  if (window) {
    window->RequestQuit();
  }
}

- (NSApplicationTerminateReply)applicationShouldTerminate:
    (NSApplication*)sender {
  return NSTerminateNow;
}

// Dock icon clicked while Kiwi is running: bring the window back.
- (BOOL)applicationShouldHandleReopen:(NSApplication*)theApplication
                    hasVisibleWindows:(BOOL)flag {
  CefRefPtr<BrowserWindow> window = BrowserWindow::GetInstance();
  if (window) {
    window->ShowWindow();
  }
  return NO;
}

- (BOOL)applicationSupportsSecureRestorableState:(NSApplication*)app {
  return YES;
}
@end

int main(int argc, char* argv[]) {
  // The CEF framework is loaded at runtime (required by the macOS sandbox).
  CefScopedLibraryLoader library_loader;
  if (!library_loader.LoadInMain()) {
    return 1;
  }

  CefMainArgs main_args(argc, argv);

  @autoreleasepool {
    [KiwiApplication sharedApplication];
    if (![NSApp isKindOfClass:[KiwiApplication class]]) {
      return 1;
    }

    CefSettings settings;
#if !defined(CEF_USE_SANDBOX)
    settings.no_sandbox = true;
#endif
    // Profile in ~/Library/Application Support/Kiwi/User Data.
    ApplyKiwiCefSettings(settings);

    CefRefPtr<App> app(new App);
    if (!CefInitialize(main_args, settings, app.get(), nullptr)) {
      return CefGetExitCode();
    }

    KiwiAppDelegate* delegate = [[KiwiAppDelegate alloc] init];
    NSApp.delegate = delegate;
    [delegate performSelectorOnMainThread:@selector(createApplication:)
                               withObject:nil
                            waitUntilDone:NO];

    CefRunMessageLoop();
    CefShutdown();
    delegate = nil;
  }
  return 0;
}
