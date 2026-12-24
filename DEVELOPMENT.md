# DEVELOPMENT.md — FNIRSI HS-02A / HS-02B hardware and firmware notes

Non-obvious, HS-02-specific facts: hardware, gotchas, temperature control and reverse engineering.
Start with [`AGENTS.md`](AGENTS.md) for the build, checks, code map and conventions. General IronOS docs live in
`Documentation/`.

The port builds on PanKleszcz's `fnirsi_hs02` work, ok2cm's colour UI, MYMDO's HS-02B fork and yakory777's
HS-02 Modern UI.

## Build & flash

- `cd source && make model=HS02A firmware-EN -j$(nproc)` (or `HS02B`, `firmware-RU`, …). Flash
  `source/Hexfile/<model>_<lang>_firmware.bin`: it carries the 16-byte header the MSD bootloader needs. The plain
  `<model>_<lang>.bin` will NOT flash.
- The two models differ in `configuration.h` (tip resistance and PID gains, see below) and in the header tag:
  `bin` for HS-02A, `BIN` for HS-02B (`FNIRSI_HEADER_TAG` in `source/Makefile`).
- Toolchain (Fedora): `arm-none-eabi-gcc-cs arm-none-eabi-gcc-cs-c++ arm-none-eabi-newlib
  arm-none-eabi-binutils-cs` + `pip install bdflib` (translation/font generation).
- **Flashing quirk:** the FNIRSI MSD bootloader mishandles USB write caching. On Linux you
  MUST copy the firmware to the mounted drive **twice**, each followed by `sync`, or the iron
  hangs in the bootloader with a half-written image. `scripts/flash_hs02b_linux.sh <file.bin>` does this
  (it asks for confirmation if the file is not named `*HS02B*firmware.bin`).

## Hardware (source: schematic RE + stock-firmware RE)

- **MCU:** Nation **N32L403** (Cortex-M4, 64 MHz). Uses an **STM32F1-style peripheral map**
  (RCC `0x40021000`, GPIOA `0x40010800`, etc.). App is linked at `0x08005800`; the first
  0x5800 is the FNIRSI bootloader (not in the `APP_` images).
- **Display:** 160×80 colour IPS, **ST7735** over SPI @ 16 MHz. Driver: `Core/Drivers/LCD.cpp`
  (`LCD_160x80`), low-level SPI in `Core/BSP/Fnirsi/SPI_Wrapper.cpp`.
  - Panel quirks: the pixel scan is **column-major** (send one full column, y = 0..79, at a time). The init sequence
    sends **INVON**, but `setInverseDisplay()` then sends INVOFF unless *Invert colours* is on, so the panel normally
    runs non-inverted and takes **true RGB565** colours, unchanged.
- **Accelerometer:** Kionix **KXTJ3-1057** on **software (bit-banged) I2C**, PA9=SCL/PA10=SDA,
  addr `0x0E`, INT not wired (polled). Driver `Core/Drivers/KXTJ3.*`.
- **Heater:** AO4407A P-MOSFET driven by PWM on PA8 (`PWR_OUT`); current sense via 10 mΩ
  shunt → PB1 (`I_MEAS`). Tip thermocouple → AD8552 → PA1 (`ADC_TEMP_Pin`), read via ADC+DMA
  (no function pokes the ADC register directly). Amp gain is ambiguous: the KiCad-redrawn
  schematic shows both 48K/1K (=49) and 56K/1K (=57) networks around the two amp channels;
  the port's `OP_AMP_GAIN_STAGE 57` suggests T_SENSE uses 56K/1K. Doesn't matter for
  accuracy — the gain constant cancels in both temperature-model paths (see below).
- **USB-PD:** CH224K sink controller negotiates voltage; MCU sets the voltage tier via
  PB6/PB7 (CFG), selectable in *Settings → Tip → PD voltage*. This is what caps available wattage.
- **Buttons:** 3 physical — UP=PB4, DOWN=PB5, OK=PB3 (all input-pullup, active low). UP/DOWN name the
  pins; which one acts as + or − follows the screen orientation (`Core/Drivers/Buttons.cpp`).

