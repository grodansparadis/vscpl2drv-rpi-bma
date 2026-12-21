# FAQ

## The driver does not start: "No BMA400, BMA456, BMA530 or BMA580 found"

* Check that I²C is on: `ls /dev/i2c-*` must list devices (see [Install the driver](./install.md#turn-on-i2c)).
* Check the wiring, and that the board has power. `i2cdetect -y 1` (package i2c-tools) must show `14` or `15` (BMA400), or `18` or `19`.
* A sensor on SPI is not found by itself: list it in `sensors` with its `/dev/spidevB.C`.
* Run the driver with `"debug" : true` and `"console-log-level" : "debug"`: the log tells which buses were looked at.
* List the sensor in `sensors`: a listed sensor is used even if it does not answer at start.

## "Failed to open /dev/i2c-1: Permission denied"

The user that runs the driver is not in the **i2c** group (**spi** for `/dev/spidev*`):

```bash
sudo usermod -aG i2c,spi vscp
```

Then restart the daemon (or log in again).

## "Failed to select address 0x18 on /dev/i2c-1: Device or resource busy"

A kernel driver has the sensor, see [Install the driver](./install.md#turn-on-i2c). Remove the overlay (or the device) and reboot.

## "has chip id 0x..: it is not a BMA400, BMA456, BMA530 or BMA580"

Another chip answers at the address. 0x18 and 0x19 are used by many chips: other accelerometers (Bosch's BMA2xx and BMA42x, ST's LIS3DH), temperature sensors (MCP9808) and more. Check with `i2cdetect` what is on the bus, and the `address` in `sensors`. Autodetection leaves such chips alone (the log has them at the debug level).

## "is not a BMA456 (chip id 0x..)"

The chip at the address is another one than `chip` says. Set `chip` to the right one, or to `"auto"`.

## "did not start its feature engine after the configuration was loaded"

A BMA456 is given its feature configuration (about 6 kB) when it is set up, and checks it. If this fails, the bus lost bytes: check the wiring and the pull-up resistors, and try a lower I²C speed or `spi-speed`.

## "does not report itself healthy"

A BMA580 tells when it has started up properly after leaving suspend. If it does not in 0.1 s, power it off and on. If it stays, the chip is damaged.

## The angles move when the sensor is moved

They are worked out from the gravity, and when the sensor is sped up, slowed down or shaken, that acceleration is added to the gravity. Use `average` to smooth out vibration. The angles are right when the sensor is still.

## Why is there no heading?

An accelerometer measures the gravity, which points the same way however the sensor is turned about the vertical: it cannot tell the heading. That takes a magnetometer, such as the BMM150 or BMM350.

## The temperature is too high, or moves in steps

The temperature is that of the chip, warmed by the board and anything near it, and it is given in steps of 1 °C (0.5 °C for the BMA400): it is there to tell the chip's own drift. Set `temperature-correction` to the difference from a good thermometer next to it.

## Which range should I use?

The smallest that is never reached. A sensor that is only tilted, or moves slowly, never sees much more than 1 g: ±2 g gives the finest steps. Knocks and vibration on machines need ±8 or ±16 g. A reading beyond the range shows as the end of the range.

## Can I use two sensors on one bus?

Yes, at different addresses: a BMA400 at 0x14 and 0x15, a BMA456 at 0x18 and 0x19, and a BMA530 or BMA580 at 0x18, so up to four on a bus. More sensors need more I²C buses, or SPI (one sensor per chip select). Each sensor found gets its own sensor indexes (0-6, 8-14, ...). CLASS1.MEASUREMENT has room for one sensor only: with more, use a class with room for more sensor indexes, see [Finding the sensors](./configure.md#finding-the-sensors).

## Does it read other accelerometers, such as the BMA423 or BMI160?

No. Each chip needs its own code: the driver reads the BMA400, BMA456, BMA530 and BMA580 only, and tells them by their chip id.

## Does it work on other computers than the Raspberry Pi?

Yes, on any Linux computer with I²C (i2c-dev) or SPI (spidev), such as BeagleBone, Orange Pi or Rock Pi boards.

## Where do I find the VSCP level II driver API specification?

[Here](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_driver_interfaces).

## Which license is used?

The driver code is released under the MIT license. The documentation is licensed under Creative Commons BY 4.0.

[filename](./bottom-copyright.md ':include')
