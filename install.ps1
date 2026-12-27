<#
.SYNOPSIS
    Installs Ondo on a Squeezebox Radio. The easiest way is a double click on "Install Ondo.cmd".
    Finds the radio on the home network by itself. Needs no LMS. SSH has to be switched on at the radio.
    If the radio still has the Logitech firmware or an 8.x, the community firmware comes along:
    Ondo is then in place already and starts after the software update that you confirm on the radio.
.PARAMETER Radio
    Address of the radio, in case the search does not find it.
.PARAMETER Force
    Overwrite Ondo if it is installed already. Settings are kept. With -Remove: do not ask first.
.PARAMETER Remove
    Remove Ondo, the same as a double click on "Remove Ondo.cmd". The old user interface comes back.
    Settings and keys (/etc/snapradio.conf, /etc/snapradio.key) stay.
#>
param(
    [Parameter(Position = 0)][ValidatePattern('^[A-Za-z0-9.-]+$')][string]$Radio,
    [switch]$Force,
    [switch]$Remove
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'ssh-options.ps1')
. (Join-Path $PSScriptRoot 'firmware.ps1')
$ziel = '/etc/snapradio'
$haken = '/etc/init.d/rcS.local'
$programm = Join-Path $PSScriptRoot 'build\snapradio'
if (-not $Remove -and -not (Test-Path $programm)) { throw 'Run .\build.ps1 first' }

# --- Find the radio ---
# All addresses of the home network, at most a /20
function Get-Adressen {
    foreach ($a in Get-NetIPAddress -AddressFamily IPv4 | Where-Object { $_.IPAddress -notmatch '^(127|169\.254)\.' -and $_.AddressState -eq 'Preferred' }) {
        $b = ([Net.IPAddress]$a.IPAddress).GetAddressBytes(); [array]::Reverse($b)
        $ich = [BitConverter]::ToUInt32($b, 0)
        $n = [uint32][math]::Pow(2, 32 - [math]::Max(20, [int]$a.PrefixLength))
        $start = $ich - $ich % $n
        for ($i = 1; $i -lt $n - 1; $i++) {
            $x = [BitConverter]::GetBytes([uint32]($start + $i)); [array]::Reverse($x)
            ([Net.IPAddress]$x).ToString()
        }
    }
}
# Addresses with an open port. As a side effect Windows learns the hardware addresses of all devices.
function Find-Offen([string[]]$Adressen, [int]$Port, [int]$Ms = 1200) {
    for ($i = 0; $i -lt $Adressen.Count; $i += 1024) {
        $v = foreach ($a in $Adressen[$i..([math]::Min($i + 1023, $Adressen.Count - 1))]) {
            $c = [Net.Sockets.TcpClient]::new()
            [pscustomobject]@{ A = $a; C = $c; T = $c.ConnectAsync($a, $Port) }
        }
        Start-Sleep -Milliseconds $Ms
        foreach ($x in $v) { if ($x.T.IsCompletedSuccessfully) { $x.A }; $x.C.Dispose() }
    }
}
# 00:04:20 is the prefix of Logitech/Slim Devices
function Find-Radios {
    $offen = @(Find-Offen (Get-Adressen) 22)
    Get-NetNeighbor -AddressFamily IPv4 -ErrorAction SilentlyContinue |
        Where-Object { $_.LinkLayerAddress -like '00-04-20*' -and $_.State -in 'Reachable', 'Stale', 'Delay', 'Probe', 'Permanent' } |
        Sort-Object IPAddress -Unique | ForEach-Object { [pscustomobject]@{ Adresse = $_.IPAddress; Mac = $_.LinkLayerAddress; Ssh = $_.IPAddress -in $offen } }
}
function Get-Ondo([string]$Adresse) {
    try { Invoke-RestMethod "http://$Adresse/api/stand" -TimeoutSec 3 } catch { if ($_.Exception.Response.StatusCode.value__ -eq 401) { @{ version = '' } } }
}
# Waits until Ondo answers. The radio may have another address after the restart.
function Wait-Ondo([string]$Mac, [string]$Adresse, [int]$Minuten) {
    $ende = (Get-Date).AddMinutes($Minuten)
    while ((Get-Date) -lt $ende) {
        Start-Sleep 5
        $wo = @($Adresse) + @(Find-Radios | Where-Object { -not $Mac -or $_.Mac -eq $Mac } | ForEach-Object Adresse) | Select-Object -Unique
        foreach ($a in $wo) { if (Get-Ondo $a) { return $a } }
    }
}

