// test-rpi-bma.cpp
//
// Loads the driver through the VSCP Level II driver API (VSCPOpen, VSCPRead,
// VSCPClose) with simulated BMA400, BMA456, BMA530 and BMA580 sensors and
// checks the measurement events: the seven measurements and their values,
// types, units and sensor indexes, the angles, the classes and codings, the
// temperature correction, the measurement settings (enable, index, guid-id),
// range and average, the interval, autodetection and the error event of a
// sensor that does not answer.
//
// Usage: test-rpi-bma <path to the driver shared library>
//
// This file is part of the VSCP (https://www.vscp.org)
//
// The MIT License (MIT)
//
// Copyright © 2000-2026 Ake Hedman and contributors, the VSCP Project
// <info@vscp.org>
//

#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <chrono>
#include <string>
#include <vector>

#include <vscp.h>
#include <vscp-class.h>
#include <vscp-type.h>

// The driver API
typedef long (*fnOpen)(const char *, const char *);
typedef int (*fnClose)(long);
typedef int (*fnRead)(long, vscpEvent *, unsigned long);
typedef unsigned long (*fnGetVersion)(void);

static fnOpen pOpen;
static fnClose pClose;
static fnRead pRead;
static fnGetVersion pGetVersion;

static int g_failed = 0;
static int g_passed = 0;

// The driver's GUID
static const uint8_t g_guid[16] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFC,
                                    0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x00, 0x02 };

struct event_t {
  uint16_t vscp_class;
  uint16_t vscp_type;
  std::vector<uint8_t> data;
  uint8_t guid[16];
};

static void
check(bool ok, const std::string &what)
{
  if (ok) {
    g_passed++;
    printf("PASS: %s\n", what.c_str());
  }
  else {
    g_failed++;
    printf("FAIL: %s\n", what.c_str());
  }
}

// The driver configuration: no autodetection on the real I2C buses, a
// short interval, no logging
static std::string
config(const std::string &extra)
{
  return std::string("{ \"interval\" : 1, \"autodetect\" : false, ") + extra +
         ", \"logging\" : { \"console-enable-log\" : false, \"file-enable-log\" : false } }";
}

// Read one event from the driver. Returns false on timeout.
static bool
receive(long h, event_t &e, unsigned long timeout = 3000)
{
  vscpEvent ev;
  memset(&ev, 0, sizeof(ev));
  if (0 != pRead(h, &ev, timeout)) {
    return false;
  }
  e.vscp_class = ev.vscp_class;
  e.vscp_type  = ev.vscp_type;
  e.data.assign(ev.pdata, ev.pdata + ev.sizeData);
  memcpy(e.guid, ev.GUID, 16);
  delete[] ev.pdata;
  return true;
}

// Big endian (MSB first) float and double
static double
getFloat(const uint8_t *p)
{
  uint32_t u = ((uint32_t) p[0] << 24) | ((uint32_t) p[1] << 16) | ((uint32_t) p[2] << 8) | p[3];
  float f;
  memcpy(&f, &u, 4);
  return f;
}

static double
getDouble(const uint8_t *p)
{
  uint64_t u = 0;
  for (int i = 0; i < 8; i++) {
    u = (u << 8) | p[i];
  }
  double d;
  memcpy(&d, &u, 8);
  return d;
}

static bool
near(double a, double b, double rel = 0.005)
{
  return fabs(a - b) <= rel * fabs(b) + 1e-9;
}

// All events of one reading: they come together, the next reading a
// second later
static std::vector<event_t>
reading(long h)
{
  std::vector<event_t> v;
  event_t e;
  if (!receive(h, e)) {
    return v;
  }
  v.push_back(e);
  while (receive(h, e, 300)) {
    v.push_back(e);
  }
  return v;
}

// Open the driver, take the events of its first reading, close it
static std::vector<event_t>
firstReading(const std::string &cfg)
{
  std::vector<event_t> v;
  long h = pOpen(config(cfg).c_str(), (const char *) g_guid);
  if (0 == h) {
    return v;
  }
  v = reading(h);
  pClose(h);
  return v;
}

