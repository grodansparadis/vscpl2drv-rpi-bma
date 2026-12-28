# Changes in vscpl2drv-rpi-bma

Every change that goes into a release is listed here, newest release first.
Add each change under **Unreleased** when it is made. When a release is
tagged, rename **Unreleased** to the version and date, and start a new
**Unreleased** section above it.

## Unreleased

- Docs: link to the documentation at the top of the README
- vscp library b77097bc: VSCP event dates read from JSON and XML were one month late, and the legacy JSON key `vscpObId` is read
## v2026.12.3-alpha - 2026-12-22

First alpha: tested with simulated sensors only, not yet on a Raspberry Pi with a real sensor.

- First version of the driver, made from vscpl2drv-rpi-bmp5: reads Bosch BMA400, BMA456, BMA530 and BMA580 accelerometers on Linux I²C buses and SPI devices (Raspberry Pi 32-bit and 64-bit and other Linux computers) through the kernel's i2c-dev and spidev interfaces, and sends the acceleration along x, y and z, the pitch, roll and tilt angles and the chip temperature as VSCP measurement events (CLASS1.MEASUREMENT float, string or normalized, CLASS1.MEASUREMENT32/64, CLASS1.MEASUREZONE, CLASS2.MEASUREMENT_FLOAT or CLASS2.MEASUREMENT_STR).
- Each chip is read with Bosch Sensortec's Sensor API for it, fetched by CMake (BSD-3-Clause, the licenses installed with the driver): BMA400 bma400_v1.5.8, BMA456 v2.29.0 (with the bma456_an feature configuration) and the common part of the BMA530 and BMA580 APIs from BMA530 v4.2.0. Normal mode at 50 Hz; range ±2 to ±16 g; an average of up to 50 samples in each reading; angles in degree or radian; temperature in °C, K or °F.
- The BMA456 temperature is read from its register as signed (Bosch's bma4_get_temperature() gives 256 °C too much below 23 °C), and its configuration is written in pieces that divide it (Bosch's loader reads past its end otherwise).
- Normalized integer values (CLASS1.MEASUREMENT normalized coding and CLASS1.MEASUREZONE) are coded by the driver, so negative values are right.
- Autodetection: addresses 0x14, 0x15, 0x18 and 0x19 on every `/dev/i2c-*` bus are looked at, and the chip id tells the chip; sensors found get indexes eight apart. Sensors can also be listed (I²C or SPI) with their own settings and chip.
- A sensor that stops answering is reported with CLASS1.ERROR hardware error, and set up again when it answers.
- JSON configuration, spdlog logging, simulated sensors (with the chips' registers) for tests without hardware.
- CMake build with the VSCP code, spdlog, nlohmann/json and Bosch's Sensor APIs fetched by CMake, Debian packages for amd64, arm64 and armhf, and a test with simulated sensors that the CI runs on all three (arm64 and armhf under QEMU).
- docsify manual with a PDF, and a man page.