$mac = ''
while (-not $Radio) {
    Write-Host 'Searching for the radio on your network ...'
    $alle = @(Find-Radios)
    $bereit = @($alle | Where-Object Ssh)
    if ($bereit.Count) {
        $wahl = $bereit[0]
        if ($bereit.Count -gt 1) {
            Write-Host 'Several radios found:'
            for ($i = 0; $i -lt $bereit.Count; $i++) {
                $o = Get-Ondo $bereit[$i].Adresse
                Write-Host "  $($i + 1)  $($bereit[$i].Adresse)  $($bereit[$i].Mac)$(if ($o) { '  (already has Ondo)' })"
            }
            do { $n = Read-Host 'Which one? Enter the number' } until ($n -match '^\d+$' -and [int]$n -ge 1 -and [int]$n -le $bereit.Count)
            $wahl = $bereit[[int]$n - 1]
        }
        $Radio = $wahl.Adresse
        $mac = $wahl.Mac
        break
    }
    if ($alle.Count) { Write-Host "Radio found ($($alle.Adresse -join ', ')), but SSH is still off." }
    else { Write-Host 'No radio found. Is it switched on and on the same network?' }
    Write-Host 'On the radio: Settings > Advanced > Remote Login > switch on SSH.'
    $e = Read-Host 'Then press Enter, or type the address of the radio'
    if ($e -match '^[A-Za-z0-9.-]+$') { $Radio = $e }
}
if (-not $Remove -and (Get-Ondo $Radio) -and -not $Force) {
    Write-Host "$Radio already runs Ondo. Updates go through its web page, which opens now."
    Write-Host 'For Ondo and the firmware in one file: start "Make Full Update.cmd".'
    Start-Process "http://$Radio/"
    exit 0
}

# --- Sign in. After this, SSH no longer asks for the password ---
# The SSH service of the Logitech firmware only knows old algorithms and RSA keys. Allowed only here.
$rsa = "${sshSchluessel}_rsa"
foreach ($s in @($sshSchluessel, 'ed25519'), @($rsa, 'rsa')) {
    if (-not (Test-Path $s[0])) {
        New-Item -ItemType Directory -Force (Split-Path $s[0]) | Out-Null
        ssh-keygen -q -t $s[1] -N '' -C 'squeezebox-radio' -f $s[0]
        if ($LASTEXITCODE) { throw 'The key could not be created' }
    }
}
$ssh = "ssh $sshOptionen -i `"$rsa`" -o StrictHostKeyChecking=accept-new -o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedAlgorithms=+ssh-rsa " +
    '-o KexAlgorithms=+diffie-hellman-group14-sha1,diffie-hellman-group1-sha1 -o Ciphers=+aes128-cbc,3des-cbc -o MACs=+hmac-sha1'
$frage = "echo V=`$(head -n 1 /etc/squeezeos.version); grep -E 'Hardware|Revision' /proc/cpuinfo; grep -E 'MemFree|Buffers|^Cached' /proc/meminfo; " +
    "[ -e $haken ] && ! grep -q snapradio $haken && echo FOREIGN; [ -e $haken ] || [ -e $ziel ] || echo NONE; echo DONE"
$stand = cmd /c "$ssh -o BatchMode=yes root@$Radio `"$frage`" 2>nul"
if ("$stand" -notmatch 'DONE') {
    Write-Host 'Please enter the password of the radio. The radio shows it under Remote Login. Nothing appears while you type.'
    $rein = foreach ($s in $sshSchluessel, $rsa) {
        $p = (Get-Content "$s.pub" -Raw).Trim()
        "grep -qF '$p' ~/.ssh/authorized_keys || echo '$p' >> ~/.ssh/authorized_keys; "
    }
    $stand = cmd /c "$ssh root@$Radio `"umask 077; mkdir -p ~/.ssh; touch ~/.ssh/authorized_keys; $(-join $rein)$frage`""
}
$text = $stand -join "`n"
if ($text -notmatch '(?m)^V=(\d+)\.(\S+)(.*)$') { throw 'Sign-in failed. Is the password right, and is SSH switched on at the radio?' }
$haupt = [int]$Matches[1]
$version = "$($Matches[1]).$($Matches[2])$($Matches[3])".Trim()
$hardware = if ($text -match '(?m)^Hardware\s*:\s*(.+)$') { $Matches[1].Trim() } else { '' }
$revision = if ($text -match '(?m)^Revision\s*:\s*(\d+)') { [int]$Matches[1] } else { -1 }
Write-Host "Radio $Radio, firmware $version"
if ($hardware -notmatch 'Baby') { throw 'This is not a Squeezebox Radio' }
if ($haupt -ge 10) { throw 'UE Smart Radio firmware: convert it first, see https://lyrion.org/getting-started/migrate-from-uesr/' }
if ($text -match 'FOREIGN') { throw "$haken already exists and is not by Ondo" }

# --- Remove: the boot hook goes first, without it the radio starts the old user interface ---
if ($Remove) {
    if ($text -match '(?m)^NONE') { Write-Host 'Ondo is not installed on this radio.'; exit 0 }
    if (-not $Force -and (Read-Host "Remove Ondo from $Radio and restart the radio? (y/n)") -notmatch '^(y|yes|j|ja)$') { Write-Host 'Nothing was changed.'; exit 0 }
    # Only delete the Wi-Fi firmware if it is by Ondo: the changed load script tells. Without the files it loads the old one.
    $wlan = '/lib/atheros'
    $befehl = "rm -f $haken $haken.neu && { ! grep -q 'Ondo: firmware' $wlan/loadAR6000l.sh 2>/dev/null || rm -f $wlan/athwlan.bin.z77 $wlan/data.patch.z77.bin; } && " +
        "rm -rf $ziel && sync && echo REMOVED"
    $antwort = cmd /c "$ssh root@$Radio `"$befehl`""
    if ("$antwort" -notmatch 'REMOVED') { throw 'Ondo could not be removed completely. Please try again' }
    cmd /c "$ssh root@$Radio `"(sleep 1; /sbin/reboot) >/dev/null 2>&1 </dev/null &`""
    Write-Host 'Ondo is removed. The radio restarts now and shows the old user interface.'
    Write-Host 'The settings of Ondo stay on the radio, in case you install it again.'
    exit 0
}

