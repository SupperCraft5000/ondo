<#
.SYNOPSIS
    Makes one update file with Ondo and the community firmware. The easiest way is a double click on "Make Full Update.cmd".
    Downloads the firmware from its official source and checks it. The result is signed like every other update.
.PARAMETER NoWindow
    Do not show the finished file in the Explorer.
#>
param([switch]$NoWindow)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'firmware.ps1')
$fassung = (Get-Content (Join-Path $PSScriptRoot 'VERSION') -Raw).Trim()
# Signed header and Ondo, that is the beginning of the file. The firmware follows.
$anfang = Join-Path $PSScriptRoot 'build\full-update.head'
if (-not (Test-Path $anfang)) { throw 'Run .\build.ps1 first' }
$soll = (Get-Content "$anfang.sha256" -Raw).Trim()
$ziel = Join-Path $PSScriptRoot "ondo-$fassung-with-firmware.update"
$ordner = Join-Path ([IO.Path]::GetTempPath()) "ondo_$PID"
try {
    $teile = Get-FirmwareTeile $ordner
    Write-Host 'Putting the update together ...'
    $aus = [IO.File]::Create("$ziel.part")
    try {
        foreach ($d in $anfang, $teile.Kern, $teile.Wurzel) {
            $ein = [IO.File]::OpenRead($d)
            try { $ein.CopyTo($aus) } finally { $ein.Dispose() }
        }
    } finally { $aus.Dispose() }
    if ((Get-FileHash "$ziel.part" -Algorithm SHA256).Hash -ne $soll) { throw 'The finished file is not right. Please unpack the ZIP again and start once more' }
    Move-Item -Force "$ziel.part" $ziel
} finally {
    Remove-Item "$ziel.part" -ErrorAction SilentlyContinue
    Remove-Item -Recurse -Force $ordner -ErrorAction SilentlyContinue
}
Write-Host "Done: $ziel"
Write-Host 'Now open the web page of the radio, choose System and then this file.'
Write-Host 'Please do not pass the file on: the firmware contains files by Logitech.'
if (-not $NoWindow) { Start-Process explorer.exe "/select,`"$ziel`"" }
