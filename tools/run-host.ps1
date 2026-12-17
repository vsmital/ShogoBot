# A game hosted by a real client (its built-in server) with bots, through the game's own host wizard, whose
# pages this script confirms; closed by pid, log kept.
#   powershell -File tools\run-host.ps1 -Name host -Map OF_NIGHT -Seconds 60 [-Bots 4] [-Skill 3] [-Shots 3]
# The client rewrites its config, so it runs from a disposable copy of the game in out\game (windowed), never the install.
param(
    [string]$Name = 'host',
    [string[]]$Map = @('OF_NIGHT'), # several maps rotate at -EndFrags
    [int]$EndFrags = 25,
    [int]$EndMinutes = 0, # end by time instead
    [int]$Bots = 4,
    [string]$Skill = '3',
    [int]$Seconds = 60,
    [int]$Shots = 0,
    [string]$Size = '800x600', # client window or screen
    [int]$UpdateRate = 0 # 0: the copy's own setting
)
$root = Split-Path -Parent $PSScriptRoot
$game = Join-Path $root 'out\game'
if (-not (Test-Path (Join-Path $game 'Client.exe'))) { throw "copy the game folder to $game first" }
$dir = Join-Path $root ("out\runs\{0}-{1}" -f (Get-Date -Format 'yyyyMMdd-HHmmss'), $Name)
New-Item -ItemType Directory -Force $dir | Out-Null
$log = Join-Path $env:LOCALAPPDATA 'shogobot\shogobot.log'
if (Test-Path $log) { Remove-Item $log }
$largs = @('--game', $game, '--bots', $Bots, '--skill', $Skill,
    '+NetHost', '1', '+NetPort', '27888', '+NetService', '0', '+NetPlayerName', 'Human', '+NetMech', '0', '+NetGameType', '1',
    '+NetGameEnd', $(if ($EndMinutes) { 2 } else { 1 }), '+NetEndFrags', $EndFrags, '+NetEndTime', $EndMinutes, '+NetMaxPlayers', '16', '+NetNumLevels', $Map.Count)
for ($i = 0; $i -lt $Map.Count; $i++) { $largs += "+NetLevel$i", "Worlds\Multi\$($Map[$i])" }
if ($UpdateRate) { $largs += '+UpdateRate', $UpdateRate }
$largs += '+HaveSettingInfo', '1', '+DontDisplaySettingsDialog', '1', '+DisableMovies', '1', '+screenwidth', $Size.Split('x')[0], '+screenheight', $Size.Split('x')[1], '+screendepth', '16'
$l = Start-Process -FilePath (Join-Path $root 'build\shogobot-launch.exe') -ArgumentList $largs -PassThru
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Text; using System.Collections.Generic; using System.Runtime.InteropServices;
public static class SbWin {
    [StructLayout(LayoutKind.Sequential)] public struct R { public int L, T, Rt, B; }
    delegate bool Each(IntPtr h, IntPtr p);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
    [DllImport("user32.dll")] static extern bool EnumWindows(Each f, IntPtr p);
    [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h, Each f, IntPtr p);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    // Presses the "Next"/"Finish" button of the process's visible dialog; the dialog's buttons, or null without a dialog.
    public static string Confirm(uint pid) {
        string seen = null; IntPtr button = IntPtr.Zero;
        EnumWindows((h, p) => {
            uint owner; GetWindowThreadProcessId(h, out owner);
            var cls = new StringBuilder(64); GetClassName(h, cls, 64);
            if (owner != pid || !IsWindowVisible(h) || cls.ToString() != "#32770") return true;
            var title = new StringBuilder(128); GetWindowText(h, title, 128); seen = title + ":";
            EnumChildWindows(h, (c, q) => {
                var k = new StringBuilder(64); GetClassName(c, k, 64);
                if (k.ToString() != "Button" || !IsWindowVisible(c)) return true;
                var s = new StringBuilder(128); GetWindowText(c, s, 128); string n = s.ToString().Replace("&", "");
                seen += " [" + n + "]";
                if (n.StartsWith("Next") || n.StartsWith("Finish")) button = c;
                return true;
            }, IntPtr.Zero);
            return true;
        }, IntPtr.Zero);
        if (button != IntPtr.Zero) PostMessage(button, 0xF5, IntPtr.Zero, IntPtr.Zero); // BM_CLICK
        return seen;
    }
}
'@
Start-Sleep -Seconds 2
$client = Get-CimInstance Win32_Process -Filter "ParentProcessId=$($l.Id) and Name='Client.exe'" | ForEach-Object { Get-Process -Id $_.ProcessId }
for ($i = 0; $i -lt 10 -and $client; $i++) {
    $page = [SbWin]::Confirm($client.Id)
    if (-not $page) { break }
    Write-Output "wizard $page"
    Start-Sleep -Milliseconds 700
}
for ($i = 0; $i -lt [Math]::Max($Shots, 1); $i++) {
    Start-Sleep -Seconds ($Seconds / [Math]::Max($Shots, 1))
    if (-not $client) { Write-Output 'no client'; break }
    $client.Refresh()
    if ($client.HasExited) { Write-Output "client exited"; break }
    if ($Shots -and $client.MainWindowHandle -ne 0) {
        $r = New-Object SbWin+R; [SbWin]::GetWindowRect($client.MainWindowHandle, [ref]$r) | Out-Null
        $bmp = New-Object Drawing.Bitmap ($r.Rt - $r.L), ($r.B - $r.T)
        $g = [Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen($r.L, $r.T, 0, 0, $bmp.Size); $g.Dispose()
        $bmp.Save((Join-Path $dir "$i.png"))
    }
}
if ($client -and -not $client.HasExited) { Write-Output "client window: '$($client.MainWindowTitle)'"; Stop-Process -Id $client.Id -Force }
Start-Sleep -Milliseconds 500
if (-not $l.HasExited) { Stop-Process -Id $l.Id -Force -ErrorAction SilentlyContinue }
if (Test-Path $log) { Copy-Item $log $dir }
Write-Output "run dir: $dir"
