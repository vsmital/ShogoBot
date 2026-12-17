# Roaming check: bots that do not shoot, one dedicated run per on-foot map, then a summary per map.
#   powershell -File tools\run-roam.ps1 [-Seconds 120] [-Bots 6] [-Maps NIGHT,SEC1]
param([string]$RunSpeed = '1.3', [int]$Seconds = 120, [int]$Bots = 6, [string[]]$Maps = @('COMM2','IKARI','LOST_CAT','MADSKILLZ','MIDNIGHT','NIGHT','NIZCORPSES','QUAKER','RESEARCH','SEC1','THERMAL','UNDERGROUND'))
$root = Split-Path -Parent $PSScriptRoot
$env:SHOGOBOT_NOFIGHT = '1'
foreach ($m in ($Maps -split ',')) {
    & (Join-Path $root 'tools\run-dedicated.ps1') -Name "roam-$m" -Map "OF_$m" -Seconds $Seconds -Bots $Bots -RunSpeed $RunSpeed | Out-Null
    Start-Sleep -Seconds 2   # let the server release its port
    $dir = (Get-ChildItem (Join-Path $root 'out\runs') -Directory -Filter "*-roam-$m" | Sort-Object Name | Select-Object -Last 1).FullName
    $log = Get-Content (Join-Path $dir 'shogobot.log')
    $sum = @{ goals = 0; replans = 0; stuck = 0; rides = 0; climbs = 0 }
    $last = @{}
    foreach ($l in ($log | Select-String "bots: '(\w+)' pos .*goals (\d+), replans (\d+), stuck (\d+), rides (\d+), climbs (\d+)")) { $last[$l.Matches[0].Groups[1].Value] = $l.Matches[0].Groups }
    foreach ($g in $last.Values) { $sum.goals += [int]$g[2].Value; $sum.replans += [int]$g[3].Value; $sum.stuck += [int]$g[4].Value; $sum.rides += [int]$g[5].Value; $sum.climbs += [int]$g[6].Value }
    $deaths = @($log | Select-String 'player state 2').Count
    $idle = @($log | Select-String -CaseSensitive 'IDLE').Count
    $wedged = @($log | Select-String -CaseSensitive 'WEDGED').Count
    '{0,-12} goals {1,4}  given up {2,3}  stuck {3,2}  idle {4,2}  deaths {5,2}  rides {6,2}  climbs {7,2}  wedged {8}' -f $m, $sum.goals, $sum.replans, $sum.stuck, $idle, $deaths, $sum.rides, $sum.climbs, $wedged
}
Remove-Item Env:SHOGOBOT_NOFIGHT
