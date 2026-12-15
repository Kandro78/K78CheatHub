# Copies what the IL2CPP family builds and tests against from the games into the git-ignored lib\il2cpp\<Game>\:
# BepInEx's .NET 6 runtime (dotnet\), BepInEx\core\*.dll and BepInEx\interop\*.dll, plus snapshot.txt with the counts,
# GameAssembly.dll's file version and the SHA-256 of global-metadata.dat. Only reads the game folders.
param([string[]]$SteamCommon = @('G:\SteamLibrary\steamapps\common', 'F:\SteamLibrary\steamapps\common'), [string[]]$Games = @('Vampire Survivors', 'Vampire Crawlers', 'Tainted Grail FoA'))
$ErrorActionPreference = 'Stop'
$lib = Join-Path $PSScriptRoot '..\lib\il2cpp'

foreach ($game in $Games) {
    # the games sit in different Steam libraries (VS and VC on F:, TG on G: since 2026-12)
    $src = $SteamCommon | ForEach-Object { Join-Path $_ $game } | Where-Object { Test-Path (Join-Path $_ 'dotnet\coreclr.dll') } | Select-Object -First 1
    if (-not $src) { $src = Join-Path $SteamCommon[0] $game }
    $dst = Join-Path $lib $game
    if (-not (Test-Path (Join-Path $src 'dotnet\coreclr.dll'))) { throw "$src has no dotnet\coreclr.dll; snapshot of $game left as it was" }
    if (Test-Path $dst) { Remove-Item $dst -Recurse -Force }
    $counts = [ordered]@{}
    foreach ($part in @(@('dotnet', 'dotnet', '*'), @('core', 'BepInEx\core', '*.dll'), @('interop', 'BepInEx\interop', '*.dll'))) {
        $to = New-Item -ItemType Directory -Force (Join-Path $dst $part[0])
        $files = Get-ChildItem (Join-Path $src $part[1]) -Filter $part[2] -File
        # stamped now: copies keep the game's mtimes, older than the last build, and MSBuild then skipped the rebuild (2026-12-15)
        $files | Copy-Item -Destination $to -PassThru | ForEach-Object { $_.LastWriteTime = Get-Date }
        $counts[$part[0]] = $files.Count
    }
    # GameAssembly.dll carries no version resource in either game, so the size and hash stand in for it.
    $gaFile = Get-Item (Join-Path $src 'GameAssembly.dll')
    $ga = "file version '$($gaFile.VersionInfo.FileVersion)', size $($gaFile.Length), sha256 $((Get-FileHash $gaFile -Algorithm SHA256).Hash)"
    $meta = (Get-FileHash (Join-Path $src "$((Get-Item (Join-Path $src '*.exe') -Exclude 'UnityCrashHandler*' | Where-Object { Test-Path (Join-Path $src "$($_.BaseName)_Data") } | Select-Object -First 1).BaseName)_Data\il2cpp_data\Metadata\global-metadata.dat") -Algorithm SHA256).Hash
    $lines = @("game $game", "date $(Get-Date -Format 'yyyy-MM-dd HH:mm')") + ($counts.GetEnumerator() | ForEach-Object { "$($_.Key) $($_.Value)" }) +
        @("GameAssembly.dll $ga", "global-metadata.dat sha256 $meta")
    Set-Content (Join-Path $dst 'snapshot.txt') $lines -Encoding utf8
    Write-Output "== $game"; $lines | Write-Output
}
