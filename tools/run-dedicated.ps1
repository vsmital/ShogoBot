# Run ShogoSrv.exe with shogobot for a fixed time, close it by pid, keep the log and the server's config.
#   powershell -File tools\run-dedicated.ps1 -Name smoke -Map OF_NIGHT -Seconds 25 [-Bots 4]
# The config is written under out\runs, never in the game folder; GameSpy and web registration are off.
param(
    [string]$Name = 'dedicated',
    [string[]]$Map = @('OF_NIGHT'), # several maps rotate at -EndFrags
    [int]$EndFrags = 25,
    [int]$Bots = 0,
    [string]$Skill = '3', # or a list taken in turn: 1,5
    [string]$RunSpeed = '1.3', # the server's stock value; the game's host menu starts at 1.0
    [int]$Seconds = 25
)
$root = Split-Path -Parent $PSScriptRoot
$dir = Join-Path $root ("out\runs\{0}-{1}" -f (Get-Date -Format 'yyyyMMdd-HHmmss'), $Name)
New-Item -ItemType Directory -Force $dir | Out-Null
$cfg = Join-Path $dir 'server.cfg'
@"
"ServerName" "shogobot test"
"GameType" "1"
"EndType" "3"
"EndFrags" "$EndFrags"
"EndTime" "15"
"MaxPlayers" "16"
"UseGameSpy" "0"
"ServerReg" "0"
"WebRegUpdate" "0"
"DashGoInfo" "1"
"ServiceName" "Internet TCP/IP"
"NetService" "0"
"UpdateInfo" "1"
"NumRezFiles" "0"
"NumLevels" "$($Map.Count)"
$(($Map | ForEach-Object { $i = 0 } { "`"Level$i`" `"Worlds\Multi\$_`""; $i++ }) -join "`r`n")
"RunSpeed" "$RunSpeed"
"WorldTimeSpeed" "-1"
"@ | Out-File $cfg -Encoding ascii
$log = Join-Path $env:LOCALAPPDATA 'shogobot\shogobot.log'
if (Test-Path $log) { Remove-Item $log }
$l = Start-Process -FilePath (Join-Path $root 'build\shogobot-launch.exe') -ArgumentList @('--dedicated', '--bots', $Bots, '--skill', $Skill, '-config', $cfg, '-go') -PassThru
Start-Sleep -Seconds $Seconds
foreach ($k in @(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($l.Id) and Name='ShogoSrv.exe'")) {
    $p = Get-Process -Id $k.ProcessId
    Write-Output "window: '$($p.MainWindowTitle)'"
    Stop-Process -Id $k.ProcessId -Force
}
Start-Sleep -Milliseconds 500
if (-not $l.HasExited) { Stop-Process -Id $l.Id -Force -ErrorAction SilentlyContinue }
if (Test-Path $log) { Copy-Item $log $dir }
Write-Output "run dir: $dir"
