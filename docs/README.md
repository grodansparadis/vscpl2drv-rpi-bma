# vscpl2drv-rpi-bma

<img src="images/logo_100.png" alt="VSCP logo" width="100">

**vscpl2drv-rpi-bma** is a VSCP Level II driver that reads Bosch BMA400, BMA456, BMA530 and BMA580 accelerometers on the I²C or SPI bus and sends the acceleration, the pitch, roll and tilt of the chip and its temperature as VSCP measurement events.

* Raspberry Pi with 32-bit (armhf) or 64-bit (arm64) Raspberry Pi OS, and any other Linux computer with I²C or SPI.
* Uses the kernel's i2c-dev and spidev interfaces: no wiringPi, pigpio or other library, and no root rights.
* Finds the sensors by itself, at addresses 0x14, 0x15, 0x18 and 0x19 on every I²C bus, and tells the chips apart by their chip id. SPI sensors are listed in the configuration.
* Seven measurements from each reading, each with its own sensor index, and its own GUID if you want: acceleration x, y and z, pitch, roll and tilt, and the chip temperature.
* Range ±2 to ±16 g, and an average of up to 50 samples in each reading.
* Reports at the interval you set.
* Any measurement class: CLASS1.MEASUREMENT (float, string or normalized integer), CLASS1.MEASUREMENT32/64, CLASS1.MEASUREZONE, CLASS2.MEASUREMENT_FLOAT or CLASS2.MEASUREMENT_STR.
* A sensor that stops answering is reported with CLASS1.ERROR.

The driver is loaded by the [VSCP daemon](https://github.com/grodansparadis/vscp), [VSCP Works](https://github.com/grodansparadis/vscp-works-qt) or any other program that uses the [VSCP Level II driver API](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_driver_interfaces).

* Driver version: ${/var/driver-name} ${/var/document-version}
* Document created: ${/var/creation-time}
* Source code: [GitHub](https://github.com/grodansparadis/vscpl2drv-rpi-bma)
* Manual as PDF: [vscpl2drv-rpi-bma.pdf](https://github.com/grodansparadis/vscpl2drv-rpi-bma/releases/download/docs-latest/vscpl2drv-rpi-bma.pdf)

## The accelerometers

| Chip | Chip id | Data | I²C address | |
|------|---------|------|-------------|-|
| BMA400 | 0x90 | 12 bits | 0x14 or 0x15 | Ultra-low power |
| BMA456 | 0x16 or 0x1A | 16 bits | 0x18 or 0x19 | With a feature engine (steps, taps, gestures) |
| BMA530 | 0xC2 | 16 bits | 0x18 | Small, low power |
| BMA580 | 0xC4 | 16 bits | 0x18 | For hearables, with bone conduction |

All four measure ±2, ±4, ±8 or ±16 g along three axes and have a temperature sensor, and are read over I²C or SPI. The driver reads each with [Bosch Sensortec's Sensor API](https://github.com/boschsensortec) for it, Bosch's own driver. Boards with the chips, a regulator and pull-up resistors are made by Bosch (shuttle boards), Adafruit, SparkFun and others.

[filename](./bottom-copyright.md ':include')
