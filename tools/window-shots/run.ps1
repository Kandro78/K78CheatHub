# Pictures of the hub's own window and a check of its texts, off-screen, no game and no settings touched: a copy of the
# Debug build runs with Hook.cs loaded into it (a .NET startup hook), with auto-connect off for every game.
#   .\run.ps1 -Shots 'Vampire Survivors|off|en|1050|1000;Skyrim Special Edition|on|de|800|900'    game|connected?|language|width|height -> out\*.png; a sixth field builds at that width first, then resizes
#   .\run.ps1 -Check en,de,ru -Widths 800,1050    every game: words broken in the middle, texts cut off -> out\check.tsv (about 80 s per language)
param([string]$Shots, [string[]]$Check, [int[]]$Widths = (800, 1050), [string]$Language = 'en')
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot\..\..").Path
$out = "$PSScriptRoot\out"; $hub = "$out\hub"
New-Item -ItemType Directory -Force $hub | Out-Null
Copy-Item "$repo\src\TrainerApp\bin\Debug\net8.0-windows\*" $hub -Include *.dll, *.exe, *.deps.json, *.runtimeconfig.json -Force
$names = [regex]::Matches([IO.File]::ReadAllText("$repo\src\TrainerApp\Games.cs"), '(?m)^\s+new\("([^"]+)", "') | ForEach-Object { $_.Groups[1].Value }
$games = [ordered]@{}; foreach ($n in $names) { $games[$n] = @{ AutoConnect = $false; ActiveToggles = @(); Hotkeys = @{}; Pinned = @(); Presets = @{} } }
[IO.File]::WriteAllText("$hub\settings.json", (@{ Games = $games; Language = $Language; SoundCues = $false } | ConvertTo-Json -Depth 5 -Compress))
D:\dotnet\dotnet.exe build $PSScriptRoot -c Release -o "$out\hook" -v q --nologo
if ($LASTEXITCODE) { throw 'hook build failed' }
Remove-Item "$out\check.tsv", "$out\error.txt" -ErrorAction SilentlyContinue
. "$repo\..\tools\start-hidden-desktop.ps1"
$env:DOTNET_STARTUP_HOOKS = "$out\hook\WindowShots.dll"; $env:SHOT_OUT = $out; $env:SHOTS = $Shots; $env:CHECK = $Check -join ','; $env:CHECK_WIDTHS = $Widths -join ','
try {
    $h = Start-HiddenProcess -FilePath "$hub\K78CheatHub.exe" -WorkingDirectory $hub -NoClipGuard
    while (Get-HiddenJobPids $h) { Start-Sleep -Milliseconds 500 }
    Close-HiddenDesktop $h
}
finally { Remove-Item Env:DOTNET_STARTUP_HOOKS }
if (Test-Path "$out\error.txt") { throw (Get-Content "$out\error.txt" -Raw) }
if ($Check) { Import-Csv "$out\check.tsv" -Delimiter "`t" -Header language, width, game, fault, text | Group-Object width, fault | Select-Object Count, Name }
