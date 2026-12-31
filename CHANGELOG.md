# Visual Boy Advance GX Changelog

All notable changes to Visual Boy Advance GX are recorded here, newest first. For the current features and setup instructions, see [README.md](README.md).

## Unreleased
* **Aspect Ratio** replaces Aspect Ratio Correction. **Maintain Aspect Ratio** is now **Original**, and **Fixed Pixel Ratio** is now **Pixel Perfect**
* On GameCube, **16:9 Correction** has moved to a **TV Shape** setting
* Fixed uneven gaps between the bars of the controller battery icons, on TVs most of all
* Fixed tilt not reaching the game in **Yoshi - Topsy-Turvy** (USA): the cartridge's tilt sensor is now enabled
* **Players** screen in the in-game menu, replacing the one-controller-at-a-time player mapping windows. In a game for two or more, arrows beside the controller strip open one screen where each controller moves between players, and two controllers swap rather than doubling up. The Wii U GamePad is always Player 1. In a single-player game every controller is Player 1. The strip no longer has P1 to P4 labels
* Player assignments now start over each time a game is loaded, and fast forward follows Player 1
* GBA and Game Boy Color games take one player. Super Game Boy multiplayer games are recognised when loaded and get two or four places; run outside Super Game Boy mode, the Players screen offers to switch
* Rumble, tilt and the pointer now follow Player 1
* GameCube: the pointer the left stick moves in the menus is now drawn. It was there but invisible, so the selection seemed to disappear
* Left and Right now step through everything on a screen such as the in-game menu, in reading order and wrapping round, instead of jumping between rows and stopping short
* A D-pad press now puts the left stick's pointer away at once, instead of appearing to do nothing for a few seconds
* **General Mappings.** A new screen, reached from Button Mappings, with the same settings as on Snes9x GX and FCE Ultra GX
* **Turbo Mode Button.** Choose which button fast forwards. The **Turbo Mode** on/off switch has moved here from the Emulation settings
* **Map ABXY to Right Stick.** The right stick can stand in for the face buttons
* **Menu Toggle.** Chooses which buttons open the in-game menu: the default (all of the usual combinations), Home or right stick, L + R + Start/+, L3 + R3, **Plus + Minus** or **ZL + ZR**. A controller that cannot make the chosen combination keeps the default ones
* **1 + 2 + +** on a Wiimote now opens the in-game menu
* Fixed Super Game Boy borders taken from the game not being saved to the `borders` folder on Wii U, Switch and Linux, or on GameCube and Wii with a CPU video filter on
* Fixed a Super Game Boy border sometimes being saved before the game had drawn it. A blank or incomplete PNG saved this way can be deleted from the `borders` folder, and it is saved again the next time you play
* The menu pointers take about a quarter of the memory they did
* The Players screen is translated
* Fixed the Players button missing when a Super Game Boy game was being run as something else, so its **Switch and reset** offer could not be reached
* Fixed longer translations being cut off or overlapping in the button chooser and the Button Mappings heading
* GameCube: the picture is now as wide on screen as on the Wii, with narrower borders at the sides
* GameCube / Wii: **Output Mode** now applies only to the game. The menu always uses the console’s preferred video mode
* GameCube: **TV Shape** also applies to the menu, and is in **Settings - Menu** as well as the game’s video settings
* Fixed a button staying enlarged when the D-pad moved the highlight off it after a pointer had been over it

