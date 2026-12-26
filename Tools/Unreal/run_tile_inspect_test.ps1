param([int]$ClientTimeoutSec = 140)
# P13 tile inspection B (opt-in automated evidence): launches real dedicated server + -game client with
# -TownTileInspect -TownTileInspectTest. The director reads Saved/Review/TileRework/UE_Slice/Survey/inspect_test_script.txt
# and injects key events only through APlayerController::InputKey; the normal controller routes/movement do the rest.
# This runner stops only the PIDs it starts. It never edits gameplay assets or data.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$exe = 'D:\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe'
$proj = Join-Path $root 'AITown.uproject'
$survey = Join-Path $root 'Saved\Review\TileRework\UE_Slice\Survey'
$logDir = Join-Path $root 'Saved\Logs'
$existing = Get-Process UnrealEditor -ErrorAction SilentlyContinue
if ($existing) { throw "UnrealEditor already running (not started by this script): $($existing.Id -join ',')" }
$srvName = 'TownTileInspectTest-Server.log'; $cliName = 'TownTileInspectTest-Client.log'
$srvPath = Join-Path $logDir $srvName; $cliPath = Join-Path $logDir $cliName
foreach ($p in @($srvPath, $cliPath)) { if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force } }
$server = $null; $client = $null
try {
    $srvArgs = @($proj, '/Game/AITown/Maps/L_ToyTown_Residential_v3', '-server', '-port=7777', '-MULTIHOME=127.0.0.1', '-unattended', '-nosplash', '-NoSound', '-NoMessaging', '-NoLiveCoding', '-NoSteam', "-log=$srvName")
    $server = Start-Process -FilePath $exe -ArgumentList $srvArgs -WorkingDirectory $root -PassThru
    Write-Output "inspect-test server pid=$($server.Id)"
    $ready = $false
    for ($i = 0; $i -lt 90; $i++) {
        Start-Sleep -Milliseconds 1000
        if ($server.HasExited) { break }
        if ((Test-Path $srvPath) -and (Select-String -LiteralPath $srvPath -Pattern 'event=Init plots=6' -Quiet)) { $ready = $true; break }
    }
    Write-Output "server ready=$ready after ~$i s"
    if (-not $ready) { throw 'Dedicated server did not become ready' }
    Start-Sleep -Seconds 2
    $cliArgs = @($proj, '127.0.0.1:7777?Name=TileWatchViewer', '-game', '-windowed', '-ResX=1280', '-ResY=720', '-nosplash', '-NoSound', '-NoMessaging', '-NoLiveCoding', '-NoSteam', "-log=$cliName", '-TownTileInspect', '-TownTileInspectTest')
    $client = Start-Process -FilePath $exe -ArgumentList $cliArgs -WorkingDirectory $root -PassThru
    Write-Output "inspect-test client pid=$($client.Id)"
    $finished = $false
    for ($j = 0; $j -lt $ClientTimeoutSec; $j++) {
        Start-Sleep -Milliseconds 1000
        if ((Test-Path $cliPath) -and (Select-String -LiteralPath $cliPath -Pattern 'TownTileInspect event=(TEST_DONE|TEST_TIMEOUT)' -Quiet)) { $finished = $true; break }
        if ($client.HasExited) { break }
    }
    for ($k = 0; $k -lt 20 -and -not $client.HasExited; $k++) { Start-Sleep -Milliseconds 500 }
    Write-Output "inspect test finished=$finished after ~$j s clientExited=$($client.HasExited)"
} finally {
    if ($client -and -not $client.HasExited) { Stop-Process -Id $client.Id -Force -ErrorAction SilentlyContinue }
    if ($server -and -not $server.HasExited) { Stop-Process -Id $server.Id -Force -ErrorAction SilentlyContinue }
    Start-Sleep -Milliseconds 800
    if (Test-Path $cliPath) { Copy-Item -LiteralPath $cliPath -Destination (Join-Path $survey 'InspectTest-Client.log') -Force }
    if (Test-Path $srvPath) { Copy-Item -LiteralPath $srvPath -Destination (Join-Path $survey 'InspectTest-Server.log') -Force }
}
if (Test-Path $cliPath) {
    Select-String -LiteralPath $cliPath -Pattern 'TownTile(Inspect|Rework) event=(READY|MODE_START|INSPECT_READY|VISIBILITY_SWEEP|HUD_SUPPRESSED|TEST_|MOVE_)|\[Town\] (Click|Blocked|Route stopped|\[Shop\]\[Client\])' | ForEach-Object { $s = $_.Line; if ($s.Length -gt 720) { $s = $s.Substring(0, 720) }; $s }
}
