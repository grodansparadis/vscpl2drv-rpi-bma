// accelsensor.cpp:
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
//  What the accelerometer families share: the I2C and SPI buses the Bosch
//  APIs are given, the simulated sensor's registers, and finding out which
//  chip is at an address.
// ----------------------------------------------------------------------------

#include <chrono>
#include <cmath>
#include <thread>
#include <vector>

#include <stdlib.h>
#include <string.h>

#include "accelsensor.h"

///////////////////////////////////////////////////////////////////////////////
// CAccelProbe
//
// Only reads the chip id
//

class CAccelProbe : public CAccel {
public:
  CAccelProbe(void)
    : CAccel(CHIP_AUTO)
  {
  }
  bool init(const accel_settings_t &, std::string &errmsg)
  {
    errmsg = "is not a known chip";
    return false;
  }
  bool readData(accel_data_t &) { return false; }
  bool open(const std::string &device, uint8_t address, uint32_t spiSpeed, std::string &errmsg)
  {
    return openBus(device, address, spiSpeed, errmsg);
  }
  bool chipId(uint8_t &id) { return readChipId(id); }

protected:
  void simReset(void) {}
  void simData(void) {}
};

///////////////////////////////////////////////////////////////////////////////
// Constructor
//

CAccel::CAccel(accelChip chip)
{
  m_chip           = chip;
  m_address        = 0;
  m_bus            = BUS_I2C;
  m_bOpen          = false;
  m_bInitialized   = false;
  m_settings.range = 2;
  m_bSimPresent    = false;
  m_simAccel[0]    = 0;
  m_simAccel[1]    = 0;
  m_simAccel[2]    = 0;
  m_simTemperature = 25;
  memset(m_simRegs, 0, sizeof(m_simRegs));
}

///////////////////////////////////////////////////////////////////////////////
// Destructor
//

CAccel::~CAccel(void)
{
  close();
}

///////////////////////////////////////////////////////////////////////////////
// chipFromName
//

bool
CAccel::chipFromName(const std::string &name, accelChip &chip)
{
  static const struct {
    const char *name;
    accelChip chip;
  } names[] = { { "auto", CHIP_AUTO },
                { "bma400", CHIP_BMA400 },
                { "bma456", CHIP_BMA456 },
                { "bma530", CHIP_BMA530 },
                { "bma580", CHIP_BMA580 } };
  std::string lower;
  for (char c : name) {
    lower += static_cast<char>(tolower(static_cast<unsigned char>(c)));
  }
  for (const auto &n : names) {
    if (lower == n.name) {
      chip = n.chip;
      return true;
    }
  }
  return false;
}

///////////////////////////////////////////////////////////////////////////////
// chipFromId
//

accelChip
CAccel::chipFromId(uint8_t id)
{
  switch (id) {
    case ACCEL_CHIP_ID_BMA400:
      return CHIP_BMA400;
    case ACCEL_CHIP_ID_BMA456:
    case ACCEL_CHIP_ID_BMA456_2:
      return CHIP_BMA456;
    case ACCEL_CHIP_ID_BMA530:
      return CHIP_BMA530;
    case ACCEL_CHIP_ID_BMA580:
      return CHIP_BMA580;
    default:
      return CHIP_AUTO;
  }
}

///////////////////////////////////////////////////////////////////////////////
// chipName
//

const char *
CAccel::chipName(accelChip chip)
{
  switch (chip) {
    case CHIP_BMA400:
      return "BMA400";
    case CHIP_BMA456:
      return "BMA456";
    case CHIP_BMA530:
      return "BMA530";
    case CHIP_BMA580:
      return "BMA580";
    default:
      return "unknown chip";
  }
}

///////////////////////////////////////////////////////////////////////////////
// create
//

