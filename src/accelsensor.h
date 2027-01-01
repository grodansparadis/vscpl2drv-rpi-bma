// accelsensor.h:
//
// This file is part of the VSCP (https://www.vscp.org)
//
// The MIT License (MIT)
//
// Copyright © 2000-2027 Ake Hedman and contributors, the VSCP Project
// <info@vscp.org>
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
//
// ----------------------------------------------------------------------------
//  A Bosch BMA400, BMA456, BMA530 or BMA580 accelerometer on an I2C bus or
//  an SPI device, or a simulated one for tests. Each chip family is read with
//  Bosch Sensortec's own Sensor API for it (bma400sensor.cpp,
//  bma456sensor.cpp, bma5sensor.cpp); this class has what they share: the
//  bus, the simulated sensor's registers and the chip detection.
// ----------------------------------------------------------------------------

#if !defined(VSCP_ACCELSENSOR_H__INCLUDED_)
#define VSCP_ACCELSENSOR_H__INCLUDED_

#include <stdint.h>
#include <string>

#include "i2c.h"
#include "spi.h"

// A device that starts with this is a simulated sensor
#define ACCEL_SIMULATE "simulate:"

// A device that starts with this is on SPI
#define ACCEL_SPIDEV "/dev/spidev"

// The error of a chip that does not answer (the others are configuration
// errors)
#define ACCEL_NO_ANSWER "does not answer"

// The I2C addresses: BMA400 0x14/0x15, BMA456 0x18/0x19, BMA530 and BMA580
// 0x18 (SDO low / high where the chip has two)
#define ACCEL_ADDRESS_BMA400_LOW  0x14
#define ACCEL_ADDRESS_BMA400_HIGH 0x15
#define ACCEL_ADDRESS_BMA4XX_LOW  0x18
#define ACCEL_ADDRESS_BMA4XX_HIGH 0x19

// The chip ids (register 0x00)
#define ACCEL_CHIP_ID_BMA400   0x90
#define ACCEL_CHIP_ID_BMA456   0x16
#define ACCEL_CHIP_ID_BMA456_2 0x1A
#define ACCEL_CHIP_ID_BMA530   0xC2
#define ACCEL_CHIP_ID_BMA580   0xC4

// Standard gravity (m/s²)
#define ACCEL_G 9.80665

// The chip families
enum accelChip { CHIP_AUTO = 0, CHIP_BMA400, CHIP_BMA456, CHIP_BMA530, CHIP_BMA580 };

///////////////////////////////////////////////////////////////////////////////
// accel_settings_t
//
// How the chip measures
//

struct accel_settings_t {
  int range; // Measurement range in g: 2, 4, 8 or 16
};

///////////////////////////////////////////////////////////////////////////////
// accel_data_t
//
// A sample
//

struct accel_data_t {
  double x;           // m/s²
  double y;           // m/s²
  double z;           // m/s²
  bool bTemperature;  // The temperature is valid
  double temperature; // °C
};

///////////////////////////////////////////////////////////////////////////////
// CAccel
//

class CAccel {
public:
  virtual ~CAccel(void);

  /*!
    @brief Make the sensor object for a chip and open its bus
    @param device The I2C bus (/dev/i2c-N), the SPI device (/dev/spidevB.C)
      or a simulated sensor
    @param address The I2C address, not used with SPI
    @param chip The chip family, or CHIP_AUTO to read the chip id (then a
      chip must answer)
    @param spiSpeed SPI clock in Hz
    @param errmsg Set to a description of the problem if it fails
    @return The sensor, or NULL
  */
  static CAccel *create(const std::string &device,
                        uint8_t address,
                        accelChip chip,
                        uint32_t spiSpeed,
                        std::string &errmsg);

  /*!
    @brief The chip family of a name (auto, bma400, bma456, bma530, bma580)
    @return true if the name is one of them
  */
  static bool chipFromName(const std::string &name, accelChip &chip);

  /*!
    @brief The chip family of a chip id
    @return CHIP_AUTO if it is not one of them
  */
  static accelChip chipFromId(uint8_t id);

  /*!
    @brief The name of a chip family (BMA400, ...)
  */
  static const char *chipName(accelChip chip);

