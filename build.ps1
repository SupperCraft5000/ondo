# Runs the tests on the PC and builds the programs for the radio into build\. -SkipTests leaves the tests out.
param([switch]$SkipTests)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$zig = '.\toolchain\zig-x86_64-windows-0.17.1\zig.exe'
if (-not (Test-Path $zig)) { throw "Zig is missing: unpack 0.17.1 from https://ziglang.org/download/ into toolchain\" }
New-Item -ItemType Directory -Force build | Out-Null
$env:ZIG_GLOBAL_CACHE_DIR = Join-Path $PSScriptRoot 'build\zig-cache'
$env:ZIG_LOCAL_CACHE_DIR = $env:ZIG_GLOBAL_CACHE_DIR
function Bauen { & $zig cc -O2 -Wall -Wextra -Wno-c23-extensions @args; if ($LASTEXITCODE) { throw "Build failed: $args" } }

# Embed the web page compressed
$roh = [IO.File]::ReadAllBytes("$PSScriptRoot\src\web\seite.html")
$aus = [IO.MemoryStream]::new()
$gz = [IO.Compression.GZipStream]::new($aus, [IO.Compression.CompressionLevel]::SmallestSize)
$gz.Write($roh, 0, $roh.Length)
$gz.Dispose()
[IO.File]::WriteAllBytes("$PSScriptRoot\build\seite.html.gz", $aus.ToArray())

# Updates are signed. The secret key lives outside the project and is never overwritten.
# If it gets lost, install.ps1 -Force (over SSH) puts a new one on the radio.
$fassung = (Get-Content "$PSScriptRoot\VERSION" -Raw).Trim()
$schluessel = Join-Path $HOME '.ssh\snapradio_update'
if (-not (Test-Path $schluessel)) {
    New-Item -ItemType Directory -Force (Split-Path $schluessel) | Out-Null
    [IO.File]::WriteAllBytes($schluessel, [Security.Cryptography.RandomNumberGenerator]::GetBytes(32))
    Write-Host "New key for updates: $schluessel (please back it up)"
}
Bauen src/paket.c src/update.c src/fremd/monocypher/monocypher.c -o build/paket.exe
$daten = & .\build\paket.exe daten $schluessel $fassung
if ($LASTEXITCODE) { throw 'Key for updates cannot be read' }
[IO.File]::WriteAllLines("$PSScriptRoot\build\update_daten.h", [string[]]$daten)

$kern = 'client', 'netz', 'decoder', 'flac', 'player', 'zeitsync' | ForEach-Object { "src/$_.c" }

$sendspin = 'src/sendspin/sendspin.c', 'src/sendspin/noise.c', 'src/sendspin/schluessel.c', 'src/sendspin/ws.c', 'src/sendspin/zeitfilter.c', 'src/fremd/monocypher/monocypher.c', 'src/cover.c'

if (-not $SkipTests) {
    Bauen test/radio-test/messung_test.c -o build/messung_test.exe
    & .\build\messung_test.exe
    if ($LASTEXITCODE) { throw 'messung_test failed' }

    if (Get-Command ffmpeg -ErrorAction SilentlyContinue) {
        Bauen test/client/flac_test.c src/flac.c src/decoder.c -o build/flac_test.exe
        foreach ($stufe in 2, 8) {
            ffmpeg -v error -y -f lavfi -i 'aevalsrc=0.5*sin(2*PI*440*t)|0.4*sin(2*PI*441*t)+0.2*random(0):s=44100:d=4' -sample_fmt s16 -compression_level $stufe build/t.flac
            ffmpeg -v error -y -i build/t.flac -f s16le build/t.ref
            & .\build\flac_test.exe build/t.flac build/t.raw
            if ($LASTEXITCODE -or (Get-FileHash build/t.ref).Hash -ne (Get-FileHash build/t.raw).Hash) { throw "FLAC level $stufe is wrong" }
        }
        Remove-Item build/t.*
    } else { Write-Warning 'ffmpeg is missing, FLAC test skipped' }

    Bauen test/client/cover_test.c src/cover.c -o build/cover_test.exe -lpthread
    $bilder = @()
    if (Get-Command ffmpeg -ErrorAction SilentlyContinue) {
        foreach ($f in 'rgb24', 'rgba', 'pal8', 'gray', 'ya8', 'monob') {
            ffmpeg -v error -y -f lavfi -i "testsrc2=s=140x140,format=rgb24,format=$f" -frames:v 1 -pix_fmt $f -pred mixed "build/cover_$f.png"
            ffmpeg -v error -y -i "build/cover_$f.png" -f rawvideo -pix_fmt rgba "build/cover_$f.raw"
            $bilder += "build/cover_$f"
        }
        # Other sizes, fitted into 140 x 140
        foreach ($f in @('160x160', '140:140'), @('160x90', '140:78'), @('90x160', '78:140'), @('80x80', '140:140')) {
            $n = "build/cover_passt$($f[0])"
            ffmpeg -v error -y -f lavfi -i "testsrc2=s=$($f[0]),format=rgb24" -frames:v 1 "$n.png"
            ffmpeg -v error -y -i "$n.png" -vf "scale=$($f[1]):flags=area,pad=140:140:(ow-iw)/2:(oh-ih)/2" -f rawvideo -pix_fmt rgba "$n.raw"
            $bilder += $n
        }
    }
    & .\build\cover_test.exe @bilder
    if ($LASTEXITCODE) { throw 'cover_test failed' }
    Remove-Item build/cover_*.png, build/cover_*.raw -ErrorAction SilentlyContinue

    Bauen test/ui/ui_test.c src/ui/bild.c src/ui/oberflaeche.c src/ui/klangbild.c src/ui/schrift_daten.c src/zonen.c src/akku.c -o build/ui_test.exe
    & .\build\ui_test.exe      # stores the pages as build/ui_*.ppm
    if ($LASTEXITCODE) { throw 'ui_test failed' }

    Bauen test/client/steuerung_test.c src/steuerung.c src/cover.c src/json.c src/netz.c -Wno-sign-compare -o build/steuerung_test.exe -lws2_32 -lpthread
    & .\build\steuerung_test.exe
    if ($LASTEXITCODE) { throw 'steuerung_test failed' }

    Bauen test/client/einstellungen_test.c src/einstellungen.c src/zonen.c src/player.c -o build/einstellungen_test.exe -lpthread
    & .\build\einstellungen_test.exe
    if ($LASTEXITCODE) { throw 'einstellungen_test failed' }

    Bauen test/client/akku_test.c src/akku.c -o build/akku_test.exe
    & .\build\akku_test.exe
    if ($LASTEXITCODE) { throw 'akku_test failed' }

    Bauen test/client/licht_test.c src/licht.c -o build/licht_test.exe
    & .\build\licht_test.exe
    if ($LASTEXITCODE) { throw 'licht_test failed' }

    Bauen test/client/wlan_test.c src/wlan_lesen.c -o build/wlan_test.exe
    & .\build\wlan_test.exe
    if ($LASTEXITCODE) { throw 'wlan_test failed' }

    # Needs ar6000.ko and loadAR6000l.sh from /lib/atheros of the community firmware
    $atheros = 'toolchain\firmware\atheros'
    if (Test-Path $atheros\ar6000.ko) {
        Bauen test/client/chip_test.c src/chip.c src/web/sha256.c -o build/chip_test.exe
        Remove-Item -Recurse -Force build\chip -ErrorAction SilentlyContinue
        Copy-Item -Recurse $atheros build\chip
        & .\build\chip_test.exe build/chip
        if ($LASTEXITCODE) { throw 'chip_test failed' }
        Remove-Item -Recurse -Force build\chip
    } else { Write-Warning "$atheros is missing, test of the Wi-Fi chip firmware skipped" }

    Bauen test/client/station_test.c src/station.c src/einstellungen.c src/zonen.c src/mdns.c src/json.c src/netz.c -Wno-sign-compare -o build/station_test.exe -lws2_32 -lpthread
    & .\build\station_test.exe
    if ($LASTEXITCODE) { throw 'station_test failed' }

    Bauen test/client/statistik_test.c src/statistik.c -o build/statistik_test.exe
    & .\build\statistik_test.exe
    if ($LASTEXITCODE) { throw 'statistik_test failed' }

    Bauen test/web/web_test.c src/web/web.c src/web/sha256.c src/einstellungen.c src/zonen.c src/empfang.c src/update.c src/fremd/monocypher/monocypher.c src/akku.c -o build/web_test.exe -lpthread
    & .\build\web_test.exe
    if ($LASTEXITCODE) { throw 'web_test failed' }

    Bauen -DNOISE_TEST test/sendspin/noise_test.c src/sendspin/noise.c src/fremd/monocypher/monocypher.c src/web/sha256.c -o build/noise_test.exe
    & .\build\noise_test.exe
    if ($LASTEXITCODE) { throw 'noise_test failed' }

    Bauen -DNOISE_TEST -Wno-sign-compare test/sendspin/sendspin_test.c @sendspin src/web/sha256.c src/mdns.c src/json.c src/netz.c src/player.c src/decoder.c src/flac.c -o build/sendspin_test.exe -lws2_32 -lwinmm -lpthread
    Bauen -Wno-sign-compare test/client/umzug_test.c @kern -o build/umzug_test.exe -lws2_32 -lwinmm -lpthread
    Bauen -Wno-sign-compare test/client/sync_test.c @kern -o build/sync_test.exe -lws2_32 -lwinmm -lpthread
    $flac = ''
    if (Get-Command ffmpeg -ErrorAction SilentlyContinue) {
        & .\build\sendspin_test.exe roh build/m0.raw build/m1.raw
        foreach ($i in 0, 1) { ffmpeg -v error -y -f s16le -ar 48000 -ac 2 -i build/m$i.raw -frame_size 1200 build/m$i.flac }
        $flac = 'build/m0.flac build/m1.flac'
    }
    # ppm, jitter in ms, disturbance (1 = network jam, 2 = disconnect); they run at the same time, about 25 s
    $faelle = '200 0 0', '-200 15 0', '50 40 0', '50 10 1', '50 10 2'
    $jobs = 0..($faelle.Count - 1) | ForEach-Object {
        Start-Process .\build\sync_test.exe -ArgumentList "$(17040 + $_) $($faelle[$_])" -NoNewWindow -PassThru `
            -RedirectStandardOutput "build/sync$_.txt" -RedirectStandardError "build/sync$_.err"
    }
    # Sendspin: ppm, jitter in ms, disconnect
    $faelle2 = '200 0 0', '-150 12 0', '50 0 1'
    if ($flac) { $faelle2 += "100 0 0 $flac", "-100 5 1 $flac" }
    $jobs += 0..($faelle2.Count - 1) | ForEach-Object {
        Start-Process .\build\sendspin_test.exe -ArgumentList "$(17050 + $_) $($faelle2[$_])" -NoNewWindow -PassThru `
            -RedirectStandardOutput "build/sync$($_ + 5).txt" -RedirectStandardError "build/sync$($_ + 5).err"
    }
    $jobs += Start-Process .\build\umzug_test.exe -ArgumentList 17060 -NoNewWindow -PassThru -RedirectStandardOutput build/synca.txt -RedirectStandardError build/synca.err
    $jobs | Wait-Process -Timeout 60
    $erg = Get-Content build/sync?.txt
    $erg
    if (@($erg -match '-> OK').Count -ne $faelle.Count + $faelle2.Count + 1) { throw 'sync_test failed' }
    Remove-Item build/sync?.txt, build/sync?.err, build/m?.raw, build/m?.flac
}

# glibc 2.8 is the oldest version a radio may have
$radio = '-target', 'arm-linux-gnueabi.2.8', '-mcpu=arm926ej_s', '-s', '-fno-sanitize=undefined',
    '-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections', '-fno-unwind-tables', '-fno-asynchronous-unwind-tables'
Bauen @radio test/radio-test/radio-test.c src/alsa.c -o build/radio-test -ldl -lrt -lm
Bauen @radio test/radio-test/last.c -o build/last -lrt
Bauen @radio test/radio-test/kosten.c src/speicher.c src/decoder.c src/flac.c src/player.c src/fremd/monocypher/monocypher.c -o build/kosten -ldl -lrt -lpthread
Bauen @radio src/main.c src/akku.c src/speicher.c src/update.c src/empfang.c src/firmware.c src/web/web.c src/web/web_server.c src/web/sha256.c src/einstellungen.c src/zonen.c src/licht.c src/station.c src/statistik.c src/wlan.c src/wlan_lesen.c src/chip.c src/mdns.c @sendspin src/alsa.c src/ausgabe_alsa.c src/json.c src/steuerung.c src/uhr.c src/ui/geraet.c src/ui/bild.c src/ui/oberflaeche.c src/ui/klangbild.c src/ui/schrift_daten.c @kern -o build/snapradio -ldl -lrt -lpthread
# Ondo alone, for the web page of any radio with Ondo
& .\build\paket.exe bauen $schluessel $fassung build/snapradio "build/ondo-$fassung.update"
if ($LASTEXITCODE) { throw 'Update package not built' }

# Ondo together with the community firmware (Ondo 0.4.0 or later). The web page only sends what the radio needs.
# For your own radios: the firmware contains files by Logitech, so do not publish this package.
. .\firmware.ps1
$teile = Get-FirmwareTeile (Join-Path $PSScriptRoot 'build\firmware')
& .\build\paket.exe gesamt $schluessel $fassung build/snapradio "build/ondo-$fassung-with-firmware.update" $teile.Kern $teile.Wurzel $teile.Version
if ($LASTEXITCODE) { throw 'Update package not built' }
$paket = "$PSScriptRoot\build\ondo-$fassung-with-firmware.update"

# Its beginning (signed header and Ondo) may be published. full-update.ps1 adds the firmware on the PC of the user.
$n = 344 + (Get-Item build/snapradio).Length
$d = [byte[]]::new($n)
$f = [IO.File]::OpenRead($paket)
try { $f.ReadExactly($d, 0, $n) } finally { $f.Dispose() }
[IO.File]::WriteAllBytes("$PSScriptRoot\build\full-update.head", $d)
$summe = (Get-FileHash $paket -Algorithm SHA256).Hash
Set-Content "$PSScriptRoot\build\full-update.head.sha256" $summe

# Installer for a PC: everything install.ps1 and full-update.ps1 need
$zip = "$PSScriptRoot\build\ondo-$fassung-installer.zip"
$inhalt = "$PSScriptRoot\build\installer\ondo-$fassung"
if (Test-Path "$PSScriptRoot\build\installer") { Remove-Item -Recurse -Force "$PSScriptRoot\build\installer" }
New-Item -ItemType Directory "$inhalt\build", "$inhalt\radio" | Out-Null
Copy-Item 'Install Ondo.cmd', 'Remove Ondo.cmd', 'Make Full Update.cmd', install.sh, full-update.sh, firmware.sh, install.ps1, full-update.ps1, VERSION, ssh-options.ps1, firmware.ps1, LICENSE, THIRD-PARTY.md $inhalt
Copy-Item -Recurse licenses $inhalt
Copy-Item build\snapradio, build\full-update.head, build\full-update.head.sha256 "$inhalt\build"
Copy-Item radio\* "$inhalt\radio"

# Try it from there: the result has to be the same file. Nothing by Logitech may stay in the installer.
New-Item -ItemType Directory "$inhalt\toolchain\firmware" | Out-Null
Copy-Item (Get-FirmwareZip) "$inhalt\toolchain\firmware"
& "$inhalt\full-update.ps1" -NoWindow | Out-Null
$fertig = "$inhalt\ondo-$fassung-with-firmware.update"
if ((Get-FileHash $fertig -Algorithm SHA256).Hash -ne $summe) { throw 'full-update.ps1 failed' }
Remove-Item $fertig
# The same for Linux, with the shell that comes with Git
$git = Split-Path (Split-Path (Get-Command git).Source)      # Git\cmd, or Git\mingw64\bin inside Git Bash
$sh = "$git\bin\sh.exe", "$git\..\bin\sh.exe" | Where-Object { Test-Path $_ } | Select-Object -First 1
if ($sh) {
    & $sh "$inhalt/full-update.sh" | Out-Null
    if ($LASTEXITCODE -or (Get-FileHash $fertig -Algorithm SHA256).Hash -ne $summe) { throw 'full-update.sh failed' }
    Remove-Item $fertig
} else { Write-Warning 'sh is missing, full-update.sh not tested' }
Remove-Item -Recurse -Force "$inhalt\toolchain"
if ((Get-ChildItem -Recurse -File $inhalt | Measure-Object Length -Sum).Sum -gt 2MB) { throw 'The installer contains too much' }
Compress-Archive -Force $inhalt $zip
Remove-Item -Recurse -Force "$PSScriptRoot\build\installer"

# packages\ is a Git repository of its own (optional): it keeps every full package. With a remote called origin it is
# pushed there too. That has to be a private server: the firmware may not be published, so GitHub is refused.
if (Test-Path packages\.git) {
    Copy-Item $paket packages
    git -C packages add -A
    git -C packages diff --cached --quiet
    if ($LASTEXITCODE) { git -C packages commit -q -m "Ondo $fassung with firmware $($fw.Name -replace '^baby_')" }
    if ($LASTEXITCODE) { throw 'Full package not committed' }
    Write-Host "Full package in packages\: $(git -C packages log -1 --format='%h %s')"
    $ziel = git -C packages config --get remote.origin.url
    if ($ziel -match 'github\.com') { Write-Warning 'packages\ is not pushed: the firmware must not go to GitHub' }
    elseif ($ziel) {
        foreach ($versuch in 1, 2) {
            git -C packages -c credential.interactive=false push -q origin HEAD
            if (-not $LASTEXITCODE) { break }
        }
        if ($LASTEXITCODE) { Write-Warning 'Full package committed but not pushed, the next build tries again' }
        else { Write-Host 'Full package pushed' }
    }
    $global:LASTEXITCODE = 0
}
Get-Item build/snapradio, "build/ondo-$fassung*" | Select-Object Name, Length
