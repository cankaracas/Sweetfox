# Security & Privacy Policy

Sweetfox is designed to be minimal, transparent, and strictly local-only.

## Architecture Guarantees
- **Zero DLL injection & zero inline hooks:** `sweetfox.exe` runs as an isolated user-mode helper that applies Win32 DWM attributes (`DwmSetWindowAttribute`, `DwmExtendFrameIntoClientArea`, `SetWindowCompositionAttribute`) strictly to top-level `MozillaWindowClass` windows.
- **Zero third-party runtime binaries:** Built entirely from `src/sweetfox.cpp` using MSVC C++20 with Control Flow Guard (`/guard:cf` and `/GUARD:CF`), `/W4 /WX`, and static CRT (`/MT`).
- **Zero administrator / UAC privileges required:** Installs strictly under `%LOCALAPPDATA%\Sweetfox` and registers a per-user logon Scheduled Task (`Sweetfox`).
- **Zero network access & zero telemetry:** Sweetfox makes no HTTP/socket calls and sends no analytics, crash reports, or update pings.
- **Zero personal data stored:** Configuration lives solely under `HKCU\Software\Sweetfox` as optional numeric DWORDs (`DarkTint`, `LightTint`, `BorderColor`, `BackdropMode`). No usernames, paths, browsing history, or cookies are read or stored.
- **Reversible:** `Uninstall_Sweetfox.cmd` / `uninstall.ps1` stops the helper, restores default DWM attributes, removes the scheduled task and `%LOCALAPPDATA%\Sweetfox`, and restores your backed-up Firefox `chrome/` and `user.js`.

## Repository Hygiene
- `.gitignore` excludes compiled binaries (`bin/`, `dist/`), environment files (`.env*`), secrets, logs, screenshots, recordings, and local Firefox profile backups.
- No hardcoded user paths, profile identifiers, or tokens exist in source code or scripts.

## Reporting a Vulnerability
Please report security issues privately via GitHub Security Advisories on the repository.
