// sweetfox.cpp — Native C++20 / Win32 Liquid Glass DWM engine for Firefox (162+ Nova)
// Zero DLL injection, zero third-party tools, zero polling timers (~0.000% idle CPU).
// Companion to Sweetsight: applies clean SWCA Acrylic glass without Windows 11's milky
// DWMSBT gray veil and clears ColorPrevalence=1 caption/border painting so corners blend.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>
#include <unordered_map>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif
#ifndef DWMWA_CAPTION_COLOR
#define DWMWA_CAPTION_COLOR 35
#endif
#ifndef DWMWA_SYSTEMBACKDROP_TYPE
#define DWMWA_SYSTEMBACKDROP_TYPE 38
#endif
#ifndef DWMSBT_AUTO
#define DWMSBT_AUTO 0
#endif
#ifndef DWMSBT_NONE
#define DWMSBT_NONE 1
#endif
#ifndef DWMWCP_DEFAULT
#define DWMWCP_DEFAULT 0
#endif
#ifndef DWMWCP_DONOTROUND
#define DWMWCP_DONOTROUND 1
#endif
#ifndef DWMWCP_ROUND
#define DWMWCP_ROUND 2
#endif
#ifndef DWMWA_COLOR_NONE
#define DWMWA_COLOR_NONE 0xFFFFFFFEu
#endif
#ifndef DWMWA_COLOR_DEFAULT
#define DWMWA_COLOR_DEFAULT 0xFFFFFFFFu
#endif

namespace {

constexpr wchar_t kMutexName[]     = L"Local\\SweetfoxGlass_Mutex_v1";
constexpr wchar_t kHostClassName[] = L"SweetfoxGlassHostWnd_v1";
constexpr wchar_t kRegPath[]       = L"Software\\Sweetfox";

constexpr UINT kWmStop    = WM_APP + 1;
constexpr UINT kWmRefresh = WM_APP + 2;
constexpr UINT kWmRestore = WM_APP + 3;

constexpr UINT_PTR kTimerSettle1 = 0x53460001;
constexpr UINT_PTR kTimerSettle2 = 0x53460002;

struct AccentPolicy {
    int AccentState;
    int AccentFlags;
    int GradientColor;
    int AnimationId;
};

struct WinCompAttrData {
    DWORD Attrib;
    PVOID pvData;
    SIZE_T cbData;
};

using FnSetWindowCompositionAttribute = BOOL(WINAPI*)(HWND, WinCompAttrData*);
FnSetWindowCompositionAttribute g_pSetWindowCompositionAttribute = nullptr;

struct GlassConfig {
    // AABBGGRR: ~12% ultra-clean deep dark glass (zero Windows 11 milky luminosity fog)
    DWORD darkTint    = 0x1E101014u;
    DWORD lightTint   = 0x30FAF6F2u;
    // DWMWA_COLOR_NONE (0xFFFFFFFE) makes rounded corners melt seamlessly into the desktop
    DWORD borderColor = DWMWA_COLOR_NONE;
    // 0 = SWCA_Acrylic (4, smooth deep glass), 1 = SWCA_BlurBehind (3)
    DWORD mode        = 0;
};

struct WindowTrack {
    bool isFullscreen = false;
    bool applied      = false;
    bool appliedLight = false;
};

struct ApplyDiag {
    HWND hwnd = nullptr;
    RECT rect{};
    bool fullscreen = false;
    bool swcaOk = false;
    HRESULT hrBackdrop = S_OK;
    HRESULT hrExtend = S_OK;
    HRESULT hrBorder = S_OK;
    HRESULT hrCaption = S_OK;
};

GlassConfig g_cfg{};
HWND g_hostHwnd = nullptr;
HWINEVENTHOOK g_hookCreate = nullptr;
HWINEVENTHOOK g_hookFg = nullptr;
HWINEVENTHOOK g_hookMinEnd = nullptr;
HWINEVENTHOOK g_hookLoc = nullptr;
std::unordered_map<HWND, WindowTrack> g_tracked;

bool IsSystemLightTheme() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD val = 0;
    DWORD sz = sizeof(val);
    DWORD type = 0;
    bool isLight = false;
    if (RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, &type,
            reinterpret_cast<LPBYTE>(&val), &sz) == ERROR_SUCCESS && type == REG_DWORD) {
        isLight = (val != 0);
    }
    RegCloseKey(hKey);
    return isLight;
}