## Gotchas / things that bite

- **`LCD` name clash:** `n32l40x.h` defines `LCD` as a peripheral pointer macro. Any file
  that uses the `LCD` **class** after including the Nation headers must `#undef LCD` first
  (see `Core/BSP/Fnirsi/BSP.cpp`).
- **HW I2C is unusable here.** The N32L40x I2C peripheral inherits the classic STM32F1 I2C
  errata (event-timing races needing top-priority IRQ/DMA, corrupt 1–2 byte reads, DMA
  conflicts, glitch sensitivity). Stock firmware and this port both use bit-banged I2C.
- **PWM pipeline width:** `powerPWM` is 395 on this board (> 255). The shared
  `X10WattsToPWM()` / `setTipPWM()` path must be `uint16_t` end to end, otherwise high duty
  wraps mod 256 and output collapses (the "100 W only reaches ~40 W" bug — fixed).

## Temperature control & calibration

- **Controller:** PID (`TIP_CONTROL_PID`), not the ARDC the port originally shipped with. Gains in `configuration.h`:

  | Model | Tip | `TIP_RESISTANCE` | KP | KI | KD |
  | :-- | :-- | :-- | :-- | :-- | :-- |
  | HS-02 / HS-02A | C245 | 25 (2.5 Ω) | 55 | 700 | 6000 |
  | HS-02B | C210 | 26 (2.6 Ω) | 40 | 700 | 4500 |

  `TIP_PID_INTEGRAL_LIMIT_SCALE` is 30 for both. This relies on the **conditional anti-windup** in the shared PID
  (`PIDThread.cpp`): without it the integral rails to ± the clamp during heatup/overshoot and the system
  limit-cycles around the set point for minutes.
- **High-temperature ramp:** on the HS-02 a rising target above 350 °C is approached at 5 °C/s (`PIDThread.cpp`).
- **Temp model** (`Core/BSP/Fnirsi/ThermoModel.cpp`) has two paths:
  1. **Stock calibration:** the stock firmware keeps 3 calibration words in its settings page at `0x0801F800`
     (word offsets 0x16/0x17/0x18; count = word − bias 0x7F21/0x7E77/0x7DC4; curve anchors 140/240/340 °C; the
     calibration menu itself uses 150/250/350). If they are valid, a piecewise-linear curve through them is used.
     `0x8000` in all three = "never calibrated" placeholder (decodes to nominal 223/393/572) and is REJECTED: the
     nominal curve over-reads by 25-30 % (hardware-verified). IronOS settings live below `0x0801F000`, so the
     stock page survives reflashing.
  2. **Fallback:** a piecewise-linear µV → °C curve measured on one HS-02A without usable factory calibration
     (`fallbackTipTempCx10`), used on both models. It gives the absolute tip temperature, so the handle reading
     is cancelled out. Calibrating the tip replaces it with path 1.
- **Diagnostics "Tip Cal" page** (*Settings → Advanced → Diagnostics*, 17th page): shows the three decoded
  calibration counts and "In Use" or "Custom Curve" (the fallback). NOTE: raw ASCII literals render garbled on the
  classic screens, whose small font only carries glyphs used by translations; their text must go through
  `make_translation.py` (`get_constants()` SmallSymbol* entries or `get_debug_menu()`).
- Stock PID for reference (from RE): incremental/velocity form, Kp=2.38 Ki=0.81 Kd=0.28
  (doubles in the .data tail), gain-scheduled ×4.5/×3.0/×2.0 at 9/12/15 V PD tiers.

## UI architecture (IronOS)

Two layers, split by concern:
- **Logic** (`Core/Threads/UI/logic/`): screen state machines / navigation / input handling, shared across devices.
  HS-02-only behaviour is in its own files (`ModernMenu.cpp`, `TipCalibration.cpp`, `utils/Hs02Controls.*`) or behind
  `LCD_160x80` / `MODEL_HS02` (e.g. `handleHomeButtonsHS02` in `HomeScreen.cpp`).
