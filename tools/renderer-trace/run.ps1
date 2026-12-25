# Starts the game in game/work with the compatibility mode it needs for 16-bit colour on current Windows.
# The mode is set for this process only; without it the software renderer exits right after the start.
$work = Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) 'game\work'
$previous = $env:__COMPAT_LAYER
$env:__COMPAT_LAYER = 'DWM8And16BitMitigation'
try { Start-Process (Join-Path $work 'div.exe') -WorkingDirectory $work }
finally { $env:__COMPAT_LAYER = $previous }
