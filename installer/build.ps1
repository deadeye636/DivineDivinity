# Builds the renderer and puts it into one file for the player: build/installer/DivineDivinityHD-Setup.exe.
# The version comes from the file VERSION, which the renderer shows in the main menu as well.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$version = (Get-Content -Raw (Join-Path $root 'VERSION')).Trim()
if ($version -notmatch '^\d+\.\d+\.\d+$') { throw "VERSION does not hold a version such as 1.2.3: $version" }
$out = Join-Path $root 'build\installer'
& (Join-Path $root 'renderer\build.ps1')
New-Item -ItemType Directory -Force $out | Out-Null
Copy-Item (Join-Path $root 'build\renderer\dd_renderer.dll') $out

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$src = Join-Path $PSScriptRoot 'src'
$numbers = ($version -replace '\.', ',') + ',0'
$cmdFile = Join-Path $out 'build.cmd'
@"
@echo off
set "PATH=%PATH%;$(Split-Path $vswhere)"
call "$(Join-Path $vs 'VC\Auxiliary\Build\vcvarsall.bat')" x86 >nul || exit /b 1
cd /d "$out"
rc /nologo /dSETUP_VERSION=$numbers /i "$src" /i "$out" /fo setup.res "$src\setup.rc" || exit /b 1
cl /nologo /MP /utf-8 /std:c++17 /O2 /W4 /EHsc /MT /DUNICODE /D_UNICODE /DNOMINMAX "$src\*.cpp" setup.res /Fe:DivineDivinityHD-Setup.exe /link /MANIFEST:NO /DEPENDENTLOADFLAG:0x800 /SUBSYSTEM:WINDOWS user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib bcrypt.lib cabinet.lib
"@ | Set-Content -Encoding ascii $cmdFile
cmd /c $cmdFile
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }
$setup = Get-Item (Join-Path $out 'DivineDivinityHD-Setup.exe')
Write-Host "$($setup.Name) $version, $([Math]::Round($setup.Length / 1KB)) KB, SHA-256 $((Get-FileHash $setup).Hash.ToLower())"
