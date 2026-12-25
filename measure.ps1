<#
.SYNOPSIS
    Runs the measuring program on the radio (only in /tmp).
.EXAMPLE
    .\measure.ps1 192.168.1.20                # only read data, no sound
    .\measure.ps1 192.168.1.20 -Measure 10    # 2 x 10 s of silence, measures clock and CPU
    .\measure.ps1 192.168.1.20 -Tone          # 3 s of a very quiet tone
#>
param(
    [Parameter(Mandatory, Position = 0)][ValidatePattern('^[A-Za-z0-9.-]+$')][string]$Radio,
    [ValidateRange(3, 600)][int]$Measure,
    [switch]$Tone
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'ssh-options.ps1')
$arg = if ($Tone) { '--ton' } elseif ($Measure) { "--messen $Measure" } else { '' }
Start-AufRadio $Radio (Join-Path $PSScriptRoot 'build\radio-test') $arg
exit $LASTEXITCODE
