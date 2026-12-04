// Kiwi - Windows implementation of platform.h.

#include "platform.h"

#include <windows.h>

#include <dwmapi.h>

#include "include/cef_image.h"
#include "resource.h"

namespace {

HANDLE g_low_memory_notification = nullptr;

// Kiwi.dll's module handle (where the logo PNGs are embedded).
HMODULE ThisModule() {
  HMODULE module = nullptr;
  ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&ThisModule), &module);
  return module;
}

void AddPngResource(CefRefPtr<CefImage> image, float scale, int id) {
  HMODULE module = ThisModule();
  HRSRC res = ::FindResourceW(module, MAKEINTRESOURCEW(id), RT_RCDATA);
  HGLOBAL data = res ? ::LoadResource(module, res) : nullptr;
  const void* bytes = data ? ::LockResource(data) : nullptr;
  if (bytes) {
    image->AddPNG(scale, bytes, ::SizeofResource(module, res));
  }
}

}  // namespace

std::filesystem::path PlatformProfileRoot() {
  wchar_t buf[MAX_PATH];
  DWORD len = ::GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
  if (len == 0 || len >= MAX_PATH) {
    return {};
  }
  return std::filesystem::path(buf) / L"Kiwi" / L"User Data";
}

std::filesystem::path PlatformUiDirectory() {
  wchar_t path[MAX_PATH] = {};
  ::GetModuleFileNameW(nullptr, path, MAX_PATH);
  return std::filesystem::path(path).parent_path() / L"ui";
}

void PlatformStartMemoryMonitor() {
  // Signalled by Windows when available physical memory runs low.
  if (!g_low_memory_notification) {
    g_low_memory_notification =
        ::CreateMemoryResourceNotification(LowMemoryResourceNotification);
  }
}

bool PlatformIsMemoryLow() {
  BOOL low = FALSE;
  return g_low_memory_notification &&
         ::QueryMemoryResourceNotification(g_low_memory_notification, &low) &&
         low;
}

// Kiwi logo as the title-bar (small) and taskbar/Alt+Tab (large) icon.
void PlatformSetWindowIcons(CefRefPtr<CefWindow> window) {
  CefRefPtr<CefImage> small_icon = CefImage::CreateImage();
  AddPngResource(small_icon, 1.0f, IDR_KIWI_PNG_16);
  AddPngResource(small_icon, 2.0f, IDR_KIWI_PNG_32);
  window->SetWindowIcon(small_icon);

  CefRefPtr<CefImage> large_icon = CefImage::CreateImage();
  AddPngResource(large_icon, 1.0f, IDR_KIWI_PNG_32);
  AddPngResource(large_icon, 1.5f, IDR_KIWI_PNG_48);
  AddPngResource(large_icon, 2.0f, IDR_KIWI_PNG_64);
  window->SetWindowAppIcon(large_icon);
}

// Windows 11 polish: rounded corners, dark border.
void PlatformStyleWindow(CefRefPtr<CefWindow> window) {
  HWND hwnd = window->GetWindowHandle();
  if (!hwnd) {
    return;
  }
  BOOL dark = TRUE;
  ::DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark,
                          sizeof(dark));
  DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUND;
  ::DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corners,
                          sizeof(corners));
  COLORREF border = RGB(0x2e, 0x2e, 0x30);
  ::DwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR, &border, sizeof(border));
}
