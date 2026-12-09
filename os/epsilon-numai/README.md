# NumAI OS

NumAI OS is a fork of [Salty-OS v4.7](https://github.com/SaltyMold/Salty-OS/tree/Salty-OS-v4.7) for the NumWorks N0120. In the Slot B home screen, the **Calculation** tile opens an installed [NumAI](https://github.com/cis5123467-sudo/numai) external app through the normal external-app loader.

The bundled 26.4.0 installer writes NumAI to the Slot B external-app area, where the **Calculation** tile opens it. You can also update NumAI separately through the external-app installer. The tile opens the built-in Calculation app when NumAI is missing or has an incompatible entry point, when external apps are hidden, or when exam mode is active. The stock Slot A home screen is independent.

**NumAI OS v0.1.4-r1** bundles **NumAI v0.1.4-r6**. Calculation passes the active palette through a short-lived memory handoff. **Settings → About → NumAI app version** shows the version Calculation selects, including a compatible copy installed over USB. The [release assets](https://github.com/cis5123467-sudo/numai-os/releases/tag/0.1.4-r1) include the bundled launcher and the Slot B userland DFU.

## Firmware targets

- **Epsilon 26.4.0** uses the Salty-OS v4.7 fork in this repository.
- **Epsilon 24.8.0** uses the matching upstream Epsilon source and the Calculation redirect in [epsilon-24.8.0.patch](tools/numai-os/epsilon-24.8.0.patch). This target uses the stock Epsilon 24 interface.

Both launchers are built for **N0120**. The 26.4.0 launcher accepts either 24.8.0 or 26.4.0 in Slot A for both installation and launch of the 26.4.0 image. The cross-version Slot B handoff was checked in the emulator. The full boot of this modified image on 24.8.0 still needs a hardware check. The separate 24.8.0 launcher installs and starts the 24.8.0 image from matching firmware. Each installer verifies the Slot B userland write. The bundled installer also verifies the NumAI app write. If Slot B already contains firmware or apps, it prompts before erasing them. Back cancels before any write. The installer leaves the Slot B kernel and device settings in place.

The USB connection screen and WebUSB landing page point to `my.numworks.com`.

## First launch

The 26.4.0 build opens onboarding in English and defaults to United Kingdom on first setup. NumAI OS opens a welcome screen that explains the Calculation tile and where to find NumAI's Courses. On 26.4.0 it also walks through the inherited theme and external-app shortcuts. On 24.8.0 it continues into the native language and country setup. Finishing setup records completion in the installed Slot B image.

## Omega theme

Omega is built into the 26.4.0 userland. On the NumAI OS home screen, hold **(** and **)** together (the **P** and **Q** keys), then press **Alpha** to move from Default to Omega. Hold the same two keys and press **Shift** to go back. Omega also appears in **Settings → Themes**. Reopen **Calculation** after switching themes to apply the new colours in NumAI. The **Follow NumAI OS theme** preference in NumAI can switch back to the gold palette.

## Building

Use **v0.1.3-r2** as the baseline for future builds.

Build the 26.4.0 Slot B userland from the root with GNU Make and the upstream toolchain:

```sh
gmake -C epsilon -j8 PLATFORM=n0120 SALTY_OS_VERSION=0.1.4 EMBED_EXTRA_DATA=1 userland.onboarding.allow3rdparty.B.dfu
```

For 24.8.0, check out upstream Epsilon commit `492874448a28d185554342f50cd65dd7b839a457`, apply `tools/numai-os/epsilon-24.8.0.patch` in that checkout and run:

```sh
gmake -j8 PLATFORM=n0120 EMBED_EXTRA_DATA=1 userland.onboarding.allow3rdparty.B.dfu
```

Use [Salty-OS Launcher v4.7](https://github.com/SaltyMold/Salty-OS-Launcher/tree/Salty-OS-v4.7) at commit `baeb06a2ccd86ae59a68de728447c34ae2566e9c` to package either result. Apply [launcher.patch](tools/numai-os/launcher.patch) in the launcher checkout. Build its base app with GNU Make and package it with:

```sh
gmake PLATFORM=device build
python3 scripts/patch_dfu.py output/device/app.nwa path/to/slot-b-userland.dfu 120 numai-os-launcher.nwa
```

The launcher defaults to 26.4.0. Use a fresh launcher build directory for the 24.8.0 target and set `NUMAI_LAUNCHER_FLAGS` to the target's version and Slot B external-app boundary. See [Launcher build flags](tools/numai-os/README.md) for the exact arguments. Packaging copies the Slot B userland element and leaves the separate device-name element out of the launcher. The optional linked NumAI app adds its own install record.

## Validation

This prototype is intended for the N0120. The standalone app and launcher are tested with simulated EADK calls and simulated flash writes. Physical installation and the full Slot B boot sequence are unverified. NumWorks' [24.8.0 custom-userland issue](https://github.com/numworks/epsilon/issues/2371) reports third-party app crashes on hardware.

The original Salty-OS documentation and credits follow.

<img src="github_assets/banner.png" alt="Salty-OS">

<p align="center">
  <a href="https://creativecommons.org/licenses/by-nc-sa/4.0/"><img alt="CC BY-NC-SA 4.0" src="https://img.shields.io/badge/License-CC%20BY--NC--SA%204.0-525252.svg?labelColor=292929&logo=creative%20commons&style=for-the-badge" /></a>
  <a href="https://github.com/SaltyMold/Salty-OS/releases"><img alt="Latest Release" src="https://img.shields.io/github/v/release/SaltyMold/Salty-OS?label=Release&labelColor=292929&color=green&logo=github&style=for-the-badge" /></a>
  <br/>
  <a href="https://discord.gg/hpeW5Jud6p"><img alt="Membres Discord" src="https://img.shields.io/badge/dynamic/json?url=https%3A%2F%2Fdiscord.com%2Fapi%2Finvites%2FhpeW5Jud6p%3Fwith_counts%3Dtrue&query=%24.approximate_member_count&logo=discord&logoColor=white&color=blue&labelColor=292929&label=Membres&style=for-the-badge" /></a>
  <a href="https://github.com/SaltyMold/Salty-OS"><img alt="GitHub Stars" src="https://img.shields.io/github/stars/SaltyMold/Salty-OS?label=Stars&labelColor=292929&color=yellow&logo=github&style=for-the-badge" /></a>
</p>

> [!WARNING]  
> The Salty-OS Website is not finished yet.
> For now, you can only use it to flash the userland.
> For themes use the python script and for the launcher install manually ABLauncher

## Table of Contents
- [About](#about)
- [Features](#features)
- [Install Salty-OS](#install-salty-os)
- [Install themes](#install-themes)
- [How to use](#how-to-use)
- [How to build](#how-to-build)

If you need help, you can join our Discord server here : https://discord.gg/hpeW5Jud6p

<a href="https://discord.gg/hpeW5Jud6p" target="_blank"><img alt="Banner Discord" src="github_assets/discord_banner.jpg" width="400px"></a>

## About

Salty-OS is a custom userland for the numworks calculator based on the latest published version of [epsilon](https://github.com/Numworks/epsilon) (26.1.0, branch `version-26`).
NumWorks calculators boot slot A by default, then you can access Slot B with a launcher (ex: [ABLaucher](https://github.com/SaltyMold/ABLauncher-Numworks)).
If the userland crashes or if you reset it, the calculator falls back to booting slot A, but slot B isn't wiped in the process, so the custom userland is still there and can be re-launched afterward.

Here are some example of the layout of the calculator flash:
<table>
  <thead>
    <tr>
      <th>Classic Epsilon</th>
      <th>SaltyOS on Slot B (locked calculator)</th>
      <th>SaltyOS on Slot A (unlocked calculator)</th>
    </tr>
  </thead>
  <tbody>
    <tr>
      <td><img src="github_assets/slots.png" width="400" alt="Classic Epsilon flash layout"></td>
      <td><img src="github_assets/slots_salty_os.png" width="400" alt="SaltyOS on Slot B"></td>
      <td><img src="github_assets/slots_salty_os_unlocked.png" width="400" alt="SaltyOS on Slot A"></td>
    </tr>
  </tbody>
</table>

The pythons scripts are in ram, so the layout of the external flash can't affect them.
The bootloader is in another flash, the internal flash.

See more at https://nwagyu.org/reference/firmware/

## Features

The userland is build with a custom onboarding and external apps allowed.
It supports locked n0110, n0115, n0120 and also unlocked n0110 (It has not been tested on unlocked n0115 or n0120, but it could work.) with Epsilon kernel 26.4.0.

### Current

- Multiple themes simultaneously.
- A custom image wallpaper per theme.
- Custom icons per theme.
- Customizable icon form per theme.
- Custom color palette per theme.
- Toggle display of external apps.
- Salty-OS settings app (About and Themes), its information comes from the repository (Makefile, git, `themes/` folder) and from the Theme Area.
- French by default, and no Python script preinstalled.

Everything customizable via a website.

### Upcoming

Ask in [discussion](https://github.com/SaltyMold/Salty-OS/discussions/) the feature you want to add.

## Install Salty-OS

If you're unsure what to choose, choose locked calculator.

<details><summary><b>Locked calculator</b></summary>

### Userland

- Go on the [Salty-OS Website](https://salty-os.gabizar.top/install).
- Go to the [Install section](https://salty-os.gabizar.top/install).
- Click and software slot B and select Salty-OS then flash.
- For now download [ABLauncher](https://github.com/SaltyMold/ABLauncher-Numworks) and install it with [app installer](https://my.numworks.com/apps).

</details>

<details><summary><b>Unlocked calculator</b></summary>

### Flash Epsilon kernel

- Go to the [Upsilon installer](https://getupsilon.web.app/install).
- Connect your calculator.
- Choose "Custom binpack".
- Download epsilon kernel 26.4.0 from the official website with [this guide](https://nwagyu.org/reference/others/downloading-epsilon.html) or from the [archive](https://git.gabizar.top/GabiZar/Epsilon-Archive/releases/)
- Flash it at address `0x90000000` for slot A and `0x90400000` for slot B

### Userland

- Go to the [Upsilon installer](https://getupsilon.web.app/install).
- Connect your calculator.
- Choose "Custom binpack".
- Download SaltyOS from the [latest release](https://github.com/SaltyMold/Salty-OS/releases/latest)
- Flash it at address `0x90020000` for slot A and `0x90420000` for slot B

</details>

## Install themes

### Website

- Go on the [Salty-OS Website](https://salty-os.gabizar.top/install).
- Go to the [Themes section](https://salty-os.gabizar.top/themes).
- Create your own theme or choose one of the existing themes from the community.

### Python

- Create a json and a folder with the name of your theme in the `themes/themes` folder of this repo.
```sh
cp themes/themes/epsilon.json themes/themes/your_theme_name.json
cp -r themes/themes/epsilon themes/themes/your_theme_name
```

- Edit the json and the icons/wallpaper in the folder.

- Create your themes bin with the python script `themes/generate_themes.py` of this repo.
```sh
python3 themes/generate_themes.py epsilon your_theme_name
```

- Flash `theme_area.bin` at `0x90270000` for slot B and at `0x90670000` for slot A (only for unlocked calculators).
```sh
python3 tools/device/dfu.py -D themes/output/theme_area.bin -s 0x90270000
```

## How to use

Every custom feature of the os has its own keybind.
It is always both parantheses and the keybind.

| Key   | Action        |
|-------|---------------|
| Shift | Previous theme    |
| Alpha | Next theme    |
| Xnt | Toggle external apps    |

## How to build

- Clone the repo.
```sh
git clone https://github.com/SaltyMold/Salty-OS
cd Salty-OS
```

- Activate the virtual environment.
```sh
python3 -m venv .venv
source .venv/bin/activate
```

- Install the dependencies.
```sh
# Use tools/setup.sh or adapt it to your system.
```

- Build the userland for n0120 for exemple.
```sh
make -j$(nproc) PLATFORM=n0120 EMBED_EXTRA_DATA=1 userland.onboarding.allow3rdparty.B.dfu
# With onboarding
# With 3rd party apps allowed
# For slot B
# With embedded extra data
```

- Flash the userland to the calculator.
```sh
python3 tools/device/dfu.py -D output/release/n0120/userland.onboarding.allow3rdparty.B.dfu -s 0x90420000
```

## Credits

- [NumWorks](https://github.com/NumWorks) for the calculator and the original Epsilon OS.
- [yannis300307](https://github.com/yannis300307/Upsilon-Catppuccin) for the Catppuccin theme.