DWORD ReadRegDword(HKEY hKey, const wchar_t* name, DWORD fallback) {
    DWORD val = fallback;
    DWORD sz = sizeof(val);
    DWORD type = 0;
    if (RegQueryValueExW(hKey, name, nullptr, &type,
            reinterpret_cast<LPBYTE>(&val), &sz) == ERROR_SUCCESS && type == REG_DWORD) {
        return val;
    }
    return fallback;
}

void LoadConfig() {
    g_cfg = GlassConfig{};
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegPath, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        g_cfg.darkTint    = ReadRegDword(hKey, L"DarkTint", g_cfg.darkTint);
        g_cfg.lightTint   = ReadRegDword(hKey, L"LightTint", g_cfg.lightTint);
        g_cfg.borderColor = ReadRegDword(hKey, L"BorderColor", g_cfg.borderColor);
        g_cfg.mode        = ReadRegDword(hKey, L"BackdropMode", g_cfg.mode);
        RegCloseKey(hKey);
    }
}

void EnsureSwcaLoaded() {
    if (!g_pSetWindowCompositionAttribute) {
        HMODULE hUser32 = GetModuleHandleW(L"user32.dll");
        if (hUser32) {
            g_pSetWindowCompositionAttribute = reinterpret_cast<FnSetWindowCompositionAttribute>(
                GetProcAddress(hUser32, "SetWindowCompositionAttribute"));
        }
    }
}

bool IsFirefoxProcessWindow(HWND hwnd) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0) return false;

    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return false;

    wchar_t path[MAX_PATH * 2]{};
    DWORD len = static_cast<DWORD>(std::size(path));
    bool ok = (QueryFullProcessImageNameW(hProc, 0, path, &len) != FALSE);
    CloseHandle(hProc);
    if (!ok || len == 0) return false;

    constexpr wchar_t kSuffix[] = L"\\firefox.exe";
    constexpr size_t kSuffixLen = (sizeof(kSuffix) / sizeof(wchar_t)) - 1;
    if (len < kSuffixLen) return false;
    return _wcsicmp(path + (len - kSuffixLen), kSuffix) == 0;
}

bool IsFirefoxMainWindow(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return false;
    if (GetAncestor(hwnd, GA_ROOT) != hwnd) return false;
    if (GetWindow(hwnd, GW_OWNER) != nullptr) return false;

    wchar_t cls[64]{};
    int len = GetClassNameW(hwnd, cls, 64);
    if (len <= 0 || wcscmp(cls, L"MozillaWindowClass") != 0) {
        return false;
    }

    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    if ((style & WS_CHILD) != 0) return false;
    // Skip hidden helper / message-only Mozilla windows; allow visible or minimized top-level browser windows
    if ((style & WS_VISIBLE) == 0 && !IsIconic(hwnd)) return false;

    const bool alreadyTracked = g_tracked.contains(hwnd);

    LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((exStyle & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)) != 0) return false;
    // Skip Picture-in-Picture / always-on-top overlays unless already tracked
    if (!alreadyTracked && (exStyle & WS_EX_TOPMOST) != 0) return false;

    // Require standard top-level resizable/caption frame (or already tracked for borderless fullscreen)
    if (!alreadyTracked && (style & (WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_THICKFRAME)) == 0) {
        return false;
    }

    if (!IsFirefoxProcessWindow(hwnd)) return false;

    return true;
}

bool IsTrueFullscreen(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd) || IsIconic(hwnd) || IsZoomed(hwnd)) return false;

    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    if (!mon) return false;
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) return false;

    RECT wr{};
    if (!GetWindowRect(hwnd, &wr)) return false;

    bool coversMonitor =
        wr.left <= mi.rcMonitor.left + 1 &&
        wr.top <= mi.rcMonitor.top + 1 &&
        wr.right >= mi.rcMonitor.right - 1 &&
        wr.bottom >= mi.rcMonitor.bottom - 1;

    if (!coversMonitor) return false;

    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    bool borderless = ((style & WS_THICKFRAME) == 0) || ((style & WS_CAPTION) == 0);
    return borderless;
}

