# Builds HerzensbandCore.dll. Usage: powershell -File Build.ps1 [-BuildDir <folder>]
param([string]$BuildDir = '')
if (-not $BuildDir) { $BuildDir = Join-Path $env:TEMP 'HerzensbandCore-build' }
$ErrorActionPreference = 'Stop'
$env:SKYRIM_DIAG = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
& 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\Launch-VsDevShell.ps1' -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
$ninja = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
& 'C:\Program Files\CMake\bin\cmake.exe' -S $PSScriptRoot -B $BuildDir -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" '-DCMAKE_BUILD_TYPE=Release' "-DDIAG=$env:SKYRIM_DIAG" | Out-Null
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& 'C:\Program Files\CMake\bin\cmake.exe' --build $BuildDir --parallel 6
exit $LASTEXITCODE
