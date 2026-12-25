# Builds the trace DLL (32-bit) into build/renderer-trace. With -Install it replaces slash<Plugin>.dll in game/work and
# selects that renderer. 1 = Direct3D 6, 3 = DirectX, 4 = software. The original DLL is kept as slash_original.dll.
param([switch]$Install, [ValidateSet(1, 3, 4)][int]$Plugin = 4, [int]$Width = 1024, [int]$Height = 768, [switch]$Fullscreen)

$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$out = Join-Path $root 'build\renderer-trace'
$work = Join-Path $root 'game\work'

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'No Visual Studio with C++ tools found' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvarsall.bat'

New-Item -ItemType Directory -Force $out | Out-Null
$source = Join-Path $PSScriptRoot 'renderer_trace.cpp'
$def = Join-Path $PSScriptRoot 'renderer_trace.def'
$cmdFile = Join-Path $out 'build.cmd'
@"
@echo off
set "PATH=%PATH%;$(Split-Path $vswhere)"
call "$vcvars" x86 >nul || exit /b 1
cd /d "$out"
cl /nologo /std:c++17 /O2 /W4 /EHsc /MT /LD /D_CRT_SECURE_NO_WARNINGS "$source" /Fe:slash_trace.dll /link /DEF:"$def"
"@ | Set-Content -Encoding ascii $cmdFile
cmd /c $cmdFile
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }

if ($Install) {
    $target = Join-Path $work "slash$Plugin.dll"
    $original = Join-Path $work 'slash_original.dll'
    if (-not (Test-Path $target)) { throw "$target not found. Copy game/original to game/work first." }
    # Start from the untouched plugins so that switching -Plugin never wraps a wrapper.
    Copy-Item (Join-Path $root 'game\original\slash?.dll') $work
    Copy-Item $target $original
    Copy-Item (Join-Path $out 'slash_trace.dll') $target

    # slashed.cfg selects the plugin, counted from 0. In the settings file width is at 0x0c, height at 0x10 and
    # fullscreen at 0x14.
    [IO.File]::WriteAllBytes((Join-Path $work 'slashed.cfg'), [BitConverter]::GetBytes($Plugin - 1))
    $name = @{ 1 = 'd3d6'; 2 = 'glide'; 3 = 'directx'; 4 = 'software' }[$Plugin]
    $settings = Join-Path $work "slashed-$name.cfg"
    $defaults = @(($Plugin - 1), 0, -1, 0, 0, 0, 0x3f800000, 0, 4, 1, 0, 1, 0)
    $bytes = [byte[]]($defaults | ForEach-Object { [BitConverter]::GetBytes([int]$_) })
    [BitConverter]::GetBytes($Width).CopyTo($bytes, 0x0c)
    [BitConverter]::GetBytes($Height).CopyTo($bytes, 0x10)
    [BitConverter]::GetBytes([int]$Fullscreen.IsPresent).CopyTo($bytes, 0x14)
    [IO.File]::WriteAllBytes($settings, $bytes)

    $config = Join-Path $work 'config.div'
    $text = [IO.File]::ReadAllText((Join-Path $root 'game\original\config.div')) -replace '(?m)^width \d+', "width $Width" -replace '(?m)^height \d+', "height $Height"
    [IO.File]::WriteAllText($config, $text)
    # After a crash the game would otherwise ask whether to reset its configuration.
    [IO.File]::WriteAllBytes((Join-Path $work 'init.cfg'), [BitConverter]::GetBytes(0))
    Write-Host "installed as slash$Plugin.dll in $work ($Width x $Height, fullscreen $Fullscreen)"
}
