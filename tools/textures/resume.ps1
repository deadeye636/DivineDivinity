# Starts the full texture run or continues it after any interruption, in the background:
# starts ComfyUI if needed, prepares missing input sheets, then upscales everything that has no result yet.
# Does nothing if a run is already active. -ComfyDir is the folder with python_embeded and ComfyUI in it.
param([string]$ComfyDir = $env:COMFY_DIR)

$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$hd = Join-Path $root 'assets\hd'
$logs = Join-Path $hd 'logs'
$url = 'http://127.0.0.1:8188/system_stats'
$python = @('run', '-q', '--no-project', '--with', 'lzallright', '--with', 'numpy', '--with', 'pillow', '--with', 'scipy',
    'python', 'tools/textures/full_run.py')

function Test-Comfy {
    try { $null = Invoke-RestMethod $url -TimeoutSec 5; $true } catch { $false }
}

$active = Get-CimInstance Win32_Process -Filter "Name = 'python.exe' OR Name = 'uv.exe'" |
    Where-Object { $_.CommandLine -match 'full_run\.py"? (prepare|upscale|compare)' }
if ($active) {
    Write-Host "already running (process $($active[0].ProcessId))"
    & uv @python status
    exit 0
}

New-Item -ItemType Directory -Force $logs | Out-Null
Set-Location $root
& uv @python prepare
if ($LASTEXITCODE -ne 0) { throw 'preparing the sheets failed' }

if (-not (Test-Comfy)) {
    if (-not $ComfyDir) { throw 'ComfyUI is not running. Give its folder with -ComfyDir or in COMFY_DIR.' }
    $exe = Join-Path $ComfyDir 'python_embeded\python.exe'
    if (-not (Test-Path $exe)) { throw "$exe not found" }
    Start-Process $exe -ArgumentList '-s', 'ComfyUI\main.py', '--windows-standalone-build', '--disable-auto-launch' `
        -WorkingDirectory $ComfyDir -WindowStyle Hidden `
        -RedirectStandardOutput (Join-Path $logs 'comfyui.log') -RedirectStandardError (Join-Path $logs 'comfyui.err')
    Write-Host 'starting ComfyUI ...'
    $limit = (Get-Date).AddMinutes(4)
    while (-not (Test-Comfy)) {
        if ((Get-Date) -gt $limit) { throw "ComfyUI did not start, see $logs\comfyui.err" }
        Start-Sleep 3
    }
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$log = Join-Path $logs "upscale-$stamp.log"
$process = Start-Process uv -ArgumentList ($python + 'upscale') -WorkingDirectory $root -WindowStyle Hidden -PassThru `
    -RedirectStandardOutput $log -RedirectStandardError (Join-Path $logs "upscale-$stamp.err")
Start-Sleep 8
if ($process.HasExited) { throw "the run ended at once, see $log and the .err file beside it" }
Write-Host "running (process $($process.Id)), progress in $log"
Get-Content $log
