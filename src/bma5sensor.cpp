// bma5sensor.cpp:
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
//  The BMA530 and BMA580, read with the common part (bma5.c) of Bosch
//  Sensortec's BMA530 and BMA580 Sensor APIs
//  (https://github.com/boschsensortec/BMA530_SensorAPI and
//  BMA580_SensorAPI), BSD-3-Clause: high performance mode at 50 Hz, 16-bit
//  samples, and the chip's temperature.
//
//  bma530_init() and bma580_init() of the APIs are done here with the same
//  steps, except that the wait for the BMA580's health status has a limit
//  (bma580_init() waits for ever).
// ----------------------------------------------------------------------------

#include <cmath>

#include <string.h>

#include "bma5.h"

#include "accelsensor.h"

// Times the health status is looked at (1 ms apart) after the BMA580 leaves
// suspend
#define BMA5_HEALTH_TRIES 100

// The simulated sensor's register values after a reset
#define SIM_ACC_CONF_2_RESET 0x01 // 4 g

class CBma5 : public CAccel {
public:
  CBma5(accelChip chip)
    : CAccel(chip)
  {
    memset(&m_dev, 0, sizeof(m_dev));
  }
  ~CBma5(void)
  {
    if (m_bOpen && m_bInitialized) {
      bma5_set_acc_conf_0(0, &m_dev); // Accelerometer and temperature off
    }
  }
  bool init(const accel_settings_t &settings, std::string &errmsg);
  bool readData(accel_data_t &data);

protected:
  void simReset(void);
  void simWrite(uint8_t reg, uint8_t value);
  void simData(void);

private:
  struct bma5_dev m_dev;
};

CAccel *
newBma5(accelChip chip)
{
  return new CBma5(chip);
}

///////////////////////////////////////////////////////////////////////////////
// init
//

