<#
.SYNOPSIS
    Sets up SSH sign-in with a key. Asks once for the password of the radio.
.EXAMPLE
    .\ssh-key.ps1 192.168.1.20
#>
param(
    [Parameter(Mandatory, Position = 0)][ValidatePattern('^[A-Za-z0-9.-]+$')][string]$Radio
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'ssh-options.ps1')
if (-not (Test-Path $sshSchluessel)) {
    ssh-keygen -q -t ed25519 -N '' -C 'squeezebox-radio' -f $sshSchluessel
    if ($LASTEXITCODE) { throw 'The key could not be created' }
}
$pub = (Get-Content "$sshSchluessel.pub" -Raw).Trim()
$befehl = "umask 077; mkdir -p ~/.ssh; touch ~/.ssh/authorized_keys; " +
    "grep -qF '$pub' ~/.ssh/authorized_keys || echo '$pub' >> ~/.ssh/authorized_keys"
ssh -o ConnectTimeout=10 "root@$Radio" $befehl
if ($LASTEXITCODE) { throw 'The key could not be copied to the radio' }
ssh -o BatchMode=yes -o ConnectTimeout=10 -i $sshSchluessel "root@$Radio" 'echo Key sign-in works'
if ($LASTEXITCODE) { throw 'The radio does not accept the key' }