# --- Everything in one archive into the radio's memory, check it there, then install ---
$mitFirmware = $haupt -lt 9
$paket = Join-Path $PSScriptRoot 'build\installation'
if (Test-Path $paket) { Remove-Item -Recurse -Force $paket }
New-Item -ItemType Directory $paket | Out-Null
Copy-Item $programm, (Join-Path $PSScriptRoot 'radio\start.sh'), (Join-Path $PSScriptRoot 'radio\rcS.local') $paket
if ($mitFirmware) {
    $bin = Get-Abbild (Get-FirmwareZip) $hardware $revision
    Copy-Item (Get-FirmwareTeile (Join-Path $PSScriptRoot 'build\firmware')).Version "$paket\system.version"
    Move-Item -Force $bin "$paket\$($fw.Name).bin"
    $frei = 0
    foreach ($m in [regex]::Matches($text, '(?m)^(?:MemFree|Buffers|Cached):\s+(\d+)')) { $frei += [int]$m.Groups[1].Value }
    if ($frei * 1KB -lt (Get-Item "$paket\$($fw.Name).bin").Length + 5MB) { throw "Not enough free memory. Switch the radio off and on, then start again" }
}
$summen = Get-ChildItem $paket | ForEach-Object { "$((Get-FileHash $_ -Algorithm MD5).Hash.ToLower())  $($_.Name)" }
[IO.File]::WriteAllText("$paket\summen", ($summen -join "`n") + "`n")
$tar = Join-Path $PSScriptRoot 'build\installation.tar'
& "$env:SystemRoot\System32\tar.exe" --format ustar -cf $tar -C $paket .
if ($LASTEXITCODE) { throw 'Archive not built' }

Write-Host "Sending Ondo$(if ($mitFirmware) { ' and the firmware, this takes about a minute' }) ..."
$t = '/tmp/ondo-inst'
# rcS.local comes last: without it the radio starts as before
$befehl = "rm -rf $t; rm -f /media/ondo; mkdir -p $t && cd $t && tar xf - && (while read s n; do [ x`$(md5sum < `$n | cut -c1-32) = x`$s ] || exit 1; done < summen) || { cd /; rm -rf $t; echo BROKEN; exit 1; }; " +
    "[ -s system.version ] || cat /etc/squeezeos.version > system.version; mkdir -p $ziel && " +
    "for n in snapradio start.sh system.version; do cp `$n $ziel/`$n.neu || exit 1; done; cp rcS.local $haken.neu && " +
    "chmod 755 $ziel/snapradio.neu $ziel/start.sh.neu $haken.neu && sync && " +
    "[ x`$(md5sum < $ziel/snapradio.neu | cut -c1-32) = x`$(md5sum < snapradio | cut -c1-32) ] && " +
    "cd $ziel && rm -f versuche frisch system.neu snapradio.alt && mv snapradio.neu snapradio && mv start.sh.neu start.sh && " +
    "mv system.version.neu system.version && mv $haken.neu $haken && sync && cd $t && rm -f snapradio start.sh rcS.local summen system.version && " +
    $(if ($mitFirmware) { "mkdir -p /media && ln -s $t /media/ondo && " } else { "cd / && rm -rf $t && " }) + 'echo FINISHED'
$antwort = cmd /c "$ssh root@$Radio `"$befehl`" < `"$tar`""
Remove-Item -Recurse -Force $paket, $tar
if ("$antwort" -notmatch 'FINISHED') { throw 'The installation failed. The radio still starts as before. Please try again' }

if ($mitFirmware) {
    Write-Host @"

One more step on the radio (keep the power supply connected):

    Settings > Advanced > Software Update, then confirm 9.0.2

The radio updates itself, restarts and then shows Ondo. This window waits for it.
If the radio was switched off in the meantime, simply start from the beginning.
"@
    $neu = Wait-Ondo $mac $Radio 20
} else {
    Write-Host 'The radio restarts now ...'
    cmd /c "$ssh root@$Radio `"rm -f /media/ondo; sync; (sleep 1; /sbin/reboot) >/dev/null 2>&1 </dev/null &`""
    Start-Sleep 10
    $neu = Wait-Ondo $mac $Radio 4
}
if ($neu) {
    Write-Host "Done. Ondo is running, its settings open now: http://$neu/"
    Start-Process "http://$neu/"
} else {
    Write-Host 'Ondo has not answered yet. If the radio shows Ondo, its address is in the menu under Network.'
}
