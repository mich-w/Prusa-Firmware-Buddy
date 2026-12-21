# CORE One community build (branch `coreone-custom`)

This is an **unofficial, community-modified** build of the Prusa Buddy firmware for the **Prusa CORE One**. It is not made or supported by Prusa Research. It is based on the official **9.2.0** release with the changes below. It is used on a CORE One+ with an MMU3 (MMU firmware 3.0.4). Status: early, not yet widely tested. Use it at your own risk.

On the printer it shows as **9.2.0.M1** (splash, home and version info screens). Prusa Connect, PrusaLink, slicers and `M115` still see plain `9.2.0`, so version checks behave as with stock firmware.

## Changes

### Stuck filament: extruder jolts, statistics and auto slowdown
The stuck filament detection (E-motor stall detection by the load cell) now also counts the smaller **jolts** of a skipping extruder that stay below a stall, e.g. from a tangled or held spool or a partial clog.

- **Settings → Printer Functions → Stuck Filament**: the detection switch, the **Stuck Filament Threshold** (default **500**, stock firmware uses 700, which was too high to catch the extruder skipping), and the optional auto slowdown.
- **Jolt Auto Slowdown** (off by default): each jolt lowers the print speed by **Slowdown Step** (default 10 %), at most every 5 s, down to **Slowdown Limit** (default 50 %). Until the limit is reached, a stall slows the print down instead of pausing it. A stall within 5 s of a slowdown is ignored, also of the one that reached the limit: the moves planned before still run at the higher speed. A stall at the limit after that pauses the print. When a print that was slowed down ends, the speed goes back to 100 %.
- **During a print with a jolt**: a warning icon in the header, a jolt count on the printing screen, and the status lights (and the bed RGB strip) turn orange. **Tune → Clear Warnings** clears them until the next jolt.
- **Statistics → Extruder Jolts**: jolts, stalls, slowdowns and peak responses of the last print, and lifetime totals.
- **G-code**: `M591 T<thousands>` sets the threshold, `M591 T<n> P` stores it, `M591 R` restores the stored value.

### MMU: default speeds in stealth mode
In the printer's **Stealth Mode**, the MMU feed rates and accelerations are capped at the MMU firmware defaults, so the MMU stays quiet too. Print profiles raise them with `M708` in the start G-code (e.g. 140 mm/s pulley load and unload). Those values are remembered and sent again when stealth mode is turned off, also during a print. The MMU's own stealth motor mode is not used: it disables the StallGuard that homes the selector and the idler.

### MMU: Abort on error screens
Most MMU error screens offer only **Retry**, so e.g. preloading an empty slot could only be left by inserting filament. Outside a print, these screens and *Load to extruder failed* now also offer **Abort**. It resets the MMU out of its error state (like *Reset MMU*) and ends the load, unload or filament change. If the MMU still holds filament past its FINDA sensor, it then retracts it, so the MMU is left with no filament in the selector. An error the MMU reports while the printer is idle is only reset. During a print the screens are unchanged, because the print would go on with the operation left halfway.

- **Skipping the automatic retries**: after an error the MMU retries the operation up to 3 times by itself. Outside a print, the progress screen offers **Abort** during these retries. It cancels the retries that are left: when the retry in progress fails, the error screen shows up straight away. Its **Retry** starts the operation again; the MMU is not reset unless you choose to.
- **Filament sensor after an MMU reset**: after *Reset MMU* or an MMU power cycle, the MMU filament sensor no longer stays at *DIS* (disabled).

### MMU: tip-shaping ramming before unloads
When the printer itself unloads the filament to the MMU (at the end of a print, *Unload* and *Change filament* in the menu, `M600`), it now uses the printer's own unload ramming sequence: two rams with cooling strokes in between, which shape a narrow tip. The stock firmware uses a short ram and pull there, which often leaves a stringy or bulged tip that jams on its way back to the MMU (see [#4796](https://github.com/prusa3d/Prusa-Firmware-Buddy/issues/4796) and [#5008](https://github.com/prusa3d/Prusa-Firmware-Buddy/issues/5008)). Tool changes during a print are unchanged: the slicer does their ramming.