// The event of a type and CLASS1.MEASUREMENT sensor index (or Level II index)
static const event_t *
find(const std::vector<event_t> &v, uint16_t type, int index)
{
  for (const event_t &e : v) {
    if (e.vscp_type != type) {
      continue;
    }
    int idx = -1;
    if (VSCP_CLASS1_MEASUREMENT == e.vscp_class) {
      idx = e.data[0] & 7;
    }
    else if ((VSCP_CLASS2_MEASUREMENT_FLOAT == e.vscp_class) || (VSCP_CLASS2_MEASUREMENT_STR == e.vscp_class) ||
             (VSCP_CLASS1_MEASUREZONE == e.vscp_class)) {
      idx = e.data[0];
    }
    if ((index < 0) || (idx == index)) {
      return &e;
    }
  }
  return NULL;
}

// CLASS1.MEASUREMENT float: unit and value
static bool
isFloat(const event_t *pe, int unit, double value, double rel = 0.001)
{
  return (NULL != pe) && (VSCP_CLASS1_MEASUREMENT == pe->vscp_class) && (5 == pe->data.size()) &&
         (0xA0 == (pe->data[0] & 0xE0)) && (unit == ((pe->data[0] >> 3) & 3)) &&
         near(getFloat(&pe->data[1]), value, rel);
}

// A normalized integer (data coding byte, exponent byte, signed integer MSB
// first) of len bytes
static double
getNormalized(const uint8_t *p, size_t len)
{
  if (len < 3) {
    return NAN;
  }
  int64_t n = static_cast<int8_t>(p[2]);
  for (size_t i = 3; i < len; i++) {
    n = n * 256 + p[i];
  }
  double v = static_cast<double>(n);
  double f = pow(10.0, p[1] & 0x1F);
  return (p[1] & 0x80) ? v / f : v * f;
}

// The formulas of the driver (degrees)
static const double G = 9.80665;

static void
angles(double x, double y, double z, double &pitch, double &roll, double &tilt)
{
  pitch = atan2(-x, sqrt(y * y + z * z)) * 180 / M_PI;
  roll  = atan2(y, z) * 180 / M_PI;
  tilt  = acos(z / sqrt(x * x + y * y + z * z)) * 180 / M_PI;
}

// The value of a CLASS1.MEASUREMENT float event (NAN if there is none)
static double
value(const event_t *pe)
{
  return ((NULL != pe) && (5 == pe->data.size())) ? getFloat(&pe->data[1]) : NAN;
}

// A sensor with an acceleration in g (x, y, z), a temperature and a chip
static std::string
sensor(const std::string &sim, const std::string &extra = "")
{
  return "\"sensors\" : [ { \"device\" : \"simulate:" + sim + "\"" + (extra.empty() ? "" : ", " + extra) + " } ]";
}

// Acceleration x, y, z (in g) at indexes 0-2, and the angles at 3-5 (°)
static bool
isReading(const std::vector<event_t> &v, double x, double y, double z, double rel = 0.002)
{
  double pitch, roll, tilt;
  angles(x, y, z, pitch, roll, tilt);
  return isFloat(find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 0), 0, x * G, rel) &&
         isFloat(find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 1), 0, y * G, rel) &&
         isFloat(find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 2), 0, z * G, rel) &&
         isFloat(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3), 1, pitch, rel) &&
         isFloat(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 4), 1, roll, rel) &&
         isFloat(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 5), 1, tilt, rel);
}

