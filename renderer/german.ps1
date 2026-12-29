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
# The conversations of the CD are older than the program. In seven of them conditions, effects or links are missing or too many, so that the
# hero could not join the thieves guild, for example. They get those of the English version, the German texts stay (docs/original-engine.md).
# Each change gives the place, the bytes replaced there and the new numbers, from back to front, so that the places stay right.
$changes = @(
    @(604240, 12, @(3, 32, 33, 131)),                                          # Yoram: a question ends when Mardaneus is cured
    @(447360, 12, @(1, 379)),                                                  # Rob: the bottle is enough for the second test
    @(327912, 12, @(1, 8122)),                                                 # Lieutenant Robin: does not leave too early
    # Lain: answers and offers the key. Not quite as in English: one link more (1, 5570597), as his own line is offered as an answer
    # there, and who declines can still ask again.
    @(307184, 28, @(5, 1, 5570595, 5, 5570597, 6, 5570592, 1, 5570597, 3, 5570597)),
    @(307092, 4, @(1)),                                                        # Lain: declining ends the conversation
    @(286088, 4, @(1, 6022)),                                                  # Kelp Dunatrim: tells about Sir Patrick
    @(137448, 20, @(3, 1, 2162699, 3, 2162701, 6, 2162692)),                   # Dorian: is accused only once, three places
    @(137360, 28, @(4, 1, 2162700, 1, 2162700, 3, 2162702, 6, 2162692)),
    @(136796, 4, @(2, 75, 498)),
    @(136176, 4, @(1, 4224)), @(136024, 8, @(2, 75, 4224)))                    # Dorian in prison: only for a hero who is a prisoner too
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
    if ((Get-FileHash $file).Hash -ne '440B4CD8637507B7979E5358F71419868D3D9440436217217E3B99E4163F5F0F') { throw "changing $file failed" }
}
# The CD version has no hints for the loading screen, so there are some of our own. The game wants one byte per character and an end after
# every line, else the last letter is missing.
$hints = Get-Content (Join-Path $PSScriptRoot 'german-hints.txt') -Encoding utf8 | Where-Object { $_ }
[IO.File]::WriteAllText((Join-Path $target 'localizations\german\hints.txt'), (($hints -join "`r`n") + "`r`n"), [Text.Encoding]::Latin1)
$config = Join-Path $target 'config.lcl'
[IO.File]::WriteAllText($config, ([IO.File]::ReadAllText($config) -replace '(?m)^language \d+', 'language 2'))
Write-Host "German game ready in $target"
exit 0