- **Drawing** (`Core/Threads/UI/drawing/<variant>/`): the actual pixel painting, one variant per resolution:
  `mono_96x16`, `mono_128x32` and `color_160x80` (HS-02). A screen shared by all devices needs its `draw_*` in
  every variant.

The OK button (PB3) is a real third button: `BUTTON_OK_SHORT/LONG`, one-shot long-press. Core input is in
`Core/Drivers/Buttons.cpp` (weak `getButtonOK()`, overridden in the Fnirsi BSP); per-screen actions are in the logic layer.

## Reverse-engineering notes

The stock firmware was reverse engineered (V1.8 vs V2.1) by the earlier forks. The write-ups are not in this
repository (`Development Resources/` is git-ignored because it holds proprietary images). Key finding: the temperature control
path (calibration, PID, factory defaults) is byte-identical V1.8↔V2.1; the only temp-relevant
change in V2.1 is the accelerometer tilt-angle logic (a new 90° breakpoint affecting
motion-sleep), which is why V2.1 "holds temperature more aggressively".

## HS-02 Modern UI layer

- **Colour UI**: everything colour lives in `Core/Threads/UI/drawing/color_160x80/draw_home_gauge.cpp`
  (gauge screens, menu, alerts, calibration). Text comes from `Hs02UiStrings.hpp`
  (`HS02_TEXT(name, en, ru)` → `Hs02UiText::name()`), glyphs from the generated `Hs02ModernFont.hpp`
  (`tools/hs02-ui-fonts/gen_modern_font.py`; re-run after editing strings). Language at run time:
  `SettingsOptions::HS02UiLanguage` (0 auto via `TranslationLanguageCode`, 1 RU, 2 EN).
- **Palettes**: the 2bpp frame has 4 colours per *row band* — call `Display::setColorBands()` every
  frame (bands are re-hashed; a palette-only change forces a refresh). Standard bands: status 0-17,
  value 18-49, bar 50-57, footer 58-79; the menu uses one band per 20 px row (four rows, no header).
- **Modes added**: `OperatingMode::ModernMenu` (`logic/ModernMenu.cpp`), `TipCalibration`
  (`logic/TipCalibration.cpp`). Both are colour screens (`isColorScreenMode`). Legacy menu is still
  reachable as `SettingsMenu` from *Advanced*.
- **Controls** (`logic/utils/Hs02Controls.*`): `hs02StepTarget`, `hs02NextPreset`, `hs02RepeatMultiplier`
  (rate-limited ~8/s, ×2 after 1 s, ×5 after 2.5 s). Target changes are saved 2 s after the last press
  and on every mode change (`hs02ControlsFlush` in `guiRenderLoop`). Beeps: `utils/Beeper.*`.
- **New settings** (appended, so old saves keep their values): `PresetTemp1..3`, `BuzzerVolume`,
  `PDVoltage`, `HS02UiLanguage`. Upgrading from < `PresetTemp1` also resets SleepTime/step defaults.
- **Stock page 0x0801F800** (`hs02StockPageBegin/Commit` in the Fnirsi BSP): 100-word stock settings
  block. Word 0 = 20 (version), words 0x16-0x18 = calibration (`count + bias`), word 18 = bootloader
  update flag `0x87456321` (RE of APP_HS_02A_V2.1.1, `NVIC_SystemReset` caller at 0x08009504).
  Words 100-102 = our one-time backup of the factory calibration words.
- **Calibration math**: with stock calibration the model returns `curve(count) - 25 °C + handle`, so
  the calibration stores `truth + 25 - handle` per point before deriving the 140/240/340 anchors.
- **Bootloader header**: HS-02A wants `bin`, HS-02B `BIN` (`FNIRSI_HEADER_TAG` in `source/Makefile`).
  Official HS-02A files: `bin\0` + LE length. Short 8.3 names are safest.
- **CH224K**: CFG2/CFG3 = 00 9 V, 01 12 V, 11 15 V, 10 20 V (`applyPDVoltageSetting`).
- **Screenshots**: `tools/hs02-wasm-preview/render_docs.sh` compiles the real drawing code for the host.
