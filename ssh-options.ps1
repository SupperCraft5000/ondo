# Shared by the scripts that talk to the radio.
# install.ps1 or ssh-key.ps1 creates the key; without it SSH asks for the password.
$sshSchluessel = Join-Path $HOME '.ssh\squeezebox_radio'
$sshOptionen = "-o ConnectTimeout=10 -i `"$sshSchluessel`""

# Copies a program to /tmp, stops the user interface, runs it and restores everything afterwards.
function Start-AufRadio([string]$Radio, [string]$Datei, [string]$Argumente) {
    if (-not (Test-Path $Datei)) { throw 'Run .\build.ps1 first' }
    $name = Split-Path $Datei -Leaf
    # "stopwdog" instead of "stop": otherwise the watchdog restarts the radio. Lasts one hour.
    $ui = '/etc/init.d/squeezeplay'
    $befehl = "cat > /tmp/$name && chmod 755 /tmp/$name || exit 1; " +
        "trap '($ui stop; [ -x /etc/init.d/rcS.local ] && /etc/init.d/rcS.local; $ui start) >/dev/null 2>&1 </dev/null; rm -f /tmp/$name' EXIT; trap 'exit 1' HUP INT TERM; " +
        "$ui stopwdog >/dev/null 2>&1 </dev/null; " +
        "for i in 1 2 3 4 5 6 7 8 9 10; do pidof jive jive_alsa snapradio >/dev/null || break; sleep 1; killall jive jive_alsa snapradio 2>/dev/null; done; sleep 1; " +
        "pidof jive jive_alsa snapradio >/dev/null && echo 'WARNING: the user interface is still running, the audio device may be busy'; " +
        "export ALSA_CONFIG_PATH=/usr/share/alsa/alsa.conf; /tmp/$name $Argumente"
    # cmd does the redirection, so that the binary arrives unchanged
    cmd /c "ssh $sshOptionen root@$Radio `"$befehl`" < `"$Datei`""
}
