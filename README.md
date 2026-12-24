# Sweetfox

**Seamless, zero-haze Liquid Glass for Mozilla Firefox on Windows 11 — without changing a single pixel of your browser layout.**

> **Spin-off of [Sweetsight](https://github.com/cankaracas/Sweetsight):** Sweetfox is a companion project and spin-off of **Sweetsight** (native Windows 11 Liquid Glass for Taskbar & File Explorer). It brings the same crystal-clear, low-overhead translucent desktop aesthetic directly into **Firefox 162+ (Nova UI)** so your taskbar, Explorer windows, and browser share one unified glass language.

---

## Overview

Most transparent browser themes either require switching to a separate browser fork or force opinionated layout overhauls (vertical sidebars, hidden toolbars, or third-party injectors).

**Sweetfox** takes a different approach: it delivers a custom, blended **Liquid Glass Firefox experience** directly on top of official Mozilla Firefox—preserving **100% of your existing layout, extensions, and official Mozilla security updates**. It pairs a tiny, zero-injection **C++20 / Win32 DWM engine** (`sweetfox.exe`, ~177 KB) with modular **`userChrome.css` / `userContent.css`** stylesheets to create one continuous frosted-glass canvas from the top window edge down through the tabs, address bar, bookmarks bar, internal `about:*` pages, **Google Search**, and **WhatsApp Web**.

---

## Key Features

### Native C++20 Liquid Glass Engine (`sweetfox.exe`)
- **Zero Haze, Blended Corners:** Applies `SetWindowCompositionAttribute(ACCENT_ENABLE_ACRYLICBLURBEHIND, AccentFlags=0)` (`0x1E101014` dark / `0x30FAF6F2` light) alongside `DwmExtendFrameIntoClientArea(-1)`, `DWMWA_BORDER_COLOR = DWMWA_COLOR_NONE`, and `DWMWA_CAPTION_COLOR = DWMWA_COLOR_NONE`—eliminating Windows 11's milky `DWMSBT` gray veil and `ColorPrevalence=1` accent titlebar strip.
- **Ultra-Lightweight & Safe:** Zero DLL injection, zero third-party tools (no Windhawk or MicaForEveryone), zero UAC/Admin privileges, and **~0.000% idle CPU** via event-driven `SetWinEventHook`.
- **Precision Window Targeting:** Verifies `firefox.exe` main windows (`MozillaWindowClass`), skips Picture-in-Picture overlays and other Gecko apps, handles `PerMonitorV2` mixed-DPI setups, responds live to Windows Dark/Light theme and display changes, and automatically suspends glass during borderless fullscreen (`F11` / fullscreen video).
- **Full Sweetsight Coexistence:** Runs cleanly side-by-side with **[Sweetsight](https://github.com/cankaracas/Sweetsight)** with zero hooks or shell conflicts.

### 100% Native Firefox Layout Preservation
- Horizontal tab strip, centered Nova URL bar, always-visible bookmarks bar, native Windows caption buttons (`-` / `□` / `×`), and Nova `about:newtab` keep their exact native geometry and spacing.
- Frosted high-contrast overlays for URL autocomplete, hamburger/extension panels, findbar, status bar, tooltips, and context menus (`widget.windows.mica.popups = 1`).
- Full Dark & Light Mode parity, Private Browsing subtle violet tint, and Windows High Contrast / `prefers-contrast` accessibility guards.

### Focused Web Glass Integration
Sweetfox intentionally styles **only** Firefox chrome, internal pages, Google Search, and WhatsApp Web—every other website remains 100% untouched:
- **Firefox Internal Pages:** `about:newtab`, `about:home`, `about:blank`, `about:privatebrowsing`, `about:preferences`, `about:addons`, `about:config`, `about:support`, and `about:downloads`.
- **Google Search, Images & AI Mode:** Regional Google TLDs via a strict Search allowlist (leaving `/maps`, `/recaptcha`, `/travel`, `/flights`, `/finance`, and non-search Google apps untouched), with clean frosted search pills, readable AI Overview cards, and seamless blended headers.
- **WhatsApp Web (`web.whatsapp.com`):** Translucent Liquid Glass panes and left/right drawers (including Archived Chats, Settings, and Contact Info with zero layer bleed-through), high-contrast obsidian/emerald message bubbles, and ghosted doodle wallpaper.

---

## Requirements
- **Windows 11** (Transparency effects enabled in Windows Settings)
- **Mozilla Firefox 162+** (Nova UI)
- *(Optional, for building from source)* Visual Studio 2022+ / Build Tools with the C++ Desktop workload and Windows 11 SDK

---

## Quick Install

### Option A: 1-Click Installer
1. Close Firefox completely.
2. Double-click **`Install_Sweetfox.cmd`** (builds `sweetfox.exe` if needed, safely backs up your original `chrome/` and `user.js`, deploys styles, and registers a zero-UAC per-user logon task).
3. Launch Firefox.

To uninstall later and restore your original Firefox profile files, double-click **`Uninstall_Sweetfox.cmd`**.

### Option B: Build & Install From Source

```powershell
# 1. Build CFG-hardened sweetfox.exe (C++20 /O2 /W4 /WX /guard:cf /MT)
powershell -ExecutionPolicy Bypass -File .\build.ps1

# 2. Close Firefox, install styles + user.js, and start helper
powershell -ExecutionPolicy Bypass -File .\install.ps1
```

> **Tip:** In Firefox `about:addons` → **Themes**, select **System theme — auto** for the cleanest native contrast and automatic Dark/Light theme switching.

---

## Live Customization (No Rebuild Needed)

Adjust `HKCU\Software\Sweetfox` DWORD values and run `.\reload.ps1` (or `.\reload.ps1 -Deploy` after editing CSS/rebuilding to update your Firefox profile and restart the helper without force-closing Firefox):

| Registry Value | Default (`AABBGGRR`) | Description |
| :--- | :--- | :--- |
| `DarkTint` | `0x1E101014` (~12% dark) | Clearer: `0x120E0E12`, darker: `0x30101014` |
| `LightTint` | `0x30FAF6F2` | Light-mode glass tint |
| `BorderColor` | `0xFFFFFFFE` (`DWMWA_COLOR_NONE`) | Subtle hairline edge: `0x004C4646` |
| `BackdropMode` | `0` (`SWCA_Acrylic`) | `1` = `SWCA_BlurBehind` |

For custom CSS tweaks that automatically survive Sweetfox updates, edit `chrome/sweetfox/overrides.css` inside your Firefox profile.

---

## CLI Flags (`sweetfox.exe`)

| Flag | Description |
| :--- | :--- |
| *(none)* | Run event-driven background helper |
| `--status` | Print daemon state and detected `firefox.exe` main windows |
| `--refresh` | Re-apply DWM glass styling immediately |
| `--apply-once` | Apply styling once with diagnostic HRESULT output |
| `--restore` | Temporarily restore default DWM attributes |
| `--stop` | Restore defaults and exit helper |
| `--tint <HEX>` | Override dark tint for a run (`AABBGGRR`) |
| `--border <HEX>` | Override DWM border color for a run |

---

## Security & Privacy

Sweetfox is strictly local-only—zero network calls, zero telemetry, zero DLL injection, and compiled with Control Flow Guard (`/guard:cf` / `/GUARD:CF`). See **[SECURITY.md](SECURITY.md)** for full architecture guarantees.

---

## Related Project

- **[Sweetsight](https://github.com/cankaracas/Sweetsight)** — The parent project bringing native Windows 11 Liquid Glass to the Taskbar and File Explorer inside `explorer.exe`.

---

## License

MIT License — see **[LICENSE](LICENSE)**.
