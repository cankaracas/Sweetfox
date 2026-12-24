Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$SrcFile = Join-Path $ScriptDir "src\sweetfox.cpp"
$OutDir = Join-Path $ScriptDir "bin"
$OutExe = Join-Path $OutDir "sweetfox.exe"

if (-not (Test-Path $OutDir)) {
    New-Item -ItemType Directory -Path $OutDir -Force | Out-Null
}

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
    throw "vswhere.exe not found. Please install Visual Studio Build Tools with C++ desktop workload."
}

$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) {
    $vsPath = & $vswhere -latest -products * -property installationPath
}
if (-not $vsPath) {
    throw "Visual Studio / Build Tools installation not found via vswhere.exe. Please install Visual Studio Build Tools with C++ desktop workload."
}
$vcvars = Join-Path $vsPath "VC\Auxiliary\Build\vcvars64.bat"
if (-not (Test-Path $vcvars)) {
    throw "vcvars64.bat not found at $vcvars"
}

Write-Host "=== Building sweetfox.exe (C++20 /O2 /W4 /WX /guard:cf /MT) ===" -ForegroundColor Cyan

$objFile = Join-Path $OutDir "sweetfox.obj"
$cmd = "`"$vcvars`" >nul && cl.exe /nologo /std:c++20 /O2 /W4 /WX /EHsc /MT /guard:cf /DUNICODE /D_UNICODE `"$SrcFile`" /Fo`"$objFile`" /Fe`"$OutExe`" /link /SUBSYSTEM:WINDOWS /GUARD:CF /OPT:REF /OPT:ICF"
cmd.exe /c $cmd
if ($LASTEXITCODE -ne 0) {
    throw "MSVC build failed with exit code $LASTEXITCODE"
}

if (Test-Path $objFile) {
    Remove-Item -Path $objFile -Force
}

$item = Get-Item $OutExe
Write-Host "[OK] Built $($item.FullName) ($([Math]::Round($item.Length / 1KB, 1)) KB)" -ForegroundColor Green
