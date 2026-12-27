# Third-party material

Ondo itself is licensed under the [No-AI-Training Copyleft License 1.0](LICENSE).

| Part | Where | License |
|---|---|---|
| [Monocypher](https://monocypher.org/) 4.0.3 | `src/fremd/monocypher/`, compiled into the program | [BSD-2-Clause or CC0-1.0](src/fremd/monocypher/LICENCE.md) |
| [Roboto](https://fonts.google.com/specimen/Roboto), (c) Google | `src/ui/schrift_daten.c`, rendered to bitmap fonts | [Apache License 2.0](licenses/Apache-2.0.txt) |
| Firmware 2.2.1.91 for the Wi-Fi chip AR6002, (c) Atheros Communications, unmodified from [linux-firmware](https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git/tree/ath6k/AR6002) | `src/fremd/atheros/`, compiled into the program and copied to the radio | [Atheros firmware license](https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git/plain/LICENSES/LICENCE.atheros-firmware): binary only, no reverse engineering |

Not part of this repository or its releases:

- The crossover plugin `babydsp` and the ALSA library by Logitech and others. Ondo uses the copies that are already on the radio.
- The [community firmware](https://sourceforge.net/projects/lmsclients/files/squeezeos/) of the Lyrion project. The installer
  downloads it from there if the radio needs it.

Logitech and Squeezebox are trademarks of Logitech. This project is not affiliated with Logitech, Lyrion, Snapcast or Music Assistant.
