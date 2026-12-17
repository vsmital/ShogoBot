# A dedicated server (with shogobot) and one real client joining it on loopback; both closed by pid, log kept.
#   powershell -File tools\run-pair.ps1 -Name join -Map OF_NIGHT -Seconds 40 [-Bots 4] [-Shots 3]
# The client rewrites its config, so it runs from a disposable copy of the game in out\game (windowed), never the install.
param(
    [string]$Name = 'pair',
    [string]$Map = 'OF_NIGHT',
    [int]$Seconds = 40,
    [int]$Port = 27888,
    [int]$Bots = 0,
    [int]$Shots = 0
)
$root = Split-Path -Parent $PSScriptRoot
$game = Join-Path $root 'out\game'
if (-not (Test-Path (Join-Path $game 'Client.exe'))) { throw "copy the game folder to $game first" }
$server = Start-Process powershell -ArgumentList @('-NoProfile', '-File', (Join-Path $PSScriptRoot 'run-dedicated.ps1'), '-Name', $Name,
    '-Map', $Map, '-Seconds', ($Seconds + 8), '-Bots', $Bots) -PassThru -WindowStyle Hidden -RedirectStandardOutput (Join-Path $root 'out\pair-server.txt')
Start-Sleep -Seconds 6
$cargs = '-windowtitle "Shogo" -rez SHOGO.REZ -rez SOUND.REZ +multiplayer 1 +Connect 127.0.0.1:{0} +NetPlayerName Human ' -f $Port
$cargs += '+HaveSettingInfo 1 +DontDisplaySettingsDialog 1 +DontDisplayNoSessions 1 +DisableMovies 1 +screenwidth 800 +screenheight 600 +screendepth 16'
$client = Start-Process -FilePath (Join-Path $game 'Client.exe') -WorkingDirectory $game -ArgumentList $cargs -PassThru
if ($Shots) {
    Add-Type -AssemblyName System.Drawing
    Add-Type 'using System; using System.Runtime.InteropServices; public static class SbWin { [StructLayout(LayoutKind.Sequential)] public struct R { public int L, T, Rt, B; } [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r); }'
}
for ($i = 0; $i -lt [Math]::Max($Shots, 1); $i++) {
    Start-Sleep -Seconds ($Seconds / [Math]::Max($Shots, 1))
    $client.Refresh()
    if ($client.HasExited) { Write-Output "client exited, code $($client.ExitCode)"; break }
    if ($Shots -and $client.MainWindowHandle -ne 0) {
        $r = New-Object SbWin+R; [SbWin]::GetWindowRect($client.MainWindowHandle, [ref]$r) | Out-Null
        $bmp = New-Object Drawing.Bitmap ($r.Rt - $r.L), ($r.B - $r.T)
        $g = [Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen($r.L, $r.T, 0, 0, $bmp.Size); $g.Dispose()
        $bmp.Save((Join-Path $root "out\$Name-$i.png")); Write-Output "out\$Name-$i.png"
    }
}
Write-Output "client window: '$($client.MainWindowTitle)'"
if (-not $client.HasExited) { Stop-Process -Id $client.Id -Force }
$server.WaitForExit(20000) | Out-Null
Get-Content (Join-Path $root 'out\pair-server.txt')
