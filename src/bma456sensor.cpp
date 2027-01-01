// bma456sensor.cpp:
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
//  The BMA456, read with Bosch Sensortec's BMA456 Sensor API
//  (https://github.com/boschsensortec/BMA456_SensorAPI), BSD-3-Clause, as in
//  Bosch's accelerometer example: the feature engine's configuration (the
//  "any/no motion" one, bma456_an, the smallest) is loaded, then the
//  accelerometer measures at 50 Hz with 16-bit samples.
// ----------------------------------------------------------------------------

#include <cmath>

#include <string.h>

#include "bma456_an.h"

#include "accelsensor.h"

// Most bytes written in one go when the configuration is loaded
#define BMA456_CONFIG_WRITE_LENGTH 256

// The simulated sensor's register values after a reset
#define SIM_POWER_CONF_RESET  0x03 // Advanced power save on
#define SIM_ACCEL_RANGE_RESET 0x01 // 4 g

class CBma456 : public CAccel {
public:
  CBma456(void)
    : CAccel(CHIP_BMA456)
  {
    memset(&m_dev, 0, sizeof(m_dev));
    m_simConfigBytes = 0;
  }
  ~CBma456(void)
  {
    if (m_bOpen && m_bInitialized) {
      bma4_set_accel_enable(BMA4_DISABLE, &m_dev);
    }
  }
  bool init(const accel_settings_t &settings, std::string &errmsg);
  bool readData(accel_data_t &data);

protected:
  void simReset(void);
  void simWrite(uint8_t reg, uint8_t value);
  bool simStepsPast(uint8_t reg) const { return BMA4_FEATURE_CONFIG_ADDR != reg; }
  void simData(void);

private:
  struct bma4_dev m_dev;
  size_t m_simConfigBytes; // Simulated sensor: configuration bytes loaded
};

CAccel *
newBma456(void)
{
  return new CBma456();
}

///////////////////////////////////////////////////////////////////////////////
// init
//

