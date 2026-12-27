<#
.SYNOPSIS
    For development: installs a freshly built Ondo (/etc/snapradio and /etc/init.d/rcS.local in the writable area).
    From the next start on it runs instead of the old user interface. The firmware itself stays unchanged.
    For a first installation use install.ps1.
.PARAMETER Remove
    Uninstalls Ondo. Settings and keys (/etc/snapradio.conf, /etc/snapradio.key) stay.
.EXAMPLE
    .\install-manual.ps1 192.168.1.20
    .\install-manual.ps1 192.168.1.20 -Remove
#>
param(
    [Parameter(Mandatory, Position = 0)][ValidatePattern('^[A-Za-z0-9.-]+$')][string]$Radio,
    [switch]$Remove
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'ssh-options.ps1')
$ziel = '/etc/snapradio'
$haken = '/etc/init.d/rcS.local'

if ($Remove) {
    # Do not touch somebody else's rcS.local
    $befehl = "[ ! -e $haken ] || grep -q snapradio $haken || { echo '$haken is not by Ondo'; exit 1; }; " +
        "rm -f $haken && { ! grep -q 'Ondo: firmware' /lib/atheros/loadAR6000l.sh 2>/dev/null || rm -f /lib/atheros/athwlan.bin.z77; } && rm -rf $ziel && sync && echo 'Removed. The old user interface starts the next time the radio is switched on.'"
    cmd /c "ssh $sshOptionen root@$Radio `"$befehl`""
    exit $LASTEXITCODE
}

$dateien = [ordered]@{
    'snapradio' = Join-Path $PSScriptRoot 'build\snapradio'
    'start.sh'  = Join-Path $PSScriptRoot 'radio\start.sh'
    'rcS.local' = Join-Path $PSScriptRoot 'radio\rcS.local'
}
foreach ($d in $dateien.Values) { if (-not (Test-Path $d)) { throw "$d is missing. Run .\build.ps1 first" } }

$befehl = "[ -s /etc/snapradio.conf ] || { echo 'Set it up with run.ps1 first'; exit 1; }; " +
    "[ ! -e $haken ] || grep -q snapradio $haken || { echo '$haken already exists and is not by Ondo'; exit 1; }; " +
    "mkdir -p $ziel"
cmd /c "ssh $sshOptionen root@$Radio `"$befehl`""
if ($LASTEXITCODE) { throw 'Installation not started' }

# First store and check everything next to the current files, then rename. The boot hook comes last.
$summen = @{}
foreach ($n in $dateien.Keys) {
    $md5 = (Get-FileHash $dateien[$n] -Algorithm MD5).Hash.ToLower()
    $summen[$n] = $md5
    $befehl = "cat > $ziel/$n.neu && [ x`$(md5sum < $ziel/$n.neu | cut -c1-32) = x$md5 ] && chmod 755 $ziel/$n.neu"
    cmd /c "ssh $sshOptionen root@$Radio `"$befehl`" < `"$($dateien[$n])`""
    if ($LASTEXITCODE) { throw "$n did not arrive intact, nothing new was installed" }
}
$befehl = "cd $ziel && sync && cat /etc/squeezeos.version > system.version && rm -f versuche frisch snapradio.alt && " +
    "mv snapradio.neu snapradio && mv start.sh.neu start.sh && mv rcS.local.neu $haken && sync && [ -x $haken ] && " +
    "[ x`$(md5sum < snapradio | cut -c1-32) = x$($summen['snapradio']) ] && [ x`$(md5sum < start.sh | cut -c1-32) = x$($summen['start.sh']) ] && " +
    "[ x`$(md5sum < $haken | cut -c1-32) = x$($summen['rcS.local']) ] && " +
    "echo 'Installed. Ondo runs from the next start on.'"
cmd /c "ssh $sshOptionen root@$Radio `"$befehl`""
if ($LASTEXITCODE) { throw 'Last step failed: undo it with -Remove and try again' }
