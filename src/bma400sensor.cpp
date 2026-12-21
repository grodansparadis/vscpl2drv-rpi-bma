// bma400sensor.cpp:
//
// This file is part of the VSCP (https://www.vscp.org)
//
// The MIT License (MIT)
//
// Copyright © 2000-2026 Ake Hedman and contributors, the VSCP Project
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
//  The BMA400, read with Bosch Sensortec's BMA400 Sensor API
//  (https://github.com/boschsensortec/BMA400_SensorAPI), BSD-3-Clause:
//  normal mode at 50 Hz, 12-bit samples, and the chip's temperature.
// ----------------------------------------------------------------------------

#include <cmath>

#include <string.h>

#include "bma400.h"

#include "accelsensor.h"

// The registers the simulated sensor acts on
#define SIM_REG_ACCEL_CONFIG_1_RESET 0x49 // 4 g, 200 Hz

class CBma400 : public CAccel {
public:
  CBma400(void)
    : CAccel(CHIP_BMA400)
  {
    memset(&m_dev, 0, sizeof(m_dev));
  }
  ~CBma400(void)
  {
    if (m_bOpen && m_bInitialized) {
      bma400_set_power_mode(BMA400_MODE_SLEEP, &m_dev);
    }
  }
  bool init(const accel_settings_t &settings, std::string &errmsg);
  bool readData(accel_data_t &data);

protected:
  void simReset(void);
  void simWrite(uint8_t reg, uint8_t value);
  void simData(void);

private:
  struct bma400_dev m_dev;
};

CAccel *
newBma400(void)
{
  return new CBma400();
}

///////////////////////////////////////////////////////////////////////////////
// init
//

bool
CBma400::init(const accel_settings_t &settings, std::string &errmsg)
{
  m_bInitialized = false;
  m_settings     = settings;
  memset(&m_dev, 0, sizeof(m_dev));
  m_dev.intf     = isSpi() ? BMA400_SPI_INTF : BMA400_I2C_INTF;
  m_dev.read     = busRead;
  m_dev.write    = busWrite;
  m_dev.delay_us = busDelay;
  m_dev.intf_ptr = this;

  auto failed = [&](const char *what, int8_t rslt) {
    if (BMA400_E_COM_FAIL == rslt) {
      errmsg = ACCEL_NO_ANSWER;
    }
    else if (BMA400_E_DEV_NOT_FOUND == rslt) {
      uint8_t id = 0;
      readChipId(id);
      char buf[80];
      snprintf(buf, sizeof(buf), "is not a BMA400 (chip id 0x%02X)", id);
      errmsg = buf;
    }
    else {
      errmsg = std::string("failed in ") + what + " (BMA400 API error " + std::to_string(rslt) + ")";
    }
    return false;
  };

  // As in Bosch's example: reset, check the chip id, set up, normal mode
  int8_t rslt = bma400_soft_reset(&m_dev);
  if (BMA400_OK != rslt) {
    return failed("bma400_soft_reset", rslt);
  }
  rslt = bma400_init(&m_dev);
  if (BMA400_OK != rslt) {
    return failed("bma400_init", rslt);
  }

  struct bma400_sensor_conf conf;
  memset(&conf, 0, sizeof(conf));
  conf.type = BMA400_ACCEL;
  rslt      = bma400_get_sensor_conf(&conf, 1, &m_dev);
  if (BMA400_OK != rslt) {
    return failed("bma400_get_sensor_conf", rslt);
  }
  conf.param.accel.odr      = BMA400_ODR_50HZ;
  conf.param.accel.range    = (2 == settings.range)   ? BMA400_RANGE_2G
                              : (4 == settings.range) ? BMA400_RANGE_4G
                              : (8 == settings.range) ? BMA400_RANGE_8G
                                                      : BMA400_RANGE_16G;
  conf.param.accel.data_src = BMA400_DATA_SRC_ACCEL_FILT_1;
  conf.param.accel.osr      = BMA400_ACCEL_OSR_SETTING_3; // Least noise
  rslt                      = bma400_set_sensor_conf(&conf, 1, &m_dev);
  if (BMA400_OK != rslt) {
    return failed("bma400_set_sensor_conf", rslt);
  }
  rslt = bma400_set_power_mode(BMA400_MODE_NORMAL, &m_dev);
  if (BMA400_OK != rslt) {
    return failed("bma400_set_power_mode", rslt);
  }

  m_bInitialized = true;
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// readData
//

bool
CBma400::readData(accel_data_t &data)
{
  memset(&data, 0, sizeof(data));
  if (!m_bInitialized) {
    return false;
  }
  struct bma400_sensor_data d;
  if (BMA400_OK != bma400_get_accel_data(BMA400_DATA_ONLY, &d, &m_dev)) {
    return false;
  }
  // 12 bits: 2048 counts is the range
  double scale = m_settings.range * ACCEL_G / 2048.0;
  data.x       = d.x * scale;
  data.y       = d.y * scale;
  data.z       = d.z * scale;

  int16_t t = 0; // 0.1 °C
  if (BMA400_OK != bma400_get_temperature_data(&t, &m_dev)) {
    return false;
  }
  data.bTemperature = true;
  data.temperature  = t / 10.0;
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// simReset
//

void
CBma400::simReset(void)
{
  memset(m_simRegs, 0, sizeof(m_simRegs));
  m_simRegs[BMA400_REG_CHIP_ID]        = ACCEL_CHIP_ID_BMA400;
  m_simRegs[BMA400_REG_ACCEL_CONFIG_1] = SIM_REG_ACCEL_CONFIG_1_RESET;
}

///////////////////////////////////////////////////////////////////////////////
// simWrite
//

void
CBma400::simWrite(uint8_t reg, uint8_t value)
{
  if (BMA400_REG_COMMAND == reg) {
    if (BMA400_SOFT_RESET_CMD == value) {
      simReset();
    }
    return;
  }
  if (BMA400_REG_CHIP_ID == reg) {
    return;
  }
  m_simRegs[reg] = value;
}

///////////////////////////////////////////////////////////////////////////////
// simData
//
// 12-bit samples (LSB, then MSB with 4 bits) when the chip is not asleep, and
// the temperature in 0.5 °C from 23 °C
//

void
CBma400::simData(void)
{
  bool bAwake = BMA400_MODE_SLEEP != (m_simRegs[BMA400_REG_ACCEL_CONFIG_0] & BMA400_POWER_MODE_MSK);
  int range   = 2 << ((m_simRegs[BMA400_REG_ACCEL_CONFIG_1] & BMA400_ACCEL_RANGE_MSK) >> BMA400_ACCEL_RANGE_POS);
  for (int i = 0; i < 3; i++) {
    uint32_t c                               = bAwake ? static_cast<uint32_t>(simCounts(m_simAccel[i], range, 12)) : 0;
    m_simRegs[BMA400_REG_ACCEL_DATA + 2 * i] = c & 0xFF;
    m_simRegs[BMA400_REG_ACCEL_DATA + 2 * i + 1] = (c >> 8) & 0x0F;
  }
  m_simRegs[BMA400_REG_TEMP_DATA] = static_cast<uint8_t>(static_cast<int8_t>(lround((m_simTemperature - 23) * 2)));
}
