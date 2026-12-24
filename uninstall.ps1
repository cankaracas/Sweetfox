param(
    [string]$ProfilePath = "",
    [switch]$Force
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$InstallDir = Join-Path $env:LOCALAPPDATA "Sweetfox"
$DstExe     = Join-Path $InstallDir "sweetfox.exe"
$TaskName   = "Sweetfox"
$CfgKey     = "HKCU:\Software\Sweetfox"

function Resolve-FirefoxProfile {
    $mozDir = Join-Path $env:APPDATA "Mozilla\Firefox"
    $iniPath = Join-Path $mozDir "profiles.ini"
    if (-not (Test-Path $iniPath)) {
        throw "profiles.ini not found at $iniPath"
    }

    $lines = Get-Content -Path $iniPath -Encoding UTF8 -ErrorAction Stop
    $section = ""
    $installDefault = $null
    $profiles = @()
    $current = $null

    foreach ($raw in $lines) {
        $line = $raw.Trim()
        if ($line -match '^\[(.+)\]$') {
            if ($current -ne $null) { $profiles += $current; $current = $null }
            $section = $matches[1]
            if ($section -match '^Profile\d+$') {
                $current = @{ Name = ""; Path = ""; IsRelative = "1"; Default = "0" }
            }
            continue
        }
        if ($line -match '^([^=]+)=(.*)$') {
            $k = $matches[1].Trim()
            $v = $matches[2].Trim()
            if ($section -match '^Install' -and $k -eq "Default" -and -not $installDefault) {
                $installDefault = $v
            } elseif ($current -ne $null -and $current.ContainsKey($k)) {
                $current[$k] = $v
            }
        }
    }
    if ($current -ne $null) { $profiles += $current }

    $targetRel = $installDefault
    if (-not $targetRel) {
        $def = $profiles | Where-Object { $_.Default -eq "1" } | Select-Object -First 1
        if ($def) { $targetRel = $def.Path }
    }
    if (-not $targetRel -and $profiles.Count -gt 0) {
        $targetRel = $profiles[0].Path
    }
    if (-not $targetRel) {
        throw "Could not determine default Firefox profile from profiles.ini"
    }

    if ([System.IO.Path]::IsPathRooted($targetRel)) {
        return $targetRel
    }
    return (Join-Path $mozDir ($targetRel -replace '/', '\'))
}

$ffProcs = Get-Process -Name "firefox" -ErrorAction SilentlyContinue
if ($ffProcs -and -not $Force) {
    Write-Host "[WARN] Firefox is currently running ($($ffProcs.Count) processes). Please close Firefox completely and re-run." -ForegroundColor Yellow
    Write-Host "       (To force continue anyway: .\uninstall.ps1 -Force)" -ForegroundColor DarkGray
    exit 2
}

if (-not $ProfilePath) {
    $ProfilePath = Resolve-FirefoxProfile
}
if (-not (Test-Path $ProfilePath)) {
    Write-Host "[ERROR] Profile directory not found: $ProfilePath" -ForegroundColor Red
    exit 3
}

Write-Host "=== Sweetfox — Uninstall ===" -ForegroundColor Cyan

# 1. Stop native helper and wait cleanly for process exit before removing binary folder
if (Test-Path $DstExe) {
    & $DstExe --stop | Out-Null
}
for ($i = 0; $i -lt 20; $i++) {
    if (-not (Get-Process -Name "sweetfox" -ErrorAction SilentlyContinue)) { break }
    Start-Sleep -Milliseconds 100
}
if (Get-Process -Name "sweetfox" -ErrorAction SilentlyContinue) {
    Get-Process -Name "sweetfox" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 150
}

# 2. Remove scheduled task, config registry key, and binary folder
if (Get-ScheduledTask -TaskName $TaskName -ErrorAction SilentlyContinue) {
    Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false -ErrorAction SilentlyContinue
    Write-Host "[REMOVE] Scheduled task removed: $TaskName" -ForegroundColor DarkGray
}
if (Test-Path $CfgKey) {
    Remove-Item -Path $CfgKey -Recurse -Force -ErrorAction SilentlyContinue
}
if (Test-Path $InstallDir) {
    Remove-Item -Path $InstallDir -Recurse -Force -ErrorAction SilentlyContinue
    Write-Host "[REMOVE] Removed %LOCALAPPDATA%\Sweetfox" -ForegroundColor DarkGray
}

# 3. Remove Firefox profile chrome/ and user.js, then restore original pre-Sweetfox backups if any
$dstChrome  = Join-Path $ProfilePath "chrome"
$dstUserJs  = Join-Path $ProfilePath "user.js"
$origChrome = Join-Path $ProfilePath "chrome.backup-original"
$origUserJs = Join-Path $ProfilePath "user.js.backup-original"

if (Test-Path $dstChrome) {
    Remove-Item -Path $dstChrome -Recurse -Force
    Write-Host "[REMOVE] Removed chrome/" -ForegroundColor DarkGray
}
if (Test-Path $dstUserJs) {
    Remove-Item -Path $dstUserJs -Force
    Write-Host "[REMOVE] Removed user.js" -ForegroundColor DarkGray
}

if (Test-Path $origChrome) {
    Copy-Item -Path $origChrome -Destination $dstChrome -Recurse -Force
    Write-Host "[RESTORE] Restored original chrome backup: chrome.backup-original" -ForegroundColor Green
} else {
    $legacyChromeBak = Get-ChildItem -Path $ProfilePath -Directory -Filter "chrome.backup-*" -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -First 1
    if ($legacyChromeBak) {
        Copy-Item -Path $legacyChromeBak.FullName -Destination $dstChrome -Recurse -Force
        Write-Host "[RESTORE] Restored legacy chrome backup: $($legacyChromeBak.Name)" -ForegroundColor Green
    }
}

if (Test-Path $origUserJs) {
    Copy-Item -Path $origUserJs -Destination $dstUserJs -Force
    Write-Host "[RESTORE] Restored original user.js backup: user.js.backup-original" -ForegroundColor Green
} else {
    $legacyUserJsBak = Get-ChildItem -Path $ProfilePath -File -Filter "user.js.backup-*" -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -First 1
    if ($legacyUserJsBak) {
        Copy-Item -Path $legacyUserJsBak.FullName -Destination $dstUserJs -Force
        Write-Host "[RESTORE] Restored legacy user.js backup: $($legacyUserJsBak.Name)" -ForegroundColor Green
    }
}

Write-Host "[OK] Sweetfox uninstalled cleanly." -ForegroundColor Green
