param([int]$ClientTimeoutSec = 120)
# P13 tile inspection A: real UE dedicated server + real -game client, client-only -TownTileSurvey.
# Captures Saved/Review/TileRework/UE_Slice/Survey/Town_TilesOnly_Panorama.png via UE HighResScreenshot (3072x2720).
# Stops only the two PIDs this script starts. Does not touch map/assets/gameplay/server rules.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$exe = 'D:\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe'
$proj = Join-Path $root 'AITown.uproject'
$survey = Join-Path $root 'Saved\Review\TileRework\UE_Slice\Survey'
$logDir = Join-Path $root 'Saved\Logs'
New-Item -ItemType Directory -Force -Path $survey | Out-Null
$existing = Get-Process UnrealEditor -ErrorAction SilentlyContinue
if ($existing) { throw "UnrealEditor already running (not started by this script): $($existing.Id -join ',')" }
$srvName = 'TownTileSurvey-Server.log'; $cliName = 'TownTileSurvey-Client.log'
$srvPath = Join-Path $logDir $srvName; $cliPath = Join-Path $logDir $cliName
foreach ($p in @($srvPath, $cliPath)) { if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force } }
$png = Join-Path $survey 'Town_TilesOnly_Panorama.png'
$server = $null; $client = $null
try {
    $srvArgs = @($proj, '/Game/AITown/Maps/L_ToyTown_Residential_v3', '-server', '-port=7777', '-MULTIHOME=127.0.0.1', '-unattended', '-nosplash', '-NoSound', '-NoMessaging', '-NoLiveCoding', '-NoSteam', "-log=$srvName")
    $server = Start-Process -FilePath $exe -ArgumentList $srvArgs -WorkingDirectory $root -PassThru
    Write-Output "survey server pid=$($server.Id)"
    $ready = $false
    for ($i = 0; $i -lt 90; $i++) {
        Start-Sleep -Milliseconds 1000
        if ($server.HasExited) { break }
        if ((Test-Path $srvPath) -and (Select-String -LiteralPath $srvPath -Pattern 'event=Init plots=6' -Quiet)) { $ready = $true; break }
    }
    Write-Output "server ready=$ready after ~$i s"
    if (-not $ready) { throw 'Dedicated server did not become ready' }
    Start-Sleep -Seconds 2
    $cliArgs = @($proj, '127.0.0.1:7777?Name=TileSurvey', '-game', '-windowed', '-ResX=1280', '-ResY=720', '-nosplash', '-NoSound', '-NoMessaging', '-NoLiveCoding', '-NoSteam', "-log=$cliName", '-TownTileSurvey')
    $client = Start-Process -FilePath $exe -ArgumentList $cliArgs -WorkingDirectory $root -PassThru
    Write-Output "survey client pid=$($client.Id)"
    $finished = $false
    for ($j = 0; $j -lt $ClientTimeoutSec; $j++) {
        Start-Sleep -Milliseconds 1000
        if ((Test-Path $cliPath) -and (Select-String -LiteralPath $cliPath -Pattern 'TownTileSurvey event=(DONE|FAILED)' -Quiet)) { $finished = $true; break }
        if ($client.HasExited) { break }
    }
    for ($k = 0; $k -lt 20 -and -not $client.HasExited; $k++) { Start-Sleep -Milliseconds 500 }
    Write-Output "survey done=$finished after ~$j s clientExited=$($client.HasExited)"
} finally {
    if ($client -and -not $client.HasExited) { Stop-Process -Id $client.Id -Force -ErrorAction SilentlyContinue }
    if ($server -and -not $server.HasExited) { Stop-Process -Id $server.Id -Force -ErrorAction SilentlyContinue }
    Start-Sleep -Milliseconds 800
    foreach ($n in @($srvName, $cliName)) { $src = Join-Path $logDir $n; if (Test-Path $src) { Copy-Item -LiteralPath $src -Destination (Join-Path $survey $n) -Force } }
}
if (-not (Test-Path $png)) { throw "Missing survey PNG: $png" }
Select-String -LiteralPath $cliPath -Pattern 'TownTile(Survey|Inspect|Rework) event=(READY|CAMERA_READY|CAPTURE_REQUESTED|CAPTURE_SAVED|DONE|FAILED)' | ForEach-Object { $_.Line }
Get-Item -LiteralPath $png | Select-Object FullName, Length, LastWriteTime
