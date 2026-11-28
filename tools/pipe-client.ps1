# Test client for the trainer module (stands in for the app). Injects if needed, connects to the
# module's pipe, runs the steps and prints what the module sends back.
# Steps: 'send <json>' | 'wait <ms>' | 'probe' (needs a Debug module build).
# Example: .\pipe-client.ps1 -Steps 'send {"Type":"set","CheatId":"god","Value":1}','wait 500','probe'
param(
    [string]$AppDir = (Join-Path $PSScriptRoot '..\src\TrainerApp\bin\Debug\net8.0-windows'),
    [string[]]$Steps = @('probe'),
    [switch]$Quiet  # only print probe/error replies
)
$ErrorActionPreference = 'Stop'
$AppDir = (Resolve-Path $AppDir).Path
$proc = Get-Process Terraria -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $proc) { throw 'Terraria is not running' }

Add-Type -TypeDefinition @'
using System; using System.IO; using System.IO.Pipes; using System.Text; using System.Threading; using System.Collections.Concurrent;
public class TrainerPipe {
    NamedPipeClientStream pipe; StreamWriter w; public ConcurrentQueue<string> Lines = new ConcurrentQueue<string>();
    public TrainerPipe(string name) {
        pipe = new NamedPipeClientStream(".", name, PipeDirection.InOut, PipeOptions.Asynchronous);
        pipe.Connect(15000);
        w = new StreamWriter(pipe, new UTF8Encoding(false)); w.AutoFlush = true;
        var t = new Thread(() => { try { var r = new StreamReader(pipe, new UTF8Encoding(false)); string l; while ((l = r.ReadLine()) != null) Lines.Enqueue(l); } catch (IOException) {} });
        t.IsBackground = true; t.Start();
    }
    public void Send(string json) { w.WriteLine(json); }
    public void Close() { pipe.Dispose(); }
}
'@

$pipeName = "TrainerApp-$($proc.Id)"
[IO.File]::WriteAllLines((Join-Path $AppDir 'inject.txt'), [string[]]@(
    (Join-Path $AppDir 'games\Terraria\Terraria.Module.dll'), 'TrainerModule.Entry', 'Start', $pipeName), (New-Object Text.UTF8Encoding $false))
$out = & (Join-Path $AppDir 'Injector.exe') $proc.Id (Join-Path $AppDir 'Bootstrap.dll')
"injector: $out (exit $LASTEXITCODE)"
if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne 2) { exit 1 }

$c = New-Object TrainerPipe $pipeName
function Drain {
    $l = $null
    while ($c.Lines.TryDequeue([ref]$l)) {
        if ($Quiet -and $l -notmatch '"Type":"(probe|error)"') { continue }
        if ($l -match '"Type":"(hello|state)"') { $l = ($l -replace '"Cheats":\[.*\]', '"Cheats":[...]') }
        "<- $l"
    }
}
Start-Sleep -Milliseconds 500
foreach ($s in $Steps) {
    if ($s -match '^wait (\d+)$') { Start-Sleep -Milliseconds ([int]$Matches[1]); Drain; continue }
    if ($s -eq 'probe') { $s = 'send {"Type":"probe"}' }
    if ($s -match '^send (.+)$') { "-> $($Matches[1])"; $c.Send($Matches[1]); Start-Sleep -Milliseconds 300; Drain; continue }
    throw "bad step: $s"
}
Start-Sleep -Milliseconds 300; Drain
$c.Close()
