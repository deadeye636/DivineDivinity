# Fetches the reference projects from docs/sources.md at their reviewed commit into references/.
# For reading only: nothing is built or run. Existing folders are left untouched.
param([switch]$IncludeDivEdit)

$ErrorActionPreference = 'Stop'
$target = Join-Path (Split-Path $PSScriptRoot -Parent) 'references'

$projects = @(
    @{ Repo = 'vvoland/opendivine';              Commit = '1ddac13735181a48ba51cb0e9bedd41c36c43373' }
    @{ Repo = 'usernameak/div_slashopt';         Commit = '72c3e6f93fdc59ae1449946998b8338092e7f2ca' }
    @{ Repo = 'sormy/ddcmpa';                    Commit = 'aa38d1b625e870fe622e1ba76b92f679ad5b19dc' }
    @{ Repo = 'Raan/DivineDivinity_StoryEditor'; Commit = 'bf761eac3a755fc9796b4591a1e11e4e5977bb92' }
    @{ Repo = 'higesho/divinedivinity-ja';       Commit = 'b3e1d4c3883becf70fcef8691b4f1c76be11c7aa' }
)
if ($IncludeDivEdit) {
    $projects += @{ Repo = 'Raan/DivEdit'; Commit = '40c4678d56f59b31389d5693bf65bb191ebf5c26' }
}

function Invoke-Git {
    git @args
    if ($LASTEXITCODE -ne 0) { throw "git $($args -join ' ') failed" }
}

New-Item -ItemType Directory -Force $target | Out-Null
foreach ($project in $projects) {
    $folder = Join-Path $target ($project.Repo -split '/')[1]
    if (Test-Path $folder) {
        $head = if (Test-Path (Join-Path $folder '.git')) { git -C $folder rev-parse --verify -q HEAD }
        if ($head -eq $project.Commit) { Write-Host "present: $($project.Repo)" }
        else { Write-Warning "$folder is not at the expected commit. Check it, then delete and fetch again." }
        continue
    }
    Invoke-Git init -q $folder
    Invoke-Git '-C' $folder fetch -q --depth 1 "https://github.com/$($project.Repo).git" $project.Commit
    Invoke-Git '-C' $folder '-c' advice.detachedHead=false checkout -q FETCH_HEAD
    Write-Host "fetched: $($project.Repo)"
}