When the filament is already retracted at least 20 mm from the nozzle, the unload skips the ramming and only pulls the filament out, as after the printer's own auto-retract. This is the case at the end of a print with a wipe tower: the slicer rams on the tower and parks the filament before the end G-code unloads it, and ramming it again would push the shaped tip back and work it in the extruder gears.

### Heat absorption switch
Before the mesh bed leveling, the printer waits for the bed frame to absorb the heat of the bed (*Absorbing heat*), to keep the bed from warping during the leveling. **Settings → Hardware → Heat Absorption** (on by default) turns this wait off. It applies only without the **Expansion Joints Gen 2**: while they are set as installed, the switch is greyed out and the stock wait (only for beds above 85 °C) stays. The wait can still be skipped per print with its **Skip** button.

### Custom version tag
`FW_CUSTOM_TAG` (CMake option, default `M1`) adds `.M1` to the version shown on the printer's screens only. Build with `-DFW_CUSTOM_TAG=` to remove it.

## Flashing
The firmware is not signed by Prusa. The printer accepts it only after the **appendix** on the xBuddy board has been broken off; see Prusa's knowledge base on flashing custom firmware before doing this.

1. Copy the `.bbf` file to a USB drive and plug it into the printer.
2. Select the file in the printer's file list and confirm the update.
3. Settings and calibration are kept. Check **Settings → Printer Functions → Stuck Filament** to see the new options.

