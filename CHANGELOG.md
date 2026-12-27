# Changes

## 0.9.3 – not released yet

- **Display:** the light sensor of the radio now dims the display when the room is dark. The brightness you set stays the upper limit. Turn it off under Menu > System > Dim in the dark, or on the web page under Display.
- **Wi-Fi:** long answers from other networks can use up the memory of the Wi-Fi chip until it no longer receives anything. Ondo now counts them and reloads the driver in time, if possible in a pause of the music. Before, the radio could stay deaf for up to half an hour after the router had been off for some minutes.
- **Wi-Fi:** when searching for your network, the radio now mostly listens instead of asking, which avoids these answers. If it does not find the network within 20 seconds, it also asks. The first connection can take longer for some networks, for example hidden ones.
- **Wi-Fi:** after failed sign-ins, the radio locked its own network for longer and longer. Ondo now removes this lock.

## 0.9.2 – 2026-12-27

- **Removing Ondo:** now part of the installer. Double-click `Remove Ondo.cmd` on Windows, or run `sh install.sh -r` on Linux.

## 0.9.1 – 2026-12-27

- **Covers** now also appear with Snapcast, if the stream comes from Music Assistant and the Snapserver passes on its cover address. Otherwise the cover view shows the logo as before.
- **Wi-Fi:** the driver of the radio sometimes stops receiving after a long time, although it still reports a connection. Ondo now checks every 10 seconds whether the router answers. After a minute without an answer it signs in again, after another minute it reloads the driver. If the driver does not come back, the radio restarts.
- **Wi-Fi:** Ondo no longer switches the Wi-Fi chip to full power. In that mode it keeps searching for other networks while connected, and long answers from newer routers nearby can stop it from receiving.
- **Wi-Fi:** newer firmware (2.2.1.91) for the Wi-Fi chip, on radios with the community firmware 9.0.2. It is used after the next restart of the radio.
- **Wi-Fi:** the radio could give up its address when it was time to renew it, because it wrongly believed that another device was using it. The music stopped for about half a minute and the address changed. Fixed after the next restart of the radio.
- **Cable:** the radio gets its address again when you plug in the cable while Wi-Fi is off. Before, it could stay without a connection.
- **Wi-Fi:** the radio keeps its address when it signs in again, if the router allows it.

## 0.9.0 – 2026-12-26

- **Battery:** radios with the battery pack show the charge on the display and on the web page, and whether it is charging.
- **Battery:** Ondo warns below 10 %. When the battery is empty, it asks for the power supply and switches the radio off properly after two minutes.
- **Battery:** no update below 20 % without the power supply.
- **Web page:** it now uses the language set on the radio. The button at the top right still changes it for one browser.
- **Linux:** the installer now also works from a Linux PC: `sh install.sh`.
- **Wi-Fi:** the connection stays up when Ondo restarts, for example after an update. Before, the radio signed in again, was gone for about half a minute and could get another address.

## 0.8.1 – 2026-12-26

- **Web page:** the tiles of different sizes are gone. Each page now has clear sections with one line per setting, the explanation on the left and the control on the right. Playback and volume are in one place.

## 0.8.0 – 2026-12-26

- **License:** Ondo is now under the [No-AI-Training Copyleft License 1.0](LICENSE). Working on the code with AI tools is allowed, using it to train AI models is not. Versions up to 0.7.1 stay under the GPL-3.0.
- **Preset keys:** the keys 1 to 6 start a radio station or playlist from Music Assistant. Assign them on the web page under Keys. This needs an access key from Music Assistant.
- **Time zone:** 32 places to choose from, on the radio under Menu, System, or on the web page under Display. Daylight saving time changes by itself.
- **New versions:** the web page tells you when there is a new version on GitHub. Your browser asks, not the radio. Turn it off under System.
- **Reset settings:** under Menu, System, or on the web page under System. Wi-Fi and Ondo itself stay.

## 0.7.1 – 2026-12-26

- **Network name:** the radio reports to the router as `ondo-` plus the last six digits of its MAC address. With a cable, this applies after the next restart of the radio.
- **Restart:** restarting from the menu or the web page no longer counts as a failed start. Three restarts in quick succession used to bring up the original user interface.
- **Wi-Fi:** unplugging the radio shortly after saving a network could destroy the Wi-Fi file. After that, neither searching nor joining worked. The file is now written safely, and Ondo repairs a damaged one when it starts.
- **Wi-Fi:** without a cable, the radio keeps the previous network until the new one works. If the new one does not work within 75 seconds, it returns to the previous one.
- **Wi-Fi:** the radio shows "Not found" when the network cannot be found, and logs each step of joining.

## 0.7.0 – 2026-12-26

- **Player:** three views to choose from: sound bars that move with the music, cover, or a ring that shows the volume. Choose under Menu, System, or on the web page under Display.
- **Covers** come from Music Assistant through Sendspin. With Snapcast, the cover view shows the logo.

## 0.6.0 – 2026-12-26

- **Language:** the display speaks English or German. Choose it on the radio under Menu, System, or on the web page under Display.

## 0.5.1 – 2026-12-25

- **Full update:** `Make Full Update.cmd` in the installer puts Ondo and the community firmware into one update file.
- Ondo itself is unchanged.

## 0.5.0 – 2026-12-25

First public version.

- **Statistics:** dropouts, buffer, Wi-Fi signal and sync deviation, with a chart of the last hour.
- **Web page:** new layout, same as the App UI of my [snapclient](https://github.com/SupperCraft5000/snapclient) fork, in English and German.
- **Language:** display, scripts and documentation are in English.

Before that, not published:

- **0.4.0:** installer for Windows, firmware update through the web page, automatic search for the Snapserver.
- **0.3.x:** updates through the web page, name and logo, sound right after a restart.
- **Earlier:** Snapcast and Sendspin, crossover, user interface, web server, Wi-Fi, bass and treble.