bool
CBma5::init(const accel_settings_t &settings, std::string &errmsg)
{
  m_bInitialized = false;
  m_settings     = settings;
  memset(&m_dev, 0, sizeof(m_dev));
  m_dev.intf       = isSpi() ? BMA5_SPI_INTF : BMA5_I2C_INTF;
  m_dev.bus_read   = busRead;
  m_dev.bus_write  = busWrite;
  m_dev.delay_us   = busDelay;
  m_dev.intf_ptr   = this;
  m_dev.context    = BMA5_SMARTPHONE;
  m_dev.dummy_byte = isSpi() ? 1 : 0;

  uint8_t expected = (CHIP_BMA580 == m_chip) ? ACCEL_CHIP_ID_BMA580 : ACCEL_CHIP_ID_BMA530;

  auto failed = [&](const char *what, int8_t rslt) {
    if (BMA5_E_COM_FAIL == rslt) {
      errmsg = ACCEL_NO_ANSWER;
    }
    else {
      errmsg = std::string("failed in ") + what + " (BMA5 API error " + std::to_string(rslt) + ")";
    }
    return false;
  };

  // Reset first, so a chip that was lost starts from the beginning. On SPI
  // a read puts the chip in SPI mode, before and after the reset.
  uint8_t id = 0;
  bma5_get_regs(0x00, &id, 1, &m_dev);
  int8_t rslt = bma5_set_cmd(BMA5_CMD_SOFTRESET, &m_dev);
  if (BMA5_OK != rslt) {
    return failed("bma5_set_cmd", rslt);
  }
  busDelay(2000, this);
  bma5_get_regs(0x00, &id, 1, &m_dev);

  // The chip id
  rslt = bma5_get_regs(0x00, &id, 1, &m_dev);
  if (BMA5_OK != rslt) {
    return failed("bma5_get_regs", rslt);
  }
  m_dev.chip_id = id;
  if (expected != id) {
    char buf[80];
    snprintf(buf, sizeof(buf), "is not a %s (chip id 0x%02X)", chipName(), id);
    errmsg = buf;
    return false;
  }

  // The BMA580 starts in suspend: wake it, and wait for its health status
  if (CHIP_BMA580 == m_chip) {
    rslt = bma5_set_cmd_suspend(BMA5_SUSPEND_DISABLE, &m_dev);
    if (BMA5_OK != rslt) {
      return failed("bma5_set_cmd_suspend", rslt);
    }
    uint8_t health = 0;
    for (int i = 0; i < BMA5_HEALTH_TRIES; i++) {
      rslt = bma5_get_health_status(&health, &m_dev);
      if ((BMA5_OK != rslt) || (BMA5_SENSOR_HEALTH_STATUS_MSK == health)) {
        break;
      }
      busDelay(1000, this);
    }
    if (BMA5_OK != rslt) {
      return failed("bma5_get_health_status", rslt);
    }
    if (BMA5_SENSOR_HEALTH_STATUS_MSK != health) {
      char buf[80];
      snprintf(buf, sizeof(buf), "does not report itself healthy (health status 0x%02X)", health);
      errmsg = buf;
      return false;
    }
  }

  // As in Bosch's accelerometer and temperature examples
  struct bma5_acc_conf acc;
  rslt = bma5_get_acc_conf(&acc, &m_dev);
  if (BMA5_OK != rslt) {
    return failed("bma5_get_acc_conf", rslt);
  }
  acc.acc_odr                 = BMA5_ACC_ODR_HZ_50;
  acc.acc_bwp                 = BMA5_ACC_BWP_NORM_AVG4;
  acc.power_mode              = BMA5_POWER_MODE_HPM;
  acc.acc_range               = (2 == settings.range)   ? BMA5_ACC_RANGE_MAX_2G
                                : (4 == settings.range) ? BMA5_ACC_RANGE_MAX_4G
                                : (8 == settings.range) ? BMA5_ACC_RANGE_MAX_8G
                                                        : BMA5_ACC_RANGE_MAX_16G;
  acc.acc_drdy_int_auto_clear = BMA5_ACC_DRDY_INT_AUTO_CLEAR_ENABLED;
  rslt                        = bma5_set_acc_conf(&acc, &m_dev);
  if (BMA5_OK != rslt) {
    return failed("bma5_set_acc_conf", rslt);
  }

  struct bma5_temp_conf temp;
  rslt = bma5_get_temp_conf(&temp, &m_dev);
  if (BMA5_OK != rslt) {
    return failed("bma5_get_temp_conf", rslt);
  }
  temp.temp_rate     = BMA5_TEMP_RATE_HZ_25;
  temp.temp_meas_src = BMA5_TEMP_MEAS_SRC_TMP_INT;
  rslt               = bma5_set_temp_conf(&temp, &m_dev);
  if (BMA5_OK != rslt) {
    return failed("bma5_set_temp_conf", rslt);
  }

  rslt = bma5_set_acc_conf_0(BMA5_SENSOR_CTRL_ENABLE, &m_dev);
  if (BMA5_OK != rslt) {
    return failed("bma5_set_acc_conf_0", rslt);
  }

  m_bInitialized = true;
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// readData
//

bool
CBma5::readData(accel_data_t &data)
{
  memset(&data, 0, sizeof(data));
  if (!m_bInitialized) {
    return false;
  }
  struct bma5_accel d;
  if (BMA5_OK != bma5_get_acc(&d, &m_dev)) {
    return false;
  }
  // 16 bits: 32768 counts is the range
  double scale = m_settings.range * ACCEL_G / 32768.0;
  data.x       = d.x * scale;
  data.y       = d.y * scale;
  data.z       = d.z * scale;

  // The temperature register is °C from 23 °C, signed (as in Bosch's
  // temperature example)
  uint8_t t = 0;
  if (BMA5_OK != bma5_get_temp_data(&t, &m_dev)) {
    return false;
  }
  data.bTemperature = true;
  data.temperature  = static_cast<int8_t>(t) + 23;
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// simReset
//

void
CBma5::simReset(void)
{
  memset(m_simRegs, 0, sizeof(m_simRegs));
  m_simRegs[0x00]                   = (CHIP_BMA580 == m_chip) ? ACCEL_CHIP_ID_BMA580 : ACCEL_CHIP_ID_BMA530;
  m_simRegs[BMA5_REG_HEALTH_STATUS] = BMA5_SENSOR_HEALTH_STATUS_MSK;
  m_simRegs[BMA5_REG_ACC_CONF_2]    = SIM_ACC_CONF_2_RESET;
}

///////////////////////////////////////////////////////////////////////////////
// simWrite
//

void
CBma5::simWrite(uint8_t reg, uint8_t value)
{
  if (BMA5_REG_CMD == reg) {
    if (BMA5_CMD_SOFTRESET == value) {
      simReset();
    }
    return;
  }
  if ((0x00 == reg) || (BMA5_REG_HEALTH_STATUS == reg)) {
    return; // Read only
  }
  m_simRegs[reg] = value;
}

///////////////////////////////////////////////////////////////////////////////
// simData
//
// 16-bit samples (LSB first) when the accelerometer is on, and the
// temperature in °C from 23 °C
//

void
CBma5::simData(void)
{
  bool bOn  = BMA5_SENSOR_CTRL_MSK == (m_simRegs[BMA5_REG_ACC_CONF_0] & BMA5_SENSOR_CTRL_MSK);
  int range = 2 << (m_simRegs[BMA5_REG_ACC_CONF_2] & BMA5_ACC_RANGE_MSK);
  for (int i = 0; i < 3; i++) {
    uint32_t c                                 = bOn ? static_cast<uint32_t>(simCounts(m_simAccel[i], range, 16)) : 0;
    m_simRegs[BMA5_REG_ACC_DATA_0 + 2 * i]     = c & 0xFF;
    m_simRegs[BMA5_REG_ACC_DATA_0 + 2 * i + 1] = (c >> 8) & 0xFF;
  }
  m_simRegs[BMA5_REG_TEMP_DATA] = static_cast<uint8_t>(static_cast<int8_t>(lround(m_simTemperature - 23)));
}
