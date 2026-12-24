# Changelog

All notable changes of **HS-02 Modern UI** (on top of [MYMDO/IronOS-FNIRSI-HS-02B](https://github.com/MYMDO/IronOS-FNIRSI-HS-02B)).

## [Unreleased]

## [1.2.0] — 2026-12-24

### Changed
- **Much faster start**: the home screen appears about 0.25 s after the firmware starts instead of about 3.3 s
  (calculated from the start-up delays). The boot animation is gone, the display is reset once instead of three times,
  and the rest of the start-up runs while the panel powers up.
- Buttons held while plugging the iron in are ignored until released. While USB-PD is still raising the voltage
  (first 2 s), standby shows `---` instead of a low-voltage or "No tip" alert, and auto-start waits for the supply.

### Fixed
- An iron powered up without a tip kept reporting "No tip" after one was inserted, until the next power cycle.

## [1.1.1] — 2026-12-24

### Fixed
- The +/− buttons were inverted when the iron is held in the right hand: they now follow the screen orientation
  (*Right*, *Left* or *Auto*). *System → +/− buttons* still reverses them on top of that.

## [1.1.0] — 2026-12-24

### Changed
- **Settings menu**: the title pill and the position counter are gone, so four rows fit on the screen instead of three.
- The iron now reports the release number (boot splash, *System → Version*) instead of `v1.05`.

### Fixed
- **Handle temperature below 0 °C** no longer wraps to about 6553 °C, which made the tip reading bogus and stopped the
  iron from heating.
- *System → Invert colours*: the colour inversion setting was missing from the colour menu, so a value left on by an
  older firmware turned the whole screen into a negative and could only be switched off in the classic IronOS menu.
  It applies immediately, and *Factory reset* now also restores normal colours without a restart.
- **Uneven UI text**: small text (pill, hints, menu, values) mixed 1 px and 2 px strokes. The Inter glyphs are now
  fitted to the pixel grid, and curved, diagonal and dense glyphs are drawn by hand (`small_glyphs.txt`), so strokes
  have an even weight. A few strings were shortened to fit.

## [1.0.1] — 2026-11-06

### Fixed
- **False "Shorted" / "No tip"** on irons whose cold tip reads ~0 µV (amplifier offset differs
  between units): a near-zero reading no longer means short or missing tip, so heating is no longer
  blocked. "No tip" is now reported for a saturated (open) thermocouple, or when the heater has been
  driven ≥ 10 W for 2 s without the reading leaving zero.
- Standby shows a clear "Low input voltage" alert below 9 V (5 V USB / non-PD supply) instead of
  misleading tip states.

## [1.0.0] — 2026-11-06

### Added
- **New colour UI** (`draw_home_gauge.cpp`): status pill, Inter typeface with 2-level anti-aliasing,
  segmented bar; states Standby, Heating, Ready, Cooling, Hot!, Sleep, No tip / Shorted.
- **Per-row palettes** for the 2bpp framebuffer (`ColorBand.hpp`, `LCD::setColorBands`): 4 colours per
  screen band instead of 4 per screen, no extra RAM.
- **Animated boot splash** drawn in code (replaces the 25 KB bitmap logo).
- **Settings menu** in the stock FNIRSI structure: Sleep / Tip / System / Advanced, English and Russian
  (switchable at run time, *Auto* follows the build language).
- **FNIRSI-style controls**: OK = heat, +/− = target with accelerating hold, OK = presets 1-3,
  hold OK = stop / settings; deferred, wear-friendly saving of the target.
- **3-point tip calibration** (150/250/350 °C) in the stock calibration format, with a factory backup
  and *Reset calibration*.
- **Buzzer volume** setting (0-10) and chimes (ready, presets, start/stop).
- **USB-PD voltage** setting (9/12/15/20 V via CH224K CFG2/CFG3).
- **Firmware update from the menu** using the stock bootloader flag (`0x87456321` @ `0x0801F800`, word 18).
- **Colour alerts** for settings reset, missing accelerometer / PD, thermal runaway and low voltage.
- Heater-load bar at temperature (like the stock power bar).
- Tools: Inter font generator, native screenshot renderer, CI building HS02A/HS02B × EN/RU with releases.

### Changed
- Default sleep timeout 50 s → 5 min, +/− step 1 → 5 °C (also migrated on upgrade).
- `TranslationLanguageCode` symbol emitted by `make_translation.py`.

### Fixed
- **HS-02A bootloader header**: lowercase `bin` tag (the HS-02B fork wrote `BIN`, which the HS-02A
  bootloader ignores). Tag chosen per model via `FNIRSI_HEADER_TAG`.
- Buzzer was compiled with volume 0 (silent).