  /*!
    @brief Check a measurement range (2, 4, 8 or 16 g)
  */
  static bool isValidRange(int range) { return (2 == range) || (4 == range) || (8 == range) || (16 == range); }

  /*!
    @brief Reset the chip, check its id and set it up to measure all the
      time (at 50 Hz)
    @param settings How to measure
    @param errmsg Set to a description of the problem if it fails
    @return true on success
  */
  virtual bool init(const accel_settings_t &settings, std::string &errmsg) = 0;

  /*!
    @brief Read the latest sample
    @param data The sample
    @return true if the chip answered
  */
  virtual bool readData(accel_data_t &data) = 0;

  /*!
    @brief Close the sensor
  */
  void close(void);

  /*!
    @brief Check that init() has been done
  */
  bool isInitialized(void) const { return m_bInitialized; }

  /*!
    @brief Forget the init (the chip must be set up again)
  */
  void setUninitialized(void) { m_bInitialized = false; }

  /*!
    @brief The chip family
  */
  accelChip getChip(void) const { return m_chip; }

  /*!
    @brief The chip name
  */
  const char *chipName(void) const { return chipName(m_chip); }

  /*!
    @brief The device name (bus or simulated sensor)
  */
  const std::string &getDevice(void) const { return m_device; }

  /*!
    @brief The I2C address
  */
  uint8_t getAddress(void) const { return m_address; }

  /*!
    @brief True if the sensor is on an SPI bus
  */
  bool isSpi(void) const { return BUS_SPI == m_bus; }

protected:
  CAccel(accelChip chip);

  /*!
    @brief Open the bus (or set up the simulated sensor)
  */
  bool openBus(const std::string &device, uint8_t address, uint32_t spiSpeed, std::string &errmsg);

  /*!
    @brief Read the chip id without the Bosch API (register 0x00; on SPI
      after a first read that puts the chip in SPI mode, with the dummy byte)
    @return true if the bus answered
  */
  bool readChipId(uint8_t &id);

  // The bus functions of the Bosch APIs (intf_ptr is the CAccel). All three
  // APIs use this signature, with int8_t results.
  static int8_t busRead(uint8_t reg, uint8_t *pdata, uint32_t len, void *intf_ptr);
  static int8_t busWrite(uint8_t reg, const uint8_t *pdata, uint32_t len, void *intf_ptr);
  static void busDelay(uint32_t period, void *intf_ptr);

  /*!
    @brief Simulated sensor: the registers after power on or a soft reset
  */
  virtual void simReset(void) = 0;

  /*!
    @brief Simulated sensor: a register was written (the default stores it)
  */
  virtual void simWrite(uint8_t reg, uint8_t value) { m_simRegs[reg] = value; }

  /*!
    @brief Simulated sensor: false for a register that a burst write does
      not step past (a data port)
  */
  virtual bool simStepsPast(uint8_t reg) const { return (void) reg, true; }

  /*!
    @brief Simulated sensor: fill in the data registers from the
      acceleration and temperature it was given
  */
  virtual void simData(void) = 0;

  /*!
    @brief Simulated sensor: a raw value for an acceleration in g
    @param g Acceleration in g
    @param range Measurement range in g
    @param bits Bits of the value (12 or 16)
    @return The value, clamped to the range
  */
  static int32_t simCounts(double g, int range, int bits);

  enum busType { BUS_I2C, BUS_SPI, BUS_SIM };

  accelChip m_chip;            // The chip family
  std::string m_device;        // Device name
  uint8_t m_address;           // I2C address
  busType m_bus;               // The kind of bus
  CI2c m_i2c;                  // The I2C bus
  CSpi m_spi;                  // The SPI bus
  bool m_bOpen;                // True when open
  bool m_bInitialized;         // True when set up for measurements
  accel_settings_t m_settings; // Settings of the last init

  // Simulated sensor
  bool m_bSimPresent;      // It answers
  double m_simAccel[3];    // Acceleration (g)
  double m_simTemperature; // °C
  uint8_t m_simRegs[256];  // The registers
  friend class CAccelProbe;
};

// The chip families (in their own files, each with its Bosch API)
CAccel *
newBma400(void);
CAccel *
newBma456(void);
CAccel *
newBma5(accelChip chip);

#endif
