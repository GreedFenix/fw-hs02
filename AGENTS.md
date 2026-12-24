# AGENTS.md

Technical guide for coding agents (and developers) working on this repository.
User-facing text lives in `README.md` / `README.ru.md`; keep internals out of there and put them here.

## Project

IronOS-based firmware for the FNIRSI **HS-02A** (C245 tips) and **HS-02B** (C210 tips) soldering irons.

- Direct upstream: [yakory777/HS-02](https://github.com/yakory777/HS-02), forked at `81df5fd`.
  See what this fork changed with `git diff 81df5fd..HEAD`.
- Lineage: Ralim/IronOS → PanKleszcz/IronOS → ok2cm/IronOS → MYMDO/IronOS-FNIRSI-HS-02B → yakory777/HS-02 → here.
- The tree still contains the other IronOS boards (Pinecil, Miniware, …). CI does not build them. Shared code
  should stay valid for them; put HS-02-only behaviour behind `MODEL_HS02` or in the Fnirsi BSP.
- `MODEL_HS02` is the family flag, set for HS02, HS02A and HS02B. To target the B model, test `MODEL_HS02B`.

## Safety rules

This code drives a 100 W heater to 450 °C.

- Do not weaken thermal-runaway protection, tip detection, power limits or sleep/shutdown to make something else work.
- Never write below `0x08005800` (the FNIRSI bootloader). It is the user's only recovery path without a debugger.
- Treat `0x0801F800` as the stock firmware's page: read-modify-write only, through `hs02StockPageBegin/Commit`.
- Do not claim hardware behaviour was verified unless a person tested it on an iron. A build and a rendered
  screen prove neither heating, timing, flashing nor PD negotiation. List what still needs a hardware check.

## Build

Needs `arm-none-eabi-gcc`/`g++` with newlib, GNU make, and Python 3 with `bdflib`.

```bash
cd source
make model=HS02A firmware-EN -j$(nproc)   # model: HS02A | HS02B; language: EN | RU | any Translations/translation_*.json
```

Always pass `model=`; the default is `Pinecilv2`. Flash `source/Hexfile/<model>_<lang>_firmware.bin`. The plain
`<model>_<lang>.bin` has no bootloader header and will not flash.

Without a local toolchain, use the same container image as CI (writes root-owned files into `source/`, so prefer
a scratch clone):

```bash
docker run --rm -v "$PWD":/src -w /src alpine:3.21 sh -c '
  apk add -q --no-cache gcc-arm-none-eabi g++-arm-none-eabi newlib-arm-none-eabi findutils python3 py3-pip make git bash &&
  pip install -q --break-system-packages bdflib &&
  git config --global --add safe.directory /src &&
  make -C source model=HS02A firmware-EN -j$(nproc)'
```

On Debian/Ubuntu (or WSL): `gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib make python3-pip`.

## Checks before committing

| Change | Do |
| :-- | :-- |
| Any firmware code | Build **both** HS02A and HS02B |
| Colour UI | `tools/hs02-wasm-preview/render_gallery.sh` (g++, python3), then look at `tools/hs02-wasm-preview/web/generated/gallery.html` |
| UI strings or `small_glyphs.txt` | Regenerate the font (below), then render the gallery in both languages |
| Visible change to a screen shown in the README | `bash tools/hs02-wasm-preview/render_docs.sh` (also needs Pillow), commit `docs/images/` |
| Menu rows in `ModernMenu.cpp` | Update the rows copied in `tools/hs02-wasm-preview/native/render_gallery.cpp` and the README menu tree |
| `Translations/*.py` | `python3 Translations/make_translation_test.py` (needs `bdflib`) |

The renderers compile the real drawing code for the host, with hardware state stubbed in
`tools/hs02-wasm-preview/src/firmware_ui_host.cpp`. C/C++ style is `source/.clang-format`; format only what you touch.

CI (`.github/workflows/build.yml`) builds HS02A/HS02B × EN/RU on pushes to `main` and on pull requests. It runs no tests.

## Code map

| Path | What |
| :-- | :-- |
| `source/Core/Threads/GUIThread.cpp` | GUI loop, start-up sequence, operating-mode dispatch |
| `source/Core/Threads/PIDThread.cpp` | temperature control loop |
| `source/Core/Threads/UI/logic/` | screen logic and input, resolution-independent, shared by all boards |
| `…/logic/ModernMenu.cpp` | colour settings menu: structure, formatting, actions |
| `…/logic/TipCalibration.cpp` | 3-point calibration flow |
| `…/logic/utils/Hs02Controls.*`, `Beeper.*` | accelerating +/−, presets, deferred saving; sounds |
| `source/Core/Threads/UI/drawing/color_160x80/` | colour drawing; most screens are in `draw_home_gauge.cpp` |
| `…/color_160x80/Hs02UiStrings.hpp` | all colour-UI text, `HS02_TEXT(name, en, ru)` |
| `…/color_160x80/Hs02ModernFont.hpp` | **generated**, never edit by hand |
| `source/Core/Drivers/LCD.*`, `ColorBand.hpp` | ST7735 driver, per-row palettes |
| `source/Core/Drivers/Buttons.cpp` | button handling, including the orientation-based +/− swap |
| `source/Core/BSP/Fnirsi/` | board support: pins, power, PD, flash, temperature model, tuning in `configuration.h` |
| `source/Core/Inc/Settings.h`, `Src/Settings.cpp` | persistent settings |
| `tools/hs02-ui-fonts/` | font generator |

`source/Core/Gen/`, `source/Objects/` and `source/Hexfile/` are build output.

## Hardware and memory

- MCU: Nation N32L403, Cortex-M4F at 64 MHz, 24 KB RAM. STM32F1-style peripheral map.
- Display: ST7735, 160×80, SPI. Accelerometer: KXTJ3-1057 on bit-banged I2C (hardware I2C is unreliable on this chip).
- Buttons: PB4 and PB5 (+/−), PB3 (OK), active low. Heater PWM PA8, current PB1, thermocouple PA0.

| Address | Content |
| :-- | :-- |
| `0x08000000` | FNIRSI bootloader (`0x5800` bytes) |
| `0x08005800` | application |
| `0x0801E000` | IronOS settings page |
| `0x0801E800` | logo page |
| `0x0801F800` | stock settings page |

Tuning in `configuration.h`: HS-02A 2.5 Ω, KP 55, KD 6000; HS-02B 2.6 Ω, KP 40, KD 4500; both KI 700.

## How things work

**Colour UI.** The framebuffer is 2 bits per pixel (3.2 KB), so 4 colours. The driver takes a separate 4-colour palette
per horizontal band: call `Display::setColorBands()` every frame. Main screens use rows 0–17 status, 18–49 value,
50–57 bar, 58–79 footer; the menu uses four 20 px rows. An element that crosses a band edge changes colour there.

**Fonts.** Only glyphs used in `Hs02UiStrings.hpp` are embedded, so a new character is missing until you run:

```bash
pip install freetype-py
python3 tools/hs02-ui-fonts/gen_modern_font.py
```

Large digits are Inter with a dim edge colour for anti-aliasing. Small text sits on the pixel grid without edge pixels;
difficult glyphs are hand-drawn in `tools/hs02-ui-fonts/small_glyphs.txt`. Every string needs English and Russian, and
both must fit. At run time *Auto* means Russian for RU/UK/BE builds and English otherwise.

**Settings.** Append new `SettingsOptions` just before `SettingsOptionsLength` and add the matching row in
`settingsConstants`. Never reorder or remove entries: saved values are stored by index.

**Bootloader header.** 16 bytes: 3-letter tag, `\0`, little-endian image length. HS-02A needs `bin`, HS-02B `BIN`
(`FNIRSI_HEADER_TAG` in `source/Makefile`). Short 8.3 file names are safest.

**Update from the menu.** `enterFirmwareUpdateMode()` writes `0x87456321` to word 18 of the stock page and resets; the
bootloader then opens the USB drive. The rest of the page is preserved.

**Calibration.** Stock words `0x16..0x18` hold `raw ADC count + bias` for 140/240/340 °C (biases
`0x7F21/0x7E77/0x7DC4`). The calibration screen measures at 150/250/350 °C, compensates for handle temperature,
interpolates to the anchors and writes the same format. Words 100–102 keep a one-time backup of the factory values.

**USB-PD voltage.** CH224K, CFG2/CFG3 on PB7/PB6: `00` 9 V, `01` 12 V, `11` 15 V, `10` 20 V. Applied at boot and on change.

**Start-up.** The panel is reset once and its power-up waits overlap the rest of the start-up. Buttons held at power-on
are ignored until released, and supply/tip alerts are suppressed for the first 2 s while PD raises the voltage.

More hardware detail, gotchas and reverse-engineering notes: [`DEVELOPMENT.md`](DEVELOPMENT.md). Parts of it are older
than this fork (PID gains, header tag for HS-02B); where it disagrees with the code, the code wins.
`Documentation/` is general IronOS documentation.

## Stock firmware

`Stock bin/APP_HS_02A_V2.1.1_260112.bin` is FNIRSI's proprietary image, kept for rollback. Do not modify it.
71,724 bytes, SHA-256 `b55bfb2dce6776fc0ca9d862250426d1daa26736d6c796b9b961ee5d9eee289f`.

## Conventions

- Record user-visible changes in `CHANGELOG.md`, and in the README section "What this fork changes".
- Keep `README.md` and `README.ru.md` in sync.
- When porting a fix, credit the author and link the source commit in the commit message.
- Commit subjects are short and imperative, e.g. `Swap +/- buttons in the right-hand orientation`.
- Release: set `BUILD_VERSION` in `source/version.h`, move the changelog entries under the version, push a `v*` tag.
  CI then publishes the four `.bin` files. Tag only when asked to.
