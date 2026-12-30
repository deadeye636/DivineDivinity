# Builds the renderer (32-bit) into build/renderer. With -Install it replaces slash4.dll in the copy of the game (-Game) and selects it.
# Without -WindowWidth and -WindowHeight the window stays as the player has chosen it, at first the whole monitor.
param([switch]$Install, [ValidateRange(400, 2400)][int]$ViewHeight = 768, [int]$WindowWidth = 0, [int]$WindowHeight = 0, [switch]$IntegratedGpu,
    [int]$CaptureInterval = 0, [switch]$TestInput, [switch]$Cheats, [int]$HdView = 0, [switch]$HighMemory,
    [ValidateSet('work', 'work_de')][string]$Game = 'work')   # folder in game/ to install to

$ErrorActionPreference = 'Stop'
if (($WindowWidth -gt 0) -ne ($WindowHeight -gt 0)) { throw 'Give both -WindowWidth and -WindowHeight or neither.' }
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $root 'build\renderer'
$work = Join-Path $root "game\$Game"

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'No Visual Studio with C++ tools found' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvarsall.bat'

New-Item -ItemType Directory -Force $out | Out-Null
$src = Join-Path $PSScriptRoot 'src'
$version = (Get-Content -Raw (Join-Path $root 'VERSION')).Trim()
# The shaders: each function that the code names as world_code::... or screen_code::... becomes a table of bytes with this name.
$shaders = foreach ($set in @(@('world', 'hd_world.cpp'), @('screen', 'presenter.cpp'))) {
    $source = Join-Path $src "$($set[0]).hlsl"
    $folder = Join-Path $out "shaders\$($set[0])"
    New-Item -ItemType Directory -Force $folder | Out-Null
    $names = [regex]::Matches((Get-Content -Raw (Join-Path $src $set[1])), "$($set[0])_code::(\w+)") | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique
    @("namespace $($set[0])_code {") + ($names | ForEach-Object { "#include `"$($set[0])/$_.h`"" }) + '}' | Set-Content -Encoding ascii "$folder.h"
    $newest = ($source, $PSCommandPath | Get-Item | Measure-Object LastWriteTime -Maximum).Maximum
    foreach ($name in $names) {
        $made = Get-Item -ErrorAction SilentlyContinue "$folder\$name.h"
        if ($made -and $made.LastWriteTime -gt $newest) { continue }
        $kind = if ($name -like '*vertex*') { 'vs_5_0' } else { 'ps_5_0' }
        "fxc /nologo /O3 /T $kind /E $name /Vn $name /Fh `"$folder\$name.h`" `"$source`" >nul || exit /b 1"
    }
}
$cmdFile = Join-Path $out 'build.cmd'
@"
@echo off
set "PATH=%PATH%;$(Split-Path $vswhere)"
call "$vcvars" x86 >nul || exit /b 1
cd /d "$out"
$($shaders -join "`r`n")
rc /nologo /i "$src" /fo renderer.res "$src\renderer.rc" || exit /b 1
cl /nologo /MP /utf-8 /std:c++17 /O2 /W4 /EHsc /MT /LD /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX /I. /DRENDERER_VERSION=\"$version\" "$src\*.cpp" renderer.res /Fe:dd_renderer.dll /link /MAP /DEF:"$src\plugin.def" d3d11.lib dxgi.lib dxguid.lib ole32.lib windowscodecs.lib user32.lib gdi32.lib winmm.lib
"@ | Set-Content -Encoding ascii $cmdFile
cmd /c $cmdFile
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }

if ($Install) {
    if (-not (Test-Path (Join-Path $work 'div.exe'))) { throw "$work is missing. Copy game/original to game/work, or game/original_de to game/work_de." }
    $ini = Join-Path $work 'dd_renderer.ini'
    $before = if (Test-Path $ini) { Get-Content -Raw $ini } else { '' }
    # The window belongs to the player, unless it is given; -WindowWidth 0 -WindowHeight 0 is full screen.
    if (-not $PSBoundParameters.ContainsKey('WindowWidth') -and $before -match '(?m)^window_width=(\d+)') {
        $WindowWidth = [int]$Matches[1]
        $WindowHeight = if ($before -match '(?m)^window_height=(\d+)') { [int]$Matches[1] } else { 0 }
    }
    if (-not $WindowWidth -or -not $WindowHeight) {
        # The primary monitor in physical pixels, like outputSize() in settings.cpp.
        Add-Type -Namespace Native -Name Screen -MemberDefinition @'
[DllImport("user32.dll")] public static extern System.IntPtr SetThreadDpiAwarenessContext(System.IntPtr context);
[DllImport("user32.dll")] public static extern int GetSystemMetrics(int index);
'@
        [void][Native.Screen]::SetThreadDpiAwarenessContext([IntPtr]-4)
        $outWidth, $outHeight = [Native.Screen]::GetSystemMetrics(0), [Native.Screen]::GetSystemMetrics(1)
    } else { $outWidth, $outHeight = $WindowWidth, $WindowHeight }
    # The size of the interface belongs to the player, too.
    if (-not $PSBoundParameters.ContainsKey('ViewHeight') -and $before -match '(?m)^view_height=(\d+)') { $ViewHeight = [int]$Matches[1] }
    # Same calculation as viewSize() in settings.cpp.
    $width = ([int][Math]::Floor($ViewHeight * $outWidth / $outHeight + 0.5) + 7) -band -bnot 7

    Copy-Item (Join-Path $root 'game\original\slash?.dll') $work
    Copy-Item (Join-Path $root 'game\original\slash4.dll') (Join-Path $work 'slash_original.dll')
    Copy-Item (Join-Path $out 'dd_renderer.dll') (Join-Path $work 'slash4.dll')
    # Without this flag a 32-bit program gets 2 GB of addresses, with it 4 GB. Only the copy of the game is changed.
    $exe = Join-Path $work 'div.exe'
    $bytes = [IO.File]::ReadAllBytes($exe)
    $flags = [BitConverter]::ToInt32($bytes, 0x3c) + 22
    if (-not ($bytes[$flags] -band 0x20)) {
        $bytes[$flags] = $bytes[$flags] -bor 0x20
        [IO.File]::WriteAllBytes($exe, $bytes)
    }
    # These belong to the player and survive a new installation.
    $chosen = foreach ($setting in @(@('zoom_percent', 100), @('hd', 1), @('hd_detail', 100), @('effects', 1), @('glow', 50), @('game_speed', 40), @('autosave', 0), @('autosave_minutes', 10), @('autosave_in_fight', 0), @('flame_speed', 50), @('shadow_softness', 50), @('flicker', 1), @('light_flicker', 50), @('fog', 1), @('fog_strength', 50), @('water', 1), @('water_strength', 50), @('sparks', 1), @('sparks_strength', 50), @('mood', 1), @('mood_strength', 50), @('smooth_motion', 1), @('relief', 1), @('relief_strength', 50), @('rain', 1), @('rain_strength', 50), @('trade_height', 40), @('trade_columns', 2), @('long_dusk', 1), @('clock', 0), @('hd_memory_mb', 1536), @('vsync', 1), @('integrated_gpu', 0), @('cheats', 0), @('settings_x', -1), @('settings_y', -1), @('cheats_x', -1), @('cheats_y', -1))) {
        $value = if ($before -match "(?m)^$($setting[0])=(-?\d+)") { $Matches[1] } else { $setting[1] }
        if ($Cheats -and $setting[0] -eq 'cheats') { $value = 1 }
        if ($IntegratedGpu -and $setting[0] -eq 'integrated_gpu') { $value = 1 }
        "$($setting[0])=$value"
    }
    # The place of the window is missing until the player has moved it.
    $chosen += foreach ($key in 'window_x', 'window_y') { if ($before -match "(?m)^$key=(-?\d+)") { "$key=$($Matches[1])" } }
    $keys = foreach ($setting in @(@('esc_closes_windows', 1), @('take_all', 32))) {
        "$($setting[0])=$(if ($before -match "(?m)^$($setting[0])=(\d+)") { $Matches[1] } else { $setting[1] })"
    }
    @('[display]') + $chosen + @("hd_path=$(Join-Path $root 'assets\hd\packs')", "view_height=$ViewHeight", "window_width=$WindowWidth", "window_height=$WindowHeight",
        '[keys]') + $keys + @('[debug]',
        "capture_interval=$CaptureInterval", "capture_dir=$(Join-Path $root 'build\captures')", "test_input=$([int]$TestInput.IsPresent)", "hd_view=$HdView", "high_memory=$([int]$HighMemory.IsPresent)") |
        Set-Content -Encoding ascii (Join-Path $work 'dd_renderer.ini')

    # slashed.cfg selects the plugin, counted from 0. In the settings file width is at 0x0c, height at 0x10 and
    # fullscreen at 0x14. Fullscreen makes the original use the display modes we offer.
    [IO.File]::WriteAllBytes((Join-Path $work 'slashed.cfg'), [BitConverter]::GetBytes(3))
    $values = @(3, 0, -1, $width, $ViewHeight, 1, 0x3f800000, 0, 4, 1, 0, 1, 0)
    [IO.File]::WriteAllBytes((Join-Path $work 'slashed-software.cfg'),
        [byte[]]($values | ForEach-Object { [BitConverter]::GetBytes([int]$_) }))
    $text = [IO.File]::ReadAllText((Join-Path $root 'game\original\config.div')) -replace '(?m)^width \d+', "width $width" -replace '(?m)^height \d+', "height $ViewHeight"
    [IO.File]::WriteAllText((Join-Path $work 'config.div'), $text)
    # After a crash the game would otherwise ask whether to reset its configuration.
    [IO.File]::WriteAllBytes((Join-Path $work 'init.cfg'), [BitConverter]::GetBytes(0))
    # The second value is 2 after a clean exit and 1 while the game runs.
    [IO.File]::WriteAllBytes((Join-Path $work 'sinfo.000'), [byte[]](1, 0, 0, 0, 2, 0, 0, 0))
    Write-Host "installed in $work, picture $width x $ViewHeight for output $outWidth x $outHeight"
}
