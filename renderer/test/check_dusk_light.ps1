# Checks the correction of the light at dusk against the original renderer, without starting the game.
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$out = Join-Path $root 'build\dusk'
New-Item -ItemType Directory -Force $out | Out-Null
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
@"
@echo off
set "PATH=%PATH%;$(Split-Path $vswhere)"
call "$(Join-Path $vs 'VC\Auxiliary\Build\vcvarsall.bat')" x86 >nul || exit /b 1
cd /d "$out"
cl /nologo /utf-8 /std:c++17 /O2 /W4 /EHsc /DNOMINMAX "$PSScriptRoot\check_dusk_light.cpp" "$root\renderer\src\dusk_light.cpp" "$root\renderer\src\patch.cpp" /Fe:check_dusk_light.exe >build.log || (type build.log & exit /b 1)
.\check_dusk_light.exe "$root\game\original\slash4.dll"
"@ | Set-Content -Encoding ascii (Join-Path $out 'build.cmd')
cmd /c (Join-Path $out 'build.cmd')
exit $LASTEXITCODE
