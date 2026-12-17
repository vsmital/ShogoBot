# Builds shogobot and zips it for players: out\release\shogobot-<version>.zip, the version from CMakeLists.txt.
#   powershell -File tools\package.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if ((Get-Content (Join-Path $root 'CMakeLists.txt') -Raw) -notmatch 'project\(shogobot VERSION ([\d.]+)') { throw 'no version in CMakeLists.txt' }
$version = $Matches[1]
& cmd /c (Join-Path $root 'tools\build.cmd') | Out-Host
if ($LASTEXITCODE) { throw 'build failed' }
$release = Join-Path $root 'out\release'
$stage = Join-Path $release "shogobot-$version"
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force (Join-Path $stage 'licenses') | Out-Null
foreach ($f in 'build\shogobot-launch.exe', 'build\shogobot.dll', 'package\shogobot.ini.example', 'package\Dedicated server.bat', 'NOTICE.md') {
    Copy-Item (Join-Path $root $f) $stage
}
Copy-Item (Join-Path $root 'LICENSE') (Join-Path $stage 'LICENSE.txt')
Copy-Item (Join-Path $root 'licenses\*') (Join-Path $stage 'licenses')
# Notepad on older Windows needs CRLF.
foreach ($f in 'README.txt', 'shogobot.ini.example') {
    $text = (Get-Content (Join-Path $root "package\$f") -Raw).Replace('@VERSION@', $version) -replace "`r?`n", "`r`n"
    [IO.File]::WriteAllText((Join-Path $stage $f), $text)
}
$zip = "$stage.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path $stage -DestinationPath $zip
Get-ChildItem $stage -Recurse -File | ForEach-Object { '{0,8}  {1}' -f $_.Length, $_.FullName.Substring($stage.Length + 1) }
Write-Output "release: $zip  sha256 $((Get-FileHash $zip).Hash.ToLower())"
