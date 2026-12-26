# Ondo: Snapcast and Music Assistant on the Logitech Squeezebox Radio

![Logitech Squeezebox Radio running Ondo as a Snapcast and Sendspin player](docs/img/hero.jpg)

Ondo (Esperanto for "wave") turns the Logitech Squeezebox Radio into a multiroom player for [Snapcast](https://github.com/badaix/snapcast) or,
through [Sendspin](https://github.com/Sendspin/spec), for [Music Assistant](https://www.music-assistant.io/) and Home Assistant.
It needs no Lyrion Music Server or Logitech Media Server (LMS), so an old Squeezebox Radio stays useful without one.
The boot loader, the kernel and the Wi-Fi driver of the radio stay as they are.

Version 0.9, see [changes](CHANGELOG.md). Project page: [suppercraft5000.github.io/ondo](https://suppercraft5000.github.io/ondo/)

| [![Ondo web page with statistics of the Squeezebox Radio: dropouts, buffer, Wi-Fi signal](docs/img/home.jpg)](docs/guide.md#web-page) | [![Web page with network settings for Snapserver, Music Assistant and Wi-Fi](docs/img/network.jpg)](docs/guide.md#web-page) | [![Ondo menus on the display of the Squeezebox Radio](docs/img/display.jpg)](docs/guide.md#on-the-radio) |
|---|---|---|
| Statistics: dropouts, buffer, signal | Everything set up in the browser | New user interface on the display |

The pictures show the real pages with sample data.

## Features

- Synchronous playback with Snapcast (FLAC, PCM) or Sendspin (FLAC, PCM, encrypted). Switch between them in the menu.
- Uses the original Logitech crossover, so the speakers are driven as intended
- Bass and treble, separate volume limits for speaker and headphones
- Three player views: sound bars that move with the music, cover (from Music Assistant), or a volume ring
- Six preset keys for radio stations and playlists from Music Assistant
- Display in English or German, clock with a choice of time zones
- Web page in English and German with all settings, statistics of the last hour and an optional password
- Ethernet and Wi-Fi
- Battery pack: shows the charge, warns in time and switches the radio off properly
- Signed updates through the browser. If a new version keeps crashing, the previous one comes back.

## Installation

You need a Squeezebox Radio, a PC on the same network (Windows with [PowerShell 7](https://aka.ms/powershell), or Linux), and a Snapserver or Music Assistant.

1. Download `ondo-<version>-installer.zip` from the [latest release](https://github.com/SupperCraft5000/ondo/releases/latest) and unpack it.
2. On the radio, switch on SSH: Settings > Advanced > Remote Login.
3. Windows: double-click `Install Ondo.cmd`. Linux: run `sh install.sh` in the unpacked folder. It finds the radio and asks once for the password that the radio shows.
4. Only if the radio still has firmware 7.x or 8.x: confirm the software update on the radio when the installer says so.

Details, updates and the way back: [user guide](docs/guide.md).

## Known limits

- Not tested yet: headphones, long-term sync with other players in one group, an empty battery, the installer on a real Linux PC, and the installation from firmware 7.x or 8.x.
- The radio's Wi-Fi is 2.4 GHz only and set to the US region, so channels 12 and 13 are probably missing.
- No Opus. Set the Snapcast stream to FLAC or PCM.
- A UE Smart Radio (firmware 10.x) has to be [converted](https://lyrion.org/getting-started/migrate-from-uesr/) first.

Ondo is a hobby project. You install it at your own risk.

## Questions

**Can the Squeezebox Radio be used without Logitech Media Server?**
Yes. With Ondo it plays directly from a Snapserver or from Music Assistant. LMS, now called Lyrion Music Server, is not needed.

**Does it work with Home Assistant?**
Yes, through Music Assistant: choose Sendspin on the radio, then allow the radio in Music Assistant.

**Does it run on the Squeezebox Touch, Boom, Controller or Classic?**
No, only on the Squeezebox Radio. The installer checks the device.

**Can I go back to the normal Squeezebox software?**
Yes, see [removing Ondo](docs/guide.md#removing-ondo).

## Documentation

- [User guide](docs/guide.md): installing, using, updating, removing, troubleshooting
- [Technical notes](docs/technical.md): building, how it works, measurements

Comments and names in the source code are in German.

## License

Copyright (C) 2026 SupperCraft5000

Licensed under the No-AI-Training Copyleft License 1.0, see [LICENSE](LICENSE).
You may use, modify and share the code, including with AI tools. Using it to train AI models is prohibited.
Third-party components keep their own licenses.
Versions up to 0.7.1 were released under the GPL-3.0.

[Third-party material](THIRD-PARTY.md). Not affiliated with Logitech, Lyrion, Snapcast or Music Assistant.