bool
CBma456::init(const accel_settings_t &settings, std::string &errmsg)
{
  m_bInitialized = false;
  m_settings     = settings;
  memset(&m_dev, 0, sizeof(m_dev));
  m_dev.intf           = isSpi() ? BMA4_SPI_INTF : BMA4_I2C_INTF;
  m_dev.bus_read       = busRead;
  m_dev.bus_write      = busWrite;
  m_dev.delay_us       = busDelay;
  m_dev.intf_ptr       = this;
  m_dev.variant        = BMA45X_VARIANT;
  m_dev.read_write_len = BMA456_CONFIG_WRITE_LENGTH;

  auto failed = [&](const char *what, int8_t rslt) {
    if (BMA4_E_COM_FAIL == rslt) {
      errmsg = ACCEL_NO_ANSWER;
    }
    else if (BMA4_E_INVALID_SENSOR == rslt) {
      char buf[80];
      snprintf(buf, sizeof(buf), "is not a BMA456 (chip id 0x%02X)", m_dev.chip_id);
      errmsg = buf;
    }
    else if (BMA4_E_CONFIG_STREAM_ERROR == rslt) {
      errmsg = "did not start its feature engine after the configuration was loaded";
    }
    else {
      errmsg = std::string("failed in ") + what + " (BMA4 API error " + std::to_string(rslt) + ")";
    }
    return false;
  };

  // Reset first, so a chip that was lost starts from the beginning
  int8_t rslt = bma4_soft_reset(&m_dev);
  if (BMA4_OK != rslt) {
    return failed("bma4_soft_reset", rslt);
  }
  busDelay(2000, this);

  // As in Bosch's example: check the chip id, load the configuration, set
  // up and enable the accelerometer
  rslt = bma456_an_init(&m_dev);
  if (BMA4_OK != rslt) {
    return failed("bma456_an_init", rslt);
  }
  // bma4_write_config_file() writes read_write_len bytes at a time, also
  // the last time, so it reads past the end of the configuration if its
  // size (1200 bytes) is not a multiple of it. The largest even divisor up
  // to BMA456_CONFIG_WRITE_LENGTH is used (240).
  for (uint16_t len = BMA456_CONFIG_WRITE_LENGTH; len >= 2; len -= 2) {
    if (0 == (m_dev.config_size % len)) {
      m_dev.read_write_len = len;
      break;
    }
  }
  rslt = bma456_an_write_config_file(&m_dev);
  if (BMA4_OK != rslt) {
    return failed("bma456_an_write_config_file", rslt);
  }

  struct bma4_accel_config conf;
  memset(&conf, 0, sizeof(conf));
  conf.odr       = BMA4_OUTPUT_DATA_RATE_50HZ;
  conf.range     = (2 == settings.range)   ? BMA4_ACCEL_RANGE_2G
                   : (4 == settings.range) ? BMA4_ACCEL_RANGE_4G
                   : (8 == settings.range) ? BMA4_ACCEL_RANGE_8G
                                           : BMA4_ACCEL_RANGE_16G;
  conf.bandwidth = BMA4_ACCEL_NORMAL_AVG4;
  conf.perf_mode = BMA4_CIC_AVG_MODE;
  rslt           = bma4_set_accel_config(&conf, &m_dev);
  if (BMA4_OK != rslt) {
    return failed("bma4_set_accel_config", rslt);
  }
  rslt = bma4_set_accel_enable(BMA4_ENABLE, &m_dev);
  if (BMA4_OK != rslt) {
    return failed("bma4_set_accel_enable", rslt);
  }

  m_bInitialized = true;
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// readData
//

bool
CBma456::readData(accel_data_t &data)
{
  memset(&data, 0, sizeof(data));
  if (!m_bInitialized) {
    return false;
  }
  struct bma4_accel d;
  if (BMA4_OK != bma4_read_accel_xyz(&d, &m_dev)) {
    return false;
  }
  // 16 bits: 32768 counts is the range
  double scale = m_settings.range * ACCEL_G / 32768.0;
  data.x       = d.x * scale;
  data.y       = d.y * scale;
  data.z       = d.z * scale;

  // The temperature register is °C from 23 °C in two's complement, 0x80
  // when there is no reading. It is read here, not with
  // bma4_get_temperature(), which takes the register as unsigned (and gives
  // 256 °C too much below 23 °C).
  uint8_t t = 0;
  if (BMA4_OK != bma4_read_regs(BMA4_TEMPERATURE_ADDR, &t, 1, &m_dev)) {
    return false;
  }
  data.bTemperature = (0x80 != t);
  data.temperature  = static_cast<int8_t>(t) + 23;
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// simReset
//

void
CBma456::simReset(void)
{
  memset(m_simRegs, 0, sizeof(m_simRegs));
  m_simRegs[BMA4_CHIP_ID_ADDR]     = ACCEL_CHIP_ID_BMA456;
  m_simRegs[BMA4_POWER_CONF_ADDR]  = SIM_POWER_CONF_RESET;
  m_simRegs[BMA4_ACCEL_RANGE_ADDR] = SIM_ACCEL_RANGE_RESET;
  m_simConfigBytes                 = 0;
}

///////////////////////////////////////////////////////////////////////////////
// simWrite
//
// The configuration is written byte by byte to the feature data port; when
// INIT_CTRL is then set to 1, the feature engine starts (INTERNAL_STATUS 1)
// if it was given a configuration.
//

void
CBma456::simWrite(uint8_t reg, uint8_t value)
{
  switch (reg) {
    case BMA4_CMD_ADDR:
      if (BMA4_SOFT_RESET == value) {
        simReset();
      }
      return;
    case BMA4_CHIP_ID_ADDR:
    case BMA4_INTERNAL_STAT:
      return; // Read only
    case BMA4_FEATURE_CONFIG_ADDR:
      m_simConfigBytes++;
      return;
    case BMA4_INIT_CTRL_ADDR:
      m_simRegs[reg] = value;
      if (0 == value) {
        m_simConfigBytes              = 0;
        m_simRegs[BMA4_INTERNAL_STAT] = 0;
      }
      else if (m_simConfigBytes > 0) {
        m_simRegs[BMA4_INTERNAL_STAT] = BMA4_ASIC_INITIALIZED;
      }
      return;
    default:
      m_simRegs[reg] = value;
      return;
  }
}

///////////////////////////////////////////////////////////////////////////////
// simData
//
// 16-bit samples (LSB first) when the accelerometer is enabled, and the
// temperature in °C from 23 °C
//

void
CBma456::simData(void)
{
  bool bEnabled = 0 != (m_simRegs[BMA4_POWER_CTRL_ADDR] & BMA4_ACCEL_ENABLE_MSK);
  int range     = 2 << (m_simRegs[BMA4_ACCEL_RANGE_ADDR] & BMA4_ACCEL_RANGE_MSK);
  for (int i = 0; i < 3; i++) {
    uint32_t c                              = bEnabled ? static_cast<uint32_t>(simCounts(m_simAccel[i], range, 16)) : 0;
    m_simRegs[BMA4_DATA_8_ADDR + 2 * i]     = c & 0xFF;
    m_simRegs[BMA4_DATA_8_ADDR + 2 * i + 1] = (c >> 8) & 0xFF;
  }
  m_simRegs[BMA4_TEMPERATURE_ADDR] = static_cast<uint8_t>(static_cast<int8_t>(lround(m_simTemperature - 23)));
}
