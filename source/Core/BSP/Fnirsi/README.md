# BSP — N32L403 based FNIRSI HS-02A / HS-02B

Hardware abstraction for the **FNIRSI HS-02A** (C245 tips) and **HS-02B** (C210 tips), plus the generic `HS02` target.
They share everything except the tip tuning in `configuration.h` and the firmware header tag.

## Specifics

* MCU Nation N32L403 (Cortex-M4 64 MHz), link at `0x08005800` (`Scripts/n32l403_flash_user.ld`).
* Display ST7735 160×80, SPI1 16 MHz (`SPI_Wrapper.cpp`, `LCD_Port.hpp`).
* Accel KXTJ3-1057, software I2C PA9/PA10 (`Software_I2C.h`).
* Heater PWM PA8 / current PB1 / thermocouple PA1 (`Pins.h`, `BSP.cpp`, `ThermoModel.cpp`).
* PD CH224K, 9 / 12 / 15 / 20 V from the *PD voltage* setting, default 20 V (`applyPDVoltageSetting()` in `BSP.cpp`,
  CFG2 PB7, CFG3 PB6); `USB_CTL` PD15.
* Buttons UP PB4 / DOWN PB5 / OK PB3 (`getButtonA/B/OK` in `BSP.cpp`).
* Tuning (`configuration.h`): `TIP_RESISTANCE` / `TIP_PID_KP` / `TIP_PID_KD` are 25 / 55 / 6000 on HS-02A and
  26 / 40 / 4500 on HS-02B. Common: `TIP_PID_KI 700`,
  `TIP_PID_INTEGRAL_LIMIT_SCALE 30`, `POWER_LIMIT 60`, `MAX_POWER_LIMIT 100`.
* Flash: settings `0x0801E000`, logo `0x08000000+122K`, stock cal page `0x0801F800` preserved.
* Firmware header: `Scripts/add_header.py` (16-byte header → `*_firmware.bin`), tag `bin` on HS-02A, `BIN` on HS-02B
  (`FNIRSI_HEADER_TAG` in `source/Makefile`).

Build: `cd source && make model=HS02A firmware-EN -j$(nproc)` (or `HS02B`).
Flash: hold OK + USB → `BOOTLOADER` MSD → copy `<model>_<lang>_firmware.bin` **twice** + `sync` on Linux.
