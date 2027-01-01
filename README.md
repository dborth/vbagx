<h1 align="center"><img src="data/svg/logo/logo.svg" alt="Visual Boy Advance GX" width="400"></h1>

[github.com/dborth/vbagx](https://github.com/dborth/vbagx) — GPL licensed

Visual Boy Advance GX is a Game Boy / Game Boy Color / Game Boy Advance emulator for the **Nintendo GameCube**, **Wii**, **Wii U**, and **Switch**, plus a native **Linux** build for SteamOS and the desktop, built on [VBA-M](https://github.com/visualboyadvance-m/visualboyadvance-m) and the shared [`libgui`](https://github.com/dborth/libgui) UI/driver framework.

Visual Boy Advance GX is homebrew — it isn't signed by Nintendo, so your console needs to be set up to run unsigned code first. If you haven't done that yet, jump to **[Installation](#installation)** below; it links to a step-by-step guide for whichever console you have.

## Nightly Builds

Every push builds automatically. Grab the latest continuous-integration build:

| Platform                    | Status                             | Download                                      |
|-----------------------------|------------------------------------|-----------------------------------------------|
| Wii / vWii                  | [![Build Status][Build]][Actions]  | [![Download][Download]][vbagx-wii]            |
| GameCube                    | [![Build Status][Build]][Actions]  | [![Download][Download]][vbagx-gamecube]       |
| Wii U                       | [![Build Status][Build]][Actions]  | [![Download][Download]][vbagx-wiiu]           |
| Switch                      | [![Build Status][Build]][Actions]  | [![Download][Download]][vbagx-switch]         |
| Linux (SteamOS)             | [![Build Status][Build]][Actions]  | [![Download][Download]][vbagx-linux]          |

[Actions]: https://github.com/dborth/vbagx/actions/workflows/build.yml
[Build]: https://github.com/dborth/vbagx/actions/workflows/build.yml/badge.svg
[Download]: https://img.shields.io/badge/Download-blue
[vbagx-wii]: https://github.com/dborth/vbagx/releases/download/Pre-release/VisualBoyAdvanceGX-Wii.zip
[vbagx-gamecube]: https://github.com/dborth/vbagx/releases/download/Pre-release/VisualBoyAdvanceGX-GameCube.zip
[vbagx-wiiu]: https://github.com/dborth/vbagx/releases/download/Pre-release/VisualBoyAdvanceGX-WiiU.zip
[vbagx-switch]: https://github.com/dborth/vbagx/releases/download/Pre-release/VisualBoyAdvanceGX-Switch.zip
[vbagx-linux]: https://github.com/dborth/vbagx/releases/download/Pre-release/VisualBoyAdvanceGX-Linux.tar.gz

> The Wii build also runs unmodified in **vWii** (the Wii U's built-in Wii-compatibility mode), including via VC-style injection for GamePad support. The Wii U build is a separate, **native** Wii U (Aroma) application — see [Wii U](#wii-u) below for how the three options compare.

## Table of Contents

- [Features](#features)
- [Installation](#installation)
  - [All Platforms: SD Card & Folder Layout](#all-platforms-sd-card--folder-layout)
  - [Wii](#wii)
  - [GameCube](#gamecube)
  - [Wii U](#wii-u)
  - [Switch](#switch)
  - [Linux (SteamOS)](#linux-steamos)
- [Autoboot (Wii)](#autoboot-wii)
- [A Game in Its Own App (Wii U)](#a-game-in-its-own-app-wii-u)
- [Initial Setup](#initial-setup)
- [Configuration](#configuration)
  - [Button Mappings](#button-mappings)
  - [Video](#video)
  - [Emulation](#emulation)
  - [Storage](#storage)
  - [Menu](#menu)
  - [Language & Custom Fonts](#language--custom-fonts)
  - [Artwork](#artwork)
  - [Network Shares (SMB)](#network-shares-smb)
- [Game List](#game-list)
  - [Modes](#modes)
  - [Layouts](#layouts)
  - [Controls](#controls)
  - [Favorites](#favorites)
- [Gameplay](#gameplay)
- [Saves](#saves)
- [Cheats](#cheats)
- [Dynamic Recompilation (JIT)](#dynamic-recompilation-jit)
- [Super Game Boy Borders](#super-game-boy-borders)
- [Turbo Mode](#turbo-mode)
- [Importing and Exporting Cartridge Saves](#importing-and-exporting-cartridge-saves)
- [Patches (IPS/UPS)](#patches-ipsups)
- [Special Wii Controls](#special-wii-controls)
- [Building from Source](#building-from-source)
- [Credits](#credits)
- [Links](#links)

> 📜 Looking for version notes? They're in the **[CHANGELOG.md](CHANGELOG.md)**.

---

## Features

- Custom-built dynamic recompiler (JIT) for GBA games, written from the ground up for VBA-GX — see [Dynamic Recompilation (JIT)](#dynamic-recompilation-jit)
- ARAM/SD hybrid virtual memory pager on GameCube — ROM data is backed by ARAM/SD completely transparently, which is what makes the JIT possible there
- Native 48kHz audio output with no upsampling, dropout-resistant buffering, and smooth fades instead of clicks
- Wiimote, Nunchuk, Wii Classic Controller, Wii U Pro Controller, and GameCube Controller support, plus the Switch Pro Controller and Joy-Cons (pair, handheld, or a single Joy-Con held sideways), and on Linux any gamepad SDL knows, plus keyboard and mouse
- **Wii U GamePad** support — full touch + buttons on the **native Wii U build**; buttons/sticks and display (no touch) on **vWii via VC-style injection** — see [Wii U](#wii-u)
- Native Wii U, Switch and Linux versions have a **GPU shader-based ScaleFX** upscaler (GX2 on Wii U, deko3d on Switch, Vulkan on Linux). Wii U and Switch output up to **1080p**; Linux draws at the display's resolution
- **Switch touch screen** support in the menus, and the same game list, saves, cheats and network shares as every other version — see [Switch](#switch)
- Rotation sensor, solar sensor (Boktai), and rumble support — on Wii U, GamePad rumble uses a shorter, reduced-amplitude pattern than the Wiimote
- Special Wii-style motion/gesture controls built in for select games — see [Special Wii Controls](#special-wii-controls)
- Save Mode: automatically resume from a Snapshot, keep the Cartridge Save, or manage everything yourself
- Cheat code support (Libretro `.cht` format) for both GBA and GB/GBC games
- IPS/UPS patch support
- Fully customizable, per-controller button mappings, including "Match Wii Controls" per game
- SD, USB, DVD, and SMB network share support (the native Wii U build supports FAT32/exFAT/NTFS USB via Mocha, and the Switch build up to three USB drives), plus ZIP/7z archive loading
- Turbo Mode, screen zoom, widescreen, unfiltered and 240p video options, pixel perfect scaling (1x/2x/3x)
- Upscaling filters — hq2x, Scale2x, 2xBR, DDT on GameCube/Wii; ScaleFX and Sharp Bilinear on Wii U and Switch — plus scanlines
- Native loading/saving of ROMs and Cartridge Saves from Goomba (a GB emulator for GBA)
- Super Game Boy border support, loaded from the game itself or from custom `.png` files
- **Game list** with three modes, **Browse | Favorites | Recent**, and three layouts, **List**, **Cover Flow** and **Grid**. Press **+** (**Start** on GameCube, **X** on a single left Joy-Con, which has no +) on a game to mark it with a star: Favorites collects every starred game across SD, USB and SMB, and Recent shows the last 8 games you played. The button tips on the page follow whichever controller you are using. See [Game List](#game-list)
- Cover art / screenshot / artwork preview support
- **Autoboot** straight into a game: with launch arguments on the [Wii](#autoboot-wii), or as [its own app](#a-game-in-its-own-app-wii-u) on the Wii U; on [Linux](#linux-steamos), pass the game's path to `vbagx-linux`
- Open source

---

## Installation

### All Platforms: SD Card & Folder Layout

However you load Visual Boy Advance GX, it looks for its files in a `vbagx` folder at the root of your storage device. Format your SD card as **FAT32** — it's the most reliable, best-tested option across all four consoles, and the one this guide assumes throughout. USB drives, DVD, and SMB network shares are also supported (see [Storage](#storage) and [Network Shares (SMB)](#network-shares-smb)), but SD is the simplest starting point and works identically on GameCube, Wii, Wii U, and Switch. (The Linux build keeps its files in your home folder instead: see [Linux (SteamOS)](#linux-steamos).)

Once you've placed the loader files for your console (below), also create these folders and drop your content in:

```text
SD:/vbagx/
├── roms/          ← your GB/GBC/GBA ROMs, or zipped/.7z
├── saves/         ← Cartridge Saves and Snapshots
├── cheats/        ← .cht cheat files (see Cheats)
├── borders/       ← custom Super Game Boy border .png files
├── screenshots/   ← in-game screenshots and/or screenshot preview images
├── covers/        ← cover art preview images
└── artwork/       ← artwork preview images
```

Only `roms/` needs anything in it to get started — the rest are created automatically the first time they're needed. You can point the emulator at different load/save folders later from [Storage](#storage).

### Wii

1. Follow the **[Wii Homebrew Guide](https://wii.hacks.guide/)** if you haven't already installed the Homebrew Channel. This is a one-time setup per console.
2. Download the Wii build (`VisualBoyAdvanceGX-Wii.zip` above) and extract it to the root of your SD card. This adds two things:
   - `apps/vbagx/boot.dol` (plus its icon/meta files) — this is what the Homebrew Channel launches.
   - `vbagx/` — your ROMs and saves folder, per [above](#all-platforms-sd-card--folder-layout).
3. Insert the SD card, open the **Homebrew Channel**, and launch **Visual Boy Advance GX**.

Your SD card should look like this:

```text
SD:/
├── apps/
│   └── vbagx/
│       ├── boot.dol
│       ├── icon.png
│       └── meta.xml
└── vbagx/
    └── roms/
        └── ...
```

### GameCube

GameCube doesn't have anything like the Wii's Homebrew Channel sitting on the console itself — instead you boot a **loader**, a small piece of software that then launches your `.dol`. The de facto standard today is **[Swiss](https://github.com/emukidid/swiss-gc)**, a GameCube loader/multitool that can read `.dol` files straight off an SD card (via an SD Gecko or SD2SP2 adapter) and handles most other loading methods too. This README assumes Swiss.

Exactly how you get Swiss running (modchip, boot-disc exploit, Broadband Adapter, etc.) depends on your GameCube's hardware revision and what you already own — **[gc-forever.com](https://www.gc-forever.com/)** is the best community hub for GameCube homebrew and hardware guides matched to your exact setup; start there if you're not sure what applies to you.

Once Swiss is running, the **recommended setup is an SD Gecko (or SD2SP2) memory-card-slot adapter**, using the same FAT32 SD card approach as Wii/Wii U — by far the most reliable and lowest-latency option.

Visual Boy Advance GX also supports **GC Loader** and **DVD** (burned disc) loading, but be aware going in: both are noticeably rougher experiences than SD — GC Loader in particular has had more reported reliability issues in this port, and burned-disc loading is slow to start and inflexible to update. Use them only if SD Gecko/SD2SP2 genuinely isn't an option for your setup.

1. Set up Swiss (or another loader of your choice) for your GameCube — see [gc-forever.com](https://www.gc-forever.com/) for hardware-specific guides.
2. Download the GameCube build (`VisualBoyAdvanceGX-GameCube.zip` above) and extract it to the root of your SD card.
3. Boot Swiss, launch `vbagx-gc.dol` from your SD Gecko/SD2SP2, and you should land in the same file browser as the other platforms.

```text
SD:/
├── vbagx-gc.dol
└── vbagx/
    └── roms/
        └── ...
```

Note that GameCube does **not** use the `apps/` folder convention that Wii does — the `.dol` sits at the SD card root (or wherever your loader expects it), while your ROMs/saves still live in `vbagx/`, same as on Wii.

### Wii U

Wii U support comes in **three genuinely different forms** — pick the one that matches what you've set up on your console:

|                     | vWii (Homebrew Channel) | vWii (VC-style injection) | Native Wii U build |
|---------------------|--------------------------|-----------------------------|----------------------|
| What it is          | The regular **Wii** build, run inside vWii | The same Wii build, launched as its own injected Virtual-Console-style channel | A dedicated Wii U (Aroma) app, `.wuhb` |
| Requires            | Homebrew Channel *inside vWii* | Homebrew Channel *inside vWii*, plus a channel built with **[TeconMoon's WiiVC Injector Mod](https://github.com/Rodrigo-Matsuura/MoonWiiVCInjector/releases)** | **Aroma** (Wii U homebrew environment) |
| GamePad             | Not usable | Usable as an **extra controller** (buttons/sticks; no touch) | **Full support** — touch, buttons |
| Output              | vWii-level, up to 480p | Same as plain vWii | Native, up to **1080p** |
| Upscaling filters   | hq2x, Scale2x, 2xBR, DDT | Same as plain vWii | GX2 shader-based **ScaleFX** |
| Which download      | `VisualBoyAdvanceGX-Wii.zip` (Wii build) | `VisualBoyAdvanceGX-Wii.zip` (Wii build) | `VisualBoyAdvanceGX-WiiU.zip` |

If you're not sure which you want: the **native build** is the strongest experience on a console with Aroma installed — full GamePad touch, 1080p, and GPU-based ScaleFX upscaling. **VC injection** is the best you'll get out of vWii itself (a usable GamePad, at Wii-level output), and plain **Homebrew Channel vWii** is the simplest but weakest of the three.

#### Native Wii U (Aroma)

1. Follow the **[Wii U Homebrew Guide](https://wiiu.hacks.guide/)** to install **Aroma** if you haven't already. One-time setup per console.
2. Download the Wii U build (`VisualBoyAdvanceGX-WiiU.zip` above) and copy `vbagx.wuhb` to `wiiu/apps/` on your SD card, alongside your other Aroma apps. Also add the `vbagx/` folder from the same download to the SD card root.
3. Insert the SD card and turn on your Wii U — with Aroma installed, **Visual Boy Advance GX shows up as its own icon directly on the Wii U Menu**, right alongside your other software. No separate app store or launcher step needed; just select it and go.

```text
SD:/
├── wiiu/
│   └── apps/
│       └── vbagx.wuhb
└── vbagx/
    └── roms/
        └── ...
```

Note the extra `wiiu/` nesting compared to Wii: the native Wii U app folder is kept separate from vWii's own `apps/` folder so the two can coexist on the same SD card without colliding.

> ⚠️ **Run the latest Aroma.** This build is only tested against, and only intended to work on, whatever the current Aroma release is at the time you're reading this. We can't promise it'll behave — or even boot — on an old Aroma build or an outdated Wii U system version. If something looks wrong, updating Aroma first is the right move before reporting it.

**Recommended companions, installed through the same Wii U Homebrew Guide:**

- **[Mocha](https://github.com/wiiu-env/MochaPayload)** — an Aroma component that gives Cafe OS access to USB storage (FAT32/exFAT/NTFS). Without it, USB drives simply won't show up as a load/save option on the native build; SD still works fine either way.
- **[Bloopair](https://github.com/GaryOderNichts/Bloopair)** — lets you pair non-Nintendo Bluetooth controllers (Switch Pro Controller, Joy-Con, DualShock/DualSense, Xbox controllers, and others) to your Wii U as if they were a Wii U Pro Controller. Handy if you don't have a GamePad or Pro Controller handy. Bloopair works at the system level within the native Wii U environment and doesn't apply inside vWii.

#### vWii (Wii Homebrew Channel, inside Wii U)

1. Follow the **[Wii Homebrew Guide](https://wii.hacks.guide/)** to install the Homebrew Channel in vWii — the process runs from inside the Wii U's Wii mode and is otherwise the same as on a standalone Wii.
2. Follow the [Wii instructions](#wii) above exactly, using the same SD card — the vWii build is the Wii build.
3. Boot into vWii on your Wii U (from the Wii U Menu) and launch it from the Homebrew Channel, same as on Wii.

This is the simplest Wii U path, but it's also the most limited one: no GamePad support at all. For GamePad support without going all the way to the native build, see VC-style injection below.

#### vWii via VC-style injection (GamePad support)

Rather than launching Visual Boy Advance GX from the Homebrew Channel every time, you can package it as its **own injected channel** using **[TeconMoon's WiiVC Injector Mod](https://github.com/Rodrigo-Matsuura/MoonWiiVCInjector/releases)**. This installs it as a Virtual-Console-style title in your vWii NAND rather than something launched through the Homebrew Channel, which is what lets you use the Wii U GamePad for display (without touch) and as an extra controller.

At a high level:

1. Install the Homebrew Channel in vWii first (see [vWii](#vwii-wii-homebrew-channel-inside-wii-u) above) — you'll still want it for updates and other homebrew.
2. Download and run **TeconMoon's WiiVC Injector Mod** on a PC, and choose **Wii Homebrew Injection (DOL)** as the injection type.
3. Point it at Visual Boy Advance GX's `boot.dol` (from the Wii build), and pick one of the available **GamePad Emulation** modes so the injector configures GamePad input for the resulting channel.
4. Build the injected package and install it to your Wii U's vWii NAND with the tool of your choice (the injector's own documentation covers this step, since it depends on your existing vWii setup).
5. Keep the `vbagx/` ROMs/saves folder on your SD card exactly as described [above](#all-platforms-sd-card--folder-layout) — the injected channel reads from the SD card the same way the Homebrew Channel version does.

Consult the injector's own documentation/thread for anything version-specific — like forwarder tooling, this is third-party software this README doesn't track closely.

---

### Switch

The Switch version is a native application that runs from the Homebrew Menu on a Switch with custom firmware (Atmosphere). It plays in both handheld and docked mode, and outputs up to **1080p**.

1. Follow the **[Switch Homebrew Guide](https://switch.hacks.guide/)** to set up custom firmware and the Homebrew Menu if you haven't already. One-time setup per console.
2. Download the Switch build (`VisualBoyAdvanceGX-Switch.zip` above) and copy its `switch/` folder to the root of your SD card. This puts `vbagx.nro` in `switch/vbagx/`.
3. Put your games in the `vbagx/` folder at the root of the SD card, as on every other version (see [All Platforms: SD Card & Folder Layout](#all-platforms-sd-card--folder-layout)).
4. Start **Visual Boy Advance GX** from the Homebrew Menu. Open the Homebrew Menu by holding **R** while starting a game ("title takeover") rather than from the Album, which gives applications far less memory.

```text
SD:/
├── switch/
│   └── vbagx/
│       └── vbagx.nro
└── vbagx/
    ├── settings.xml      ← created the first time you run it
    └── roms/
        └── ...
```

The app's own files all live in `vbagx/` on the SD card: `settings.xml`, `favorites.txt` and `recent.txt`, any [custom font](#language--custom-fonts), and the `roms/`, `saves/`, `cheats/`, `screenshots/`, `covers/` and `artwork/` folders. Nothing is written to `switch/`, so you can update Visual Boy Advance GX by replacing `vbagx.nro` alone.

#### Controllers

Every controller works in the menus and in games, and each kind has its own [button mapping](#button-mappings), set up so you can start playing without changing anything:

| Controller | How it works |
|---|---|
| **Pro Controller** | The full set of buttons: A/B/X/Y, D-pad, L/R, ZL/ZR, +/−, and both sticks. |
| **Joy-Con pair** (and **handheld mode**) | The same buttons and mapping as the Pro Controller. In handheld mode the console's own controls are Player 1. |
| **A single Joy-Con** (held sideways) | Its four face buttons are named by where they are: **right is A, bottom is B, top is X, left is Y**. SL and SR are **L** and **R**, and the stick moves the pointer in the menus and acts as the D-pad in games. Start and Select are on the + (right Joy-Con) or − (left Joy-Con) button and on SR. |

Up to four players can connect at once. The **controller status bar** in the menu footer shows what is connected to each player slot, with each controller's battery level beneath it.
In a game for two or more, the arrows beside the strip open the **Players** screen, to change which player a controller is. The Wii U GamePad is always Player 1, and in a single-player game every controller is. Changes last until another game is loaded. Only Super Game Boy games take more than one player: the listed ones get their places when loaded, and any other once the game asks for them. GameCube has neither the strip nor this screen: the port a controller is plugged into is its player.

- **The touch screen** works in the menus: tap to click, and drag to scroll (see [Controls](#controls)). It is not used in games.
- **Opening the in-game menu.** The Switch does not hand the HOME button to applications, so the in-game menu opens with **right stick left**, or **L + R + +** held together (**L + R + −** on a single left Joy-Con). You can change this under **Button Mappings → General Mappings → Menu Toggle** (see [Button Mappings](#button-mappings)).
- **Turbo Mode** is on the right stick by default; a single Joy-Con, which has no right stick, uses a click of its stick instead. You can choose another button under **Turbo Mode Button**.
- **Motion games** (Yoshi's Universal Gravitation, Kirby's Tilt 'n' Tumble, WarioWare: Twisted) use the controller's motion sensor, which is only switched on while such a game is playing. Hold a Pro Controller or Joy-Con (a pair, or a single one sideways) flat in front of you like an NES controller and tilt it like a steering wheel; in handheld mode, hold the console upright and tilt it as you would a Game Boy Advance. In Yoshi's Universal Gravitation the picture turns with you.
- **Rumble** is a short tick in the menus, and the game's own rumble where a game has it; see [Menu](#menu).

#### Pressing HOME, sleep and closing the software

Pressing **HOME**, putting the console to sleep, or opening any system overlay **saves your game** (according to your [Save Mode](#save-mode)) and pauses the emulator, with the sound off, until you return. If you then choose **Close Software** from the HOME menu, nothing more is lost: the save has already been written.

Quitting Visual Boy Advance GX from its own **Exit** button returns you to the Homebrew Menu.

#### Storage

- **SD card** (FAT32 recommended). The `vbagx/` folder at its root is where everything lives.
- **USB drives**, up to three at once (FAT32 and exFAT), connected to the dock or to the console's USB port. They can be plugged in and removed while the app is running, and each one appears in the device list as it is mounted. See [Storage](#storage).
- **SMB network shares** over Wi-Fi or a wired adapter. The first connection brings the console's network up, which can take a few seconds. See [Network Shares (SMB)](#network-shares-smb).

#### Video

The picture is drawn at 1080p docked and 720p handheld. The **ScaleFX** and **Sharp Bilinear** upscalers and the **Scanline Overlay** are available (see [Video](#video)); the default is **Sharp Bilinear**, with **16:9** aspect ratio correction on.

---

### Linux (SteamOS)

The Linux build runs on SteamOS and on any Linux desktop with Vulkan. It starts fullscreen at the desktop's resolution, or in a 1280x720 window if `LIBGUI_WINDOWED=1` is set, and **F11** switches between the two.

On a Wayland desktop the app runs natively where the compositor supports the `fifo-v1` protocol (recent versions of the major desktops do), and otherwise through XWayland, which the credits show as **x11**. Both work. To force native Wayland, start it with `SDL_VIDEO_DRIVER=wayland` set; SDL avoids that by default on compositors without `fifo-v1` because performance can suffer.

1. Download the Linux build (`VisualBoyAdvanceGX-Linux.tar.gz` above). It is built for the current SteamOS, on 64-bit x86 (x86_64). Desktop distributions need glibc 2.41 or newer.
2. Extract it to a folder of your choice, which makes a `vbagx` folder. Keep the `lib/` folder next to `vbagx-linux`: it holds the libraries your system may not have (SDL3, Tremor and mxml).
3. Run `./vbagx-linux` from that folder.

- **Starting a game.** `vbagx-linux` opens the game list. `vbagx-linux /path/to/game.gba` starts straight into that game; it must be in your home folder or on a removable drive. In Steam, add `vbagx-linux` as a non-Steam game and put the path in its launch options.
- **Files.** Settings are in `~/.config/vbagx/`. Put your ROMs in `~/Games/GBA/`. Everything else is in `~/.local/share/vbagx/`: `saves/`, `cheats/`, `screenshots/`, `covers/`, `artwork/` and `borders/`. `XDG_CONFIG_HOME` and `XDG_DATA_HOME` are honoured when they point inside your home folder. ROMs can also be kept anywhere else in your home folder: browse to them, and the folder is remembered. A removable drive (an SD card or USB drive the system has mounted under `/run/media` or `/media`) is listed as a storage device, up to three at a time, and is read for games and saves like the SD card is, using a `vbagx/` folder at its root (ROMs in `vbagx/roms/`). Snapshots are interchangeable with the other versions.
- **Controllers.** Any gamepad SDL knows works, including the Steam Input virtual gamepad. A gamepad has its own button mappings (**Gamepad**); the defaults put B on the left face button, A on the bottom one, L and R on the shoulder buttons, Select on Back and Start on Start. SDL names the face buttons by position, so the bottom button is A on every pad. Push the right stick right to fast forward. The in-game menu opens with **right stick left**, **L + R + Start**, or the **Guide** button where the system lets the game have it. Games with tilt sensors use the pad's motion sensor where it has one. On a handheld its own controls are not a player: they share Player 1 with whichever controller you plug in, so an external gamepad is always Player 1, the next ones Player 2 to 4, and the handheld's buttons still work as Player 1. Without an external gamepad they are Player 1 alone. A controller keeps its player number while it stays connected, and one plugged in later takes the lowest free number. The handheld is shown in the GamePad slot of the controller strip with the system's battery.
- **Keyboard and mouse.** Arrows move, **Z** is B, **X** is A, **Q** and **E** are L and R, **Shift** is Select, **Tab** is Start, and **C** fast forwards. In the menus **Enter** is A and **Esc** (or **Backspace**) is B. In a game, **Esc** opens the in-game menu, and pressing it again there returns to the game. **F1** is the Home button. The mouse points. The wheel steps through the menus.
- **Touch screen.** Works in the menus and in games that are played with a pointer, as on the Wii U and Switch. In Steam's Game Mode the app has the system pass real touches through, so a tap clicks what is under your finger when you lift, and dragging scrolls.
- **Video.** The **ScaleFX** and **Sharp Bilinear** upscalers and scanlines run on the GPU through Vulkan, as on the Wii U and Switch.
- **Network shares** are not built in: mount the share with your desktop or `/etc/fstab` and open it from your home folder.

To build it yourself, see [Building from Source](#building-linux).

## Autoboot (Wii)

Visual Boy Advance GX can start straight into a game, with no game list. The game is passed to the app as two launch arguments, from the Homebrew Channel or from WiiFlow:

| Argument | What to give | Example |
|---|---|---|
| 1 | The folder the ROM is in, starting with `sd:/` or `usb:/`, with no file name | `sd:/vbagx/roms` |
| 2 | The ROM's full file name, with its extension | `Super Game.gba` |

Both are needed. The ROM can be uncompressed, a `.zip`, or a `.7z` (the first file in it is loaded). Give the whole file name: a partial one matches the first file that contains it.

### From the Homebrew Channel

Each channel in the Homebrew Channel is a folder in `apps/` holding a `boot.dol`, so give the game its own folder, with a copy of Visual Boy Advance GX's `boot.dol`, a `meta.xml` and, if you like, its own `icon.png`:

```text
SD:/apps/supergame/
├── boot.dol          ← copied from apps/vbagx/
├── meta.xml          ← with the <arguments> below
└── icon.png
```

```xml
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<app version="1">
  <name>Super Game</name>
  <short_description>Visual Boy Advance GX</short_description>
  <long_description>Super Game, started in Visual Boy Advance GX</long_description>
  <arguments>
    <arg>sd:/vbagx/roms</arg>
    <arg>Super Game.gba</arg>
  </arguments>
  <ahb_access />
</app>
```

Each `<arg>` is one argument, so names with spaces need no quoting. A `&` in a name must be written `&amp;`. When you update Visual Boy Advance GX, copy the new `boot.dol` into these folders too.

### From WiiFlow

In the WiiFlow plugin `.ini` for Visual Boy Advance GX, set these two lines and leave the rest as they are:

```text
dolFile=apps/vbagx/boot.dol
arguments={device}:/{path}|{name}
```

The `|` separates the two arguments. A third `|{loader}` argument, found in some plugin files, is ignored. Games on a USB drive need a FAT32 partition. WiiFlow keeps its game list in a cache, so use **Reload Cache** after adding games.

### While autobooted

- The in-game menu has **Exit** in place of **Main Menu**. It returns to the loader that started the game, or to the Wii Menu if there is none; the **Exit Action** setting is not used.
- **Load Device** and **Save Device** are set to the drive named in the first argument, and saved in your settings. Saves for a game on `usb:/` therefore go to USB.
- Your usual `settings.xml`, [Save Mode](#save-mode) and button mappings apply.
- If the game cannot be loaded, Visual Boy Advance GX opens as usual.

---

## A Game in Its Own App (Wii U)

On the native Wii U build, a game can be packed together with Visual Boy Advance GX into its own `.wuhb`, with its own icon on the Wii U Menu. Starting it goes straight into the game, with no game list, and the in-game menu has **Exit** in place of **Main Menu**. (On the Wii, see [Autoboot](#autoboot-wii): the Homebrew Channel and WiiFlow pass the game as launch arguments. The Wii U has no launch arguments, so the game travels inside the app.)

The **Autoboot Kit** (`VisualBoyAdvanceGX-WiiU-Autoboot-Kit.zip`, on the same download page as the app) has everything needed: `vbagx-wiiu.rpx`, the `wuhbtool` that packs a `.wuhb`, build scripts for Windows and Linux/macOS, and step-by-step instructions in its `README.md`. In short: put the ROM in the kit's `content/` folder, run the build script, and copy the `.wuhb` to `wiiu/apps/`.

Aroma shows a `.wuhb`'s `content` folder to the app as read-only. What Visual Boy Advance GX finds there:

```text
content/
├── Super Game.gba        the ROM (`.gba`, `.gb`, `.gbc`, `.sgb`, or a .zip of one). The only ROM here is the game
├── autoboot.ini     optional: title =, rom =, settings =
└── settings.xml     optional: settings for this game
```

- **The Game page shows the game's name:** `title` from `autoboot.ini`, or the ROM's file name. Use `rom` if `content/` holds more than one file that could be a ROM.
- **Saves are on the SD card.** The Cartridge Save and Snapshots go in `vbagx/saves`, named after the ROM's file name, and [Save Mode](#save-mode) works as usual. They are shared with the full app if it is installed. A `.7z` cannot be used inside an app; a `.zip` can.
- **Settings are read-only.** The SD card's `settings.xml` applies first, then the one in `content/` over it. Changes made in the menu last until you leave; neither file is written, so a bundled game never changes the full app's settings. A `settings.xml` made by the app also holds your network share's login: trim it to what the game needs before sharing the app.
- **If the app cannot start its game** (no ROM, a name in `autoboot.ini` that is not there, a ROM that cannot be loaded), it says why and opens as usual, with the game list.

---

## Initial Setup

The first time you run Visual Boy Advance GX, it writes a new `settings.xml` next to the app (in `apps/vbagx/` on Wii, `wiiu/apps/vbagx/` on Wii U, and `vbagx/` on the SD card root on GameCube and Switch; in `~/.config/vbagx/` on Linux) to store your configuration. If you're upgrading from a previous version, the emulator may start with a message that your preferences have been reset — you'll need to set them again.

On launch, the emulator drops you into the [game list](#game-list). Navigate with the D-Pad, the Wiimote pointer, or the left stick (it moves the pointer), and select with the **A** button; press **B** to swap between controlling the list and controlling the buttons. Press **Home** at the main menu to exit — what exactly that does is configurable, see [Menu](#menu). Click the logo to see the credits.

## Configuration

Press **A** on the **Settings** box from the main menu to open the settings screen. **Reset Settings** restores everything to defaults; **Go Back** returns to the game list.

### Button Mappings

Configure the GBA/GB controller independently for each input device you have connected (GameCube Controller, Wiimote, Nunchuk+Wiimote, Classic Controller, Wii U Pro Controller, Switch Pro Controller, Joy-Cons, and on Linux an SDL gamepad). Different controls are used depending on what's plugged into the Wii Remote — Nunchuk means Nunchuk + Wii Remote. GameCube controllers can be used at the same time as Wii Remotes, controlling the same player. Press **Home** while configuring to cancel.

Game Boy and Game Boy Color games don't have L and R buttons — those only work in Game Boy Advance games.

Whatever controls you choose here can be overridden for certain games by choosing **Match Wii Controls** (or **Match GC Controls** on GameCube) at the top of the Button Mappings screen, with the appropriate expansion plugged in — see [Special Wii Controls](#special-wii-controls). Games without special Wii controls just use whatever you configured here.

In addition to the controls you configure, these always apply:

| Input | Action |
|---|---|
| Escape (keyboard) | Opens the emulator's in-game menu (for gamepads, see **Menu Toggle** below) |
| Right analog stick (by default) | Fast forward (see **Turbo Mode Button** below) |
| Right analog stick | Zoom (if enabled) |
| + / - | Game Boy Start / Select |

The **General Mappings** screen (reached from Button Mappings) also lets you configure:

| Setting | Options |
|---|---|
| **Turbo Mode** | On/off |
| **Turbo Mode Button** | Which button fast forwards while held (see [Turbo Mode](#turbo-mode)); the default is the right stick (a click of the stick on a single Joy-Con) |
| **Map ABXY to Right Stick** | Off by default. Lets a right analog stick stand in for the four face buttons, following your mappings. The stick then still does its other jobs: left opens the menu unless **Menu Toggle** is set to something else, and right fast forwards unless **Turbo Mode Button** is |
| **Menu Toggle** | Which button/combo brings up the in-game menu. The default accepts all of them: **Home**, **right stick left**, **L3 + R3**, **L + R + Start/+**, and on Wiimotes **1 + 2 + +**. Home does not exist on Switch, where the other combinations are used (a single left Joy-Con uses **L + R + −**). **Plus + Minus** or **ZL + ZR** can be chosen instead of the default; a controller without the chosen buttons keeps the default combinations |

### Video

| Setting | Options |
|---|---|
| **Output Mode** *(GameCube/Wii only)* | Automatic (recommended), NTSC (480i), NTSC (480p), PAL (576i), European RGB (240i), NTSC (240p), European RGB (240p). Applies to the game; the menu uses the console's preferred mode |
| **Aspect Ratio** | **Original** keeps the handheld’s square pixels, **Partial Stretch**, **Stretch to Fit** |
| **TV Shape** *(GameCube only)* | 4:3 or 16:9. Tells the emulator which TV it is drawing on; the Wii, Wii U, Switch and Linux detect it. Applies to the menu and games, and is also in Settings - Menu |
| **Bilinear Filtering** | On/Off — has no effect when Sharp Bilinear is selected as the Wii U, Switch or Linux upscaling filter (the setting shows **N/A**), since that filter does its own filtering |
| **Hardware Softening** *(GameCube/Wii only)* | Off, Auto, Sharp, Soft |
| **Upscaling** | GameCube/Wii: None, hq2x, hq2x Soft, hq2x Bold, Scale2x, TV Mode, 2xBR, 2xBR-lv1, DDT · Wii U, Switch and Linux: None, ScaleFX, Sharp Bilinear |
| **Scanline Overlay** | On/Off |
| **GBA / GB Screen Zoom** | Horizontal and vertical zoom, kept separately for GBA and GB/GBC |
| **GBA / GB Pixel Perfect** | Off, 1x, 2x, or 3x — overrides zoom and aspect ratio for a crisp integer-scaled image |
| **Screen Position** | Nudge the output if it isn't centered on your display |

### Emulation

| Option | Notes |
|---|---|
| **Dynamic Recompilation** *(GBA only)* | See [Dynamic Recompilation (JIT)](#dynamic-recompilation-jit) |
| **Frameskip** *(GBA only)* | On/Off |
| **Hardware** *(GB/GBC only)* | GB, SGB, GBC, or Auto — forces Super Game Boy mode when set to SGB, even for Game Boy Color games |
| **Super Game Boy Border** | See [Super Game Boy Borders](#super-game-boy-borders) |
| **Custom Palette** *(GB only)* | Opens the palette editor |
| **Mono Screen Palette** *(GB only)* | Green Screen or Monochrome Screen tint |
| **Mono Colorization** *(GB only)* | On/Off — built-in color palettes for select unpatched monochrome games |
| **Show Framerate** | Displays an on-screen FPS counter |
| **Offset from UTC (hours)** | For GB/GBC real-time-clock games — only needed if you share the same Cartridge Save across time-zone-aware platforms |

### Storage

| Option | Options |
|---|---|
| **Load Device** | SD, USB, DVD, Network, Auto |
| **Save Device** | SD, USB, Network, Auto |
| **Load Folder** | Opens an on-screen keyboard to set a custom ROM folder |
| **Save Folder** | Opens an on-screen keyboard to set a custom save folder |
| **Cheats Folder** | Opens an on-screen keyboard to set a custom cheats folder |
| **Screenshots Folder** | Opens an on-screen keyboard to set a custom screenshots folder |
| **Covers Folder** | Opens an on-screen keyboard to set a custom covers folder |
| **Artwork Folder** | Opens an on-screen keyboard to set a custom artwork folder |

On Linux the devices are **Home Folder**, **USB** (removable drives the system has mounted) and **Auto**; there is no DVD or Network choice.

Which saves are written and loaded for you automatically is set by the **Save Mode**, on the Saves screen — see [Saves](#saves).

### Menu

| Option | Options |
|---|---|
| **Exit Action** *(GameCube/Wii only)* | Where **Exit** takes you. Wii: Auto, Return to Loader, Return to Wii Menu, Power off Wii. GameCube: Return to Loader, Reboot |
| **Wiimote Orientation** *(Wii and Wii U only)* | Vertical, Horizontal — only for a Wiimote with nothing plugged into it |
| **Music Volume** / **Sound Effects Volume** | |
| **Language** | See [Language & Custom Fonts](#language--custom-fonts) |
| **Preview Image** | See [Artwork](#artwork) |
| **Game List View** | List, Cover Flow, Grid — see [Layouts](#layouts) |
| **Rumble** | Enabled/Disabled — a short tick as you move through the menus, and a game's own rumble. On Wii U, the GamePad uses a shorter, reduced-amplitude pattern than the Wiimote; on Switch it is a light tick in the controller's HD rumble; on Linux it uses the gamepad's rumble, where it has one. A tap on the touch screen gives a lighter pulse than the tick; dragging gives none |

### Language & Custom Fonts

For Japanese or Korean, supply a matching font file yourself — `jp.ttf` or `ko.ttf` — placed in your app folder (`apps/vbagx/` on Wii, `vbagx/` on the SD card root on Wii U and Switch — the same folder as `settings.xml` — alongside `vbagx-gc.dol` on GameCube). On Linux, put it in `~/.local/share/vbagx/`. Once the font file is in place, select that language from **Settings → Menu → Language** and it switches fonts automatically.

You can also customize the menu's background music by dropping a `bg_music.ogg` into the same app folder (`~/.local/share/vbagx/` on Linux).

### Artwork

Cover art, screenshots, or general artwork can be shown on the main menu when a game is highlighted. Pick which one to display under **Settings → Menu → Preview Image**. Each image lives in its matching folder (`vbagx/covers`, `vbagx/screenshots`, `vbagx/artwork`) and must be a PNG named exactly the same as the ROM (e.g. `Pokemon Emerald.png` for `Pokemon Emerald.gba`), no larger than 640×480 and 512 KB. A file over 512 KB is not shown: larger images are slower to load, so shrink or compress it. **240×160** for GBA, **160x144** for GB/GBC, and **256x224** with the SGB border are the recommended sizes. The Cover Flow and Grid [layouts](#layouts) show the same images; a game without one gets a placeholder.

### Network Shares (SMB)

To load or save over your LAN, enter your SMB share settings under **Settings → Network**: **IP**, **Name** (the share name), **Username**, and **Password**. **Name** may also include a folder inside the share, e.g. `Roms/GBA`: the share is then used as if that folder were its root (the folder has to exist).

> 🔑 If your SMB share doesn't have a password, **leave the Password field blank** — don't type anything into it. An empty password connects as guest.

Network Shares (SMB) uses `libsmb2` on all four consoles, with the SMB dialect auto-negotiated (SMB2/3) rather than hardcoded — meaning it talks to modern Windows/Samba shares out of the box. One share can be connected at a time. The Linux build has no share support of its own: mount the share with your desktop or `/etc/fstab` and open it from your home folder.

---

## Game List

The game list loads automatically on startup and lists the contents of your `vbagx/roms` folder (or wherever you've pointed Load Folder — see [Storage](#storage)). Open a game — uncompressed, or zipped in a `.zip`/`.7z` archive — to load it, or open **Up One Level** to navigate.

The page is made of:

- **Mode tabs** in the header: Browse, Favorites and Recent.
- **The list**, in one of three [layouts](#layouts). A strip across its top says where you are — the open folder, or the mode — and which entry you are on (*9 of 13*).
- **The game's image** beside the list (List layout), from the folder chosen under **Settings → Menu → Preview Image**.
- **Button tips** along the bottom of the list: what the buttons of the controller you are using do. They change when you press a button on another controller, and they are only shown for buttons that make sense at that moment (a favorite can't be added to a folder).
- **Settings** at the bottom left and **Exit** at the bottom right.

### Modes

- **Browse** — your folders and games, device by device. It remembers the folder you were in.
- **Favorites** — every game you have starred, from every device, sorted by name. Games open from it like from any other folder.
- **Recent** — the last 8 games you played, newest first.

Step through the modes with the mode buttons (see [Controls](#controls)), or click a tab. Next from Recent goes to Browse. Each mode remembers its selection, and after a game or a restart the list opens in the mode you left it in.

### Layouts

- **List** — rows, eight to a page, with the game's image beside them.
- **Cover Flow** — the covers in a row, the selected one in front; folders and **Up One Level** are tiles in the row like any other entry.
- **Grid** — covers in a grid, with a scroll bar on the side.

Switch layouts with the view button (see [Controls](#controls)), by clicking one of the three icons at the top right of the list, or under **Settings → Menu → Game List View**. The layout you leave the list in is the one it opens with. Cover Flow and Grid need some memory for the covers; if there isn't enough free memory for them, the list stays in the List layout.

### Controls

| Controller | Open | Favorite | Previous / next mode | Next layout |
|---|---|---|---|---|
| GameCube controller | **A** | **Start** | **L** / **R** | **Y** |
| Wii Classic Controller, Wii U Pro Controller, Wii U GamePad | **A** | **+** | **L** / **R** | **Y** |
| Switch Pro Controller, Joy-Con pair, handheld | **A** | **+** | **L** / **R** | **Y** |
| A single right Joy-Con (sideways) | its right button (**A**) | **+** | **SL** / **SR** | its left button (**Y**) |
| A single left Joy-Con (sideways) | its right button (**A**) | its top button (**X**) | **SL** / **SR** | its left button (**Y**) |
| Wiimote | **A** | **+** | **1** / **-** | **2** |
| Wiimote with a Nunchuk | **A** | **+** | **C** / **-** | **2** |
| Wiimote held sideways | **2** | **+** | (none) / **-** | click the icons |
| SDL gamepad (Linux) | **A** (bottom button) | **Start** | **L** / **R** | top button |
| Keyboard (Linux) | **Enter** | **Tab** | **Q** / **E** | **Y** |
| Mouse (Linux), Wii U GamePad, Switch or Linux touch screen | click or tap | — | click or tap a tab | click or tap the icons |

- **Up / Down** move through the list. In the List layout, **Left / Right** turn the page; in Cover Flow they move along the covers; in Grid they move in all four directions. The left analog stick moves the pointer instead.
- **-** also steps to the next mode on any controller that has it.
- A sideways Wiimote's 1 and 2 are its B and A, so they are never used for anything else on that page; with a Wiimote held sideways, change the layout with the pointer, or under Settings.
- **Touch.** A tap clicks when your finger lifts, so a swipe never clicks anything. Drag a list up or down to scroll it (a quick flick keeps it coasting, and putting a finger down stops it without clicking what is under it); in Cover Flow, drag sideways to spin the covers, and a flick sends them flying until they settle on one; in Grid, drag up or down. The settings and saves lists scroll the same way. Touch anywhere along a scroll bar to hold its handle, and drag it. A tap gives a light vibration; dragging gives none.
- A pointer or touch can always click a row or cover, a tab, the layout icons, the scroll bar, **Settings** and **Exit**. **Home** exits (on Wii U it opens the Wii U menu overlay); the Switch has no Home for applications, so use **Exit**. On Linux, Home is **F1**, or the **Guide** button where the system lets the app have it.

### Favorites

Press the favorite button (**+**, **Start** on GameCube, **X** on a single left Joy-Con, which has no +) on a game in the list to add it to your favorites, and again to remove it. A favorite has a star at the right end of its row. Folders and files inside a 7z archive can't be favorites; the 7z itself can.

In **Favorites** the favorite button removes the highlighted entry. In **Recent** it adds or removes a favorite.

The lists are kept in `favorites.txt` (up to 300 favorites) and `recent.txt` next to `settings.xml`, one path per line.

## Gameplay

Once you choose a game, it starts. Press **Home** to open the in-game menu (Saves, Button Mappings, Reset, Game Settings). Where a controller has no Home button — on the Switch, any controller — push the **right stick left** or hold **L + R + Start/+** instead (see **Menu Toggle** under [Button Mappings](#button-mappings)). Select **Main Menu** to return to the [game list](#game-list), or **Close** to resume play.

- **Saves** manages your Snapshots and the game's Cartridge Save, and sets the Save Mode (see [Saves](#saves)).
- **Button Mappings** opens the [button mapping](#button-mappings) screen. For games with [special Wii controls](#special-wii-controls) it also holds the Match Wii Controls choice, and while that is on the button wears a small **Wii** (**GC** on GameCube) badge.
- **Reset** resets the current game.
- **Game Settings** has Emulation, Video, Screenshot, and Cheats (your loaded cheat codes, below).

If you're playing a Boktai game with the solar sensor active, a Weather button beside Game Settings lets you set the in-game weather; sunlight is based on the weather, time of day, and the angle of your Wiimote. Note that if it's night time for real, there won't be any sun regardless of what you set the weather to.

## Saves

Visual Boy Advance GX has two kinds of saves: the **Cartridge Save**, the game's own in-game save (only applicable to games that have one), and **Snapshots**, which capture exactly where you are and let you resume later. Loading a Snapshot replaces the Cartridge Save's contents in memory, so be careful. Open **Saves** from the in-game menu (press **Home** while playing) to manage them. See [Importing and Exporting Cartridge Saves](#importing-and-exporting-cartridge-saves) for moving saves to or from other platforms.

### Save Mode

**Save Mode** decides what Visual Boy Advance GX saves and loads for you, without being asked. It is the button beside **Go Back** at the bottom of the Saves screen: it shows the current mode, and clicking it opens the list of three. Your choice is remembered.

- **Snapshot** (default) — Picks up exactly where you left off, as if you never turned the console off. Opening the game loads its *Auto Snapshot*, which is saved when you leave the game for good. Load an earlier Snapshot from the **Saves** screen and quit, and the game comes back there next time. If a game has no Auto Snapshot yet, its Cartridge Save is loaded instead.
- **Cartridge Save** — Like a real console: the game's own save is kept for you, and the game starts fresh each time. Opening the game loads its Cartridge Save (`.sav`), which is saved when you leave the game for good.
- **Manual** — Nothing is saved or loaded unless you do it yourself from the **Saves** screen.

**Leaving the game for good** means quitting Visual Boy Advance GX (from the game, or from the menu), the console shutting it down, or choosing another game. Only then is the autosave written. To keep your progress part-way through, **Update** the Auto Snapshot from the Saves screen (or **Save Now**, in Cartridge Save mode) and carry on playing.

### The Saves screen

- **Snapshots** fill a grid. The **Auto Snapshot** comes first: tagged *Autosave* when Save Mode is Snapshot, and *Paused* in the other modes, where it isn't updated. Next is **New Snapshot** (called **Manual Snapshot** in Snapshot mode, where saving one is optional), then the Snapshot the game was started from (tagged *Playing from*), then the rest, newest first.
- **Click a Snapshot** to Load it, replace it with your current progress, or Delete it. The Auto Snapshot can also be updated with your progress (when Save Mode is Snapshot) or deleted; its popover says it is saved when you leave the game. The *Load* row comes first on it, so reloading after a bad moment is one click.
- **The Cartridge Save** has its own card under the grid, for games that have one. In **Snapshot** mode it is only a note — the Cartridge Save is kept inside your Snapshots, so there is nothing to manage. In **Cartridge Save** mode it is tagged *Autosave*; click it to **Save Now** (write it to its file, ahead of leaving the game), or to make a backup, or to restore or delete one. In **Manual** mode you can also **Load** it into the game.
- **Games without a Cartridge Save** show only Snapshots. In Cartridge Save mode the screen says so.

## Cheats

Visual Boy Advance GX supports cheat codes for both GBA and GB/GBC games, loaded from Libretro-format `.cht` files. Cheat files must be named to match the ROM (e.g. `Pokemon Emerald.gba` needs `Pokemon Emerald.cht`) and placed in `vbagx/cheats`. A `.cht` file is a simple text file with one description/code pair per cheat, numbered starting from 0:

```
cheat0_desc = "Infinite Health"
cheat0_code = "0203AD4C 00000063"
cheat1_desc = "Infinite Money"
cheat1_code = "83007CFC 270F"
```

Quotes around the value are optional. The description is what's shown in the in-game Cheats menu; if left out, the cheat is labelled "Unnamed Cheat". Once a matching `.cht` file is found, its cheats load automatically when the ROM starts — press **Home** during a game, then choose **Cheats** to see the list and toggle codes on or off. Toggling takes effect immediately, no reset needed.

Code formats are recognized automatically, so you don't need to tell Visual Boy Advance GX which kind you're entering:

| Platform | Recognized formats |
|---|---|
| GBA | CodeBreaker (12 hex digits), GameShark GBA v3 (16 hex digits) |
| GB/GBC | Game Boy Game Genie (`XXX-YYY` or `XXX-YYY-ZZZ`), Game Boy GameShark (8 hex digits) |

Spaces and hyphens inside a code are ignored, and hex digits are case-insensitive, so codes can be pasted in from most sources without reformatting. A single cheat entry can chain multiple codes together by joining them with `+` on the same `_code` line (some CodeBreaker/GameShark cheats need more than one line to work).

## Dynamic Recompilation (JIT)

Visual Boy Advance GX includes a dynamic recompiler (JIT) for GBA games, built entirely from scratch for VBA-GX. Rather than interpreting GBA code one instruction at a time, it translates hot game code directly into native Broadway/Gekko CPU instructions, while carefully preserving the timing accuracy of the original interpreter core. The result is a major speed boost with excellent compatibility — even demanding GBA titles run with plenty of headroom above a full, locked 60fps, rather than merely scraping by.

The recompiler generates PowerPC code, so it belongs to the GameCube, Wii and Wii U builds; the Switch and Linux builds run the interpreter core.

Turn it on or off from **Settings → Emulation → GBA Dynamic Recompilation**. On Wii it's on solid ground and safe to leave on by default. On GameCube it's newer, made possible by the ARAM/SD hybrid ROM pager, and is offered as an option rather than the default while it gets more mileage across a wider range of games and ROM sizes.

Dynamic Recompilation is very stable, but if you notice graphical glitches or other unexpected behavior in a specific game, try turning it off to see whether the issue goes away with the standard interpreter core.

## Super Game Boy Borders

Borders can be loaded from two places: PNG files in your `vbagx/borders` folder, or from the game itself when running in Super Game Boy mode (**Settings → Emulation** → border set to "From game (SGB only)"; you can also force SGB mode even for Game Boy Color games from the same menu).

If the `borders/` folder exists but no border for the current game is present there yet, the border loaded from the game will automatically be written out to a `.png` — so after running a game once in SGB mode, you can reuse that same border in GBC mode. Set the border option to "From .png file" to load borders exclusively from the folder; PNGs can be up to 640×480 and work for both GB(C) and GBA games.

The PNG filename must be `[TITLE].png`, where `[TITLE]` is the ROM's internal title (at offset `0x134` for GB games, `0xA0` for GBA games) — for example, `POKEMON_SFXAAXE.png` for Pokémon Silver. If no file by that exact name exists, Visual Boy Advance GX falls back to `default.png` (GB) or `defaultgba.png` (GBA).

Borders render along with the game's video output, so border pixels are the same size as game pixels: a Game Boy game appears in the middle 160×144 of the border, and a Game Boy Advance game in the middle 240×160, regardless of the border image's actual resolution.

## Turbo Mode

Hold the **right analog stick** to the right during play to fast forward (click the stick on a single Joy-Con; **C** on a keyboard). Turbo Mode is on by default. Choose another button, or turn it off, under **Button Mappings → General Mappings**. Games using [Match Wii Controls](#special-wii-controls) keep their own fast forward controls.

## Importing and Exporting Cartridge Saves

Visual Boy Advance GX can load Cartridge Saves saved by VBA-M on other platforms (Mac/PC/Linux/etc.), and vice versa.

- **To import**, make sure the `.srm` file's name matches your ROM's filename (aside from the extension).
- **To export**, copy the save from your console's `vbagx/saves` folder over to the other platform — you may need to rename it to whatever that VBA-M build expects.

## Patches (IPS/UPS)

Patches — for colourizing a monochrome Game Boy game, translating it, or removing a special-hardware requirement — are widely available online in IPS or UPS format; you don't need to patch anything yourself. Drop the `.ips`/`.ups` file in `vbagx/roms` alongside the ROM, named exactly the same as the ROM (patches can't be applied to a ROM inside a `.zip`, so check the archive for the real filename first).

Colourized/translated games may still show minor distortion, though it's improved over previous versions. Some unpatched monochrome games also have built-in color palettes and will appear in colour without any patch at all.

> ⚠️ **Don't use patched Boktai ROMs** (except the Boktai 3 translation patch, which is fine) — the real game relies on a solar sensor that VBA GX supports natively, and old-emulator compatibility patches will break that support. The same goes for WarioWare Twisted, Kirby's Tilt 'n' Tumble, and Yoshi's Universal Gravitation (Topsy Turvy): use the original ROMs, which are already fully supported.

## Special Wii Controls

Choose **Match Wii Controls** (or **Match GC Controls**) at the top of the Button Mappings screen to use motion/gesture controls modeled after each game's Wii/GameCube counterpart, with a Wii Remote, Nunchuk, Classic Controller, or GameCube Controller plugged in. Games without an entry here just use your regular configured controls.

> **Match Wii Controls replaces your Button Mappings for the games listed below.** The choice only appears on the Button Mappings screen of those games, as **My Mappings | Match Wii Controls**. While Match Wii Controls is selected the mappings are shown faded: they are kept, not erased, and apply again when you switch back. The setting is global rather than per game, but it only affects the games in this table.
>
> While it is selected, the Button Mappings screen lists what each control does in that game, around the drawing of the controller you are using (the same descriptions as below, in short). Shakes, swings and pointing are listed under **Motion**. Select a line to see where the control is and the full description. Every game with special controls is listed this way, for every kind of controller. Where the descriptions below cover a controller, the screen uses them; where they don't (the Classic Controller and GameCube pad in most games, and Mario Kart, Star Wars, The Lord of the Rings and Castlevania altogether), it lists the controls as the code reads them, and a line that can only say which Game Boy button a control presses says so ("A button"). Where a game leaves a controller's buttons to your Button Mappings, they are shown as normal, with an "Other buttons" line when only some of them are left to your mappings.

</details>

<details>
<summary><strong>Boktai (custom controls)</strong></summary>

Not based on any other game — designed specifically for VBA-GX's solar sensor emulation, and identical with or without a Nunchuk attached. Point the Wii Remote at the sky to quickly charge your Gun del Sol; point it at the ground to block sunlight and prevent overheating, or hold it normally for in-between. Press Home during play to set the in-game weather — sunlight depends on weather, time of day, and Wiimote angle (max sun isn't actually best, since it rots fruit and overheats your gun; weather must be reset every session). Swing to swing your sword/weapon; D-Pad or Nunchuk stick walks; B fires the Gun del Sol; A reads signs/opens chests/talks; C/2 looks around or changes subscreen (R); +/- = start/select; Z/1 changes element or subscreen (L); 1 (with Nunchuk) fast-forwards.

</details>

<details>
<summary><strong>WarioWare: Twisted &amp; Kirby's Tilt 'n' Tumble</strong></summary>

**WarioWare: Twisted:** Rotate the Wii Remote to rotate. Hold Z to lock the current menu item. A = select, B = cancel, + = start.

**Kirby's Tilt 'n' Tumble:** Tilt the Wii Remote to tilt the world; shake to flick Kirby and enemies into the air. A shoots you out of holes in the ground or off clouds.

</details>

<details>
<summary><strong>Mortal Kombat, Lego Star Wars, Harry Potter, Medal of Honor, One Piece, Kid Dracula</strong></summary>

**Mortal Kombat** (Nunchuk stick to move/jump): D-Pad Left/Up/Down/Right = Low Punch/High Punch/Low Kick/High Kick, Z = block, A = throw, C = change style/run/costume/character, + = pause, - = costume/character.

**Lego Star Wars:** Swing to swing your lightsaber, flick up to grapple. A = jump, B = shoot, Z = use the Force / build Lego, C = change character/talk, - = force power, + = start, 1/2 = fast-forward.

**Harry Potter** (spell gestures not yet implemented): Wave to cast a spell. Nunchuk stick walks; D-Pad changes subscreen/navigates menus; the Order of the Phoenix game needs the IR pointer to aim spells. A = interact/Jinx, B = wand/charm/cancel, Z = run/sneak, C = location name/flute/jump, - = map/tasks, + = pause/menu, 1/2 = change spells.

**Medal of Honor** (Nunchuk stick to move): swing up to reload. In Underground you aim/turn with the IR pointer like an FPS; Infiltrator doesn't use pointer aiming. B = shoot, - = use, + = pause/objectives/menu, 2 or D-Pad Up = reload, D-Pad Left/Right = change weapon, D-Pad Down = crouch, C = strafe, 1 = run.

**One Piece — Wii:** A = attack, B = jump, - = change character, + = pause, C (double-click, hold) = dash, Z = grab, 2 = fast-forward. **GameCube:** A = attack, X = attack up, Y = jump, B = grab, R = change character, Start = pause, L (double-click, hold) = dash, Z = grab, right stick = fast-forward.

**Kid Dracula** (no Wii release of this game exists — controls are original to VBA-GX): pressing the fire button always shoots a small fireball; hold to charge and use your currently selected item instead. Switching back to your previous item is automatic unless you've since switched again.
- *Wii Remote + Nunchuk:* A = jump, B = use item, Z = NOR weapon (fireball), C = BAT weapon (turn into bat, 5s), + = pause, - = switch item, 1/2 = fast-forward.
- *Classic Controller:* A/B = jump, Y = use item, X = NOR weapon, R/ZR = BAT weapon, + = pause, - = switch item, 1/2 = fast-forward.

</details>

---

## Building from Source

Visual Boy Advance GX builds for GameCube, Wii, Wii U, Switch and Linux from this one repository.

### Consoles

The toolchain
and dependencies (devkitPro, `libogc2`, `wut` or `libnx`, and `libsmb2`, `libmocha`,
`libdvm` and `libusbhsfs` built from source) are the same for every project that uses libgui,
so they are documented once in the
**[libgui Building guide](https://github.com/dborth/libgui/blob/master/doc/building.md)**.
Follow it through to the end of the dependency steps, then:

```sh
git clone https://github.com/dborth/vbagx.git
cd vbagx
make wii -j3     # Wii      -> executables/vbagx-wii.dol
make gc -j3      # GameCube -> executables/vbagx-gc.dol
make wiiu -j3    # Wii U    -> executables/vbagx-wiiu.wuhb
make switch -j3  # Switch   -> executables/vbagx-switch.nro
```

Besides the libgui dependencies, Visual Boy Advance GX also needs `mxml`. On GameCube, Wii
and Wii U that is the `ppc-mxml` package. devkitPro has no mxml package for the
Switch, so build it from source with `bash .github/scripts/build-mxml-switch.sh`.
The Switch build also needs GNU gettext (`msgfmt`) for the language files, and its
USB support comes from `libusbhsfs`; build with `NX_USB_STORAGE=0` to leave USB out.
This repository's `.github/workflows/build.yml` is a working reference for the full
build; for Switch it uses the `devkitpro/devkita64` container.

<a name="building-linux"></a>
### Linux (SteamOS and desktop)

The Linux build needs neither devkitPro nor the console libraries above. You need a C/C++ compiler, `make`, `pkg-config`, `glslangValidator`, `msgfmt`, and the development files of **SDL3 (3.2 or newer)**, FreeType, libpng, zlib, mxml (3.x) and Tremor (`libvorbisidec`) with libogg. On Ubuntu and Debian:

```sh
sudo apt install build-essential git pkg-config glslang-tools gettext libfreetype-dev libpng-dev zlib1g-dev \
                 libmxml-dev libvorbisidec-dev libogg-dev libsdl3-dev
```

If your distribution has no `libsdl3-dev` package, leave it out and build SDL3 from source as described in the [libgui Building guide](https://github.com/dborth/libgui/blob/master/doc/building.md#linux-steamos-and-desktop). Then:

```sh
git clone https://github.com/dborth/vbagx.git
cd vbagx
make linux -j3   # Linux    -> executables/vbagx-linux
./executables/vbagx-linux
```

The released Linux build is made in the Steam Linux Runtime 4.0 SDK container, with SDL3, Tremor and mxml packaged in `lib/` beside the binary.

## Credits

| Role | Credit |
|---|---|
| Coding & menu design | Daryl Borth (Tantric) |
| Additional coding | libertyernie, Carl Kenner, dancinninjac, cebolleto |
| Menu artwork | the3seashells |
| Menu sound | Peter de Man |
| VBA GameCube/Wii | SoftDev, emukidid |
| VBA-M | VBA-M Team |
| Visual Boy Advance | Forgotten |
| libogc / devkitPPC | shagkur & WinterMute |

And many others who have contributed over the years!

## Links

- [Visual Boy Advance GX Project Page](https://github.com/dborth/vbagx)
- [Wii Homebrew Guide](https://wii.hacks.guide/)
- [Wii U Homebrew Guide](https://wiiu.hacks.guide/)
- [Switch Homebrew Guide](https://switch.hacks.guide/)
- [gc-forever.com — GameCube homebrew/hardware hub](https://www.gc-forever.com/)
- [Swiss](https://github.com/emukidid/swiss-gc) — the recommended GameCube loader
- [TeconMoon's WiiVC Injector Mod](https://github.com/Rodrigo-Matsuura/MoonWiiVCInjector/releases)
- [Mocha](https://github.com/wiiu-env/MochaPayload) — USB storage access for the native Wii U build
- [Bloopair](https://github.com/GaryOderNichts/Bloopair) — Bluetooth controller pairing for the native Wii U build
- [Change History (CHANGELOG.md)](CHANGELOG.md)

## Game Boy Printer

Games that support the Game Boy Printer can print. Set **Game Boy Printer** in a
game's emulation settings to Off, Save PNG (the default), Print, or Print and save
PNG. Printouts are saved or printed the next time you open the menu.

PNGs go to the screenshots folder. Printing uses a network printer that takes IPP
(PWG raster or Apple raster) or PCL on port 9100, found automatically or by the IP
address you enter. The printing code in `source/printer` comes from
[libwiiinput](https://github.com/quatric/libwiiinput) and is licensed under the
GNU AGPL v3.