int
main(int argc, char *argv[])
{
  // Unbuffered: if the test is stopped, what it printed is not lost
  setvbuf(stdout, NULL, _IONBF, 0);

  if (argc < 2) {
    fprintf(stderr, "Usage: %s <path to the driver>\n", argv[0]);
    return 2;
  }

  void *lib = dlopen(argv[1], RTLD_NOW);
  if (NULL == lib) {
    fprintf(stderr, "Failed to load %s: %s\n", argv[1], dlerror());
    return 2;
  }

  pOpen       = (fnOpen) dlsym(lib, "VSCPOpen");
  pClose      = (fnClose) dlsym(lib, "VSCPClose");
  pRead       = (fnRead) dlsym(lib, "VSCPRead");
  pGetVersion = (fnGetVersion) dlsym(lib, "VSCPGetVersion");
  if (!pOpen || !pClose || !pRead || !pGetVersion) {
    fprintf(stderr, "The driver does not have the Level II driver API\n");
    return 2;
  }
  printf("Driver version 0x%08lX\n", pGetVersion());

  std::vector<event_t> v;
  const event_t *pe;
  // A BMA456 (the simulated sensor's default chip), at 0x18
  const std::string sim = sensor("0.5,-0.25,0.75,31");
  double pitch, roll, tilt;
  angles(0.5, -0.25, 0.75, pitch, roll, tilt);

  // ---- The seven measurements, CLASS1.MEASUREMENT float ----

  v = firstReading(sim);
  check(7 == v.size(), "Seven measurement events in a reading");
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 0), 0, 0.5 * G),
        "Acceleration x, index 0, m/s²: " + std::to_string(0.5 * G));
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 1), 0, -0.25 * G),
        "Acceleration y, index 1, m/s²: " + std::to_string(-0.25 * G));
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 2), 0, 0.75 * G),
        "Acceleration z, index 2, m/s²: " + std::to_string(0.75 * G));
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3), 1, pitch), "Pitch, index 3, degree: " + std::to_string(pitch));
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 4), 1, roll), "Roll, index 4, degree: " + std::to_string(roll));
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 5), 1, tilt), "Tilt, index 5, degree: " + std::to_string(tilt));
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 6), 1, 31, 0.0001), "Chip temperature, index 6, °C: 31");
  check((7 == v.size()) && (0 == memcmp(v[0].guid, g_guid, 16)), "The events have the driver's GUID");

  // ---- The chips ----

  v = firstReading(sensor("0.5,-0.25,0.75,31,bma400", "\"chip\" : \"bma400\""));
  check((7 == v.size()) && isReading(v, 0.5, -0.25, 0.75) &&
          isFloat(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 6), 1, 31, 0.0001),
        "BMA400 (\"chip\" : \"bma400\", so at 0x14): the same reading");

  v = firstReading(sensor("-0.3,0.4,-0.85,-12.5,bma400", "\"address\" : \"0x14\""));
  check((7 == v.size()) && isReading(v, -0.3, 0.4, -0.85, 0.005) &&
          isFloat(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 6), 1, -12.5, 0.0001),
        "BMA400 found from its chip id at 0x14: -0.3, 0.4, -0.85 g, -12.5 °C (12 bits, 0.5 °C)");

  v = firstReading(sensor("0.5,-0.25,0.75,31,bma530"));
  check((7 == v.size()) && isReading(v, 0.5, -0.25, 0.75) &&
          isFloat(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 6), 1, 31, 0.0001),
        "BMA530: the same reading");

  v = firstReading(sensor("0.5,-0.25,0.75,-40,bma580", "\"chip\" : \"bma580\""));
  check((7 == v.size()) && isReading(v, 0.5, -0.25, 0.75) &&
          isFloat(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 6), 1, -40, 0.0001),
        "BMA580: the same reading, -40 °C");

  v = firstReading(sensor("0,0,1,-12.4"));
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 6), 1, -12, 0.0001),
        "BMA456 below 23 °C: -12.4 °C reads -12 °C (1 °C steps)");

  v = firstReading(sensor("0.5,-0.25,0.75,85", "\"chip\" : \"bma456\""));
  check((7 == v.size()) && isReading(v, 0.5, -0.25, 0.75) &&
          isFloat(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 6), 1, 85, 0.0001),
        "BMA456 (\"chip\" : \"bma456\"): the same reading, 85 °C");

  // ---- Angles ----

  v = firstReading(sensor("0,0,1"));
  check((7 == v.size()) && (fabs(value(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3))) < 1e-6) &&
          (fabs(value(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 4))) < 1e-6) &&
          (fabs(value(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 5))) < 1e-6) &&
          isFloat(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 6), 1, 25, 0.0001),
        "Flat (0, 0, 1 g): pitch, roll and tilt 0; temperature 25 °C by default");
  {
    // atan2 gives -0 for x = 0: the float sign bit must not be set
    const event_t *pp = find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3);
    const event_t *pr = find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 4);
    check(pp && pr && (5 == pp->data.size()) && (5 == pr->data.size()) && !(pp->data[1] & 0x80) &&
            !(pr->data[1] & 0x80),
          "Flat (0, 0, 1 g): pitch and roll are 0, not -0");
  }

  v = firstReading(sensor("0,0,-1"));
  check((fabs(value(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3))) < 1e-6) &&
          isFloat(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 4), 1, 180) &&
          isFloat(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 5), 1, 180),
        "Upside down: roll 180°, tilt 180°");

  v = firstReading(sensor("1,0,0"));
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3), 1, -90) &&
          isFloat(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 5), 1, 90),
        "x up: pitch -90°, tilt 90°");

  v = firstReading(sensor("0,1,0"));
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 4), 1, 90) &&
          isFloat(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 5), 1, 90),
        "y up: roll 90°, tilt 90°");

  v = firstReading(sensor("0,0,0.05"));
  check((4 == v.size()) && !find(v, VSCP_TYPE_MEASUREMENT_ANGLE, -1) &&
          isFloat(find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 2), 0, 0.05 * G, 0.005),
        "Free fall (0.05 g): no angles, the acceleration and temperature are sent");

  v = firstReading(sim + ", \"angle-unit\" : \"radian\"");
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3), 0, pitch * M_PI / 180) &&
          isFloat(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 5), 0, tilt * M_PI / 180),
        "Angle unit radian: unit 0, pitch " + std::to_string(pitch * M_PI / 180) + " rad");

  // ---- Measurement settings ----

  v = firstReading(sensor("3,-1,0.5", "") + ", \"range\" : 2");
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 0), 0, 2 * G * 32767 / 32768, 0.0001) &&
          isFloat(find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 1), 0, -G, 0.0001),
        "Range 2 g: 3 g reads as the end of the range");

  v = firstReading(sensor("12,-7.5,0.5") + ", \"range\" : 16");
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 0), 0, 12 * G, 0.0001) &&
          isFloat(find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 1), 0, -7.5 * G, 0.0001),
        "Range 16 g: 12 g and -7.5 g");

  v = firstReading(sensor("12,-7.5,0.5,25,bma400", "\"chip\" : \"bma400\"") + ", \"range\" : 16");
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 0), 0, 12 * G, 0.001), "BMA400, range 16 g: 12 g");

  v = firstReading(sensor("12,-7.5,0.5,25,bma530") + ", \"range\" : 8");
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 0), 0, 8 * G * 32767 / 32768, 0.0001) &&
          isFloat(find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 1), 0, -7.5 * G, 0.0001),
        "BMA530, range 8 g: 12 g reads as the end of the range");

  v = firstReading(sensor("3.5,0,1") + ", \"range\" : 3");
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 0), 0, 3.5 * G, 0.0001),
        "Range 3 is refused: 4 g is used (3.5 g reads)");

  v = firstReading(sim + ", \"average\" : 5");
  check((7 == v.size()) && isReading(v, 0.5, -0.25, 0.75), "Average of 5 samples: the same reading");

  v = firstReading(sim + ", \"average\" : 51");
  check(7 == v.size(), "Average 51 is refused: one sample is used");

  // ---- Settings ----

  v = firstReading(sim + ", \"temperature-correction\" : 2.5");
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 6), 1, 28.5, 0.0001), "Temperature correction 2.5: 28.5");

  v  = firstReading(sim + ", \"measurements\" : { \"temperature\" : { \"index\" : 7, \"guid-id\" : 258 }, "
                          "\"tilt\" : false, \"roll\" : { \"enable\" : false } }");
  pe = find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 7);
  check((5 == v.size()) && (NULL != pe) && (1 == pe->guid[14]) && (2 == pe->guid[15]) &&
          (0 == memcmp(pe->guid, g_guid, 14)) && !find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 4) &&
          !find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 5),
        "Measurements: temperature index 7 with GUID id 0x0102; tilt and roll off");
  pe = find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 0);
  check((NULL != pe) && (0 == memcmp(pe->guid, g_guid, 16)), "... the others keep the driver's GUID");

  v  = firstReading(sensor("0.5,-0.25,0.75,31", "\"index\" : 8, \"zone\" : 4, \"subzone\" : 5") +
                   ", \"vscp-class\" : 1060");
  pe = find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 10);
  check((7 == v.size()) && (NULL != pe) && (12 == pe->data.size()) && (4 == pe->data[1]) && (5 == pe->data[2]) &&
          (0 == pe->data[3]) && near(getDouble(&pe->data[4]), 0.75 * G, 0.0001),
        "Sensor index 8, zone 4, subzone 5: acceleration z at index 10");

  // ---- Units, classes and codings ----

  v = firstReading(sim + ", \"temperature-unit\" : \"K\"");
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 6), 0, 304.15, 0.0001),
        "Temperature unit K: 304.15 K, unit 0");

  v = firstReading(sim + ", \"temperature-unit\" : \"F\"");
  check(isFloat(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 6), 2, 87.8, 0.0001), "Temperature unit F: 87.8 °F, unit 2");

  v  = firstReading(sim + ", \"vscp-class\" : 1060, \"zone\" : 4, \"subzone\" : 5");
  pe = find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 5);
  check((7 == v.size()) && (NULL != pe) && (VSCP_CLASS2_MEASUREMENT_FLOAT == pe->vscp_class) &&
          (12 == pe->data.size()) && (4 == pe->data[1]) && (5 == pe->data[2]) && (1 == pe->data[3]) &&
          near(getDouble(&pe->data[4]), tilt, 0.0001),
        "CLASS2.MEASUREMENT_FLOAT: tilt index 5, zone 4, subzone 5, degree");

  v  = firstReading(sim + ", \"vscp-class\" : 1040");
  pe = find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 1);
  check((NULL != pe) && (VSCP_CLASS2_MEASUREMENT_STR == pe->vscp_class) && (0 == pe->data[3]) &&
          near(atof(std::string(pe->data.begin() + 4, pe->data.end()).c_str()), -0.25 * G, 0.0001),
        "CLASS2.MEASUREMENT_STR: acceleration y");

  v  = firstReading(sim + ", \"vscp-class\" : 65, \"zone\" : 4, \"subzone\" : 5");
  pe = find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 4);
  check((7 == v.size()) && (NULL != pe) && (VSCP_CLASS1_MEASUREZONE == pe->vscp_class) && (4 == pe->data[1]) &&
          (5 == pe->data[2]) && (pe->data.size() >= 6) && (pe->data.size() <= 8) && (0x88 == pe->data[3]) &&
          near(getNormalized(&pe->data[3], pe->data.size() - 3), roll, 0.0001),
        "CLASS1.MEASUREZONE: roll index 4, zone 4, subzone 5, degree, " +
          (pe ? std::to_string(getNormalized(&pe->data[3], pe->data.size() - 3)) : std::string("-")));

  v = firstReading(sim + ", \"vscp-class\" : 70");
  check((7 == v.size()) && (VSCP_CLASS1_MEASUREMENT32 == v[0].vscp_class) && (4 == v[0].data.size()),
        "CLASS1.MEASUREMENT32: 4 bytes");

  v = firstReading(sim + ", \"vscp-class\" : 60");
  check((7 == v.size()) && (VSCP_CLASS1_MEASUREMENT64 == v[0].vscp_class) && (8 == v[0].data.size()),
        "CLASS1.MEASUREMENT64: 8 bytes");

  v  = firstReading(sim + ", \"coding\" : \"string\"");
  pe = find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 6);
  check((NULL != pe) && (0x40 == (pe->data[0] & 0xE0)) &&
          near(atof(std::string(pe->data.begin() + 1, pe->data.end()).c_str()), 31, 0.001),
        "CLASS1.MEASUREMENT, string coding: \"31\"");

  v  = firstReading(sim + ", \"coding\" : \"normalized\"");
  pe = find(v, VSCP_TYPE_MEASUREMENT_ACCELERATION, 1);
  check((7 == v.size()) && (NULL != pe) && (0x81 == pe->data[0]) && (pe->data.size() >= 3) &&
          near(getNormalized(pe->data.data(), pe->data.size()), -0.25 * G, 0.0001),
        "CLASS1.MEASUREMENT, normalized integer coding: acceleration y " +
          (pe ? std::to_string(getNormalized(pe->data.data(), pe->data.size())) : std::string("-")));
  pe = find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3);
  check((NULL != pe) && (0x8B == pe->data[0]) && near(getNormalized(pe->data.data(), pe->data.size()), pitch, 0.0001),
        "... pitch (negative) " +
          (pe ? std::to_string(getNormalized(pe->data.data(), pe->data.size())) : std::string("-")));
  pe = find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 6);
  check((NULL != pe) && (0x8E == pe->data[0]) && (3 == pe->data.size()) && (0 == pe->data[1]) && (31 == pe->data[2]),
        "... temperature 31 °C: one byte, no decimals");

  v  = firstReading(sensor("0,0,1,-20") + ", \"coding\" : \"normalized\"");
  pe = find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 6);
  check((NULL != pe) && (3 == pe->data.size()) && near(getNormalized(pe->data.data(), pe->data.size()), -20, 0.0001),
        "... temperature -20 °C");

  // ---- Logging ----

  {
    // A log file that cannot be opened must not stop the driver
    std::string cfg = "{ \"interval\" : 1, \"autodetect\" : false, " + sim +
                      ", \"logging\" : { \"console-enable-log\" : false, \"file-enable-log\" : true, "
                      "\"file-path\" : \"/does-not-exist/vscpl2drv-test.log\" } }";
    long h = pOpen(cfg.c_str(), (const char *) g_guid);
    check(0 != h, "A log file that cannot be opened: VSCPOpen still works");
    if (h) {
      check(!reading(h).empty(), "A log file that cannot be opened: readings are sent");
      pClose(h);
    }
  }

  // ---- Interval ----

  {
    long h = pOpen(config(sim).c_str(), (const char *) g_guid);
    check(0 != h, "VSCPOpen with interval 1 s");
    if (h) {
      reading(h);
      auto t0 = std::chrono::steady_clock::now();
      int n   = 0;
      for (int i = 0; i < 3; i++) {
        if (7 == reading(h).size()) {
          n++;
        }
      }
      // reading() waits 0.3 s after the last event of each reading
      double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      printf("      3 readings in %.2f s\n", s);
      check((3 == n) && (s > 2.5) && (s < 3.6), "Readings 1 s apart");
      pClose(h);
    }
  }

  // ---- Errors ----

  event_t e;
  {
    // A configured sensor is used even if it does not answer (it may get
    // power later): it is reported with CLASS1.ERROR
    long h =
      pOpen(config(sensor("none", "\"index\" : 6, \"zone\" : 1, \"subzone\" : 2")).c_str(), (const char *) g_guid);
    check(0 != h, "VSCPOpen with a configured sensor that does not answer");
    if (h) {
      bool ok = receive(h, e);
      check(ok && (VSCP_CLASS1_ERROR == e.vscp_class) && (VSCP_TYPE_ERROR_HARDWARE == e.vscp_type) &&
              (3 == e.data.size()) && (6 == e.data[0]) && (1 == e.data[1]) && (2 == e.data[2]),
            "Sensor not answering: CLASS1.ERROR hardware error, index 6, zone 1, subzone 2");
      check(!receive(h, e, 2500), "... reported once");
      pClose(h);
    }
  }

  {
    // A simulated BMA400 answers at 0x14 only, and the default address is
    // 0x18 unless "chip" is bma400
    long h = pOpen(config(sensor("0,0,1,25,bma400", "\"index\" : 2")).c_str(), (const char *) g_guid);
    if (h) {
      bool ok = receive(h, e);
      check(ok && (VSCP_CLASS1_ERROR == e.vscp_class) && (2 == e.data[0]),
            "BMA400 without \"chip\" or \"address\": looked for at 0x18 (nothing answers: CLASS1.ERROR)");
      pClose(h);
    }
    else {
      check(false, "VSCPOpen with a BMA400 looked for at 0x18");
    }
  }

  {
    long h = pOpen(config(sensor("0,0,1", "\"address\" : \"0x19\", \"index\" : 3")).c_str(), (const char *) g_guid);
    if (h) {
      bool ok = receive(h, e);
      check(ok && (VSCP_CLASS1_ERROR == e.vscp_class) && (3 == e.data[0]),
            "Address \"0x19\": the sensor is looked for there (nothing answers: CLASS1.ERROR)");
      pClose(h);
    }
    else {
      check(false, "VSCPOpen with address \"0x19\"");
    }
  }

  check(0 == pOpen(config(sensor("0,0,1,25,bma530", "\"chip\" : \"bma456\"")).c_str(), (const char *) g_guid),
        "\"chip\" : \"bma456\" for a BMA530: VSCPOpen fails (the only sensor is refused)");

  check(0 == pOpen(config(sensor("0,0,1", "\"chip\" : \"bma423\"")).c_str(), (const char *) g_guid),
        "\"chip\" : \"bma423\" (not one of them): VSCPOpen fails");

  check(0 == pOpen(std::string("{ \"autodetect\" : true, \"autodetect-devices\" : [ \"simulate:none\" ], "
                               "\"logging\" : { \"console-enable-log\" : false, \"file-enable-log\" : false } }")
                     .c_str(),
                   (const char *) g_guid),
        "Nothing configured and nothing found: VSCPOpen fails");

  check(0 == pOpen(config("\"sensors\" : [ { \"device\" : \"/dev/does-not-exist\" } ]").c_str(), (const char *) g_guid),
        "Missing I2C bus: VSCPOpen fails");

  check(
    0 ==
      pOpen(config("\"sensors\" : [ { \"device\" : \"/dev/spidev-does-not-exist\", \"chip\" : \"bma456\" } ]").c_str(),
            (const char *) g_guid),
    "Missing SPI device: VSCPOpen fails");

  check(0 == pOpen(config(sensor("0.5,1")).c_str(), (const char *) g_guid), "Bad simulated sensor: VSCPOpen fails");

  check(0 == pOpen(config(sensor("20,0,0")).c_str(), (const char *) g_guid),
        "Simulated sensor beyond 16 g: VSCPOpen fails");

  // ---- Autodetection ----

  {
    std::string cfg = sensor("0,0,1,20") + ", \"autodetect\" : true, \"vscp-class\" : 1060, "
                                           "\"autodetect-devices\" : [ \"simulate:none\", "
                                           "\"simulate:0,0,1,30,bma400\", \"simulate:0,-1,0,22,bma580\" ]";
    // config() turns autodetection off, so the configuration is built here
    std::string full = std::string("{ \"interval\" : 1, ") + cfg +
                       ", \"logging\" : { \"console-enable-log\" : false, \"file-enable-log\" : false } }";
    long h = pOpen(full.c_str(), (const char *) g_guid);
    check(0 != h, "VSCPOpen with autodetection");
    if (h) {
      v                  = reading(h);
      const event_t *t6  = find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 6);
      const event_t *t14 = find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 14);
      const event_t *t22 = find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 22);
      const event_t *r20 = find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 20);
      check((21 == v.size()) && (NULL != t6) && near(getDouble(&t6->data[4]), 20, 0.0001) && (NULL != t14) &&
              near(getDouble(&t14->data[4]), 30, 0.0001) && (NULL != t22) &&
              near(getDouble(&t22->data[4]), 22, 0.0001) && (NULL != r20) &&
              near(getDouble(&r20->data[4]), -90, 0.0001),
            "Configured sensor keeps index 0; the BMA400 found gets index 8 and the BMA580 index 16 "
            "(7 events each)");
      pClose(h);
    }
  }

  printf("\n%d passed, %d failed\n", g_passed, g_failed);
  return g_failed ? 1 : 0;
}
