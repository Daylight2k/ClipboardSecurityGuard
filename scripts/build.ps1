param(
    [ValidateSet("debug", "release")]
    [string]$Config = "release",
    [switch]$SkipTests,
    [switch]$DeployQt
)

$ErrorActionPreference = "Stop"

$vsRoot = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"
$vcvars = Join-Path $vsRoot "VC\Auxiliary\Build\vcvars64.bat"
$cmakeBin = Join-Path $vsRoot "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
$qtBin = "C:\Qt\6.8.3\msvc2022_64\bin"

if (-not (Test-Path $vcvars)) {
    throw "vcvars64.bat not found at $vcvars"
}

$preset = "windows-x64-$Config"
$cmd = "set `"PATH=$cmakeBin;%PATH%`" && call `"$vcvars`" >nul && cmake --preset $preset && cmake --build --preset $preset"
if (-not $SkipTests) {
    $cmd += " && ctest --preset $preset --output-on-failure"
}

cmd /c $cmd
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

if ($DeployQt) {
    $windeploy = Join-Path $qtBin "windeployqt.exe"
    $exe = Join-Path $PSScriptRoot "..\build\$Config\ClipboardSecurityGuard.exe"
    if ((Test-Path $windeploy) -and (Test-Path $exe)) {
        & $windeploy --no-translations --no-opengl-sw $exe
    }
}
