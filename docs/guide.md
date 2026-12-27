# User guide

- [Installing](#installing)
- [On the radio](#on-the-radio)
- [Web page](#web-page)
- [Updating](#updating)
- [Removing Ondo](#removing-ondo)
- [Troubleshooting](#troubleshooting)

## Installing

You need a PC on the same network as the radio: Windows with [PowerShell 7](https://aka.ms/powershell), or [Linux](#linux). Connect the radio to its power supply.

1. Download `ondo-<version>-installer.zip` from the [latest release](https://github.com/SupperCraft5000/ondo/releases/latest) and unpack it.
2. On the radio, open Settings > Advanced > Remote Login and switch on SSH. The radio shows a password.
3. Double-click `Install Ondo.cmd`. It searches your network for the radio, asks for the password once and copies Ondo.
4. What happens next depends on the firmware of the radio:
   - **9.x:** The radio restarts and shows Ondo.
   - **7.x or 8.x:** The installer also downloads the free community firmware 9.0.2 (16 MB) and copies it to the radio.
     On the radio, open Settings > Advanced > Software Update and confirm 9.0.2. After the restart, Ondo runs.
     This path has not been tried on a real radio yet.

Then the settings open in your browser. Ondo finds the Snapserver by itself. For Music Assistant, change "Play via" to Sendspin.

If the search does not find the radio, start the installer with its address:

```powershell
.\install.ps1 192.168.1.20
```

### Linux

The same ZIP works on Linux. Open a terminal in the unpacked folder and run:

```sh
sh install.sh
```

If the search does not find the radio, add its address: `sh install.sh 192.168.1.20`. `sh full-update.sh` does the same as `Make Full Update.cmd`.
The scripts need `ssh`, `curl`, `tar` and `unzip`, and `ip` and `ping` for the search. Do not run them as root.
They have not been tried on a real Linux PC yet, only with the Unix shell of Git for Windows.

### Firmware file
The community firmware is not part of the Ondo release, because it contains files by Logitech that may not be passed on.
The installer and `Make Full Update.cmd` download it by themselves and check it. If the PC has no internet access, download it elsewhere:

- [baby_9.0.2_r17164.zip](https://sourceforge.net/projects/lmsclients/files/squeezeos/baby_9.0.2_r17164.zip/download) from the Lyrion project,
  MD5 `eee9fe620a381d60f289b2a7ab0cde75`
- Put it, still zipped, into the folder `toolchain/firmware` next to `install.ps1` and `install.sh`. Create the folder if it is missing.

A UE Smart Radio (firmware 10.x) has to be [converted](https://lyrion.org/getting-started/migrate-from-uesr/) first.

## On the radio

![Pages of the display](img/display.jpg)

| Control | Effect |
|---|---|
| Volume knob | Volume, on every page except the Wi-Fi password |
| Large knob | Turn: volume, or move in the menu. Press: open the menu, choose |
| Back | One level up |
| Home | Back to the start page |
| Play/pause, next, previous | Control the playback, if the server allows it |
| Power | Standby |
| Keys 1 to 6 | Start the assigned station, also from standby |

| Menu | Contents |
|---|---|
| Play via | Snapcast or Sendspin |
| Sound | Mute, maximum volume, maximum for headphones, bass, treble |
| Network | Connection, address, Wi-Fi, clear the web password |
| System | Brightness, dim in the dark, clock in standby, player view (sound bars, cover or ring), language (English or German), time zone, name, version, reset settings, restart |

Titles and playback control need a server that offers them. Music Assistant does so with Sendspin and with its built-in Snapserver.

**Wi-Fi password:** Turn the large knob to a character and press it. The volume knob jumps between 0-9, a-z, A-Z and Done.
It is easier on the web page while the radio is connected by cable.

## Web page

![Web page](img/home.jpg)

Open the address that the radio shows under Menu > Network. The page works on phones and computers.

- **Home:** state, statistics, playback and volume
- **Sound:** bass, treble and volume limits
- **Display:** brightness, dimming in the dark, standby, player view, language (for the display and this page) and time zone. The button at the top right changes the language in this browser only
- **Keys:** stations for the preset keys
- **Network:** name, server, Wi-Fi, pairing with Music Assistant
- **System:** update, password, restart, reset settings

### Preset keys

The keys 1 to 6 start radio stations and playlists from the library of Music Assistant. The radio has to be a player there, through Sendspin or its built-in Snapserver.

1. In Music Assistant, open your profile and create a token under "Long-lived access tokens".
2. On the web page of the radio, open Keys, paste the token and save.
3. Choose a station or playlist for each key. The list shows up to 50 of each.

A key replaces the queue of the player. If the radio plays in a group, the whole group changes.
The token allows control of Music Assistant, so a separate user without admin rights is best. The radio stores it in its settings file and never shows it again.
It travels unencrypted through your home network. Enter the address of Music Assistant under Network, so that the radio does not have to search for it.

### Statistics

| Value | Meaning |
|---|---|
| Dropouts | Interruptions since the start of Ondo. A pause by the server does not count. |
| Buffer | Music in reserve, in milliseconds |
| Connection | Wi-Fi signal in dBm, closer to 0 is better. "Cable" for Ethernet. |
| Sync deviation | Difference between the measured and the intended playback time |

The chart covers the last hour. It shows the Wi-Fi signal, or the buffer if the radio is connected by cable. Each dot is a minute with dropouts.
The values are lost when Ondo restarts.

### Battery

With the battery pack for the Squeezebox Radio, the display shows the charge next to the time, and the web page shows it under Home. A bolt means that it is charging.

Below 10 %, Ondo warns on the display. When the battery is empty, the radio asks for the power supply and switches itself off after two minutes. Below 20 %, updates need the power supply.
The radio only estimates the charge. The value can be wrong at first, after the pack was put in.

### Password

The password is optional. Without one, anybody on your network can change the settings.
The page uses no encryption (HTTP), so choose a password that you use nowhere else. Do not make the radio reachable from the internet.
Forgotten? Choose Menu > Network > Clear web password on the radio.

## Updating

1. Download `ondo-<version>.update` from the [latest release](https://github.com/SupperCraft5000/ondo/releases/latest).
2. On the web page, open System, choose the file and confirm.

The web page tells you when there is a new version. For this, your browser asks GitHub at most once every six hours. The radio itself does not. You can turn it off under System.

### Ondo and firmware in one file

If the radio still has an older firmware 9.x, this updates both in one go. The radio needs Ondo 0.4.0 or later.

1. Unpack `ondo-<version>-installer.zip` and double-click `Make Full Update.cmd` (Linux: `sh full-update.sh`).
   It downloads the firmware from its official source, checks it and makes `ondo-<version>-with-firmware.update`.
2. On the web page, open System, choose this file and confirm. Do not switch the radio off until it has restarted.

The page only sends what the radio needs. Keep the file to yourself, because it contains files by Logitech.

### Good to know

Settings are kept. The radio only accepts signed files. If a new version crashes three times within its first two minutes, the previous one comes back.

## Resetting the settings

Menu > System > Reset settings, or System on the web page. This deletes name, server, web password, access key, preset keys and all other settings of Ondo.
Ondo, the Wi-Fi and the pairing with Music Assistant stay.

## Removing Ondo

The installer can also remove Ondo. You need the unpacked ZIP from the [latest release](https://github.com/SupperCraft5000/ondo/releases/latest).

- **Windows:** double-click `Remove Ondo.cmd`.
- **Linux:** run `sh install.sh -r` in the unpacked folder.

It finds the radio, asks before it changes anything, removes Ondo and restarts the radio. Then the original user interface is back.
This has only been tried on a simulated radio so far, not on a real one.
If the search does not find the radio, add its address: `.\install.ps1 192.168.1.20 -Remove` or `sh install.sh -r 192.168.1.20`.

The settings for Ondo stay on the radio, in case you install it again. The radio also keeps the community firmware 9.0.2.

## Troubleshooting

**The installer finds no radio.** SSH has to be on, and radio and PC have to be on the same network. Otherwise start `install.ps1` or `install.sh` with the address.

**"Finding server" stays on the display.** Enter the address of the server on the web page under Network.

**"Not approved yet".** Allow the radio in Music Assistant.

**No sound with Snapcast.** Check in the server that the radio is not muted and that the stream uses FLAC or PCM.

**The web page is gone.** The radio may have got a new address from your router. It shows it under Menu > Network. A fixed address in the router avoids this.

**The radio does not start properly.** In this order:

1. If Ondo crashes three times shortly after starting, the original user interface appears by itself.
2. Switch the radio on and unplug it (do not use Restart) before two minutes have passed, three times in a row. The fourth time, the original user interface starts.
   Remove the battery first, if there is one.
3. Hold **Previous** while switching on: the radio starts the backup of the previous firmware.
4. Hold **Plus** while switching on: factory reset. This also deletes Ondo, the Wi-Fi settings and the SSH access.

Steps 3 and 4 only work when the radio was completely without power.

**Something else?** Please open a [bug report](https://github.com/SupperCraft5000/ondo/issues/new?template=bug_report.yml).
