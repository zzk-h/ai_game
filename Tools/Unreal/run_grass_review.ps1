param(
    [ValidateSet('Play','Perf','PerfOff','StudioTest')] [string]$Mode = 'Play',
    [string]$Tag = '',
    [string]$ServerExtra = '',
    [string]$ClientExtra = '',
    [int]$ClientTimeoutSec = 300
)
# P12 grass review runner. Starts our own real UE5.9 dedicated server + game client (loopback only),
# waits for the opt-in FTownMeadowTest harness to finish, then stops only the PIDs it started.
#   Play    : -TownMeadowPlay screenshots (default follow camera + closer follow boom; wind / palette / density)
#   Perf    : -TownMeadowPerf frame-interval measurement (ON: medium 10 s, low 8 s, high 8 s)
#   PerfOff : -TownMeadowPerf -TownMeadowOff baseline (OFF, 10 s)
# Outputs: Saved/Logs/Grass-<Tag>-Server.log, Saved/Logs/Grass-<Tag>-Client.log,
#          Saved/Review/GrassSample/<Tag>_processes.json and copied PNGs under Saved/Review/GrassSample/Play/.
$ErrorActionPreference = "Continue"
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$exe = 'D:\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe'
$proj = Join-Path $root 'AITown.uproject'
$reviewDir = Join-Path $root 'Saved\Review\GrassSample'
$logDir = Join-Path $root 'Saved\Logs'
$shotDir = Join-Path $root 'Saved\Screenshots\WindowsEditor'
if (-not (Test-Path $reviewDir)) { New-Item -ItemType Directory -Force -Path $reviewDir | Out-Null }
if (-not $Tag) { $Tag = "$Mode-$(Get-Date -Format 'HHmmss')" }
$serverLogName = "Grass-$Tag-Server.log"
$clientLogName = "Grass-$Tag-Client.log"
$serverLog = Join-Path $logDir $serverLogName
$clientLog = Join-Path $logDir $clientLogName
$record = Join-Path $reviewDir "$Tag-processes.json"
$existing = Get-Process UnrealEditor -ErrorAction SilentlyContinue
if ($existing) { Write-Output "ABORT: UnrealEditor already running (not ours): $($existing.Id -join ',')"; exit 3 }
if (Test-Path $serverLog) { Remove-Item -LiteralPath $serverLog -Force }
if (Test-Path $clientLog) { Remove-Item -LiteralPath $clientLog -Force }

$serverArgs = @($proj, '/Game/AITown/Maps/L_ToyTown_Residential_v3', '-server', '-port=7777', '-MULTIHOME=127.0.0.1', '-unattended', '-nosplash', '-NoSound', '-NoMessaging', '-NoLiveCoding', '-NoSteam', "-log=$serverLogName")
if ($ServerExtra.Trim()) { $serverArgs += ($ServerExtra.Trim() -split '\s+') }
$server = Start-Process -FilePath $exe -ArgumentList $serverArgs -WorkingDirectory $root -PassThru
Write-Output "server started pid=$($server.Id) tag=$Tag"
$ready = $false
for ($i = 0; $i -lt 150; $i++) {
    Start-Sleep -Milliseconds 1000
    if ($server.HasExited) { break }
    if ((Test-Path $serverLog) -and (Select-String -LiteralPath $serverLog -Pattern 'event=Init plots=6' -Quiet)) { $ready = $true; break }
}
Write-Output "server ready=$ready after ~$i s"
if (-not $ready) {
    if (-not $server.HasExited) { Stop-Process -Id $server.Id -Force -ErrorAction SilentlyContinue }
    @{ serverPid = $server.Id; ready = $false } | ConvertTo-Json | Set-Content -LiteralPath $record
    exit 4
}
Start-Sleep -Seconds 3