ApplyDiag ApplyGlassToWindow(HWND hwnd, bool isLight) {
    ApplyDiag d{};
    d.hwnd = hwnd;
    GetWindowRect(hwnd, &d.rect);
    d.fullscreen = IsTrueFullscreen(hwnd);

    EnsureSwcaLoaded();

    if (d.fullscreen) {
        // Temporarily suspend glass during borderless fullscreen video / F11
        DWM_BLURBEHIND bb{};
        bb.dwFlags = DWM_BB_ENABLE;
        bb.fEnable = FALSE;
        DwmEnableBlurBehindWindow(hwnd, &bb);

        if (g_pSetWindowCompositionAttribute) {
            AccentPolicy off{};
            off.AccentState = 0;
            WinCompAttrData data{19, &off, sizeof(off)};
            g_pSetWindowCompositionAttribute(hwnd, &data);
        }

        MARGINS noGlass{0, 0, 0, 0};
        DwmExtendFrameIntoClientArea(hwnd, &noGlass);

        int noRound = DWMWCP_DONOTROUND;
        DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &noRound, sizeof(noRound));
        return d;
    }

    // 1. Sync dark/light DWM frame state
    BOOL darkMode = isLight ? FALSE : TRUE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkMode, sizeof(darkMode));

    // 2. Clear Microsoft's milky DWMSBT_TRANSIENTWINDOW backdrop
    int noneBackdrop = DWMSBT_NONE;
    d.hrBackdrop = DwmSetWindowAttribute(hwnd, DWMWA_SYSTEMBACKDROP_TYPE, &noneBackdrop, sizeof(noneBackdrop));

    // 3. Extend glass across the full client area (eliminates top ColorPrevalence caption band)
    MARGINS fullGlass = {-1, -1, -1, -1};
    d.hrExtend = DwmExtendFrameIntoClientArea(hwnd, &fullGlass);

    // 4. Enable DWM blur behind client region
    HRGN hRgn = CreateRectRgn(0, 0, -1, -1);
    DWM_BLURBEHIND bb{};
    bb.dwFlags = DWM_BB_ENABLE | DWM_BB_TRANSITIONONMAXIMIZED;
    bb.fEnable = TRUE;
    if (hRgn) {
        bb.dwFlags |= DWM_BB_BLURREGION;
        bb.hRgnBlur = hRgn;
    }
    bb.fTransitionOnMaximized = TRUE;
    DwmEnableBlurBehindWindow(hwnd, &bb);
    if (hRgn) DeleteObject(hRgn);

    // 5. Apply Sweetfox SWCA Acrylic (AccentFlags=0 -> ZERO milky Win11 luminosity veil!)
    if (g_pSetWindowCompositionAttribute) {
        AccentPolicy policy{};
        policy.AccentState = (g_cfg.mode == 1) ? 3 /*ACCENT_ENABLE_BLURBEHIND*/ : 4 /*ACCENT_ENABLE_ACRYLICBLURBEHIND*/;
        policy.AccentFlags = 0;
        policy.GradientColor = static_cast<int>(isLight ? g_cfg.lightTint : g_cfg.darkTint);
        policy.AnimationId = 0;

        WinCompAttrData data{19 /*WCA_ACCENT_POLICY*/, &policy, sizeof(policy)};
        d.swcaOk = (g_pSetWindowCompositionAttribute(hwnd, &data) != FALSE);
    }

    // 6. Rounded corners + blended border & caption (eliminates ColorPrevalence=1 border/titlebar)
    int cornerPref = DWMWCP_ROUND;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &cornerPref, sizeof(cornerPref));

    COLORREF border = g_cfg.borderColor;
    d.hrBorder = DwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR, &border, sizeof(border));

    COLORREF caption = DWMWA_COLOR_NONE;
    d.hrCaption = DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &caption, sizeof(caption));

    return d;
}

