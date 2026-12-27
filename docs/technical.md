# Technical notes

Internally everything is called `snapradio` (paths, header, package format), because updates cannot rename it.
Comments and names in the source code are in German.

## Building

Needs Windows, [PowerShell 7](https://aka.ms/powershell) and [Zig 0.17.1](https://ziglang.org/download/), unpacked into `toolchain\`. ffmpeg is optional, for the FLAC tests.

```powershell
.\build.ps1             # tests on the PC, then builds for the radio into build\
.\build.ps1 -SkipTests
```

| Result | Purpose |
|---|---|
| `build\snapradio` | the program |
| `build\ondo-<version>.update` | update for the web page |
| `build\ondo-<version>-installer.zip` | installer for a PC |
| `build\ondo-<version>-with-firmware.update` | update including the community firmware, only for your own radios |

The last package contains files by Logitech. Do not publish it. Only its header is signed, and the header holds the checksums of the firmware.
So the installer carries just the beginning of the package (`build\full-update.head`), and `full-update.ps1` appends the firmware on the PC of the user.
The build checks that both files are identical.

To keep every full package on your PC, run `git init packages` once. The build then commits it there. If that repository has a remote called `origin`, the build also pushes to it. Use only a private server of your own for that, because the firmware may not be published. The folder is ignored by this repository.
 The build downloads the firmware (16 MB) from SourceForge once and checks it.

Updates are signed with Ed25519. The build creates the secret key `~\.ssh\snapradio_update` if it is missing and compiles the public key into the program.
A radio therefore only accepts updates from whoever built its current version. With your own build, change over once with `install.ps1 <radio> -Force`.

## Scripts for development

```powershell
.\ssh-key.ps1 192.168.1.20                  # once: sign in with a key
.\fetch-alsa.ps1 192.168.1.20               # copy crossover and ALSA files to vom-radio\, not needed for building
.\run.ps1 192.168.1.20 [snapserver]         # trial run from /tmp, ends after 5 minutes
.\measure.ps1 192.168.1.20                  # read data; -Measure 10: clock and CPU; -Tone: quiet test tone
.\install-manual.ps1 192.168.1.20 [-Remove] # install a build, or remove Ondo
pwsh -NoProfile -File test\web\mock.ps1     # web page with sample data at http://localhost:8098/
pwsh -NoProfile -File test\web\images.ps1   # pictures of this documentation
```

## Hardware and system

- i.MX25, ARM926EJ-S (ARMv5TE, no FPU), 400 MHz, 64 MB RAM, 128 MB flash
- Kernel 2.6.26.8-rt16, glibc 2.11.1, ALSA 1.0.18. No system calls newer than 2.6.26: `accept4`, `pipe2`, `epoll_create1`, `eventfd2`, `SOCK_CLOEXEC`.
- Wi-Fi AR6002. The current Linux driver `ath6kl` does not support it, so the old kernel stays.
- Framebuffer 240 x 640, 16 bit: portrait with two pages, the picture has to be rotated by 90 degrees.
- Input: `event0` and `event1` are keys, `event2` the knobs. `REL_WHEEL` is the large knob, `REL_MISC` the volume knob; clockwise is negative.
- Without an LMS the clock starts in 1970, so Ondo asks an NTP server (`pool.ntp.org`, once an hour). The radio has no time zone data, the rules are in `src/zonen.c`.
- The preset keys report `KEY_F1` to `KEY_F6`.

## Sound

- Output always goes through ALSA `default` and `babydsp`, Logitech's crossover. `dac` or `hw` bypass it and can endanger the tweeter.
- `babydsp` is a closed glibc library. This is why Ondo links dynamically against glibc and uses the ALSA library of the radio.
- `babydsp` creates the control `Crossover` only when the device is opened. After a start, `weiche_anlegen()` opens it once without sound.
- `Headphone Switch` reports the plug. To the speaker: first `Crossover` on, then `Endpoint` to speaker. To the headphones: the other way round.
- 44.1 and 48 kHz run without resampling. The player follows the server clock by adding or dropping single frames.

## Snapcast

The Snapserver (0.35.0) may keep a dead connection after a power cut and then sends stream changes only to that one.
Covers: `steuerung_bild_thread()` takes `artUrl` from the stream metadata and orders a 160 x 160 PNG from the image proxy of Music Assistant, because the decoder reads only PNG. Other addresses are ignored.

`verwaist()` in `src/client.c` compares with the control interface (port 1705) and reconnects.

## Sendspin

- Found by mDNS or set by address, port 8927. Agreed format: 48 kHz, 16 bit, FLAC or PCM, so that titles change without a gap.
- Encrypted with Noise `KKpsk2_25519_ChaChaPoly_SHA256`, checked against a test vector of [snow](https://github.com/mcginty/snow).
- `/etc/snapradio.key` holds the identity, the pairing key and the paired servers. Keep it secret.
- Pairing by text has not been tried with a real server.
- Snapcast and Sendspin players cannot be in one group in Music Assistant.

## Preset keys

`src/station.c` sends `POST /api` to port 8095 of Music Assistant: `players/all` to find its own player by Sendspin key, MAC address or name, then `player_queues/play_media`.
The server is the address set for Music Assistant, else the one found by mDNS (`_mass._tcp`), else the Snapserver.

## Network

- The light sensor is read once per second from `/sys/bus/i2c/devices/1-0010/ambient`. The value is a time: about 1 under a torch, 50 with room light, 100000 (the maximum) in the dark. `src/licht.c` turns it into a brightness on a logarithmic scale.
  Radios from hardware revision 7 on have another sensor. Its scale is taken from the original interface and has not been measured.
- Ethernet (`eth0`) and Wi-Fi (`eth1`) have the same MAC address and must never be active at the same time.
  Both report to the DHCP server as `ondo-` plus the last six digits of that address. For the cable, Ondo adds a `hostname` line to `/etc/network/interfaces`.
  `src/wlan.c` turns on Wi-Fi only after the cable has been missing for 4 s.
- The Wi-Fi driver can go deaf: it reports a connection, but receives nothing. `router_da()` sends one packet to the router every 10 s and looks for its answer in `/proc/net/arp`.
  `wlan_wachen()` decides: after 60 s sign in again, after another 60 s reload the driver, then again after 5, 10, 20 and 30 minutes.
  Unloading has a limit of 15 s, because `rmmod -w` in `/etc/init.d/wlan` can wait forever. If the driver stays, the radio restarts and the kernel log is kept in `/etc/snapradio/wlan.log`.
- Probe responses that are too long for the AR6002 appear in the kernel log as `Truncated Management frame`. Each one seems to cost receive memory until the driver is loaded again. `wlan_kernel()` counts them since the last `Driver Rev` line.
  `wlan_verbraucht()` reloads the driver from 8 lines on, if there is no connection or no music has played for 30 s, and from 12 on also during music, but only if the number has grown since the connection. If the count is soon back up, it waits longer each time, and until then the radio only searches passively.
- `wlan_suchart()` searches passively for 20 s, then actively for 15 s, then passively for 60 s and later 120 s between active searches (`wmiconfig --scanctrlflags`, AR6002 only). Active searches find hidden networks and those with long beacons. If a network was only found that way, the next search starts actively. The search in the menu is always active.
- `wlan_entsperren()` lifts the temporary lock of `wpa_supplicant` after failed sign-ins (`TEMP-DISABLED`) with `DISABLE_NETWORK`, `ENABLE_NETWORK` and `REASSOCIATE`: after 15 s, then less and less often, up to every 5 minutes.
  The ideas for the passive search and the lock come from the [UE Smart Radio Toolkit](https://github.com/HieronymusFox/ue-smart-radio-toolkit).
- Ondo starts `udhcpc` for Wi-Fi without `-a`. With it, the radio checks at every renewal whether another device answers for its address. This raised a false alarm after three hours, and the radio gave the address back.
- The chip stays in its normal power mode (`rec`). With `maxperf` it scans every minute while connected, and probe responses it has to cut off can make it go deaf ([details](https://github.com/ralph-irving/squeezeos/issues/25)).
- `src/chip.c` puts firmware 2.2.1.91 for the AR6002 into `/lib/atheros` and changes `loadAR6000l.sh` to load it. It does so only if `ar6000.ko` and the script are exactly those of the community firmware 9.0.2.
  The files land in the writable layer, the originals stay in the cramfs. The chip gets the new firmware the next time the driver is loaded.
  Back to the old one, over SSH: `touch /etc/snapradio/old-wifi-firmware; rm /lib/atheros/athwlan.bin.z77; reboot`. Delete the first file to use the new one again.
- Users of the original interface report a second fault: after the access point was off for some minutes, the radio signs in and gets an address, but no answers arrive ([forum](https://forums.lyrion.org/forum/user-forums/squeezebox-radio/106645-wifi-connection-unstable-lost-on-three-radios), autumn 2025).
  The cause is unknown; one developer suspects the newer driver 2.2.1.83. `router_da()` should notice this too, but it has not been tested with Ondo.
  Known gap: if reloading the driver does not help, Ondo keeps reloading it and does not restart the radio.
- The web server runs on port 80. Changes need a header of their own and pass a check of `Origin` and `Host`, against requests from foreign web pages.

## Installation, updates and the way back

- Ondo lives in `/etc/snapradio` in the writable area. `/etc/init.d/rcS.local` starts it instead of the original interface. No original file is replaced.
- It only starts on the system version noted in `system.version`.
- `start.sh` watches the program. The file `frisch` marks a version that has not yet run for two minutes; until then `snapradio.alt` is the fallback.
  A version that hangs without crashing counts as good after two minutes.
- Packages are checked before anything is written. The firmware is written next to the running system, read back and then switched over in one step.
  The old system stays as a backup.
- The boot loader is never written. It has no automatic fallback, only the keys "Previous" (backup) and "Plus" (factory reset).

## Measurements

On one radio, connected by cable:

- Crystal +18 ppm at 44.1 kHz, +15 ppm at 48 kHz
- CPU about 32 % and 3.3 MB of memory with FLAC 48 kHz, bass filter, crossover and display (version 0.3).
- The moving sound bars add about 10 percentage points: 42 % instead of 32 %, without dropouts (version 0.7, Sendspin).
  The kernel's own counter (`top`) is useless here, `test/radio-test/last.c` measures it differently.
- Deviation from the server clock mostly below 0.15 ms
- Firmware update from 9.0.1 to 9.0.2 through the web page: 26 s plus restart

Zig's own `memcpy` is 18 times slower on this processor than the one of glibc, so `src/speicher.c` redirects it.

## Ideas

Progress of the title, alarm clock, Opus, own picture right after switching on.