## 3.1.0 - December 24, 2026
* **Nintendo Switch.** A native build for Switch, run from the Homebrew Menu, in handheld and docked mode with output up to 1080p. Menus, sound, saves, cheats, the game list, and storage (SD, up to three USB drives, and SMB network shares) all work as on the other versions, with the touch screen in the menus and the **ScaleFX** and **Sharp Bilinear** upscalers plus scanlines. Pro Controller, Joy-Con pairs, handheld mode and a single sideways Joy-Con each have their own button mappings, tilt games work with the motion sensors, and the in-game menu opens with the right stick or L + R + +, since the Switch does not give applications the HOME button. Pressing HOME, sleeping the console, or closing the software saves first. Saves and snapshots are interchangeable with the Wii, Wii U and GameCube versions. See [README.md](https://github.com/dborth/vbagx#switch).
* **SteamOS and Linux.** A native build for SteamOS and desktop Linux, on SDL3 with Vulkan (SDL_GPU): `make -f Makefile.linux`. Menus, sound, saves, cheats, borders, the game list and touch work as on the other versions, with the **ScaleFX** and **Sharp Bilinear** upscalers plus scanlines. Any SDL gamepad has its own button mappings, with rumble and tilt where the pad has them, the keyboard and mouse work too, and `vbagx-linux game.gba` starts straight into a game. A handheld's own controls share Player 1 with an external gamepad instead of taking a player of their own. In Game Mode the touch screen scrolls and taps like a finger, and the mouse wheel steps through the menus. ROMs go in `~/Games/GBA/`, and removable drives the system has mounted are listed as storage. Network shares are left to the operating system. See [README.md](https://github.com/dborth/vbagx#linux-steamos).
* **True widescreen menus.** On a 16:9 screen the menus use the full width instead of being stretched from 4:3, and text, shapes and artwork keep their proportions. GameCube menus are laid out for 4:3
* **Touch screen.** On the Wii U GamePad and the Switch, a tap now clicks when your finger lifts instead of when it lands, so a swipe never clicks anything, and dragging scrolls: the game list, the settings and saves screens, the Grid, and Cover Flow, which spins with your finger and keeps going when you flick it, then settles on a cover. Touch anywhere along a scroll bar to hold its handle. A tap gives a light vibration and dragging gives none. On the Wii U, touching the GamePad no longer presses a button in games.
* **Clearer menu text.** A new font that is easier to read at small sizes, drawn with its hinting and placed to a third of a pixel
* Fixed cartridge rumble not working in WarioWare: Twisted! and Drill Dozer
* **Network shares** can point at a folder inside the share: enter `Roms/GBA` as the share name and that folder is used as if it were the top of the share
* **On-screen keyboard:** text too long for the field now shows its end, where you are typing, and Backspace removes whole characters such as accented letters
* Refreshed button icons and menu styling
* Fixed a card on the Saves screen vibrating when two pointers are on screen
* Wii U: cover art, screenshots, artwork and save thumbnails are no longer stretched horizontally
* Fixed light fringes around the edges of the pointer and other images when they are scaled or rotated, most visible on the Wii in widescreen

## 3.0.7 - December 15, 2026
* **Three game list layouts: List, Cover Flow and Grid.** Cover Flow (in 3D) and Grid show the game's image as covers, with folders as tiles. Pick one under **Settings -> Menu -> Game List View**, with the icons at the top right of the list, or with the view button (Y, or 2 on a Wiimote).
* **Buttons per controller.** Each controller has its own buttons for the modes, the layout and favorites, and a Wiimote held sideways never uses its 1 and 2 (they are its B and A) for them. A pointer or touch needs none: the tabs and layout icons can be clicked
* **Favorites.** Press + (Start on GameCube) on a game to mark it with a star (thanks TeleTubby666!)
* **Game list layout.** Mode tabs in the header, a strip on the list that says where you are, the cover beside it, and a row under the list that shows what the buttons do.
* **Game list modes: Browse | Favorites | Recent.** Press L / R (or - on a Wiimote) to switch. **Favorites** collects every starred game, from every device, A to Z; it replaces the Favorites entry on the device list. **Recent** shows the last 8 games you played, newest first. Each mode remembers its place, so switching back to Browse returns to the same folder
* **A game in its own Wii U app.** Pack a ROM and Visual Boy Advance GX into one `.wuhb` (the new Autoboot Kit has the tools and instructions) and it starts straight into the game, with an **Exit** button instead of **Main Menu** and no game list. The game's name, and optional settings, come from `autoboot.ini` and `settings.xml` beside the ROM. Saves go to the SD card as for any game
* Fixed ZIP file loading failures (from archives created from some tools), and ZIP load errors are now reported consistently
* Exiting no longer hangs if a background thread is stuck
* Fixed a ROM with the same name as the `.7z` it is in showing as a blank row
* Fixed a timing problem that could upset the file list on the Saves screen
* Fixed uneven letter spacing in menu text
* Translated text on the Saves screen now shrinks to fit
* Updated translations

## 3.0.6 - November 18, 2026
* Fixed GB, GBC and GBA games running slow on PAL (576i) 50Hz output
* Fixed JIT IRQ latency bug causing graphical artifacts
* **Restored the original controls of the games with special Wii controls** (Zelda, Mario, Metroid, Ninja Turtles, Mortal Kombat, Star Wars, Harry Potter, Medal of Honor, Boktai, The Lord of the Rings, Castlevania and the rest). The input refactor had rewritten them as a single layout for every controller, which lost things like the Nunchuk's C fast-forward and the D-pad items in the Zelda games, the D-pad punches and kicks in Mortal Kombat, and shoot and jump on A and B in the Metroid games. Each game reads the Wii Remote, Nunchuk, Classic Controller and GameCube pad as it originally did, through a compatibility layer (legacyinput.cpp), and the Wii U Pro Controller and GamePad play as a Classic Controller everywhere, including the games that only read the Classic Controller on its own
* **Match Wii Controls (Match GC Controls on GameCube) has moved to the Button Mappings screen**, next to what it replaces. For a game with special Wii controls, a **My Mappings | Match Wii Controls** choice appears at the top; while Match Wii Controls is selected the mappings are shown faded, and the in-game menu's Button Mappings button wears a **Wii** badge. Games without special controls never show it, and the in-game menu is back to its simpler layout
* **While Match Wii Controls is selected, the Button Mappings screen lists what each control does in that game** ("A: Jump", "Z: Target / shield"...) around the controller you are using, with shakes and swings under Motion, instead of your mappings. Every game with special controls is listed for every kind of controller: from the README where it describes them, otherwise from what the code does. Where a game leaves a controller's buttons to your Button Mappings, your mappings are shown as normal, with a note when only some buttons are left to them
* Fixed some potential startup crash causes
* Updated translations
* Wii U - ignore unmountable drives, improve handling of blocked threads
* Other minor fixes and enhancements

## 3.0.5 - November 3, 2026
* **The left analog stick now moves the pointer in the menus**, on every controller, like a mouse. It no longer also steps through the buttons; the D-pad still does
* **A Wiimote with anything plugged into it is now always vertical in the menus**, and its buttons and IR pointer work alongside the extension (a Nunchuk on Wii and a Classic Controller on both Wii and Wii U previously lost them)
* **Redesigned Button Mappings screen.** One screen now replaces the separate controller and button screens, showing each button on a drawing of the controller and letting you choose a button by pressing it or from a list.
* **Redesigned Saves screen.** The Save, Load and Delete buttons are now a single **Saves** button. Snapshots fill a grid, with the game's **Cartridge Save** (shown only for games that have one) in its own card beneath. Choosing a card opens a small popover of what can be done with it; the save file's backups are listed from its popover. The Auto Load, Auto Save and Append Auto settings are replaced by a single **Save Mode**: **Snapshot** (the default), **Cartridge Save**, or **Manual**.
* **Redesigned in-game menu.** **Button Mappings** and **Match Wii Controls** (**Match GC Controls** on GameCube) have moved from Game Settings to the in-game menu's front page. Match Wii Controls now switches between ON and OFF right where it is when clicked
* **Renamed to match what they are.** SRAM and RAM saves are now called **Cartridge Saves**, and save states are called **Snapshots**, throughout the menus, messages and documentation
* **Files are named the same way for everyone.** A Snapshot's auto slot is always `<game> Auto.sgm`, and a Cartridge Save is always `<game>.sav`, never with Auto on the end. Files named the old way are renamed the next time the game is opened (if both exist, the newer is kept as the Cartridge Save and the other as a backup)
* **Removed** the Auto Load, Auto Save and Append Auto to .SAV Files settings

## 3.0.4 - October 20, 2026
* **New menu look!** The menus have been rebuilt with a fresh, modern style: a deeper purple header and footer, cleaner rounded buttons with soft shadows, a redesigned game list with a slimmer scrollbar and a clear highlight on the selected entry, new prompt windows, and more. The menu graphics are now drawn procedurally by the renderer instead of being loaded from PNG images, so they stay sharp at any output resolution
* **New controller status bar** in the menu footer, replacing the Wiimote battery icons. Each of the four player slots (P1-P4) now shows the type of controller connected (Wiimote, GameCube controller, etc.), with the battery level shown for Wiimote controllers and the Gamepad. Empty slots appear dimmed
* Wii U: the Wiimote tilt sensor now works (Kirby Tilt-N-Tumble, Yoshi Topsy-Turvy, WarioWare Twisted!, Boktai's Gun Del Sol), and Yoshi's Universal Gravitation rotates the screen as on Wii
* Wii U: Japanese/Korean/Chinese fonts are now also found in `vbagx/` or `wiiu/apps/vbagx/` on the SD card even before settings have been saved, and stay crisp at 1080p
* Wii U: fix texture reuse causing cover art issues with varying image sizes
* Wii U: fix aspect ratio issues
* Wii U: fix garbled Japanese file and folder names in the game list and game menu. The Wii U returns non-ASCII names as Shift-JIS (CP932) rather than UTF-8, so they are now converted for display (file access still uses the original name)
* Wii U: the menu now defaults to the Wii U system language
* Wii - double MEM1 JIT cache from 8MB to 16MB. Gives a ~5% performance boost
* Wii - fixed some libsmb2 issues preventing network shares from working (thanks TeleTubby666!)

## 3.0.3 - October 1, 2026
* **Native Wii U release!** Visual Boy Advance GX now runs natively on the Wii U as its own app, with its own icon on the Wii U Menu. Requires [Aroma](https://wiiu.hacks.guide/) - run the latest Aroma release and launch the `.wuhb` directly from it
  * Output up to 1080p, with a new GPU-powered **ScaleFX** upscaler shader and a **Sharp Bilinear** shader, plus a scanline shader
  * Crisp, upscaled menus with sharper text and HD artwork
  * Full **Wii U GamePad** support - touch screen, buttons, and rumble (including in-game rumble) - alongside Wiimote, Nunchuk, Classic Controller, and Wii U Pro Controller
  * Correct 16:9 aspect ratio handling, with Wii U aspect ratio handling
  * SD card plus up to 3 USB drives at once, with hotplug. USB supports FAT32, exFAT, and NTFS (requires [Mocha](https://github.com/wiiu-env/MochaPayload), an optional Aroma component)
  * Press the HOME button to open the Wii U menu overlay. In game, HOME still opens the app menu.
  * Sound plays on both the TV and the GamePad
  * Recommended: install [Bloopair](https://github.com/GaryOderNichts/Bloopair) to pair Bluetooth controllers (Switch Pro, Joy-Con, DualShock/DualSense, Xbox, and more) as if they were a Wii U Pro Controller
  * The new GBA JIT is ported to Wii U, fully working, and on by default. You can check whether it's enabled under Settings > Emulation. If it's off and can't be turned on, that depends on how the app was launched - it's recommended to launch the `.wuhb` directly from Wii U menu with the latest Aroma
* Network shares now use libsmb2 (replacing the old SMB code) for modern SMB2/3 server support, on GameCube, Wii, and Wii U.
* Wii: added support for multiple USB devices at once, with proper hotplug. Only devices that are actually mounted appear in the device list
* GameCube: added hotplug support for SD Gecko and SD2SP2 - devices can now be inserted and removed while the app is running
* Reworked and simplified the video settings, and added a new Emulation menu:
  * Video options are now: Output Mode, Aspect Ratio Correction, Bilinear Filtering, Hardware Softening (GameCube/Wii), Upscaling, Scanline Overlay, GBA/GB Screen Zoom and Fixed Pixel Ratio, and Screen Position
  * Wii U: scanlines are available as an independent overlay that can be combined with the upscaling filters
  * Frameskip, Turbo Mode, Show Framerate, and the Game Boy palette/colorization options are all grouped in the Emulation menu alongside Dynamic Recompilation
* Note: due to renaming, settings will all be reset upon first load
* Menu rumble is gentler
* GameCube: ZIP-compressed GBA ROMs up to 16MB can now be loaded
* GameCube: fixed ROM paging issues, including a freeze in the virtual memory system, and GB/GBC ROM loading

## 3.0.2 — August 12, 2026
* Fixed crash returning to the menu when set to non-English language
* Fixed bug with Monochrome Screen setting not being applied consistently
* Improved game compatibility with a new mechanism to automatically detect the proper settings
* Fixed bugs with border handling code (refactored/rewritten)

## 3.0.1 — August 11, 2026
* Implemented a brand new Dynamic Recompilation (JIT) core for GBA games on both Wii and GameCube, built entirely from scratch. This is a from-the-ground-up addition, not a port - real GBA titles now run with plenty of headroom to run at full speed, well beyond what the interpreter core could sustain. Enable it from Settings > Emulation
* Replaced GameCube's old ROM paging system with a new ARAM/SD hybrid virtual memory pager - ROM data now streams transparently from SD into ARAM and MEM1 on demand instead of needing to fit entirely in memory ahead of time, allowing the JIT to be possible (since it doesn't have to be aware of backing data location)
* Rewritten memory management for both Wii/GameCube, freeing up 8MB+ for a JIT Cache, while still allowing 32MB ROMs
* Added cheat code support for both GBA and GB/GBC games, using the Libretro .cht file format
* GB/GBA audio is cleaner and truer to the original hardware, with one less resampling step - it is now generated natively at 48kHz - instead of upsampled from 44100Hz (GBA) and 22050Hz (GB)
* Audio samples are now written directly into the output buffer with no intermediate mixing buffer in between, reducing audio latency
* Smart dynamic audio rate control keeps playback speed correctly matched to real GBA hardware timing, with a stronger correction kicking in only when actually needed to avoid a dropout - this means fewer, less noticeable pitch adjustments during normal play
* Buffer underruns (audio momentarily running dry) now fade smoothly to silence and back instead of producing a hard click, and startup/resume is primed to avoid an initial stutter
* Reworked frameskip and frame pacing so video timing is smoother and more consistent, especially when the JIT core is running well above 60fps, and skipped frames are spaced more evenly instead of clumping
* Added FPS display option

## 3.0.0 — July 6, 2026
* Added video filters - hq2x, Scale2x, Scanlines, 2xBR, DDT
* Optimized video rendering
* Replaced C texture generation with optimized PPC ASM
* Improved audio code
* Refactored/improved synchronization and frameskip handling
* Numerous VBA-M core performance optimizations
* New blur effect when pausing a game
* Rewritten in-game cursor
* Reworked save/load device and preferences logic
* Fixed crash when removing devices (eg: SD/USB)
* Fixed flashes/artifacts/colors when switching video modes
* Streamlined/enhanced build
* General performance enhancements
* Other general enhancements
* Compiled with latest devkitPPC/libogc2

## 2.5.1 — April 13, 2026
* Compiled with latest devkitPPC/libogc2

## 2.5.0 — July 30, 2025
* Added GC Loader support (mrysav)
* Compiled with latest devkitPPC/libogc2

## 2.4.9 — May 18, 2025
* Compiled with latest devkitPPC/libogc2
* Updated MBC2 save handling (saulfabregwiivc)
* Increased max zoom to 1.6 for GB/GBA

## 2.4.8 — March 30, 2024
* Added L+R+START for return to the menu for GCN controller (saulfabreg)
* Fixed MBC2 data saving for F-1 Race, Kirby's Pinball Land, etc. (saulfabreg, based on fix from Steelskin)
* Fixed MBC7 data saving for Kirby Tilt 'n' Tumble (saulfabreg, based on fix from Steelskin)
* Compiled with latest devkitPPC/libogc
* Added Swedish translation (IsakTheHacker)
* Updated translations

## 2.4.7 — July 31, 2023
* Compiled with latest devkitPPC/libogc
* Switch to chosen video mode on first load if not automatic
* Fixed a crash upon relaunching after removing a SD/USB device (InfiniteBlueGX)

## 2.4.6 — June 15, 2022
* Compiled with latest devkitPPC/libogc
* Added "Enable Turbo Mode" toggle to the Video Settings menu (based on InfiniteBlueGX's code)
* Updated translations
* Improved forwarder support

## 2.4.5 — March 23, 2021
* Added L+R+START for back to menu for Wii Classic Controller
* Updated French translation (thanks Tanooki16!)
* Fixed issue with displaying screenshots

## 2.4.4 — February 6, 2021
* Fixed SD2SP2 / SD gecko issues (again)

## 2.4.3 — January 31, 2021
* Fixed SD2SP2 issues
* Changed max game image dimensions to 640x480 to support screenshots

## 2.4.2 — January 18, 2021
* Compiled with latest devkitPPC/libogc
* Added ability to change the player mapped to a connected controller
* Significant memory usage reductions (fonts and loading cover images)
* Other minor fixes

## 2.4.1 — June 29, 2020
* Compiled with latest devkitPPC/libogc
* Fixed some 3rd party controllers with invalid calibration data
* Translation updates
* Added Wii U vWii Channel, widescreen patch, and now reports console/CPU speed
* Added support for serial port 2 (SP2 / SD2SP2) on Gamecube
* Fixed Wii U Pro controller button mapping not being used in one case
* Fixed ZL button mapping for Wii U GamePad
* Other minor fixes

## 2.4.0 — April 13, 2019
* Fixed crash when used as wiiflow plugin
* Fixed crash on launch when using network shares
* Fixed issues with on-screen keyboard
* Updated Korean translation

## 2.3.9 — January 25, 2019
* Added ability to load external fonts and activated Japanese/Korean translations. Simply put the ko.ttf or jp.ttf in the app directory
* Added ability to customize background music. Simply put a bg_music.ogg in the app directory
* Added ability to change preview image source with + button (thanks Zalo!)
* Fixed issue with resetting motion controls
* Fixed issue with Mode 0 graphics transparency

## 2.3.8 — January 4, 2019
* Restored changes lost from 2.3.0 core upgrade (GameCube virtual memory, optimizations from dancinninjac, GB color palettes, rotation/tilt for WarioWare Twisted, in-game rumble)
* Improved WiiFlow integration
* Fixed controllers with no analog sticks
* Added Wii U GamePad support (thanks Fix94!)

## 2.3.7 — August 28, 2018
* Allow loader to pass two arguments instead of three (libertyernie)
* don't reset settings when going back to an older version
* Fix a few potential crashes caused by the GUI
* Other minor fixes/improvements
* Compiled with latest libOGC/devkitPPC

## 2.3.6 — December 11, 2016
* Restored Wiiflow mode plugin by fix94
* Restored fix filebrowser window overlapping
* Change all files End Of Line to windows mode
* Remove update check for updates

## 2.3.5 — December 10, 2016
* Hide saving dialog that pops up briefly when returning from a game

## 2.3.4 — September 15, 2016
* Added the delete save file (SRAM / Snapshot) option
* Changed the box colors for the SRAM and Snapshots files to match the color scheme of the emu GUI
* Change the "Power off Wii" exit option to completely turn off the wii, ignoring the WC24 settings
* Updated settings file name in order to have it's own settings file name
* Added an option to switch between screenshots, covers, or artwork images, with their respective named folders at the device's root. You can set which one to show, by going to Settings > Menu > Preview Image. The .PNG image file needs to have the same name as the ROM (e.g.: Mother 3.png)
* Removed sound from GUI (thanks to Askot)
* Added option to switch between the Green or Monochrome GB color screen. You can set which one to show by going to Settings > Emulation > GB Screen Palette

## 2.3.3 — June 25, 2016
* Fixed the GC pad Down input on the File browser window
* Added Koston's green gb color screen
* Added the Screenshot Button
* Increased and Centered the Screenshot image and reduce game list width
* Added a background for the preview image
* Added the WiiuPro Controller icon on the controller settings
* Fix DSI error / Bug from Emulator Main Menu

## 2.3.2 — March 4, 2015 — libertyernie
* Wii U: if widescreen is enabled in the Wii U setting, VBA GX will use a 16:9 aspect ratio, except while playing a game with fixed pixel mode turned on
* There are now three options for border in the emulation settings menu (see "Super Game Boy borders" section for details)
* PNG borders now supported for GBA games
* Video mode "PAL (50Hz)" renamed to "PAL (576i)"
* Video mode "PAL (60Hz)" renamed to "European RGB (480i)"
* 240p support added (NTSC and European RGB modes)
* All video modes now use a width of 704 for the best pixel aspect ratio

## 2.3.1b — November 8, 2014 — Glitch
* Added FIX94's libwupc for WiiU Pro Controllers
* Added tueidj's vWii Widescreen Fix

## 2.3.1 — October 14, 2014 — libertyernie
* Super Game Boy border support
* Borders can be loaded from (and are automatically saved to) PNG files
* Any border loaded from the game itself will override the custom PNG border
* Custom palette support from 2.2.8 restored
* Option added to select Game Boy hardware (GB/SGB/GBC/auto)
* Fixed pixel ratio mode added
* Overrides zoom and aspect ratio settings
* To squish the picture so it appears correctly on a 16:9 TV, you can open the settings.xml file and add 10 to the gbFixed/gbaFixed value. However, setting your TV to 4:3 mode will yield a better picture.
* Real-time clock fixes for GB/GBC games, including Pokémon G/S/C
* RTC data in save file stored as little-endian
* Option added for UTC offset in the main menu (only required if you use the same SRAM on other, time-zone-aware platforms)
* New option for selecting "sharp" or "soft" filtering settings
* "Sharp" was the default for 480p, "soft" was the default for 480i

## 2.3.0 — September 10, 2014 — libertyernie
* VBA-M core updated to r1231
* Tiled rendering used for GBA games (new VBA-M feature, originally from RetroArch) - provides a major speed boost!
* Changes from cebolleto's version
* Screenshots can be displayed for each game on the menu
* Nicer 7-Zip support
* When you leave a folder, the folder you just left will be selected
* New options available:
* Disable the " Auto" string being appended to save files
* Disable frameskip entirely on GBA
* Keyboard fixed (from libwiigui r56)
* GUI prompt is now purple instead of green (button colors more intuitive)
* Goomba and Goomba Color ROM support:
* Any Game Boy ROM stored within a Goomba ROM can be loaded "natively" in the Game Boy (Color) emulator (or the Goomba ROM can be loaded as GBA)
* Game Boy SRAM stored within Goomba SRAM is loaded and saved correctly

## 2.2.8 — July 29, 2012
* Fixed lag with GameCube controllers

## 2.2.7 — July 7, 2012
* Fixed PAL support

## 2.2.6 — July 6, 2012
* Support for newer Wiimotes
* Fixed missing audio channel bug (eg: in Mario & Luigi: Superstar Saga)
* Improved controller behavior - allow two directions to be pressed simultaneously
* Compiled with devkitPPC r26 and libogc 1.8.11

## 2.2.5 — May 15, 2011
* Added Turkish translation

## 2.2.4 — March 23, 2011
* Fixed browser regressions with stability and speed

## 2.2.3 — March 19, 2011
* Improved USB and controller compatibility (recompiled with latest libogc)
* Enabled SMB on GameCube (thanks Extrems!)
* Added Catalan translation
* Translation updates

## 2.2.2 — October 7, 2010
* Fixed "blank listing" issue for SMB
* Improved USB compatibility and speed
* Added Portuguese and Brazilian Portuguese translations
* Channel updated (improved USB compatibility)
* Other minor changes

## 2.2.1 — August 14, 2010
* IOS 202 support removed
* USB 2.0 support via IOS 58 added - requires that IOS58 be pre-installed
* DVD support via AHBPROT - requires latest HBC

## 2.2.0 — July 22, 2010
* Fixed broken auto-update

## 2.1.9 — July 20, 2010
* Reverted USB2 changes

## 2.1.8 — July 14, 2010
* Ability to use both USB ports (requires updated IOS 202 - WARNING: older versions of IOS 202 are NO LONGER supported)
* Hide non-ROM files
* Other minor improvements

## 2.1.7 — June 20, 2010
* USB improvements
* GameCube improvements - audio, SD Gecko, show thumbnails for saves
* Other minor changes

## 2.1.6 — May 19, 2010
* DVD support fixed
* Fixed some potential hangs when returning to menu
* Video/audio code changes
* Fixed scrolling text bug
* Other minor changes

## 2.1.5 — April 9, 2010
* Fix auto-save bug

## 2.1.4 — April 9, 2010
* Fixed issue with saves (GBA) and snapshots (GB)
* Most 3rd party controllers should work now (you're welcome!)
* Translation updates (German and Dutch)
* Other minor changes

## 2.1.3 — March 30, 2010
* Fixed ROM allocation. Should solve some unexplained crashes
* Numerous performance optimizations (thanks dancinninja!)
* DVD / USB 2.0 support via IOS 202. DVDx support has been dropped. It is highly recommended to install IOS 202 via the included installer
* Multi-language support (only French translation is fully complete)
* Thank you to everyone who submitted translations
* SMB improvements/bug fixes
* Minor video & input performance optimizations
* Disabling rumble now also disables in-game rumbling
* Fixed saving of GB screen position adjustment

## 2.1.2 — December 23, 2009
* Numerous core optimizations (thanks dancinninjac!)
* File browser now scrolls down to the last game when returning to browser
* Auto update for those using USB now works
* Fixed scrollbar up/down buttons
* Minor optimizations

## 2.1.1 — December 7, 2009
* Save state corruption issues fixed

## 2.1.0 — December 2, 2009
* Fixed SMB (for real this time!)

## 2.0.9 — November 30, 2009
* Fixed SMB
* Added separate horizontal/vertical zoom options, and separate GB/GBA ones
* Improved scrolling timing - the more you scroll, the fast it goes
* Fixed reset button on Wii console - now you can reset multiple times
* APU optimization (dancinninjac)
* Minor code optimizations
* Reduce memory fragmentation - fixes out of memory crashes

## 2.0.8 — October 7, 2009
* Revamped filebrowser and file I/O
* Fixed MBC2 saving/loading
* Fixed some GB-Z80 instructions
* DVD loading in GameCube should work now (untested and unsupported)
* Many, many other bug fixes

## 2.0.7 — September 16, 2009
* Text rendering corrections
* SMB improvements
* Built with latest libraries
* Video mode switching now works properly
* Other minor bugfixes and cleanup

## 2.0.6 — July 22, 2009
* Fixed "No game saves found." message when there are actually saves.
* Fixed shift key on keyboard
* Text scrolling works again
* Change default prompt window selection to "Cancel" button

## 2.0.5 — July 9, 2009
* Faster SMB/USB browsing
* Last browsed folder is now remembered
* Fixed controller mapping reset button
* Fixed no sound on GameCube version
* Directory names are no longer altered
* Preferences now only saved on exit
* Fixed on-screen keyboard glitches
* SRAM auto-saved on power-off from within a game
* Prevent 7z lockups, better 7z error messages

## 2.0.4 — June 30, 2009
* Fixed auto-update
* Increased file browser listing to 10 entries, decreased font size
* Added text scrolling on file browser
* Added reset button for controller mappings
* Settings are now loaded from USB when loading the app from USB on HBC
* Fixed menu crashes caused by ogg player bugs
* Fixed memory card saving verification bug
* Fixed game savebrowser bugs
* Miscellaneous code cleanup/corrections

## 2.0.3 — May 30, 2009
* Fixed SD/USB corruption bug
* SMB works again
* GUI bugs fixed, GUI behavioral improvements
* GB Palette editing
* More built-in palettes
* Palettes now fade to white correctly instead of getting brighter
* Can now turn off palette colorizing
* Workaround for palette issue on Mega Man I GB - palette disabled
* Star Wars, TMNT, Lord Of The Rings, Castlevania Wii Controls
* Fix for WarioWare startup - Nunchuk C button or Wii Remote B button will now make calibration easy by locking the gyroscope.
* Fixed issues with constant rumbling

## 2.0.2 — May 26, 2009
* Improved stability
* Fixed broken SDHC from HBC 1.0.2 update
* Fixed issues with returning to menu from in-game
* Add option to disable rumble
* Auto-determines if HBC is present - returns to Wii menu otherwise
* Unfiltered mode fixed
* Miscellaneous bugfixes

## 2.0.1 — April 30, 2009
* Multiple state saves now working
* Built with more stable libogc/libfat
* Fixed settings saving glitches
* Fixed Mortal Kombat GameCube controller bug
* Fixed Zelda DX palette bug
* Fixed Harry Potter 1-3 keyboard bug

## 2.0.0 — April 27, 2009
* New GX-based menu, with a completely redesigned layout. Has Wiimote IR support, sounds, graphics, animation effects, and more
* Thanks to the3seashells for designing some top-notch artwork, to Peter de Man for composing the music, and a special thanks to shagkur for fixing libogc bugs that would have otherwise prevented the release
* Onscreen keyboard for changing save/load folders and network settings
* Menu configuration options (configurable exit button, wiimote orientation, volumes)
* New save manager, allowing multiple saves and save browsing. Shows screenshots for Snapshot saves, and save dates/times
* Added video shifting option
* Added video mode selection (recommended to leave on Automatic)
* USB Mouse support (buttons only)
* Keyboard shift key bug fixed
* Built-in 14 colour palettes for some monochrome gameboy games (Magnetic Soccer, Malibu Beach Volleyball, Marble Madness, Metroid 2, Mortal Kombat, Mortal Kombat II, Mortal Kombat 3, Mr. Do!)
* Rumble works in GBC games designed for rumble cartridges but shipped without rumble cartridges, such as Disney's Tarzan for GBC
* Improved Mortal Kombat Wii Controls
* Mortal Kombat games now have many extra characters to choose
* Wii Controls for more Teenage Mutant Ninja Turtles games
* Improved Lego Star Wars controls
* Boktai menu now tells you when there can't be sun because it is night
* Minor bug fixes

## 1.0.9 — April 7, 2009
* Gamecube controller should no longer rumble constantly

## 1.0.8 — April 4, 2009
* "Match Wii Game" controls option! Games that have a Wii equivalent can be played using the controls for that Wii game. For example all Zelda games can be played with Twilight Princess controls. See the Instructions section below for important details.
* Rotation/Tilt sensor games all work
* Solar sensors (Boktai 1/2/3)
* Rumble (except for games that rely on Gameboy Player)
* Keyboard
* PAL support, finally!
* New scaling options, choose how much stretching you want
* Colourised games now partially work but still have distortion
* "Corvette" no longer has a screwed up palette (but still crashes)
* Triggers net reconnection on SMB failure
* Source code refactored, and project file added
* Instructions section added to this readme file

## 1.0.7 — January 27, 2009
* Updated to VBA-M r847
* Corrected sound interpolation
* Faster SD/USB - new read-ahead cache
* Removed trigger of back to menu for Classic Controller right joystick
* Fixed a bug with reading files < 2048 bytes
* Fixed GBA games on GameCube
* Fixed homebrew GBA games on GameCube
* Fixed some memory leaks, buffer overflows, etc
* Code cleanup, other general bugfixes

## 1.0.6 — December 24, 2008
* Fixed save state saving bug
* Fixed unstable SD card access
* Proper SD/USB hotswap (Wii only)
* Auto-update feature (Wii only)
* Rewritten SMB access - speed boost, NTLM now supported (Wii only)
* Improved file access code
* Resetting preferences now resets controls
* Minor bug fixes

## 1.0.5 — November 19, 2008
* SDHC works now
* Frameskipping tweaks
* Fixed snapshot loading issue
* Full widescreen support
* Changed scaling
* Zooming fixed (thanks eke-eke!)
* PAL timing changes - EURGB60 mode forced
* Wii - Added console/remote power button support
* Wii - Added reset button support (resets game)
* Wii - Settings file is now named settings.xml and is stored in the same folder as the DOL (eg: apps/vbagx/settings.xml)
* GameCube - Added DVD motor off option
* GameCube - Fixed GBA loading issue

## 1.0.4 — October 28, 2008
* Complete port of VBA-M - now uses blaarg's new audio core, latest GB core
* Frameskipping improvements
* Sound processing improved - L-R channel reversal corrected, skipping fixed
* Saving problems fixed, game compatibility improved
* IPS/UPS/PPF patch support
* SD/USB hot-swapping!
* SDHC support
* Zoom setting saved
* Widescreen correction option
* GameCube support is back, including Qoob support!

## 1.0.3 — October 15, 2008
* New timing / frameskip algorithm - should (hopefully) work 100% better!
* Performance improvements - video threading, PPC core partly activated
* Video zooming option
* Unfiltered video option
* 7z support
* Loading progress bars added

## 1.0.2 — October 6, 2008
* New core! The core is now a custom combination of VBA-M and VBA 1.72
* Added DVD, SMB, ZIP, GameCube MC support
* Faster USB/SD speeds
* Screen alignment and flickering problems fixed
* 128K save support added
* Better emulation speeds. Should now be nearly full speed all the time for most games.
* Turbo speed feature. Mapped to right C-stick (classic controller & Gamecube controller), and A+B for wiimote
* Controller mapping preferences bug fixed. Your preferences will reset automatically to correct any problems in your preferences file
* Many other tweaks behind the scenes

## 1.0.1 — September 18, 2008
* GBA games now run at full speed
* Menu improvements, with spiffy new background
* Fixed L/R buttons - they work now

## 1.0.0 — September 16, 2008
* Now compiles with devkitpro r15
* One makefile to make all versions
* Complete rewrite based on code from SNES9x GX
* Now has a menu! ROM selector, preferences, controller mapping, etc
* Wiimote, Nunchuk, and Classic controller support
* Button mapping for all controller types
* Full support for SD and USB
* Load/save preference selector. ROMs, saves, and preferences are saved/loaded according to these
* 'Auto' settings for save/load - attempts to automatically determine your load/save device(s) - SD, USB
* Preferences are loaded and saved in XML format. You can open VBAGX.xml edit all settings, including some not available within the program
