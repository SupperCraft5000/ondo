<#
.SYNOPSIS
    Copies the Logitech crossover (babydsp) and its ALSA files from the radio to vom-radio\, for development.
    Changes nothing on the radio.
.EXAMPLE
    .\fetch-alsa.ps1 192.168.1.50
#>
param(
    [Parameter(Mandatory, Position = 0)][ValidatePattern('^[A-Za-z0-9.-]+$')][string]$Radio
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'ssh-options.ps1')
$ziel = Join-Path $PSScriptRoot 'vom-radio'
$tar = Join-Path $ziel 'alsa.tar'
New-Item -ItemType Directory -Force $ziel | Out-Null

# -h: store links as real files, Windows cannot unpack them otherwise
$befehl = 'cd / && tar -chf - $(ls -d usr/lib/alsa-lib usr/lib/libasound.so.2 usr/share/alsa etc/asound.conf etc/squeezeos.version 2>/dev/null)'
cmd /c "ssh $sshOptionen root@$Radio `"$befehl`" > `"$tar`""
if ($LASTEXITCODE) { Remove-Item $tar; throw 'Copying from the radio failed' }
& "$env:SystemRoot\System32\tar.exe" -xf $tar -C $ziel
if ($LASTEXITCODE) { throw "Unpacking failed: $tar" }
Remove-Item $tar

$plugin = Join-Path $ziel 'usr\lib\alsa-lib\libasound_module_pcm_babydsp.so'
if (-not (Test-Path $plugin)) { throw "Crossover not found: $plugin" }
Write-Host "Crossover copied: $plugin ($((Get-Item $plugin).Length) bytes)"
