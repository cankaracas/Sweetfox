# reload.ps1 — Re-applies Sweetfox SWCA Acrylic glass styling (or deploys updated files with -Deploy)
param(
    [switch]$Deploy,
    [string]$ProfilePath = ""
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$installDir = Join-Path $env:LOCALAPPDATA 'Sweetfox'
$installedExe = Join-Path $installDir 'sweetfox.exe'
$localExe = Join-Path $root 'bin\sweetfox.exe'
$taskName = 'Sweetfox'

function Resolve-FirefoxProfile {
    $mozDir = Join-Path $env:APPDATA 'Mozilla\Firefox'
    $iniPath = Join-Path $mozDir 'profiles.ini'
    if (-not (Test-Path $iniPath)) {
        throw "profiles.ini not found at $iniPath"
    }

    $lines = Get-Content -Path $iniPath -Encoding UTF8 -ErrorAction Stop
    $section = ''
    $installDefault = $null
    $profiles = @()
    $current = $null

    foreach ($raw in $lines) {
        $line = $raw.Trim()
        if ($line -match '^\[(.+)\]$') {
            if ($current -ne $null) { $profiles += $current; $current = $null }
            $section = $matches[1]
            if ($section -match '^Profile\d+$') {
                $current = @{ Name = ''; Path = ''; IsRelative = '1'; Default = '0' }
            }
            continue
        }
        if ($line -match '^([^=]+)=(.*)$') {
            $k = $matches[1].Trim()
            $v = $matches[2].Trim()
            if ($section -match '^Install' -and $k -eq 'Default' -and -not $installDefault) {
                $installDefault = $v
            } elseif ($current -ne $null -and $current.ContainsKey($k)) {
                $current[$k] = $v
            }
        }
    }
    if ($current -ne $null) { $profiles += $current }

    $targetRel = $installDefault
    if (-not $targetRel) {
        $def = $profiles | Where-Object { $_.Default -eq '1' } | Select-Object -First 1
        if ($def) { $targetRel = $def.Path }
    }
    if (-not $targetRel -and $profiles.Count -gt 0) {
        $targetRel = $profiles[0].Path
    }
    if (-not $targetRel) {
        throw 'Could not determine default Firefox profile from profiles.ini'
    }

    if ([System.IO.Path]::IsPathRooted($targetRel)) {
        return $targetRel
    }
    return (Join-Path $mozDir ($targetRel -replace '/', '\'))
}

if ($Deploy) {
    $srcChrome = Join-Path $root 'chrome'
    $srcUserJs = Join-Path $root 'user.js'
    if (-not (Test-Path $srcChrome) -or -not (Test-Path $srcUserJs)) {
        throw 'chrome/ or user.js not found next to reload.ps1.'
    }
    if (-not (Test-Path $localExe)) {
        throw 'bin\sweetfox.exe not found. Run .\build.ps1 first.'
    }

    if (-not $ProfilePath) {
        $ProfilePath = Resolve-FirefoxProfile
    }
    if (-not (Test-Path $ProfilePath)) {
        throw "Profile directory not found: $ProfilePath"
    }

    $dstChrome = Join-Path $ProfilePath 'chrome'
    $dstUserJs = Join-Path $ProfilePath 'user.js'
    $dstOv = Join-Path $dstChrome 'sweetfox\overrides.css'
    $existingOverridesBytes = $null
    if (Test-Path $dstOv) {
        $existingOverridesBytes = [System.IO.File]::ReadAllBytes($dstOv)
    }

    if (Test-Path $dstChrome) {
        Remove-Item -Path $dstChrome -Recurse -Force
    }
    Copy-Item -Path $srcChrome -Destination $dstChrome -Recurse -Force
    Copy-Item -Path $srcUserJs -Destination $dstUserJs -Force
    Set-Content -Path (Join-Path $dstChrome 'sweetfox\.sweetfox-managed') -Value 'Sweetfox' -Encoding ASCII

    if ($existingOverridesBytes -ne $null) {
        [System.IO.File]::WriteAllBytes($dstOv, $existingOverridesBytes)
    }
    Write-Host '[DEPLOY] Updated chrome/ and user.js in Firefox profile.' -ForegroundColor Cyan

    # Update native helper cleanly without touching Firefox processes
    if (Test-Path $installedExe) {
        & $installedExe --stop | Out-Null
        for ($i = 0; $i -lt 20; $i++) {
            if (-not (Get-Process -Name 'sweetfox' -ErrorAction SilentlyContinue)) { break }
            Start-Sleep -Milliseconds 100
        }
    }
    if (Get-Process -Name 'sweetfox' -ErrorAction SilentlyContinue) {
        Get-Process -Name 'sweetfox' -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
        Start-Sleep -Milliseconds 150
    }

    if (-not (Test-Path $installDir)) {
        New-Item -ItemType Directory -Path $installDir -Force | Out-Null
    }
    Copy-Item -Path $localExe -Destination $installedExe -Force

    if (Get-ScheduledTask -TaskName $taskName -ErrorAction SilentlyContinue) {
        Start-ScheduledTask -TaskName $taskName
        Start-Sleep -Milliseconds 350
    } else {
        Start-Process -FilePath $installedExe -WindowStyle Hidden
        Start-Sleep -Milliseconds 250
    }

    Write-Host '[OK] Sweetfox deployed and daemon restarted (restart Firefox to reload CSS).' -ForegroundColor Green
    exit 0
}

$exe = if (Test-Path $installedExe) { $installedExe } elseif (Test-Path $localExe) { $localExe } else { $null }
if (-not $exe) {
    throw 'sweetfox.exe not found. Run .\build.ps1 or .\install.ps1 first.'
}

$proc = Start-Process -FilePath $exe -ArgumentList '--refresh' -Wait -PassThru
if ($proc.ExitCode -eq 0) {
    Write-Host 'Sweetfox refreshed.' -ForegroundColor Green
} else {
    Write-Warning "sweetfox.exe exited with code: $($proc.ExitCode)"
}