void RestoreWindow(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return;
    EnsureSwcaLoaded();

    DWM_BLURBEHIND bb{};
    bb.dwFlags = DWM_BB_ENABLE;
    bb.fEnable = FALSE;
    DwmEnableBlurBehindWindow(hwnd, &bb);

    if (g_pSetWindowCompositionAttribute) {
        AccentPolicy off{};
        off.AccentState = 0;
        WinCompAttrData data{19, &off, sizeof(off)};
        g_pSetWindowCompositionAttribute(hwnd, &data);
    }

    MARGINS noGlass{0, 0, 0, 0};
    DwmExtendFrameIntoClientArea(hwnd, &noGlass);

    int defCorner = DWMWCP_DEFAULT;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &defCorner, sizeof(defCorner));

    int autoBackdrop = DWMSBT_AUTO;
    DwmSetWindowAttribute(hwnd, DWMWA_SYSTEMBACKDROP_TYPE, &autoBackdrop, sizeof(autoBackdrop));

    COLORREF defColor = DWMWA_COLOR_DEFAULT;
    DwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR, &defColor, sizeof(defColor));
    DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &defColor, sizeof(defColor));
}

void CleanupStaleTracked() {
    for (auto it = g_tracked.begin(); it != g_tracked.end(); ) {
        if (!IsWindow(it->first)) {
            it = g_tracked.erase(it);
        } else {
            ++it;
        }
    }
}

