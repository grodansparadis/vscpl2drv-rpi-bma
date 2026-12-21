# Events and wiring

## Wiring on a Raspberry Pi

### I²C

| Board | Raspberry Pi pin | Signal |
|-------|------------------|--------|
| VIN / VCC | 1 (3.3 V) | Power. Boards with a regulator also take 5 V, but 3.3 V keeps the bus at the Pi's level. |
| GND | 6 | Ground |
| SDA / SDX | 3 (GPIO 2) | I²C1 SDA (`/dev/i2c-1`) |
| SCL / SCX | 5 (GPIO 3) | I²C1 SCL |
| SDO | GND, or 1 (3.3 V) | The address: BMA400 0x14 (low) or 0x15 (high), BMA456 0x18 or 0x19. Many boards set it already. |
| CS / CSB | not connected, or 3.3 V | Must be high for I²C (boards pull it up). |
| INT1, INT2 | not connected | Not used. |

The Pi has pull-up resistors on pins 3 and 5. Several chips can share the bus at different addresses.

### SPI

| Board | Raspberry Pi pin | Signal |
|-------|------------------|--------|
| VIN / VCC | 1 (3.3 V) | Power |
| GND | 6 | Ground |
| SCK / SCX | 23 (GPIO 11) | SPI0 SCLK |
| SDI / SDX | 19 (GPIO 10) | SPI0 MOSI |
| SDO | 21 (GPIO 9) | SPI0 MISO |
| CS / CSB | 24 (GPIO 8) or 26 (GPIO 7) | CE0 (`/dev/spidev0.0`) or CE1 (`/dev/spidev0.1`) |

The chip goes to SPI mode the first time its CS pin goes high after being low, and stays in it until it loses power or is reset: the driver reads the chip once first to make that happen.

### Mounting the sensor

The angles are those of the chip, so mount the board firmly on what it is to measure, flat if you can: a chip lying face up reads 0 g on x and y and +1 g on z, with pitch, roll and tilt 0°. The axes are printed on most boards; on others see the chip's datasheet.

## The measurements

The chips measure all the time at 50 Hz. Every `interval` seconds the driver reads each sensor (the average of `average` samples) and sends seven events:

| Measurement | Type | Unit | Index | How it is made |
|-------------|------|------|-------|----------------|
| Acceleration x | 33 | m/s² (0) | 0 | The chip's reading along x, in g × 9.80665. |
| Acceleration y | 33 | m/s² (0) | 1 | Along y. |
| Acceleration z | 33 | m/s² (0) | 2 | Along z. |
| Pitch | 30 | degree (1) or radian (0) | 3 | atan2(−x, √(y² + z²)): -90° to 90°, +90° with the x axis pointing down. |
| Roll | 30 | degree (1) or radian (0) | 4 | atan2(y, z): -180° to 180°, +90° with the y axis pointing up. |
| Tilt | 30 | degree (1) or radian (0) | 5 | acos(z / √(x² + y² + z²)): the angle between the z axis and the vertical, 0° to 180°. |
| Temperature | 6 | °C (1), K (0) or °F (2) | 6 | The chip's temperature minus `temperature-correction`. |

A chip that is still measures only the gravity, 1 g upwards, so the angles are where it is pointed. They are those usual for an accelerometer: roll is taken first, then pitch (as in NXP's application note AN3461). The tilt does not depend on which way the chip is turned about the vertical. When the chip is moved, the acceleration is added to the gravity and the angles are off. When the acceleration is less than 0.1 g, as in free fall, the angles are not sent. The chip cannot tell the heading (the rotation about the vertical): that takes a magnetometer.

The chip is read with Bosch Sensortec's Sensor API for it, Bosch's own driver: [BMA400](https://github.com/boschsensortec/BMA400_SensorAPI), [BMA456](https://github.com/boschsensortec/BMA456_SensorAPI) and [BMA530](https://github.com/boschsensortec/BMA530_SensorAPI) / [BMA580](https://github.com/boschsensortec/BMA580_SensorAPI) (the common part of the last two is the same). The BMA456 is given its feature configuration first, as Bosch's code requires; the driver does not use its features (steps, taps and so on).

### Measurement events

The class and its data depend on `vscp-class`:

| `vscp-class` | Class | Data |
|--------------|-------|------|
| 10 (default) | [CLASS1.MEASUREMENT](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.measurement) | Byte 0: coding, unit and sensor index (0-7). Bytes 1-: the value as a float, a string or a normalized integer (`coding`). |
| 60 | [CLASS1.MEASUREMENT64](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.measurement64) | The value as a double. |
| 65 | [CLASS1.MEASUREZONE](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.measurezone) | Byte 0: index, byte 1: zone, byte 2: subzone, bytes 3-: the value as a normalized integer. |
| 70 | [CLASS1.MEASUREMENT32](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.measurement32) | The value as a float. |
| 1040 | [CLASS2.MEASUREMENT_STR](https://grodansparadis.github.io/vscp-doc-spec/#/./class2.measurement_str) | Byte 0: index, byte 1: zone, byte 2: subzone, byte 3: unit, bytes 4-: the value as a string. |
| 1060 | [CLASS2.MEASUREMENT_FLOAT](https://grodansparadis.github.io/vscp-doc-spec/#/./class2.measurement_float) | Byte 0: index, byte 1: zone, byte 2: subzone, byte 3: unit, bytes 4-11: the value as a double. |

All multi-byte values are sent MSB first. CLASS1.MEASUREMENT has room for sensor index 0-7 only (the three lowest bits are used). CLASS1.MEASUREMENT32 and 64 have no index or unit: tell the measurements apart by type and `guid-id` (the three accelerations and the three angles have the same type), and the angles are then in the `angle-unit` given.

A value as a normalized integer (`"coding" : "normalized"`, and class 65) has up to seven significant digits; with class 65 it gets fewer if it does not fit in three bytes. The driver codes it itself, negative values included.

### Examples

A chip lying flat: acceleration z (index 2) is 1 g, 9.80665 m/s², as CLASS1.MEASUREMENT with float coding (the default):

```
class 10, type 33, data A2,41,1C,E8,0A
```

0xA2 is float coding (101), unit m/s² (00) and sensor index 2 (010). 0x411CE80A is 9.80665.

A tilt of 12.5° (index 5, unit degree):

```
class 10, type 30, data AD,41,48,00,00
```

A roll of -18.5° as CLASS2.MEASUREMENT_FLOAT with zone 1 and subzone 2:

```
class 1060, type 30, data 04,01,02,01,C0,32,80,00,00,00,00,00
```

## Error events

When a sensor stops answering, the driver sends [CLASS1.ERROR](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.error), type 13 (hardware error), once:

| Byte | Content |
|------|---------|
| 0 | Sensor index (the sensor's `index`) |
| 1 | Zone |
| 2 | Subzone |

No reading is sent for the sensor while the error lasts. Before each later reading the driver resets the chip and sets it up again, and when it answers the readings start again. Turn the error events off with `"report-errors" : false`; the log still has the errors.

## Events to the driver

The driver acts on no events from the host.

[filename](./bottom-copyright.md ':include')
