# Configure the driver

The driver is configured with a JSON file, or a JSON string given to the driver in place of the path to the file. Sample files are in the *resources/* folder of the repository, and */usr/local/share/vscpl2drv-rpi-bma/bma.json* is installed with the driver.

## Adding the driver to the VSCP daemon

Add the driver to the level II driver section of the VSCP daemon configuration file (default */etc/vscp/vscpd.json*):

```json
"drivers" : {
  "level2" : [
    {
      "enable" : true,
      "name" : "motion",
      "path-driver" : "/var/lib/vscp/drivers/level2/libvscpl2drv-rpi-bma.so",
      "path-config" : "/etc/vscp/bma.json",
      "guid" : "FF:FF:FF:FF:FF:FF:FF:FC:88:99:AA:BB:CC:DD:00:00"
    }
  ]
}
```

| Option | Description |
|--------|-------------|
| `enable` | The driver is loaded if `true`. |
| `name` | A name of your choice for the driver instance. |
| `path-driver` | Path to the driver. |
| `path-config` | Path to the driver configuration file (described below). |
| `guid` | GUID of the driver instance. The measurement events carry it (see `guid-id` below for giving each measurement its own). |

## The configuration file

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
    "index": 0,
    "zone": 0,
    "subzone": 0,
    "angle-unit": "degree",
    "temperature-correction": 0.0,
    "range": 4,
    "average": 1,
    "spi-speed": 1000000,
    "autodetect": true,
    "autodetect-devices": [],
    "report-errors": true,
    "measurements": {
        "acceleration-x": { "enable": true, "index": 0, "guid-id": -1 },
        "acceleration-y": { "enable": true, "index": 1, "guid-id": -1 },
        "acceleration-z": { "enable": true, "index": 2, "guid-id": -1 },
        "pitch": { "enable": true, "index": 3, "guid-id": -1 },
        "roll": { "enable": true, "index": 4, "guid-id": -1 },
        "tilt": { "enable": true, "index": 5, "guid-id": -1 },
        "temperature": { "enable": true, "index": 6, "guid-id": -1 }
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

### Readings

| Option | Default | Description |
|--------|---------|-------------|
| `interval` | 60 | Seconds between the readings. Decimals are allowed; the least is 1. |
| `vscp-class` | 10 | Class of the measurement events, see [Events](./using.md#measurement-events). |
| `coding` | `"float"` | Data coding of CLASS1.MEASUREMENT: `"float"`, `"string"` or `"normalized"`. |
| `temperature-unit` | `"C"` | Unit of the temperature: `"C"` (°C, unit 1), `"K"` (kelvin, unit 0) or `"F"` (°F, unit 2). |
| `angle-unit` | `"degree"` | Unit of the pitch, roll and tilt: `"degree"` (unit 1) or `"radian"` (unit 0). |
| `report-errors` | true | Send [CLASS1.ERROR](./using.md#error-events) when a sensor stops answering. |

The acceleration is sent in its standard unit, m/s² (unit 0). 1 g is 9.80665 m/s².

### Temperature correction

| Option | Default | Description |
|--------|---------|-------------|
| `temperature-correction` | 0 | Subtracted from the chip temperature, in °C. It can also be set for each sensor in `sensors`. |

The temperature is that of the chip, measured to tell its own drift: the BMA400 gives it in 0.5 °C steps, the others in 1 °C steps. It follows the air around the board only roughly.

### Measurements

Each of the seven measurements can be turned off, given its own sensor index, and given its own GUID:

```json
"measurements" : {
  "tilt" : { "enable" : true, "index" : 5, "guid-id" : 5 },
  "temperature" : false
}
```

| Measurement | Default index | |
|-------------|---------------|-|
| `acceleration-x` | 0 | Acceleration along the chip's x axis, m/s² |
| `acceleration-y` | 1 | Acceleration along y |
| `acceleration-z` | 2 | Acceleration along z |
| `pitch` | 3 | Rotation about y, from the gravity: -90° to 90° |
| `roll` | 4 | Rotation about x, from the gravity: -180° to 180° |
| `tilt` | 5 | Angle between the z axis and the vertical: 0° (flat, face up) to 180° (upside down) |
| `temperature` | 6 | Chip temperature, minus `temperature-correction` |

| Option | Default | Description |
|--------|---------|-------------|
| `enable` | true | Send the measurement. `"tilt" : false` is short for `"tilt" : { "enable" : false }`. |
| `index` | see above | Sensor index of the measurement. The sensor's `index` is added to it. |
| `guid-id` | -1 | -1: the event has the driver's GUID. 0-65535: the two last bytes of the GUID are set to this number (MSB first), so the measurement has a GUID of its own. With the driver's GUID ending in 00:00 and `guid-id` 1-7, each measurement gets GUID …:00:01 to …:00:07. |

Only the measurements given are changed; the others keep their settings. See [Events](./using.md#the-measurements) for how they are worked out.

### How the sensor measures

| Option | Default | Description |
|--------|---------|-------------|
| `range` | 4 | Measurement range in g: 2, 4, 8 or 16. A larger range takes harder shakes and knocks; a smaller one gives finer steps. Accelerations beyond it read as the end of the range. |
| `average` | 1 | Samples averaged in each reading, 1-50. The chip measures at 50 Hz, so the samples are 20 ms apart: 10 samples take 0.2 s. More samples give steadier angles. |
| `spi-speed` | 1000000 | SPI clock in Hz. |

The chips measure all the time at 50 Hz, with their own averaging and low-pass filter (BMA400: oversampling 3 and filter 1; BMA456: 4 samples, CIC averaging; BMA530 and BMA580: high performance mode, 4 samples). Each reading is the newest sample, or the average of `average` samples. A reading shows where the chip is pointed and how fast it is being sped up at that moment: it does not catch a knock between two readings.

The step in a reading is the range over the counts of the chip: with ±4 g, 0.12 mg for the BMA456, BMA530 and BMA580 (16 bits) and 2 mg for the BMA400 (12 bits).

### Finding the sensors

| Option | Default | Description |
|--------|---------|-------------|
| `autodetect` | true | Look for sensors when the driver starts. |
| `autodetect-devices` | `[]` | The I²C buses to look at. Empty: all `/dev/i2c-*`. |
| `index` | 0 | Added to the measurements' indexes. Each sensor found gets the first free one of `index`, `index` + 8, `index` + 16, ... |
| `zone`, `subzone` | 0 | Zone and subzone of the events. |

Autodetection reads the chip id at addresses 0x14, 0x15, 0x18 and 0x19 on each bus and uses the chips it knows: 0x90 (BMA400), 0x16 or 0x1A (BMA456), 0xC2 (BMA530) and 0xC4 (BMA580). Other chips at those addresses, such as other accelerometers or a temperature sensor at 0x18, are left alone. SPI sensors are not looked for, since an SPI device does not tell what is on it: list them in `sensors`. The sensors are found in bus number order, then address order. The log tells which bus and address got which index and chip.

CLASS1.MEASUREMENT has sensor indexes 0-7 only, and one sensor uses seven. With more than one sensor use class 65, 1040 or 1060 (index 0-255, and zone and subzone), give the sensors different `zone` or `subzone` with those classes, or give the measurements their own GUIDs with `guid-id`.

### Sensors

Sensors listed in `sensors` are always used, also when autodetection is off:

```json
"sensors" : [
  { "device" : "/dev/i2c-1", "address" : "0x19", "name" : "door", "zone" : 1 },
  { "device" : "/dev/i2c-1", "chip" : "bma400", "name" : "mailbox", "index" : 8, "zone" : 2,
    "measurements" : { "temperature" : false } },
  { "device" : "/dev/spidev0.0", "chip" : "bma456", "name" : "machine", "index" : 16 }
]
```

| Option | Default | Description |
|--------|---------|-------------|
| `device` | (required) | The I²C bus, `/dev/i2c-N`, or the SPI device, `/dev/spidevB.C`. |
| `chip` | `"auto"` | `"bma400"`, `"bma456"`, `"bma530"` or `"bma580"`, or `"auto"` to tell from the chip id. Then a chip that is not the one given is refused. |
| `address` | 0x18 (BMA400: 0x14) | The I²C address, as a number (24) or a string (`"0x18"`). BMA400: 0x14 with SDO low, 0x15 with SDO high. BMA456: 0x18 or 0x19. BMA530 and BMA580: 0x18. Not used with SPI. |
| `name` | the device | Name in the log. |
| `index` | `index` | Added to the measurements' indexes. |
| `zone`, `subzone` | `zone`, `subzone` | Zone and subzone of the events. |
| `temperature-correction` | the driver's | As above, for this sensor. |
| `measurements` | the driver's | As above: only the measurements and options given replace the driver's. |
| `enable` | true | Set to false to leave the sensor out. |

A BMA400 is looked for at 0x18 unless `chip` is `"bma400"` or `address` is given: give one of them. A listed sensor that does not answer is still used: the driver reports it with CLASS1.ERROR and starts sending its readings when it answers (with `"chip" : "auto"`, the chip id is read then). Autodetection skips the bus and address pairs listed in `sensors`. The driver does not start if no sensor is listed and none is found.

### Simulated sensors

For tests without hardware, a device can be `simulate:<x>,<y>,<z>[,<°C>][,<chip>]`, for example `simulate:0,0,1,22.5,bma530`: a chip measuring that acceleration in g (-16 to 16) and temperature (25 °C if not given). The chip is a BMA456 if not given; it is at 0x14 if it is a BMA400 and at 0x18 if not. It has the registers Bosch's code uses, including the BMA456's configuration loading. `simulate:none` is a missing sensor.

### General

| Option | Default | Description |
|--------|---------|-------------|
| `debug` | false | Log every reading. |
| `write` | false | Not used: the driver has no settings that can be changed remotely. |
| `rx-filter` | all | Filter for the events from the host. The driver does not act on them. |
| `max-queue-size` | 32000 | Maximum number of events in the queues. |

### Logging

| Option | Description |
|--------|-------------|
| `console-enable-log` | Log to the console. |
| `console-log-level` | off, critical, error, warn, info, debug or trace. |
| `console-pattern` | [spdlog pattern](https://github.com/gabime/spdlog/wiki/3.-Custom-formatting). |
| `file-enable-log` | Log to a file. |
| `file-log-level` | off, critical, error, warn, info, debug or trace. |
| `file-pattern` | spdlog pattern. |
| `file-path` | The log file. The user that runs the driver must be allowed to write it. |
| `file-max-size` | Size in bytes at which the file is rotated. |
| `file-max-files` | Number of rotated files kept. |

[filename](./bottom-copyright.md ':include')