CAccel *
CAccel::create(const std::string &device, uint8_t address, accelChip chip, uint32_t spiSpeed, std::string &errmsg)
{
  // Simulated sensor: "simulate:<x g>,<y g>,<z g>[,<°C>][,<chip>]" (it
  // answers at the chip's first address: 0x14 for a BMA400, else 0x18) or
  // "simulate:none" (no sensor: it does not answer)
  if (0 == device.rfind(ACCEL_SIMULATE, 0)) {
    std::string what  = device.substr(strlen(ACCEL_SIMULATE));
    accelChip simChip = (CHIP_AUTO == chip) ? CHIP_BMA456 : chip;
    bool bPresent     = false;
    double v[4]       = { 0, 0, 0, 25 };
    if ("none" != what) {
      std::vector<std::string> parts;
      size_t start = 0;
      while (true) {
        size_t pos = what.find(',', start);
        parts.push_back(what.substr(start, (std::string::npos == pos) ? std::string::npos : pos - start));
        if (std::string::npos == pos) {
          break;
        }
        start = pos + 1;
      }
      accelChip named;
      if (!parts.empty() && chipFromName(parts.back(), named) && (CHIP_AUTO != named)) {
        if ((CHIP_AUTO != chip) && (named != chip)) {
          errmsg = "is a simulated " + std::string(chipName(named)) + ", not a " + chipName(chip);
          return NULL;
        }
        simChip = named;
        parts.pop_back();
      }
      bool ok = (parts.size() >= 3) && (parts.size() <= 4);
      for (size_t i = 0; ok && (i < parts.size()); i++) {
        char *pend = NULL;
        v[i]       = strtod(parts[i].c_str(), &pend);
        ok         = !parts[i].empty() && (NULL != pend) && (0 == *pend);
      }
      ok = ok && (fabs(v[0]) <= 16) && (fabs(v[1]) <= 16) && (fabs(v[2]) <= 16) && (v[3] >= -40) && (v[3] <= 85);
      if (!ok) {
        errmsg = "'" + device +
                 "' is not a simulated sensor (simulate:<x g>,<y g>,<z g>[,<°C>][,bma400|bma456|bma530|bma580], "
                 "-16-16 g and -40-85 °C, or simulate:none)";
        return NULL;
      }
      uint8_t simAddress = (CHIP_BMA400 == simChip) ? ACCEL_ADDRESS_BMA400_LOW : ACCEL_ADDRESS_BMA4XX_LOW;
      bPresent           = (simAddress == address);
    }
    if ((CHIP_AUTO == chip) && !bPresent) {
      errmsg = ACCEL_NO_ANSWER;
      return NULL;
    }

    CAccel *p = (CHIP_BMA400 == simChip) ? newBma400() : (CHIP_BMA456 == simChip) ? newBma456() : newBma5(simChip);
    if (!p->openBus(device, address, spiSpeed, errmsg)) {
      delete p;
      return NULL;
    }
    p->m_bSimPresent    = bPresent;
    p->m_simAccel[0]    = v[0];
    p->m_simAccel[1]    = v[1];
    p->m_simAccel[2]    = v[2];
    p->m_simTemperature = v[3];
    p->simReset();
    return p;
  }

  // The chip id tells the family
  if (CHIP_AUTO == chip) {
    CAccelProbe probe;
    if (!probe.open(device, address, spiSpeed, errmsg)) {
      return NULL;
    }
    uint8_t id = 0;
    if (!probe.chipId(id)) {
      errmsg = ACCEL_NO_ANSWER;
      return NULL;
    }
    chip = chipFromId(id);
    if (CHIP_AUTO == chip) {
      char buf[100];
      snprintf(buf, sizeof(buf), "has chip id 0x%02X: it is not a BMA400, BMA456, BMA530 or BMA580", id);
      errmsg = buf;
      return NULL;
    }
  }

  CAccel *p = (CHIP_BMA400 == chip) ? newBma400() : (CHIP_BMA456 == chip) ? newBma456() : newBma5(chip);
  if (!p->openBus(device, address, spiSpeed, errmsg)) {
    delete p;
    return NULL;
  }
  return p;
}

///////////////////////////////////////////////////////////////////////////////
// openBus
//

