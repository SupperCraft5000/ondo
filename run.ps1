<#
.SYNOPSIS
    Runs Ondo on the radio as a trial (only in /tmp) and ends it after -Seconds.
    Settings are stored in /etc/snapradio.conf on the radio. Snapserver, -MaxVolume and -Name are saved there
    and can be left out afterwards. Default for the highest volume: 40 percent.
.EXAMPLE
    .\run.ps1 192.168.1.20 192.168.1.5
#>
param(
    [Parameter(Mandatory, Position = 0)][ValidatePattern('^[A-Za-z0-9.-]+$')][string]$Radio,
    [Parameter(Position = 1)][ValidatePattern('^[A-Za-z0-9.-]+$')][string]$Snapserver,
    [ValidateRange(10, 3000)][int]$Seconds = 300,
    [ValidateRange(10, 100)][int]$MaxVolume,
    [ValidatePattern('^[A-Za-z0-9_-]+$')][string]$Name
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'ssh-options.ps1')
$options = "$Snapserver --dauer $Seconds"
if ($MaxVolume) { $options += " --laut-max $MaxVolume" }
if ($Name) { $options += " --name $Name" }
Start-AufRadio $Radio (Join-Path $PSScriptRoot 'build\snapradio') $options
exit $LASTEXITCODE
