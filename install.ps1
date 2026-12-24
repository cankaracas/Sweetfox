param(
    [string]$ProfilePath = "",
    [switch]$NoAutostart,
    [switch]$Force
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$ScriptDir  = Split-Path -Parent $MyInvocation.MyCommand.Path
$SrcChrome  = Join-Path $ScriptDir "chrome"
$SrcUserJs  = Join-Path $ScriptDir "user.js"
$SrcExe     = Join-Path $ScriptDir "bin\sweetfox.exe"
$LocalExe   = Join-Path $ScriptDir "sweetfox.exe"
$BuildPs1   = Join-Path $ScriptDir "build.ps1"
$InstallDir = Join-Path $env:LOCALAPPDATA "Sweetfox"
$DstExe     = Join-Path $InstallDir "sweetfox.exe"
$TaskName   = "Sweetfox"

if (-not (Test-Path $SrcChrome) -or -not (Test-Path $SrcUserJs)) {
    Write-Host "[ERROR] chrome/ or user.js not found next to install.ps1." -ForegroundColor Red
    exit 1
}

if (-not (Test-Path $SrcExe) -and (Test-Path $LocalExe)) {
    $SrcExe = $LocalExe
}

if (-not (Test-Path $SrcExe)) {
    if (Test-Path $BuildPs1) {
        Write-Host "[BUILD] sweetfox.exe not found; building from source..." -ForegroundColor Cyan
        & $BuildPs1
    } else {
        Write-Host "[ERROR] sweetfox.exe not found." -ForegroundColor Red
        exit 1
    }
}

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

# 1. Check running Firefox instances
$ffProcs = Get-Process -Name "firefox" -ErrorAction SilentlyContinue
if ($ffProcs -and -not $Force) {
    Write-Host "[WARN] Firefox is currently running ($($ffProcs.Count) processes). Please close Firefox completely and re-run." -ForegroundColor Yellow
    Write-Host "       (To force continue anyway: .\install.ps1 -Force)" -ForegroundColor DarkGray
    exit 2
}

# 2. Resolve target profile
if (-not $ProfilePath) {
    $ProfilePath = Resolve-FirefoxProfile
}
if (-not (Test-Path $ProfilePath)) {
    Write-Host "[ERROR] Profile directory not found: $ProfilePath" -ForegroundColor Red
    exit 3
}

Write-Host "=== Sweetfox — Liquid Glass for Firefox (162+ Nova) ===" -ForegroundColor Cyan

# 3. Clean up any legacy SweetsightFirefox prototype installation
$legacyTask = "SweetsightFirefox"
$legacyDir  = Join-Path $env:LOCALAPPDATA "SweetsightFirefox"
$legacyExe  = Join-Path $legacyDir "sweetsight_firefox.exe"
$legacyReg  = "HKCU:\Software\SweetsightFirefox"
$runKey     = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Run"

if (Test-Path $legacyExe) {
    & $legacyExe --stop | Out-Null
    Start-Sleep -Milliseconds 120
}
Get-Process -Name "sweetsight_firefox" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
if (Get-ScheduledTask -TaskName $legacyTask -ErrorAction SilentlyContinue) {
    Unregister-ScheduledTask -TaskName $legacyTask -Confirm:$false -ErrorAction SilentlyContinue
    Write-Host "[CLEANUP] Removed legacy scheduled task: $legacyTask" -ForegroundColor DarkGray
}
if (Get-ItemProperty -Path $runKey -Name $legacyTask -ErrorAction SilentlyContinue) {
    Remove-ItemProperty -Path $runKey -Name $legacyTask -ErrorAction SilentlyContinue
}
if (Test-Path $legacyReg) {
    Remove-Item -Path $legacyReg -Recurse -Force -ErrorAction SilentlyContinue
}
if (Test-Path $legacyDir) {
    Remove-Item -Path $legacyDir -Recurse -Force -ErrorAction SilentlyContinue
    Write-Host "[CLEANUP] Removed legacy folder: %LOCALAPPDATA%\SweetsightFirefox" -ForegroundColor DarkGray
}

# 4. Stop any previous Sweetfox helper cleanly
if (Test-Path $DstExe) {
    & $DstExe --stop | Out-Null
    Start-Sleep -Milliseconds 150
}
Get-Process -Name "sweetfox" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue

# 5. Backup original pre-Sweetfox chrome/ and user.js (never clobber original rollback point on upgrade)
$dstChrome  = Join-Path $ProfilePath "chrome"
$dstUserJs  = Join-Path $ProfilePath "user.js"
$origChrome = Join-Path $ProfilePath "chrome.backup-original"
$origUserJs = Join-Path $ProfilePath "user.js.backup-original"
$existingOverridesBytes = $null

$isManagedChrome = (Test-Path (Join-Path $dstChrome "sweetfox\.sweetfox-managed")) -or (Test-Path (Join-Path $dstChrome "sweetfox\tokens.css"))

if (Test-Path $dstChrome) {
    $ovNew = Join-Path $dstChrome "sweetfox\overrides.css"
    $ovOld = Join-Path $dstChrome "sweetsight\overrides.css"
    if (Test-Path $ovNew) {
        $existingOverridesBytes = [System.IO.File]::ReadAllBytes($ovNew)
    } elseif (Test-Path $ovOld) {
        $existingOverridesBytes = [System.IO.File]::ReadAllBytes($ovOld)
    }
    if (-not $isManagedChrome -and -not (Test-Path $origChrome)) {
        Copy-Item -Path $dstChrome -Destination $origChrome -Recurse -Force
        Write-Host "[BACKUP] Original chrome/ saved as chrome.backup-original" -ForegroundColor DarkGray
    }
    Remove-Item -Path $dstChrome -Recurse -Force
}

if (Test-Path $dstUserJs) {
    $firstLine = Get-Content -Path $dstUserJs -TotalCount 1 -Encoding UTF8 -ErrorAction SilentlyContinue
    $isManagedUserJs = $isManagedChrome -or ($firstLine -like '*Sweetfox*')
    if (-not $isManagedUserJs -and -not (Test-Path $origUserJs)) {
        Copy-Item -Path $dstUserJs -Destination $origUserJs -Force
        Write-Host "[BACKUP] Original user.js saved as user.js.backup-original" -ForegroundColor DarkGray
    }
}

# 6. Copy chrome/ and user.js into Firefox profile and write management marker
Copy-Item -Path $SrcChrome -Destination $dstChrome -Recurse -Force
Copy-Item -Path $SrcUserJs -Destination $dstUserJs -Force
Set-Content -Path (Join-Path $dstChrome "sweetfox\.sweetfox-managed") -Value "Sweetfox" -Encoding ASCII

if ($existingOverridesBytes -ne $null) {
    $dstOv = Join-Path $dstChrome "sweetfox\overrides.css"
    [System.IO.File]::WriteAllBytes($dstOv, $existingOverridesBytes)
    Write-Host "[KEEP] Preserved user overrides.css." -ForegroundColor DarkGray
}

# 7. Install and start native C++20 Sweetfox helper via Scheduled Task (zero UAC)
if (-not (Test-Path $InstallDir)) {
    New-Item -ItemType Directory -Path $InstallDir -Force | Out-Null
}
Copy-Item -Path $SrcExe -Destination $DstExe -Force

if (-not $NoAutostart) {
    $currentUser = [Security.Principal.WindowsIdentity]::GetCurrent().Name
    $action   = New-ScheduledTaskAction -Execute $DstExe
    $trigger  = New-ScheduledTaskTrigger -AtLogOn -User $currentUser
    $settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit ([TimeSpan]::Zero) -MultipleInstances IgnoreNew
    Register-ScheduledTask -TaskName $TaskName -Action $action -Trigger $trigger -Settings $settings -Description "Sweetfox native SWCA Liquid Glass DWM helper for Firefox" -Force | Out-Null
    Write-Host "[AUTOSTART] Registered logon task: $TaskName (no UAC)" -ForegroundColor DarkGray
    Start-ScheduledTask -TaskName $TaskName
    Start-Sleep -Milliseconds 350
} else {
    Start-Process -FilePath $DstExe -WindowStyle Hidden
    Start-Sleep -Milliseconds 250
}

Write-Host "[OK] Sweetfox installed and started!" -ForegroundColor Green
Write-Host "Launch Firefox to enjoy blended Liquid Glass (including Google & WhatsApp Web)." -ForegroundColor Cyan
