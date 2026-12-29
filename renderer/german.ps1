# Makes a German game in game/work_de: the GOG version with texts and voices of the German CD version. The originals stay as they
# are. Afterwards: build.ps1 -Install -Game work_de. Savegames in work_de survive if the script runs again with -Force.
param([switch]$Force)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$gog = Join-Path $root 'game\original'
$cd = Join-Path $root 'game\original_cd\installed'
$target = Join-Path $root 'game\work_de'
foreach ($needed in (Join-Path $gog 'div.exe'), (Join-Path $cd 'localizations\german\text.cmp'), (Join-Path $cd 'dat\German\itemgen.cmp')) {
    if (-not (Test-Path $needed)) { throw "$needed is missing" }
}
if ((Test-Path $target) -and -not $Force) { throw "$target exists already, use -Force to overwrite its program and data files" }

# /E without /PURGE: nothing that exists only in the target gets deleted.
robocopy $gog $target /E /XD (Join-Path $gog 'savegames') /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw "copying failed ($LASTEXITCODE)" }
New-Item -ItemType Directory -Force (Join-Path $target 'savegames') | Out-Null
foreach ($part in 'localizations\german', 'dat\German') {
    robocopy (Join-Path $cd $part) (Join-Path $target $part) /E /A-:R /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "copying failed ($LASTEXITCODE)" }
}
# The conversations of the CD are older than the program. Two lines of the conversation with the cattle thief in prison lack the condition
# that the hero is a prisoner too, switch 4224 (docs/original-engine.md). Each change gives the place, the bytes replaced there and the new numbers.
$changes = @(@(136176, 4, @(1, 4224)), @(136024, 8, @(2, 75, 4224)))   # from back to front, so the places stay right
foreach ($voice in 'male', 'female') {
    $file = Join-Path $target "localizations\german\$voice\dialogs.div"
    if ((Get-FileHash $file).Hash -ne 'D20BC997611D92B30405D457DB4F3503E2DED013AA4DF7243AED1D74712E7003') {
        Write-Warning "$file is an unknown version, its conversations stay as they are"
        continue
    }
    $bytes = [Collections.Generic.List[byte]][IO.File]::ReadAllBytes($file)
    foreach ($change in $changes) {
        $bytes.RemoveRange($change[0], $change[1])
        $bytes.InsertRange($change[0], [byte[]]($change[2] | ForEach-Object { [BitConverter]::GetBytes([int]$_) }))
    }
    [IO.File]::WriteAllBytes($file, $bytes.ToArray())
    if ((Get-FileHash $file).Hash -ne 'B47ECDD1134DF1B37EF5523D98F578F42F74C94BE519470855CBC080D0ED610F') { throw "changing $file failed" }
}
# The CD version has no hints yet, these stay English.
Copy-Item (Join-Path $gog 'localizations\english\hints.txt') (Join-Path $target 'localizations\german')
$config = Join-Path $target 'config.lcl'
[IO.File]::WriteAllText($config, ([IO.File]::ReadAllText($config) -replace '(?m)^language \d+', 'language 2'))
Write-Host "German game ready in $target"
exit 0
