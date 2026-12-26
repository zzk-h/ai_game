# P13 tile inspection B: launch a fresh local dedicated server + interactive clean-screen client and LEAVE THEM RUNNING.
# Client flags: -TownTileInspect only. Grass/meadow+tint, buildings, trees/rocks, old grain/crops, NPCs and the regular
# Slate HUD are hidden on this client only. The real reworked ground, local player Pawn, follow camera, raw-tile
# collision, input bindings and all server logic remain active. Exit the client window (or stop the two recorded PIDs)
# to end; a normal launch (no -TownTileInspect) restores the regular game presentation.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$exe = 'D:\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe'
$proj = Join-Path $root 'AITown.uproject'
$survey = Join-Path $root 'Saved\Review\TileRework\UE_Slice\Survey'
$logDir = Join-Path $root 'Saved\Logs'
New-Item -ItemType Directory -Force -Path $survey | Out-Null
$existing = Get-Process UnrealEditor -ErrorAction SilentlyContinue
if ($existing) { throw "UnrealEditor already running (not started by this script): $($existing.Id -join ',')" }
$srvName = 'TownTileInspect-Server.log'; $cliName = 'TownTileInspect-Client.log'
$srvPath = Join-Path $logDir $srvName; $cliPath = Join-Path $logDir $cliName
foreach ($p in @($srvPath, $cliPath)) { if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force } }
$server = $null; $client = $null
$srvArgs = @($proj, '/Game/AITown/Maps/L_ToyTown_Residential_v3', '-server', '-port=7777', '-MULTIHOME=127.0.0.1', '-unattended', '-nosplash', '-NoSound', '-NoMessaging', '-NoLiveCoding', '-NoSteam', "-log=$srvName")
$server = Start-Process -FilePath $exe -ArgumentList $srvArgs -WorkingDirectory $root -PassThru
Write-Output "inspect server started pid=$($server.Id)"
$ready = $false
for ($i = 0; $i -lt 90; $i++) {
    Start-Sleep -Milliseconds 1000
    if ($server.HasExited) { break }
    if ((Test-Path $srvPath) -and (Select-String -LiteralPath $srvPath -Pattern 'event=Init plots=6' -Quiet)) { $ready = $true; break }
}
Write-Output "server ready=$ready after ~$i s"
if (-not $ready) { if (-not $server.HasExited) { Stop-Process -Id $server.Id -Force -ErrorAction SilentlyContinue }; throw 'Dedicated server did not become ready' }
Start-Sleep -Seconds 2
$cliArgs = @($proj, '127.0.0.1:7777?Name=TileWatchViewer', '-game', '-windowed', '-ResX=1280', '-ResY=720', '-nosplash', '-NoSound', '-NoMessaging', '-NoLiveCoding', '-NoSteam', "-log=$cliName", '-TownTileInspect')
$client = Start-Process -FilePath $exe -ArgumentList $cliArgs -WorkingDirectory $root -PassThru
Write-Output "inspect client started pid=$($client.Id)"
$ready2 = $false
for ($j = 0; $j -lt 90; $j++) {
    Start-Sleep -Milliseconds 1000
    if ($client.HasExited) { break }
    if ((Test-Path $cliPath) -and (Select-String -LiteralPath $cliPath -Pattern 'TownTileInspect event=INSPECT_READY' -Quiet)) { $ready2 = $true; break }
}
Write-Output "inspect client ready=$ready2 after ~$j s exited=$($client.HasExited)"
if (-not $ready2) { throw 'Inspect client did not reach INSPECT_READY (see Saved/Logs logs)' }
foreach ($n in @($srvName, $cliName)) { Copy-Item -LiteralPath (Join-Path $logDir $n) -Destination (Join-Path $survey $n) -Force }
$record = [ordered]@{ mode = 'TownTileInspect'; openedAt = (Get-Date).ToString('o'); serverPid = $server.Id; clientPid = $client.Id; serverLog = $srvName; clientLog = $cliName; flags = '-TownTileInspect'; autoLoginAccount = 'TileWatch'; viewport = '1280x720 windowed'; ready = $ready2; hud = 'suppressed'; grass = 'hidden locally'; nonGround = 'hidden locally'; npc = 'hidden locally'; player = 'visible and interactive'; note = 'Keep both processes alive for Lead acceptance. Normal launch without -TownTileInspect restores grass/buildings/NPC/HUD.' }
$record | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $survey 'live-pids.json') -Encoding UTF8
Select-String -LiteralPath $cliPath -Pattern 'TownTile(Inspect|Rework) event=(READY|MODE_START|INSPECT_READY|VISIBILITY_SWEEP|HUD_SUPPRESSED|AUTOLOGIN)' | Select-Object -Last 8 | ForEach-Object { $_.Line }
Write-Output "Recorded $((Join-Path $survey 'live-pids.json'))"
