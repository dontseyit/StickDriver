// -----------------------------------------------------------------------------
//  KnownChips: parts this firmware can recognise but cannot read.
//
//  An entry is an identity register and its value, with no factory. A device
//  at 0x68 that answers 0x24 at register 0x00, for example, is a BMI270. BUS
//  names these parts, and SENSORS skips them. To add a driver for one, write
//  it in a file of its own and delete the line here.
//
//  Every value below comes from vendor or reference code:
//
//    BMI270      this firmware's own ImuService, which probes it on this board
//    MPU6886     M5Unified utility/imu/MPU6886_Class.hpp: DEV_ID_MPU6886
//    MPU6050     M5Unified, same header: DEV_ID_MPU6050
//    MPU9250     M5Unified, same header: DEV_ID_MPU9250
//    SH200Q      M5Unified utility/imu/SH200Q_Class.inl: WhoAmI() != 0x18
//    BMM150      M5Unified utility/imu/BMM150_Class: CHIP_ID_ADDR 0x40
//    AK8963      M5Unified utility/imu/AK8963_Class: WHO_AM_I_ADDR 0x00
//    BME280      Bosch BME280_SensorAPI: BME280_CHIP_ID, BME280_REG_CHIP_ID
//    BMP280      Adafruit_BMP280_Library: BMP280_CHIPID, register confirmed
//                against M5Unit-ENV's own BMP280.h
//    BMP388/390  Bosch BMP3_SensorAPI: BMP3_CHIP_ID, BMP390_CHIP_ID
//    VL53L0X     Pololu vl53l0x-arduino: IDENTIFICATION_MODEL_ID != 0xEE
//    MAX30102    SparkFun_MAX3010x: MAX30105_PARTID 0xFF, EXPECTEDPARTID
//                0x15, whose comment reads "Identical to MAX30102"
//
//  PortService's address table only suggests parts. A match here is the part's
//  own register answering with a cited value.
//
//  The order of the table matters. identify() returns the first entry whose
//  register answers correctly, so parts with a documented chip-id register
//  come before parts that read an address the other might leave undefined.
//  BME280 and BMP280 identify at 0xD0. BMP388 and BMP390 identify at 0x00,
//  which is not a register on a BME280, so 0xD0 is checked first.
//
//  That order holds only inside this table, which one loop registers. The
//  linker decides the order between this file and a driver's own file.
//  identify() therefore checks every part with an identity register before
//  any part that only claims an address.
// -----------------------------------------------------------------------------
#include "sensors/Sensor.h"

namespace sd::sensors {
namespace {

constexpr SensorInfo kChips[] = {
    // -- pressure, strong chip-id register first ------------------------------
    {"BME280",  "pressure, temperature, humidity", {0x76, 0x77}, true, 0xD0, 0x60},
    {"BMP280",  "pressure, temperature",           {0x76, 0x77}, true, 0xD0, 0x58},
    {"BMP388",  "pressure, temperature",           {0x76, 0x77}, true, 0x00, 0x50},
    {"BMP390",  "pressure, temperature",           {0x76, 0x77}, true, 0x00, 0x60},

    // -- motion ---------------------------------------------------------------
    {"BMI270",  "accelerometer, gyroscope",        {0x68, 0x69}, true, 0x00, 0x24},
    {"MPU6886", "accelerometer, gyroscope",        {0x68, 0x69}, true, 0x75, 0x19},
    {"MPU6050", "accelerometer, gyroscope",        {0x68, 0x69}, true, 0x75, 0x68},
    {"MPU9250", "accelerometer, gyroscope, mag",   {0x68, 0x69}, true, 0x75, 0x71},
    {"SH200Q",  "accelerometer, gyroscope",        {0x6C, 0x00}, true, 0x30, 0x18},

    // -- magnetometers --------------------------------------------------------
    {"BMM150",  "magnetometer",                    {0x10, 0x00}, true, 0x40, 0x32},
    {"AK8963",  "magnetometer",                    {0x0C, 0x00}, true, 0x00, 0x48},

    // -- ranging --------------------------------------------------------------
    {"VL53L0X", "time-of-flight distance",         {0x29, 0x00}, true, 0xC0, 0xEE},

    // -- optical --------------------------------------------------------------
    // Shares 0x57 with M5Stack's ultrasonic unit, which has no identity
    // register. identify() therefore checks this entry first. See the two-pass
    // note in SensorRegistry.
    {"MAX30102", "pulse oximetry",                 {0x57, 0x00}, true, 0xFF, 0x15},
};

/// Registers the whole table. A driver gets a file of its own because it is
/// code, and these entries are data, so one table holds them.
struct ChipRegistrar {
    ChipRegistrar() {
        for (const SensorInfo& info : kChips) {
            SensorRegistry::instance().add(info, nullptr);
        }
    }
};

const ChipRegistrar kRegistrar;

}  // namespace
}  // namespace sd::sensors
