# The module's save-changing rows in a loaded save, Achievements With Mods unticked for the run (any other loaded mod
# then keeps achievements off). Messages from -Msgs through g1r_pipe.py. Restores Mods.ini and the saves afterwards.
param([string]$Msgs = "$PSScriptRoot\save-rows.txt")
$ErrorActionPreference = 'Stop'
$sp = $PSScriptRoot
$lock = 'G:\Modding stuff\testing\game.lock'
foreach ($w in 1..80) { if (-not (Test-Path $lock) -and -not (Get-Process G1R-Win64-Shipping -EA SilentlyContinue)) { break }; Start-Sleep 15 }
if ((Test-Path $lock) -or (Get-Process G1R-Win64-Shipping -EA SilentlyContinue)) { "busy: $(Get-Content $lock -EA SilentlyContinue)"; return }
New-Item $lock -Value "Gothic 1 Remake hub-module-save-rows $(Get-Date -Format s)" | Out-Null
"open windows: $((Get-Process | Where-Object { $_.MainWindowHandle -ne 0 -and $_.MainWindowTitle } | ForEach-Object ProcessName | Sort-Object -Unique) -join ', ')"
. 'G:\Modding stuff\Gothic 1 Remake\Gothic-1-Remake-Cheatmenu\tools\selftest\g1r-bot.ps1'
$saved = "$env:LOCALAPPDATA\G1R\Saved"
$bk = 'G:\Modding stuff\Gothic 1 Remake\save-backups\hubprobe-' + (Get-Date -Format yyyyMMdd-HHmmss)
New-Item -ItemType Directory -Force $bk | Out-Null; Copy-Item "$saved\Mods.ini" $bk; Copy-Item "$saved\SaveGames" "$bk\SaveGames" -Recurse
"backup: $bk"
$log = 'G:\Modding stuff\Trainer App\src\Games\G1R\out\x64\G1R.Module.log'; Remove-Item $log -EA SilentlyContinue
try {
    [IO.File]::WriteAllText("$saved\Mods.ini", ([IO.File]::ReadAllText("$saved\Mods.ini") -replace 'Kandro78-AchievementsWithMods=1', 'Kandro78-AchievementsWithMods=0'))
    "Mods.ini for the run: $((Get-Content "$saved\Mods.ini" | Where-Object { $_ -match '=' }) -join ' ')"
    $start = Get-Date
    Start-Process 'G:\SteamLibrary\steamapps\common\Gothic 1 Remake\G1R-Win64-Shipping.exe'
    foreach ($i in 1..90) { Start-Sleep 1; $p = Get-Process G1R-Win64-Shipping -EA SilentlyContinue | Where-Object MainWindowTitle | Select-Object -First 1; if ($p) { break } }
    if (-not $p) { throw 'no game window after 90 s' }
    $h = $p.Handle; $rest = 45 - ((Get-Date) - $start).TotalSeconds; if ($rest -gt 0) { Start-Sleep $rest }
    python "$sp\g1r_pipe.py" $p.Id inject wait:1 | Out-Null
    foreach ($try in 1..10) { Show-Game; Start-Sleep -Milliseconds 700; if (Test-GameFront $false) { Send-Click 0.161 0.338; 'clicked Continue'; break } }
    Start-Sleep 6
    foreach ($try in 1..6) { Show-Game; Start-Sleep -Milliseconds 500; if (Test-GameFront $false) { Send-Click 0.585 0.675; 'clicked Continue anyway'; break } }
    Start-Sleep 45
    foreach ($try in 1..6) { Show-Game; Start-Sleep -Milliseconds 500; if (Test-GameFront $false) { Send-Key Space; "Space sent at $(Get-Date -Format T)"; break } }
    $ErrorActionPreference = 'Continue'
    python "$sp\g1r_pipe.py" $p.Id "@$Msgs" 2>&1 | ForEach-Object { if ($_ -notmatch '"Type":"hello"') { if ($_.Length -gt 500) { $_.Substring(0, 500) } else { $_ } } }
    $b = Get-Screen; $b.Save("$sp\g1r_saverows.png"); $b.Dispose()
    '-- module log'; Get-Content $log | Where-Object { $_ -notmatch 'call |back from|game time' } | Select-Object -Last 12
    $p.Refresh(); if ($p.HasExited) { "GAME EXITED, exit code 0x$('{0:X}' -f $p.ExitCode)" } else { "game alive, responding $($p.Responding)" }
} catch { "FAILED: $($_.Exception.Message) at line $($_.InvocationInfo.ScriptLineNumber)" }
finally {
    $ErrorActionPreference = 'Continue'
    Get-Process G1R-Win64-Shipping -EA SilentlyContinue | Stop-Process -Force; Start-Sleep 3
    Copy-Item "$bk\Mods.ini" "$saved\Mods.ini" -Force
    "Mods.ini restored: $((Get-FileHash "$saved\Mods.ini").Hash -eq (Get-FileHash "$bk\Mods.ini").Hash)"
    Get-ChildItem "$bk\SaveGames" -File | ForEach-Object { $d = "$saved\SaveGames\$($_.Name)"; if ((Test-Path $d) -and ((Get-FileHash $d).Hash -ne (Get-FileHash $_.FullName).Hash)) { Copy-Item $_.FullName $d -Force; "restored $($_.Name)" } }
    Get-ChildItem "$saved\SaveGames" -File | Where-Object { -not (Test-Path "$bk\SaveGames\$($_.Name)") } | ForEach-Object { "NEW save file (left in place): $($_.Name)" }
    Remove-Item $lock -Force; 'lock removed'
}