void ApplyAllFirefoxWindows(bool force, std::vector<ApplyDiag>* outDiags = nullptr) {
    CleanupStaleTracked();
    bool isLight = IsSystemLightTheme();

    struct EnumCtx {
        bool isLight;
        bool force;
        std::vector<ApplyDiag>* diags;
    } ctx{isLight, force, outDiags};

    EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL {
        auto* c = reinterpret_cast<EnumCtx*>(lParam);
        if (!IsFirefoxMainWindow(hwnd)) return TRUE;

        bool fs = IsTrueFullscreen(hwnd);
        auto& tr = g_tracked[hwnd];
        if (c->force || !tr.applied || tr.isFullscreen != fs || tr.appliedLight != c->isLight) {
            ApplyDiag diag = ApplyGlassToWindow(hwnd, c->isLight);
            tr.applied = true;
            tr.isFullscreen = fs;
            tr.appliedLight = c->isLight;
            if (c->diags) c->diags->push_back(diag);
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
}

void RestoreAllFirefoxWindows() {
    EnumWindows([](HWND hwnd, LPARAM) -> BOOL {
        if (IsFirefoxMainWindow(hwnd)) {
            RestoreWindow(hwnd);
        }
        return TRUE;
    }, 0);
    g_tracked.clear();
}

void ScheduleSettle() {
    if (!g_hostHwnd) return;
    SetTimer(g_hostHwnd, kTimerSettle1, 140, nullptr);
    SetTimer(g_hostHwnd, kTimerSettle2, 480, nullptr);
}

void CALLBACK OnWinEvent(
    HWINEVENTHOOK,
    DWORD event,
    HWND hwnd,
    LONG idObject,
    LONG idChild,
    DWORD,
    DWORD)
{
    if (idObject != OBJID_WINDOW || idChild != CHILDID_SELF || !hwnd) return;

    if (event == EVENT_OBJECT_DESTROY) {
        g_tracked.erase(hwnd);
        return;
    }

    if (event == EVENT_OBJECT_LOCATIONCHANGE) {
        auto it = g_tracked.find(hwnd);
        if (it == g_tracked.end()) return;
        if (!IsFirefoxMainWindow(hwnd)) {
            g_tracked.erase(it);
            return;
        }
        bool fs = IsTrueFullscreen(hwnd);
        if (fs != it->second.isFullscreen) {
            bool isLight = IsSystemLightTheme();
            ApplyGlassToWindow(hwnd, isLight);
            it->second.isFullscreen = fs;
            it->second.appliedLight = isLight;
        }
        return;
    }

    if (!IsFirefoxMainWindow(hwnd)) return;

    bool isLight = IsSystemLightTheme();
    bool fs = IsTrueFullscreen(hwnd);
    auto& tr = g_tracked[hwnd];

    if (event == EVENT_OBJECT_CREATE || event == EVENT_OBJECT_SHOW || event == EVENT_SYSTEM_MINIMIZEEND) {
        ApplyGlassToWindow(hwnd, isLight);
        tr.applied = true;
        tr.isFullscreen = fs;
        tr.appliedLight = isLight;
        ScheduleSettle();
    } else if (event == EVENT_SYSTEM_FOREGROUND) {
        if (!tr.applied || tr.isFullscreen != fs || tr.appliedLight != isLight) {
            ApplyGlassToWindow(hwnd, isLight);
            tr.applied = true;
            tr.isFullscreen = fs;
            tr.appliedLight = isLight;
        }
    }
}

LRESULT CALLBACK HostWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_TIMER:
            if (wParam == kTimerSettle1 || wParam == kTimerSettle2) {
                KillTimer(hwnd, wParam);
                ApplyAllFirefoxWindows(true);
                return 0;
            }
            break;
        case WM_SETTINGCHANGE:
        case WM_DISPLAYCHANGE:
            LoadConfig();
            ApplyAllFirefoxWindows(true);
            return 0;
        case kWmRefresh:
            LoadConfig();
            ApplyAllFirefoxWindows(true);
            return 0;
        case kWmRestore:
            RestoreAllFirefoxWindows();
            return 0;
        case kWmStop:
            RestoreAllFirefoxWindows();
            PostQuitMessage(0);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void AttachConsoleIfNeeded() {
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* f = nullptr;
        freopen_s(&f, "CONOUT$", "w", stdout);
        freopen_s(&f, "CONOUT$", "w", stderr);
    }
}

bool HasArg(int argc, wchar_t** argv, const wchar_t* flag) {
    for (int i = 1; i < argc; ++i) {
        if (_wcsicmp(argv[i], flag) == 0) return true;
    }
    return false;
}

bool GetArgHex(int argc, wchar_t** argv, const wchar_t* flag, DWORD& outVal) {
    for (int i = 1; i + 1 < argc; ++i) {
        if (_wcsicmp(argv[i], flag) == 0) {
            wchar_t* end = nullptr;
            unsigned long v = wcstoul(argv[i + 1], &end, 16);
            if (end != argv[i + 1] && *end == L'\0') {
                outVal = static_cast<DWORD>(v);
                return true;
            }
        }
    }
    return false;
}

int RunDaemon(HINSTANCE hInst) {
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND existing = FindWindowW(kHostClassName, nullptr)) {
            PostMessageW(existing, kWmRefresh, 0, 0);
        }
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = HostWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kHostClassName;
    RegisterClassExW(&wc);

    // Hidden top-level zero-size WS_POPUP window so WM_SETTINGCHANGE & WM_DISPLAYCHANGE are delivered
    g_hostHwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kHostClassName, L"SweetfoxGlass",
        WS_POPUP,
        0, 0, 0, 0, nullptr, nullptr, hInst, nullptr);

    LoadConfig();
    ApplyAllFirefoxWindows(true);

    g_hookCreate = SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_SHOW,
        nullptr, OnWinEvent, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    g_hookFg = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
        nullptr, OnWinEvent, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    g_hookMinEnd = SetWinEventHook(EVENT_SYSTEM_MINIMIZEEND, EVENT_SYSTEM_MINIMIZEEND,
        nullptr, OnWinEvent, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    g_hookLoc = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE,
        nullptr, OnWinEvent, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_hookCreate) UnhookWinEvent(g_hookCreate);
    if (g_hookFg)     UnhookWinEvent(g_hookFg);
    if (g_hookMinEnd) UnhookWinEvent(g_hookMinEnd);
    if (g_hookLoc)    UnhookWinEvent(g_hookLoc);
    if (g_hostHwnd)   DestroyWindow(g_hostHwnd);
    if (hMutex)       CloseHandle(hMutex);
    return 0;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;

    LoadConfig();
    DWORD customTint = 0;
    if (GetArgHex(argc, argv, L"--tint", customTint)) {
        g_cfg.darkTint = customTint;
    }
    DWORD customBorder = 0;
    if (GetArgHex(argc, argv, L"--border", customBorder)) {
        g_cfg.borderColor = customBorder;
    }

    int exitCode = 0;

    if (HasArg(argc, argv, L"--stop")) {
        AttachConsoleIfNeeded();
        if (HWND existing = FindWindowW(kHostClassName, nullptr)) {
            DWORD_PTR res = 0;
            if (SendMessageTimeoutW(existing, kWmStop, 0, 0, SMTO_ABORTIFHUNG, 2000, &res) != 0) {
                wprintf(L"[OK] Sweetfox stopped and restored.\n");
            } else {
                wprintf(L"[WARN] Timed out stopping Sweetfox daemon (err=%lu).\n", GetLastError());
                exitCode = 1;
            }
        } else {
            RestoreAllFirefoxWindows();
            wprintf(L"[INFO] Sweetfox was not running; restored any Firefox windows.\n");
        }
    } else if (HasArg(argc, argv, L"--restore")) {
        AttachConsoleIfNeeded();
        if (HWND existing = FindWindowW(kHostClassName, nullptr)) {
            DWORD_PTR res = 0;
            if (SendMessageTimeoutW(existing, kWmRestore, 0, 0, SMTO_ABORTIFHUNG, 2000, &res) != 0) {
                wprintf(L"[OK] Firefox DWM defaults restored.\n");
            } else {
                wprintf(L"[WARN] Timed out sending restore to Sweetfox daemon (err=%lu).\n", GetLastError());
                exitCode = 1;
            }
        } else {
            RestoreAllFirefoxWindows();
            wprintf(L"[OK] Firefox DWM defaults restored.\n");
        }
    } else if (HasArg(argc, argv, L"--refresh")) {
        AttachConsoleIfNeeded();
        if (HWND existing = FindWindowW(kHostClassName, nullptr)) {
            PostMessageW(existing, kWmRefresh, 0, 0);
            wprintf(L"[OK] Refresh sent to running Sweetfox daemon.\n");
        } else {
            ApplyAllFirefoxWindows(true);
            wprintf(L"[OK] Applied once (daemon not running).\n");
        }
    } else if (HasArg(argc, argv, L"--status")) {
        AttachConsoleIfNeeded();
        HWND existing = FindWindowW(kHostClassName, nullptr);
        bool light = IsSystemLightTheme();
        wprintf(L"Sweetfox Daemon=%s LightTheme=%d DarkTint=0x%08lX Border=0x%08lX Mode=%lu\n",
            existing ? L"Running" : L"Stopped", light ? 1 : 0,
            g_cfg.darkTint, g_cfg.borderColor, g_cfg.mode);

        int count = 0;
        EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL {
            if (!IsFirefoxMainWindow(hwnd)) return TRUE;
            int* cnt = reinterpret_cast<int*>(lParam);
            (*cnt)++;
            RECT r{};
            GetWindowRect(hwnd, &r);
            wprintf(L"  Firefox HWND=0x%p Rect=(%ld,%ld,%ld,%ld) Fullscreen=%d\n",
                hwnd, r.left, r.top, r.right, r.bottom, IsTrueFullscreen(hwnd) ? 1 : 0);
            return TRUE;
        }, reinterpret_cast<LPARAM>(&count));
        if (count == 0) {
            wprintf(L"  (No visible Firefox windows found)\n");
        }
        exitCode = existing ? 0 : 1;
    } else if (HasArg(argc, argv, L"--apply-once")) {
        AttachConsoleIfNeeded();
        std::vector<ApplyDiag> diags;
        ApplyAllFirefoxWindows(true, &diags);
        wprintf(L"Applied Sweetfox SWCA Acrylic to %zu Firefox window(s) (DarkTint=0x%08lX Border=0x%08lX):\n",
            diags.size(), g_cfg.darkTint, g_cfg.borderColor);
        for (const auto& d : diags) {
            wprintf(L"  HWND=0x%p Rect=(%ld,%ld,%ld,%ld) FS=%d SWCA=%s BackdropHR=0x%08lX ExtendHR=0x%08lX BorderHR=0x%08lX CaptionHR=0x%08lX\n",
                d.hwnd, d.rect.left, d.rect.top, d.rect.right, d.rect.bottom,
                d.fullscreen ? 1 : 0, d.swcaOk ? L"OK" : L"FAIL",
                static_cast<unsigned long>(d.hrBackdrop),
                static_cast<unsigned long>(d.hrExtend),
                static_cast<unsigned long>(d.hrBorder),
                static_cast<unsigned long>(d.hrCaption));
        }
    } else {
        exitCode = RunDaemon(hInst);
    }

    LocalFree(argv);
    return exitCode;
}
