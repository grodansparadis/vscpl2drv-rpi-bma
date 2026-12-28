# vscpl2drv-rpi-bma

![License](https://img.shields.io/badge/license-MIT-blue.svg)
[![Linux](https://github.com/grodansparadis/vscpl2drv-rpi-bma/actions/workflows/build-linux.yml/badge.svg?branch=main)](https://github.com/grodansparadis/vscpl2drv-rpi-bma/actions/workflows/build-linux.yml?query=branch%3Amain+is%3Asuccess)
[![Raspberry Pi arm64](https://github.com/grodansparadis/vscpl2drv-rpi-bma/actions/workflows/build-raspberry-pi-arm64.yml/badge.svg?branch=main)](https://github.com/grodansparadis/vscpl2drv-rpi-bma/actions/workflows/build-raspberry-pi-arm64.yml?query=branch%3Amain+is%3Asuccess)
[![Raspberry Pi armhf](https://github.com/grodansparadis/vscpl2drv-rpi-bma/actions/workflows/build-raspberry-pi-armhf.yml/badge.svg?branch=main)](https://github.com/grodansparadis/vscpl2drv-rpi-bma/actions/workflows/build-raspberry-pi-armhf.yml?query=branch%3Amain+is%3Asuccess)
[![Project Status: Active](https://www.repostatus.org/badges/latest/active.svg)](https://www.repostatus.org/#active)

<img src="./logo.png" width="100">

**Documentation:** <https://grodansparadis.github.io/vscpl2drv-rpi-bma/>

  * **Available for**: Linux (Raspberry Pi 32-bit and 64-bit, and other Linux computers with I²C or SPI)
  * **Driver**: libvscpl2drv-rpi-bma.so

## Introduction

A VSCP Level II driver that reads Bosch BMA400, BMA456, BMA530 and BMA580 accelerometers on the I²C or SPI bus and sends their readings as VSCP measurement events.

* **Seven measurements**: acceleration along x, y and z (m/s²), the pitch, roll and tilt of the chip from the gravity (degree or radian), and the chip temperature. Each has its own sensor index (0-6 by default) and, if you want, its own GUID.
* **Four chips**: the chip id tells which one is on the bus. Each is read with Bosch Sensortec's own Sensor API for it ([BMA400](https://github.com/boschsensortec/BMA400_SensorAPI), [BMA456](https://github.com/boschsensortec/BMA456_SensorAPI), [BMA530](https://github.com/boschsensortec/BMA530_SensorAPI) and [BMA580](https://github.com/boschsensortec/BMA580_SensorAPI)).
* **I²C or SPI**: addresses 0x14, 0x15, 0x18 and 0x19 on every `/dev/i2c-*` bus are looked at; sensors on `/dev/spidevB.C`, or with their own settings, are listed in the configuration.
* **Settings**: range (±2 to ±16 g) and an average of up to 50 samples for each reading.
* **Any measurement class**: CLASS1.MEASUREMENT (float, string or normalized), CLASS1.MEASUREMENT32/64, CLASS1.MEASUREZONE, CLASS2.MEASUREMENT_FLOAT or CLASS2.MEASUREMENT_STR; temperature in °C, K or °F.
* **Errors**: a sensor that stops answering is reported with CLASS1.ERROR, and set up again when it answers.
* **No libraries**: the kernel's i2c-dev and spidev interfaces are used directly (no wiringPi or pigpio), and no root rights are needed, only the `i2c` or `spi` group.
* `"device" : "simulate:0,0,1"` gives a sensor in memory with the chip's registers, to try the driver without hardware.

The driver reports readings at an interval: it does not use the chips' features (step counter, taps, activity and so on).

The driver has been tested with simulated sensors only, not yet with a real BMA400, BMA456, BMA530 or BMA580.

## Documentation

The manual is at <https://grodansparadis.github.io/vscpl2drv-rpi-bma> and [as a PDF](https://github.com/grodansparadis/vscpl2drv-rpi-bma/releases/download/docs-latest/vscpl2drv-rpi-bma.pdf). The sources are in the [docs](./docs) folder.

## Install

Install with apt from the VSCP apt repository, <https://apt.vscp.org> (see [Install the driver](https://grodansparadis.github.io/vscpl2drv-rpi-bma/#/./install)), or download the Debian package for your computer (arm64 for 64-bit Raspberry Pi OS, armhf for 32-bit, amd64 for a PC) from the [releases](https://github.com/grodansparadis/vscpl2drv-rpi-bma/releases) and install it with `sudo apt install ./vscpl2drv-rpi-bma_x.y.z_arm64.deb`. Turn on I²C (or SPI) with `raspi-config`.

## Build

```bash
sudo apt install build-essential cmake libssl-dev libexpat1-dev pandoc
./build-unix.sh
```

Everything else (the VSCP code, spdlog, nlohmann/json and Bosch's Sensor APIs) is fetched by CMake. `ctest --test-dir build` runs the tests. See [docs/build.md](./docs/build.md), which also shows how to cross-compile for the Raspberry Pi.

## Other sources of information

 * The VSCP site - https://www.vscp.org
 * The VSCP document site - https://docs.vscp.org/
 * VSCP discussions - https://github.com/grodansparadis/vscp/discussions

## License

The driver code is released under the [MIT license](./LICENSE). The documentation is licensed under Creative Commons BY 4.0.

The driver includes Bosch Sensortec's BMA400, BMA456 and BMA530 Sensor APIs (the BMA530 one has the common part of the BMA530 and BMA580 APIs), which are licensed under BSD-3-Clause; their licenses are installed with the driver (*share/doc/vscpl2drv-rpi-bma/LICENSE.BMA400_SensorAPI* and so on).