bool
CAccel::openBus(const std::string &device, uint8_t address, uint32_t spiSpeed, std::string &errmsg)
{
  close();
  m_device       = device;
  m_address      = address;
  m_bInitialized = false;

  if (0 == device.rfind(ACCEL_SIMULATE, 0)) {
    m_bus   = BUS_SIM;
    m_bOpen = true;
    return true;
  }

  if (0 == device.rfind(ACCEL_SPIDEV, 0)) {
    m_bus = BUS_SPI;
    // SPI mode 0 (the chips also take mode 3)
    if (!m_spi.open(device, spiSpeed, 0, errmsg)) {
      return false;
    }
    m_bOpen = true;
    return true;
  }

  m_bus = BUS_I2C;
  if (!m_i2c.open(device, address, errmsg)) {
    return false;
  }
  m_bOpen = true;
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// close
//

void
CAccel::close(void)
{
  m_i2c.close();
  m_spi.close();
  m_bOpen        = false;
  m_bInitialized = false;
}

///////////////////////////////////////////////////////////////////////////////
// readChipId
//

bool
CAccel::readChipId(uint8_t &id)
{
  id = 0;
  if (isSpi()) {
    // The first SPI read puts the chip in SPI mode. A read on SPI gives a
    // dummy byte first.
    uint8_t buf[2] = { 0, 0 };
    busRead(0x80, buf, 2, this);
    if (0 != busRead(0x80, buf, 2, this)) {
      return false;
    }
    id = buf[1];
    return true;
  }
  return 0 == busRead(0x00, &id, 1, this);
}

///////////////////////////////////////////////////////////////////////////////
// simCounts
//

int32_t
CAccel::simCounts(double g, int range, int bits)
{
  int32_t full = 1 << (bits - 1);
  long c       = lround(g / range * full);
  if (c > full - 1) {
    c = full - 1;
  }
  if (c < -full) {
    c = -full;
  }
  return static_cast<int32_t>(c);
}

///////////////////////////////////////////////////////////////////////////////
// busRead
//

int8_t
CAccel::busRead(uint8_t reg, uint8_t *pdata, uint32_t len, void *intf_ptr)
{
  CAccel *p = static_cast<CAccel *>(intf_ptr);
  if ((NULL == p) || !p->m_bOpen) {
    return -1;
  }

  switch (p->m_bus) {

    case BUS_SIM:
      if (!p->m_bSimPresent) {
        return -1;
      }
      p->simData();
      for (uint32_t i = 0; i < len; i++) {
        pdata[i] = p->m_simRegs[(reg + i) & 0xFF];
      }
      return 0;

    case BUS_SPI: {
      // The Bosch APIs have set the read bit of the register address, and
      // ask for the dummy byte too
      std::vector<uint8_t> tx(len + 1, 0);
      std::vector<uint8_t> rx(len + 1, 0);
      tx[0] = reg;
      if (!p->m_spi.transfer(tx.data(), rx.data(), len + 1)) {
        return -1;
      }
      memcpy(pdata, rx.data() + 1, len);
      return 0;
    }

    default:
      return p->m_i2c.writeRead(&reg, 1, pdata, len) ? 0 : -1;
  }
}

///////////////////////////////////////////////////////////////////////////////
// busWrite
//

int8_t
CAccel::busWrite(uint8_t reg, const uint8_t *pdata, uint32_t len, void *intf_ptr)
{
  CAccel *p = static_cast<CAccel *>(intf_ptr);
  if ((NULL == p) || !p->m_bOpen || (0 == len)) {
    return -1;
  }

  if (BUS_SIM == p->m_bus) {
    if (!p->m_bSimPresent) {
      return -1;
    }
    uint8_t r = reg;
    for (uint32_t i = 0; i < len; i++) {
      p->simWrite(r, pdata[i]);
      if (p->simStepsPast(r)) {
        r++;
      }
    }
    return 0;
  }

  // Consecutive registers from reg (the Bosch APIs have cleared the read bit
  // on SPI)
  std::vector<uint8_t> buf(len + 1);
  buf[0] = reg;
  memcpy(buf.data() + 1, pdata, len);

  if (BUS_SPI == p->m_bus) {
    std::vector<uint8_t> rx(len + 1, 0);
    return p->m_spi.transfer(buf.data(), rx.data(), len + 1) ? 0 : -1;
  }
  return p->m_i2c.write(buf.data(), len + 1) ? 0 : -1;
}

///////////////////////////////////////////////////////////////////////////////
// busDelay
//

void
CAccel::busDelay(uint32_t period, void *intf_ptr)
{
  CAccel *p = static_cast<CAccel *>(intf_ptr);
  if ((NULL != p) && (BUS_SIM == p->m_bus)) {
    return; // The simulated sensor is never busy
  }
  std::this_thread::sleep_for(std::chrono::microseconds(period));
}