To go back, flash the official 9.2.0 (or newer) `.bbf` from [Prusa Drivers](https://www.prusa3d.com/drivers/) the same way.

## Building
Follow [Getting Started](#getting-started) below, for example:

    python utils/build.py --preset coreone --build-type release --bootloader yes

The firmware is then in `build/products`.

---

# Buddy
This repository includes source code and firmware releases for the Original Prusa 3D printers based on the 32-bit ARM microcontrollers.

The currently supported models are:
- Original Prusa MINI/MINI+
- Original Prusa MK3.5
- Original Prusa MK3.9
- Original Prusa MK4
- Original Prusa XL
- Prusa CORE One

## Getting Started

### Requirements

- Python 3.8 or newer
- system installation of Python's `requests` package (use either pip or your system package manager)

### Cloning this repository

Run `git clone https://github.com/prusa3d/Prusa-Firmware-Buddy.git`.

### Building (on all platforms, without an IDE)

Run `python utils/build.py`. The binaries are then going to be stored under `./build/products`.

- Without any arguments, it will build a release version of the firmware for all supported printers and bootloader settings.
- Use `--build-type` to select build configurations to be built (`debug`, `release`).
- Use `--preset` to select for which printers the firmware should be built.
- By default, it will build the firmware in "prerelease mode" set to `beta`. You can change the prerelease using `--prerelease alpha`, or use `--final` to build a final version of the firmware.
- Use `--host-tools` to include host tools in the build
- Find more options using the `--help` flag!

#### Examples:

Build the firmware for MINI and XL in `debug` mode:

```bash
python utils/build.py --preset mini,xl --build-type debug
```

Build the firmware for MINI using a custom version of gcc-arm-none-eabi (available in `$PATH`) and use `Make` instead of `Ninja` (not recommended):

```bash
python utils/build.py --preset mini --toolchain cmake/AnyGccArmNoneEabi.cmake --generator 'Unix Makefiles'
```

#### Windows 10 troubleshooting

If you have python installed and in your PATH but still getting cmake error `Python3 not found.` Try running python and python3 from cmd. If one of it opens Microsoft Store instead of either opening python interpreter or complaining `'python3' is not recognized as an internal or external command,
operable program or batch file.` Open `manage app execution aliases` and disable `App Installer` association with `python.exe` and `python3.exe`.

### Development

The build process of this project is driven by CMake and `build.py` is just a high-level wrapper around it. As most modern IDEs support some kind of CMake integration, it should be possible to use almost any editor for development. Below are some documents describing how to setup some popular text editors.

- [Visual Studio Code](doc/editor/vscode.md)
- [Vim](doc/editor/vim.md)
- [Eclipse, STM32CubeIDE](doc/editor/stm32cubeide.md)
- [Other LSP-based IDEs (Atom, Sublime Text, ...)](doc/editor/lsp-based-ides.md)

#### Contributing

If you want to contribute to the codebase, please read the [Contribution Guidelines](doc/contributing.md).

#### XL and Puppies

With the XL, the situation gets a bit more complex. The firmware of XLBuddy contains firmwares for the puppies (Dwarf, Modularbed and the HT controller of the 5-tool XL) to flash them when necessary. We support several ways of dealing with those firmwares when developing:

1. Build Dwarf/Modularbed/HT controller firmware automatically and flash it on startup by XLBuddy (the default)
    - The Dwarf, ModularBed & HT controller firmware will be built from this repo.
    - The puppies are going to be flashed on startup by the XLBuddy. The puppies have to be running the [Puppy Bootloader](http://github.com/prusa3d/Prusa-Bootloader-Puppy).
    - The HT controller lives in the sixth dwarf dock (reset line `dwarf6Reset`, bootloader address 0x10, Modbus address 0x20) and its bootloader reports hardware type 47. It is optional: an empty dock is simply skipped.

2. Use pre-built Dwarf/Modularbed/HT controller firmware and flash it on startup by xlBuddy
    - Specify the location of the .bin file with `DWARF_BINARY_PATH`/`MODULARBED_BINARY_PATH`/`HTCONTROLLER_BINARY_PATH`.
    - For example
    ```
    cmake .. --preset xl_release_boot -DDWARF_BINARY_PATH=/Downloads/dwarf-4.4.0-boot.bin
    ```

3. Do not include any puppy firmware, and do not flash the puppies by XLBuddy.
    ```
    -DENABLE_PUPPY_BOOTLOAD=NO
    ```
    - With the `ENABLE_PUPPY_BOOTLOAD` set to false, the project will disable Puppy flashing & interaction with Puppy bootloaders.
    - It is up to you to flash the correct firmware to the puppies (noboot variant).

5. Keep bootloaders but do not write firmware on boot.
    ```
    -DPUPPY_SKIP_FLASH_FW=YES
    ```
    - With the `PUPPY_SKIP_FLASH_FW` set to true, the project will disable Puppy flashing on boot.
    - You can keep other puppies that are not debugged in the same state as before.
    - Use puppy build config with bootloaders (e.g. `xl-dwarf_debug_boot`) on one or more puppies.
    - Recommend breakpoint at the end of `puppy_task_body()` to prevent buddy from resetting the puppy immediately when puppy stops on breakpoint.

See /ProjectOptions.cmake for more information about those cache variables.

#### Running tests
See the detailed testing guide in our [comprehensive testing guide].

[comprehensive testing guide]: tests/unit/README.md

## Flashing Custom Firmware

To install custom firmware, you have to break the appendix on the board. Learn how to in the following article https://help.prusa3d.com/article/zoiw36imrs-flashing-custom-firmware.

## Feedback

- [Feature Requests from Community](https://github.com/prusa3d/Prusa-Firmware-Buddy/labels/feature%20request)

## Credits

- [Marlin](https://marlinfw.org/) - 3D printing core driver
- [Klipper](https://www.klipper3d.org/) - input shaper code based on Klipper

## License

The firmware source code is licensed under the GNU General Public License v3.0 and the graphics and design are licensed under Attribution-NonCommercial-ShareAlike 4.0 International (CC BY-NC-SA 4.0). Fonts are licensed under different license (see [LICENSE](LICENSE.md)).
