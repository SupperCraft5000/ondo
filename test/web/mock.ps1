# Stands in for a radio: serves src/web/seite.html and answers its requests with sample data.
#   pwsh -NoProfile -File test/web/mock.ps1        then open http://localhost:8098/
#   -Cable   the radio is connected by cable instead of Wi-Fi
param([switch]$Cable, [int]$Port = 8098)
$l = [Net.HttpListener]::new(); $l.Prefixes.Add("http://localhost:$Port/"); $l.Start()
$start = Get-Date; $pw = ''; $sid = ''
$s = [ordered]@{ passwort = 0; laut = 34; stumm = 0; laut_max = 80; kh_max = 40; bass = 3; hoehen = 1; helligkeit = 7; helligkeit_auto = 1; standby = 0; sprache = 0; ansicht = 2; update = 1; kopfhoerer = 0
    verbunden = 1; spielt = 1; steuerbar = 1; quelle = 1; wartet = 0; name = 'Kitchen'; server = '192.168.1.5'; sendspin = '192.168.1.2'; titel = "F$([char]0xfc)r Elise"
    interpret = 'Ludwig van Beethoven'; netz = $(if ($Cable) { 'Cable' } else { 'Wi-Fi' }); adresse = '192.168.1.20'; version = [IO.File]::ReadAllText("$PSScriptRoot/../../VERSION").Trim(); firmware = '9.0.2 r17164'
    akku = 1; akku_prozent = 64; akku_schwach = 0; akku_update = 1; zeitzone = 'Berlin'; uhr = '19:42'; version_pruefen = 1; ma_zugang = 0; taste1 = 'library://radio/1'; taste1_name = 'Morning Radio'; taste2 = ''; taste2_name = ''; taste3 = ''; taste3_name = ''; taste4 = ''; taste4_name = ''; taste5 = ''; taste5_name = ''; taste6 = ''; taste6_name = ''
    wlan_ssid = 'Home'; wlan_stand = $(if ($Cable) { 'Ready' } else { 'Connected' }); wlan_sucht = 0
    netze = @(@{ staerke = 4; art = 1; ssid = 'Home' }, @{ staerke = 2; art = 0; ssid = 'Guests' }, @{ staerke = 1; art = 2; ssid = 'Office' })
    laeuft_s = 0; speicher = 51800; puffer = 910; puffer_max = 1000; aussetzer = 3; abweichung = 40; rssi = $(if ($Cable) { 0 } else { -58 }); rate = 48000
    verlauf = @(0..59 | ForEach-Object { , @($(if ($Cable) { 0 } else { -56 - ($_ * 7 % 9) }), $(if ($_ -eq 22) { 2 } elseif ($_ -eq 43) { 1 } else { 0 }), $(if ($_ -in 22, 43) { 240 } else { 860 + $_ * 13 % 60 })) }) }
while ($l.IsListening) {
    $c = $l.GetContext(); $q = $c.Request; $r = $c.Response; $p = $q.Url.AbsolutePath
    $ms = [IO.MemoryStream]::new(); if ($q.HasEntityBody) { $q.InputStream.CopyTo($ms) }; $d = @{}
    if ($ms.Length -lt 2000) { foreach ($t in [Text.Encoding]::UTF8.GetString($ms.ToArray()) -split '&') { $k, $v = $t -split '=', 2; if ($k) { $d[$k] = [Net.WebUtility]::UrlDecode($v) } } }
    $code = 200; $type = 'application/json; charset=utf-8'; $out = '{}'; $bin = $null
    $frei = -not $pw -or ($sid -and $q.Cookies['sitzung'].Value -eq $sid)
    if ($q.HttpMethod -eq 'POST' -and -not $q.Headers['X-Snapradio']) { $code = 403 }
    elseif ($p -eq '/') { $out = [IO.File]::ReadAllText("$PSScriptRoot/../../src/web/seite.html"); $type = 'text/html; charset=utf-8' }
    elseif ($p -eq '/scene') { $out = [IO.File]::ReadAllText("$PSScriptRoot/scene.html"); $type = 'text/html; charset=utf-8' }
    elseif ($p -match '^/display/(\w+)\.png$' -and (Test-Path "$PSScriptRoot/../../build/$($Matches[1]).png")) { $bin = [IO.File]::ReadAllBytes("$PSScriptRoot/../../build/$($Matches[1]).png"); $type = 'image/png' }
    elseif ($p -eq '/api/anmelden') { if ($d.passwort -ceq $pw) { $sid = 's1'; $r.AppendHeader('Set-Cookie', 'sitzung=s1; Path=/; HttpOnly') } else { $code = 403; $out = '{"fehler":"Wrong password"}' } }
    elseif (-not $frei) { $code = 401; $out = '{"fehler":"Please sign in"}' }
    elseif ($p -eq '/api/stand') { $s.laeuft_s = 187200 + [int]((Get-Date) - $start).TotalSeconds; $out = $s | ConvertTo-Json -Compress -Depth 4 }
    elseif ($p -eq '/api/zeitzonen') { $out = '["New York","UTC","London","Berlin","Tokyo"]' }
    elseif ($p -eq '/api/sender') { $out = '{"laeuft":0,"fehler":"","liste":[{"playlist":0,"uri":"library://radio/1","name":"Morning Radio"},{"playlist":0,"uri":"library://radio/2","name":"Jazz <24>"},{"playlist":1,"uri":"library://playlist/7","name":"Dinner"}]}' }
    elseif ($p -eq '/api/kopplung') { $out = '{"text":"SP:0SAMPLE-PAIRING-TEXT"}' }
    elseif ($p -eq '/api/passwort') { $pw = $d.neu; $s.passwort = [int][bool]$pw; $sid = 's1'; $r.AppendHeader('Set-Cookie', 'sitzung=s1; Path=/; HttpOnly') }
    elseif ($p -eq '/api/update') { Write-Host "update: $($ms.Length) bytes"; if ($ms.Length -lt 1000) { $code = 400; $out = '{"fehler":"The file is damaged"}' } }
    elseif ($p -eq '/api/setzen') { $d.Keys | Where-Object { $_ -ne 'ma_schluessel' } | ForEach-Object { Write-Host "$_=$($d[$_])" }; if ($d.Contains('ma_schluessel')) { $s.ma_zugang = [int][bool]$d.ma_schluessel }; foreach ($k in $d.Keys) { if ($s.Contains($k)) { $s[$k] = if ($s[$k] -is [int]) { [int]$d[$k] } else { $d[$k] } } elseif ($k -eq 'befehl' -and $d[$k] -eq 'playPause') { $s.spielt = 1 - $s.spielt } } }
    else { $code = 404 }
    [byte[]]$b = if ($bin) { $bin } else { [Text.Encoding]::UTF8.GetBytes($out) }
    $r.StatusCode = $code; $r.ContentType = $type
    try { $r.OutputStream.Write($b); $r.Close() } catch { }
}
