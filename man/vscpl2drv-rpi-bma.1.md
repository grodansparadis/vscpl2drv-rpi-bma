% VSCPL2DRV-RPI-BMA(1) VSCP Level II driver
% Åke Hedman, Grodans Paradis AB
% December 2026

# NAME

vscpl2drv-rpi-bma - VSCP Level II driver for BMA400, BMA456, BMA530 and BMA580 accelerometers on I2C or SPI

# SYNOPSIS

**libvscpl2drv-rpi-bma.so**

A VSCP Level II driver. It is loaded by the VSCP daemon (**vscpd**(8)), VSCP Works or any other program that uses the VSCP Level II driver API, and is configured with the JSON configuration file described below. The path of the configuration file is given to the driver when it is opened (**path-config** in the daemon's driver configuration).

# DESCRIPTION

The driver reads Bosch BMA400, BMA456, BMA530 and BMA580 accelerometers connected to an I2C bus (*/dev/i2c-N*) or an SPI bus (*/dev/spidevB.C*) of a Raspberry Pi (32-bit or 64-bit) or any other Linux computer, with Bosch Sensortec's Sensor APIs (included in the driver; BSD-3-Clause). The chips measure all the time at 50 Hz. Every **interval** seconds the driver reads each sensor (the average of **average** samples, 20 ms apart) and sends seven VSCP measurement events:

| Measurement | Type | Unit | Index |
| --- | --- | --- | --- |
| acceleration-x | 33 acceleration | m/s² (0) | 0 |
| acceleration-y | 33 acceleration | m/s² (0) | 1 |
| acceleration-z | 33 acceleration | m/s² (0) | 2 |
| pitch | 30 angle | degree (1), or radian (0) | 3 |
| roll | 30 angle | degree (1), or radian (0) | 4 |
| tilt | 30 angle | degree (1), or radian (0) | 5 |
| temperature | 6 temperature | °C (1), or K/°F | 6 |

The angles come from the gravity the chip measures: pitch = atan2(-x, sqrt(y² + z²)), roll = atan2(y, z) and tilt = acos(z / |a|), the angle between the z axis and the vertical. They are not sent when the acceleration is under 0.1 g (free fall). The temperature is that of the chip, minus **temperature-correction**.

With **autodetect** on, the driver reads the chip id at addresses 0x14, 0x15, 0x18 and 0x19 on all I2C buses (or the ones in **autodetect-devices**) when it starts and uses every chip with chip id 0x90 (BMA400), 0x16 or 0x1A (BMA456), 0xC2 (BMA530) or 0xC4 (BMA580). SPI sensors are not looked for: list them in **sensors**. Sensors listed in **sensors** are always used, even if they do not answer at the start.

A sensor that stops answering is reported once with CLASS1.ERROR hardware error (class 1, type 13) with the sensor's index, zone and subzone in data bytes 0-2. It is set up again before each later reading until it answers.

The device **simulate:**_x_,_y_,_z_[,_°C_][,_chip_] gives a chip in memory measuring that acceleration (in g, -16 to 16) and temperature (default 25 °C). _chip_ is **bma400**, **bma456** (the default), **bma530** or **bma580**; a BMA400 is at address 0x14, the others at 0x18. **simulate:none** is a missing sensor.

# CONFIGURATION

```json
{
    "debug": false,
    "write": false,
    "rx-filter": "0,0,0,-,0,0,0,-",
    "max-queue-size": 32000,
    "interval": 60,
    "vscp-class": 10,
    "coding": "float",
    "temperature-unit": "C",
    "angle-unit": "degree",
    "index": 0,
    "zone": 0,
    "subzone": 0,
    "temperature-correction": 0.0,
    "range": 4,
    "average": 1,
    "spi-speed": 1000000,
    "autodetect": true,
    "autodetect-devices": [],
    "report-errors": true,
    "measurements": {
        "acceleration-x": {
            "enable": true,
            "index": 0,
            "guid-id": -1
        },
        "acceleration-y": {
            "enable": true,
            "index": 1,
            "guid-id": -1
        },
        "acceleration-z": {
            "enable": true,
            "index": 2,
            "guid-id": -1
        },
        "pitch": {
            "enable": true,
            "index": 3,
            "guid-id": -1
        },
        "roll": {
            "enable": true,
            "index": 4,
            "guid-id": -1
        },
        "tilt": {
            "enable": true,
            "index": 5,
            "guid-id": -1
        },
        "temperature": {
            "enable": true,
            "index": 6,
            "guid-id": -1
        }
    },
    "sensors": [],
    "logging": {
        "console-enable-log": false,
        "console-log-level": "info",
        "console-pattern": "[vscpl2drv-rpi-bma %c] [%^%l%$] %v",
        "file-enable-log": true,
        "file-log-level": "info",
        "file-pattern": "[vscpl2drv-rpi-bma %c] [%^%l%$] %v",
        "file-path": "/var/log/vscp/vscpl2drv-rpi-bma.log",
        "file-max-size": 5242880,
        "file-max-files": 7
    }
}
```

**interval**
:   Seconds between the readings (at least 1). Default 60.

**vscp-class**
:   Class of the measurement events: 10 CLASS1.MEASUREMENT (default), 60 CLASS1.MEASUREMENT64, 65 CLASS1.MEASUREZONE, 70 CLASS1.MEASUREMENT32, 1040 CLASS2.MEASUREMENT_STR or 1060 CLASS2.MEASUREMENT_FLOAT.

**coding**
:   Data coding of CLASS1.MEASUREMENT: **float** (default), **string** or **normalized**.

**temperature-unit**
:   Unit of the temperature: **C** (default), **K** or **F**.

**angle-unit**
:   Unit of the angles: **degree** (default) or **radian**.

**index**, **zone**, **subzone**
:   Zone and subzone of the events, and a sensor index added to the index of each measurement. Default 0. Each sensor that is found gets the first free index from **index** in steps of 8 (0, 8, 16, ...).

**temperature-correction**
:   Subtracted from the temperature (°C). Default 0.

**measurements**
:   For each of **acceleration-x**, **acceleration-y**, **acceleration-z**, **pitch**, **roll**, **tilt** and **temperature**: **enable** (default true; *false* alone is short for { "enable" : false }), **index** (defaults in the table above) and **guid-id** (-1, the default: the driver's GUID; 0-65535: the two last bytes of the GUID).

**range**
:   Measurement range in g: 2, 4 (default), 8 or 16.

**average**
:   Samples averaged in each reading, 1 (default) to 50.

**spi-speed**
:   SPI clock in Hz. Default 1000000.

**autodetect**, **autodetect-devices**
:   Look for sensors when the driver starts (default true), on these I2C buses (empty: all */dev/i2c-\**).

**report-errors**
:   Send CLASS1.ERROR when a sensor stops answering. Default true.

**sensors**
:   Sensors that are always used. Each has **device**, and optionally **chip** (**auto**, the default: from the chip id; **bma400**, **bma456**, **bma530** or **bma580**), **address** (default 0x18, or 0x14 when **chip** is **bma400**), **name**, **enable**, **index**, **zone**, **subzone**, **temperature-correction** and **measurements**.

**debug**, **rx-filter**, **max-queue-size**, **write**, **logging**
:   As for all VSCP Level II drivers. The driver does not act on events from the host.

# EXAMPLES

A BMA400 on I2C bus 1 at 0x15, ±2 g, angles from an average of 10 samples, as CLASS2.MEASUREMENT_FLOAT:

    "vscp-class" : 1060, "autodetect" : false, "range" : 2, "average" : 10,
    "sensors" : [ { "device" : "/dev/i2c-1", "chip" : "bma400", "address" : "0x15" } ]

# FILES

*/var/lib/vscp/drivers/level2/libvscpl2drv-rpi-bma.so*
:   The driver.

*/usr/local/share/vscpl2drv-rpi-bma/bma.json*
:   Sample configuration.

# SEE ALSO

**vscpd**(8), **vscpl2drv-rpi-bmp5**(1), **vscpl2drv-rpi-bme680**(1)

The source code and the full documentation: <https://github.com/grodansparadis/vscpl2drv-rpi-bma> and <https://grodansparadis.github.io/vscpl2drv-rpi-bma>

# COPYRIGHT

Copyright 2000-2027 Åke Hedman, Grodans Paradis AB. See the LICENSE file of the driver.