$clientArgs = @($proj, '127.0.0.1:7777?Name=GrassObserver', '-game', '-windowed', '-ResX=1280', '-ResY=720', '-nosplash', '-NoSound', '-NoMessaging', '-NoLiveCoding', '-NoSteam', '-log=Grass-Client-window.log', "-log=$clientLogName", '-TownMeadowPlay')
if ($Mode -eq 'Perf') { $clientArgs = ($clientArgs | Where-Object { $_ -ne '-TownMeadowPlay' }) + '-TownMeadowPerf' }
if ($Mode -eq 'PerfOff') { $clientArgs = ($clientArgs | Where-Object { $_ -ne '-TownMeadowPlay' }) + @('-TownMeadowPerf', '-TownMeadowOff') }
if ($Mode -eq 'StudioTest') { $clientArgs = ($clientArgs | Where-Object { $_ -ne '-TownMeadowPlay' }) + @('-TownMeadowStudioTest', '-TownArtStudio') }
if ($ClientExtra.Trim()) { $clientArgs += ($ClientExtra.Trim() -split '\s+') }
# keep only one -log= argument: the second (named client log) wins in UE; drop the window shim
$clientArgs = @($clientArgs | Where-Object { $_ -ne '-log=Grass-Client-window.log' })
$client = Start-Process -FilePath $exe -ArgumentList $clientArgs -WorkingDirectory $root -PassThru
Write-Output "client started pid=$($client.Id) mode=$Mode"
$started = Get-Date
$done = $false
for ($j = 0; $j -lt $ClientTimeoutSec; $j++) {
    Start-Sleep -Milliseconds 1000
    if ($client.HasExited) { $done = $true; break }
    if ((Test-Path $clientLog) -and (Select-String -LiteralPath $clientLog -Pattern 'TownTest\]\[Meadow\] event=HARNESS_EXIT_OK|TownTest\]\[Meadow\] event=FAIL ' -Quiet)) { $done = $true; break }
}
$elapsed = [int]((Get-Date) - $started).TotalSeconds
Write-Output "client done=$done after $elapsed s exited=$($client.HasExited)"
for ($k = 0; $k -lt 16 -and -not $client.HasExited; $k++) { Start-Sleep -Milliseconds 500 }
if (-not $client.HasExited) { Stop-Process -Id $client.Id -Force -ErrorAction SilentlyContinue }
if (-not $server.HasExited) { Stop-Process -Id $server.Id -Force -ErrorAction SilentlyContinue }
Start-Sleep -Milliseconds 800
if (-not $client.HasExited) { try { $null = $client.WaitForExit(3000) } catch {} }
@{ serverPid = $server.Id; clientPid = $client.Id; clientLog = $clientLogName; elapsedSec = $elapsed; clientExited = $client.HasExited } | ConvertTo-Json | Set-Content -LiteralPath $record

if (Test-Path $clientLog) {
    Write-Output "---- meadow log milestones ----"
    Select-String -LiteralPath $clientLog -Pattern '\[Town(Meadow|Test\]\[Meadow)' | Where-Object { $_.Line -match 'event=(HARNESS_|SHOT|FAIL|READY|TUNING_|SCATTER|REBUILT|WIND_APPLIED|COLOR_APPLIED|PERF |CHANNEL_AUDIT|PLAY_|WARM_|IN_TOWN|CLOSE_CAMERA|DISABLED|MI_MISSING|SPECIES_|UNKNOWN|TINT_MI|STUDIO_)' } | ForEach-Object {
        $s = $_.Line
        if ($s.Length -gt 300) { $s = $s.Substring(0, 300) }
        $s
    }
}
if (($Mode -eq 'Play' -or $Mode -eq 'StudioTest') -and (Test-Path $shotDir)) {
    $playDir = Join-Path $reviewDir 'Play'
    if (-not (Test-Path $playDir)) { New-Item -ItemType Directory -Force -Path $playDir | Out-Null }
    $shotPattern = if ($Mode -eq 'StudioTest') { 'Studio_*.png' } else { 'Grass_*.png' }
    $recent = Get-ChildItem $shotDir -Filter $shotPattern -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $started.AddSeconds(-5) }
    foreach ($f in $recent) {
        $name = $f.Name -replace '-(HighRes|HDR|Sequence|Mask)?_?\d+\.png$', '.png'
        if ($name -match '_\d+\.png$') { $name = $name -replace '_\d+\.png$', '.png' }
        $dest = Join-Path $playDir ("{0}_{1}" -f $Tag, $name)
        Copy-Item -LiteralPath $f.FullName -Destination $dest -Force
        Write-Output "shot: $($f.Name) -> $dest"
    }
}
