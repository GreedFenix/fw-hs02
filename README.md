<p align="center"><img src="docs/images/banner-en.png" width="820" alt="HS-02 Modern UI"></p>

<p align="center">
  <b>English</b> · <a href="README.ru.md">Русский</a>
</p>

<p align="center">
  <a href="https://github.com/misikovich/fw-hs02/actions/workflows/build.yml"><img src="https://github.com/misikovich/fw-hs02/actions/workflows/build.yml/badge.svg" alt="Build"></a>
  <a href="https://github.com/misikovich/fw-hs02/releases/latest"><img src="https://img.shields.io/badge/firmware-latest%20release-0a84ff" alt="Release"></a>
  <img src="https://img.shields.io/badge/devices-HS--02A%20%7C%20HS--02B-ff9f0a" alt="Devices">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPLv3-30d158" alt="License"></a>
</p>

# HS-02 Modern UI

Custom firmware for the **FNIRSI HS-02A** (C245 tips) and **HS-02B** (C210 tips) soldering irons, with a clean colour interface in English and Russian.

> [!NOTE]
> **This is a fork of [yakory777/HS-02](https://github.com/yakory777/HS-02)**, which is itself based on [IronOS](https://github.com/Ralim/IronOS). The colour interface, menu and calibration are yakory777's work. See [what this fork changes](#what-this-fork-changes) and the [credits](#credits).

> [!WARNING]
> This is unofficial firmware for a device that heats to 450 °C. Use it at your own risk. You can [go back to the stock firmware](#going-back-to-the-stock-firmware) at any time.

## What this fork changes

Compared with [yakory777/HS-02](https://github.com/yakory777/HS-02) v1.0.1:

**Improved**

- **Faster start.** The home screen appears in about 0.25 s instead of 3.3 s (calculated from the start-up delays). The boot animation is gone.
- **Roomier menu.** Four rows fit on the screen instead of three.
- **Cleaner text.** Small letters have even strokes, and a few labels are shorter so they fit.
- **Invert colours** is now in the System menu, and Factory reset restores normal colours right away.
- **Calmer start-up.** Buttons held while plugging in are ignored, and there are no false low-voltage or "No tip" alerts while the charger is still raising the voltage.
- **Version** shows the actual release number.

**Fixed**

- The + and − buttons were swapped when holding the iron in the right hand.
- The iron would not heat when its handle was below 0 °C.
- "No tip" stayed on the screen after inserting a tip if the iron had been powered up without one.

**For developers:** a [preview page](tools/hs02-wasm-preview/README.md) of every colour screen, and [`AGENTS.md`](AGENTS.md).

The below-zero fix is ported from [IronOS](https://github.com/Ralim/IronOS/commit/d2afd98a123adfaf888b237645e904cada66c0da) by Ralim, and *Invert colours* from [HS-02-kappes](https://github.com/kappesrez-cyber/HS-02-kappes). Details are in the [changelog](CHANGELOG.md); the code is in the [full comparison](https://github.com/misikovich/fw-hs02/compare/81df5fdbbe858286e7534980e35aaf32cc1f749e...main).

## Features

- Large, readable temperature and clear status on every screen
- Buttons that work like the stock firmware, with three temperature presets
- Tip calibration with a thermometer, and one-click return to factory values
- Adjustable sound, brightness and USB-PD voltage (9 / 12 / 15 / 20 V)
- Sleep when the iron is not moving, automatic power-off and overheating protection
- Firmware updates started from the menu

## Screens

<table>
  <tr>
    <td align="center"><img src="docs/images/en/standby.png" width="360"><br><sub><b>Standby</b>: heater off, target and preset on the right</sub></td>
    <td align="center"><img src="docs/images/en/heating.png" width="360"><br><sub><b>Heating</b>: the bar shows progress to the target</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/en/ready.png" width="360"><br><sub><b>Ready</b>: a chime, and the bar becomes the heater load</sub></td>
    <td align="center"><img src="docs/images/en/cooling.png" width="360"><br><sub><b>Cooling</b>: the target was lowered</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/en/standby_hot.png" width="360"><br><sub><b>Hot!</b>: heater off but the tip is above 50 °C (blinks)</sub></td>
    <td align="center"><img src="docs/images/en/sleep.png" width="360"><br><sub><b>Sleep</b>: holds the sleep temperature until you move the iron</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/en/menu_root.png" width="360"><br><sub><b>Settings</b>: Sleep / Tip / System / Advanced</sub></td>
    <td align="center"><img src="docs/images/en/menu_edit.png" width="360"><br><sub><b>Editing a value</b>: the accent capsule</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/en/calib_ready.png" width="360"><br><sub><b>Calibration</b>: enter the thermometer reading</sub></td>
    <td align="center"><img src="docs/images/en/warn_runaway.png" width="360"><br><sub><b>Safety alerts</b>: thermal runaway, low voltage, …</sub></td>
  </tr>
</table>

## Controls

| Screen | + / − | OK | Hold OK |
| :-- | :-- | :-- | :-- |
| **Standby** | change the target | start heating | open Settings |
| **Soldering** | change the target | next preset | stop heating |
| **Sleep** | wake up | wake up | wake up |
| **Settings** | move / change a value | open / confirm | back |
| **Calibration** | enter the thermometer reading | next point | cancel |

Hold + or − to change the temperature faster. Holding both opens Settings in standby and stops heating while soldering.

## Settings

```
Settings
├── Sleep      Sleep after · Sleep temperature · Power off after · Motion sensor
├── Tip        Preset 1 · Preset 2 · Preset 3 · +/− step · Max power · PD voltage
│              Calibration › · Reset calibration
├── System     Sound · Brightness · Orientation · +/− buttons · Language · Invert colours
│              Firmware update · Factory reset · Version
├── Advanced   All IronOS settings (the original menu) · Diagnostics
└── Exit
```

By default the presets are 300 / 330 / 360 °C, and the iron goes to sleep (150 °C) after 5 minutes. The menu saves and closes after a minute without input.

## Flashing

1. Download the file for **your** model from [Releases](https://github.com/misikovich/fw-hs02/releases/latest):

   | Your iron | English | Russian |
   | :-- | :-- | :-- |
   | HS-02**A** (C245 tips) | `HS02A_EN.bin` | `HS02A_RU.bin` |
   | HS-02**B** (C210 tips) | `HS02B_EN.bin` | `HS02B_RU.bin` |

2. Unplug the iron, hold **OK** and connect it to a computer with a USB-C *data* cable. Release OK when the screen asks for the firmware file. If this firmware is already installed, you can use *Settings → System → Firmware update* instead.
3. Copy the `.bin` file to the **BOOTLOADER** drive within about 40 seconds.
4. The iron updates and restarts by itself.

> [!TIP]
> **Linux:** copy the file **twice**, running `sync` after each copy. **Windows:** if nothing happens, copy it again.

## Going back to the stock firmware

1. If you calibrated the tip, you can first restore the factory values with *Tip → Reset calibration*.
2. Get the official file. For the **HS-02A** it is in [`Stock bin`](Stock%20bin/) (© FNIRSI, included only for rollback). For the **HS-02B**, get it from [fnirsi.com](https://www.fnirsi.com) or support@fnirsi.com.
3. Flash it as described above, keeping its original file name.

## Tip calibration

You need a tip thermometer.

1. Open *Settings → Tip → Calibration*. The iron heats to 150 °C.
2. When the status turns **green**, measure the tip, set that value with **+/−** and press **OK**.
3. Repeat at 250 °C and 350 °C.

*Reset calibration* brings back the factory values.

## Development

Build instructions, code structure and technical details are in [`AGENTS.md`](AGENTS.md), with hardware notes in [`DEVELOPMENT.md`](DEVELOPMENT.md). Plans are in [`TODO.md`](TODO.md).

## Credits

- [**yakory777/HS-02**](https://github.com/yakory777/HS-02): the direct upstream of this fork, with the colour interface, menu, controls and calibration
- [**IronOS**](https://github.com/Ralim/IronOS) by Ben V. Brown (Ralim) and contributors: the soldering firmware underneath
- [**PanKleszcz/IronOS**](https://github.com/PanKleszcz/IronOS): the original HS-02 port
- [**ok2cm/IronOS**](https://github.com/ok2cm/IronOS): first colour display support, temperature control, OK button
- [**MYMDO/IronOS-FNIRSI-HS-02B**](https://github.com/MYMDO/IronOS-FNIRSI-HS-02B): HS-02B support ([original README](Documentation/upstream-fork/README.uk.md))
- [**HS-02-kappes**](https://github.com/kappesrez-cyber/HS-02-kappes): the *Invert colours* menu item
- [**Inter**](https://github.com/rsms/inter) typeface by Rasmus Andersson

## License

[GNU GPLv3](LICENSE), like IronOS. Bundled third-party parts keep their own licenses. Not affiliated with FNIRSI.
