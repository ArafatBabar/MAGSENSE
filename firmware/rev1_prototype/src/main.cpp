/**
 * @file main.cpp
 * @brief MagSense firmware entry point — 5-sensor magnetic imaging platform.
 *
 * Initialises all five MMC5983MA sensors on the shared SPI bus, reads the
 * TMP112 temperature sensor via I2C, and streams structured data over USB.
 *
 * Pin mapping (hardware v1.0):
 *   SCK  → GPIO18  MISO → GPIO19  MOSI → GPIO23
 *   CS1  → GPIO5   (Center)
 *   CS2  → GPIO15  (Bottom)
 *   CS3  → GPIO26  (Top)
 *   CS4  → GPIO4   (Right)
 *   CS5  → GPIO25  (Left)
 *   SDA  → GPIO21  SCL  → GPIO22  (TMP112)
 *
 * @author MagSense Project
 * @license MIT
 */

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>

#include "drivers/mmc5983ma/MMC5983MA.h"
#include "drivers/tmp112/TMP112.h"
#include "core/StreamingTask.h"

#if defined(ESP32)
#define PRINTF Serial.printf
#else
#include <stdarg.h>
static void PRINTF(const char* fmt, ...) {
    char buf[128];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    Serial.print(buf);
}
#endif

// ---------------------------------------------------------------------------
// Hardware pin definitions
// ---------------------------------------------------------------------------
namespace Pins {
#if defined(ESP32)
    inline constexpr uint8_t kSck  = 18u;
    inline constexpr uint8_t kMiso = 19u;
    inline constexpr uint8_t kMosi = 23u;

    inline constexpr uint8_t kCsCenter = 5u;
    inline constexpr uint8_t kCsBottom = 32u;
    inline constexpr uint8_t kCsTop    = 27u;
    inline constexpr uint8_t kCsRight  = 13u;
    inline constexpr uint8_t kCsLeft   = 25u;

    inline constexpr uint8_t kI2cSda = 21u;
    inline constexpr uint8_t kI2cScl = 22u;
#elif defined(__AVR_ATmega2560__)
    // Arduino Mega 2560 Pins
    inline constexpr uint8_t kSck  = 52u;
    inline constexpr uint8_t kMiso = 50u;
    inline constexpr uint8_t kMosi = 51u;

    // Use standard digital pins for CS
    inline constexpr uint8_t kCsCenter = 53u;
    inline constexpr uint8_t kCsBottom = 49u;
    inline constexpr uint8_t kCsTop    = 48u;
    inline constexpr uint8_t kCsRight  = 47u;
    inline constexpr uint8_t kCsLeft   = 46u;

    // Mega hardware I2C pins
    inline constexpr uint8_t kI2cSda = 20u;
    inline constexpr uint8_t kI2cScl = 21u;
#else
    #error "Unsupported architecture. Please define pins for your board."
#endif
}

// ---------------------------------------------------------------------------
// SPI diagnostic: read Product ID register (0x2F) from a single CS pin
// ---------------------------------------------------------------------------
static uint8_t readProductIdRaw(uint8_t csPin) {
    // MMC5983MA: SPI Mode 0 or 3. Testing Mode 0.
    // We use 100 kHz for signal integrity over jumper wires with 5 sensors.
    const SPISettings settings(100000UL, MSBFIRST, SPI_MODE0);

    // MMC5983MA SPI address byte:
    // bit 7 = R/W (1=read), bit 6 = 0, bits 5-0 = address
    // Product ID register = 0x2F -> 0x2F | 0x80 = 0xAF
    const uint8_t readCmd = 0x2Fu | 0x80u;

    SPI.beginTransaction(settings);
    digitalWrite(csPin, LOW);
    SPI.transfer(readCmd);
    uint8_t id = SPI.transfer(0x00u);
    digitalWrite(csPin, HIGH);
    SPI.endTransaction();

    return id;
}

// ---------------------------------------------------------------------------
// Run SPI bus probe on all CS pins
// ---------------------------------------------------------------------------
static void runSpiDiagnostic() {
    Serial.println("\n========== SPI BUS DIAGNOSTIC ==========");
    PRINTF("SPI pins: SCK=%u  MISO=%u  MOSI=%u\n",
                  Pins::kSck, Pins::kMiso, Pins::kMosi);
    Serial.println("-----------------------------------------");

    struct CsEntry {
        const char* label;
        uint8_t pin;
    };

    const CsEntry entries[] = {
        {"Center", Pins::kCsCenter},
        {"Bottom", Pins::kCsBottom},
        {"Top",    Pins::kCsTop},
        {"Right",  Pins::kCsRight},
        {"Left",   Pins::kCsLeft},
    };

    // Ensure all CS pins are HIGH (deselected) before starting
    for (const auto& e : entries) {
        pinMode(e.pin, OUTPUT);
        digitalWrite(e.pin, HIGH);
    }
    delay(1); // let lines settle

    for (const auto& e : entries) {
        uint8_t id = readProductIdRaw(e.pin);
        const char* verdict = (id == 0x30u) ? "OK (0x30)"
                            : (id == 0x00u) ? "FAIL -> 0x00 (MISO stuck LOW / not connected)"
                            : (id == 0xFFu) ? "FAIL -> 0xFF (MISO stuck HIGH / CS not reaching sensor)"
                                            : "FAIL -> unexpected value";
        PRINTF("  %-8s CS=GPIO%-2u  Product ID=0x%02X  %s\n",
                      e.label, e.pin, id, verdict);
    }

    Serial.println("-----------------------------------------");
    Serial.println("Expected Product ID: 0x30");
    Serial.println("If all show 0xFF: check MISO wiring (GPIO19)");
    Serial.println("If all show 0x00: check SCK (GPIO18) and MOSI (GPIO23)");
    Serial.println("If one fails: that specific CS wire is the problem");
    Serial.println("=========================================\n");
}

// ---------------------------------------------------------------------------
// Sensor instances
// ---------------------------------------------------------------------------
using Sensor = MagSense::MMC5983MA::MMC5983MA;

static Sensor gSensorCenter(Pins::kCsCenter);
static Sensor gSensorBottom(Pins::kCsBottom);
static Sensor gSensorTop   (Pins::kCsTop);
static Sensor gSensorRight (Pins::kCsRight);
static Sensor gSensorLeft  (Pins::kCsLeft);

static MagSense::TMP112 tmp112; // Global TMP112 instance (defaults to Wire, 0x48)

static Sensor* const kSensors[] = {
    &gSensorCenter,
    &gSensorBottom,
    &gSensorTop,
    &gSensorRight,
    &gSensorLeft,
};
static constexpr size_t kSensorCount = sizeof(kSensors) / sizeof(kSensors[0]);

// ---------------------------------------------------------------------------
// Sensor configuration
// ---------------------------------------------------------------------------
static constexpr auto kBandwidth = MagSense::MMC5983MA::Bandwidth::Hz100;
static constexpr auto kSRMode    = MagSense::MMC5983MA::SRMode::Auto;

// Track which sensors initialised successfully
static bool gSensorOk[kSensorCount] = {};
static size_t gWorkingSensorCount = 0u;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

/**
 * @brief Initialise a single sensor with consistent settings.
 * @param sensor  Reference to sensor object.
 * @param label   Human-readable name for error reporting.
 * @return true on success.
 */
static bool initialiseSensor(Sensor& sensor, const char* label) {
    using namespace MagSense::MMC5983MA;

    // Retry initialization a few times in case the sensor needs time to transition to SPI mode
    Result r = Result::SpiError;
    for (int retry = 0; retry < 3; ++retry) {
        r = sensor.begin();
        if (r == Result::Ok) {
            break;
        }
        delay(50); // wait before retrying
    }
    
    if (r != Result::Ok) {
        PRINTF("[ERROR] %s begin() failed: %u\n", label, static_cast<uint8_t>(r));
        return false;
    }

    r = sensor.setSRMode(kSRMode);
    if (r != Result::Ok) {
        PRINTF("[ERROR] %s setSRMode() failed: %u\n", label, static_cast<uint8_t>(r));
        return false;
    }

    r = sensor.setBandwidth(kBandwidth);
    if (r != Result::Ok) {
        PRINTF("[ERROR] %s setBandwidth() failed: %u\n", label, static_cast<uint8_t>(r));
        return false;
    }



    PRINTF("[OK]    %s ready (CS=%u)\n", label, sensor.csPin());
    return true;
}

/**
 * @brief Print one sensor's latest field in a tab-delimited row.
 */
static void printSensorRow(const Sensor& sensor, const char* label) {
    const auto f = sensor.fieldUT();
    Serial.print("  ");
    Serial.print(label);
    Serial.print("  X=");
    Serial.print(f.x, 2);
    Serial.print("  Y=");
    Serial.print(f.y, 2);
    Serial.print("  Z=");
    Serial.print(f.z, 2);
    Serial.println(" µT");
}

// ---------------------------------------------------------------------------
// Arduino lifecycle
// ---------------------------------------------------------------------------

void setup() {
    Serial.begin(921600);
    delay(200u); // allow USB CDC to enumerate

    Serial.println("\n=== MagSense v0.1 (diagnostic build) ===");

    // Initialise SPI bus with explicit pin mapping if on ESP32, else standard begin
#if defined(ESP32)
    SPI.begin(Pins::kSck, Pins::kMiso, Pins::kMosi);
#else
    SPI.begin(); // Arduino Mega uses default hardware SPI pins 50, 51, 52
#endif

    // Initialise I2C for TMP112
#if defined(ESP32)
    Wire.begin(static_cast<int>(Pins::kI2cSda),
               static_cast<int>(Pins::kI2cScl));
#else
    Wire.begin(); // Arduino Mega uses hardware I2C pins 20, 21 by default
#endif

    Serial.println("\n[DEBUG] Scanning I2C bus...");
    uint8_t i2cDevices = 0;
    for (uint8_t address = 1; address < 127; address++) {
        Wire.beginTransmission(address);
        if (Wire.endTransmission() == 0) {
            PRINTF("  Found I2C device at 0x%02X\n", address);
            i2cDevices++;
        }
    }
    if (i2cDevices == 0) {
        Serial.println("  No I2C devices found.\n");
    } else {
        Serial.println("  I2C scan complete.\n");
    }

    // -----------------------------------------------------------------------
    // DIAGNOSTIC: Raw SPI probe before using the driver
    // -----------------------------------------------------------------------
    runSpiDiagnostic();

    // -----------------------------------------------------------------------
    // Bring up all five magnetometers (graceful — skip failures)
    // -----------------------------------------------------------------------
    const char* labels[] = {"Center", "Bottom", "Top", "Right", "Left"};
    for (size_t i = 0u; i < kSensorCount; ++i) {
        gSensorOk[i] = initialiseSensor(*kSensors[i], labels[i]);
        if (gSensorOk[i]) {
            ++gWorkingSensorCount;
        }
    }

    // Initialize TMP112
    if (!tmp112.begin()) {
        Serial.println("[ERROR] TMP112 begin() failed: Sensor not found");
    } else {
        Serial.println("[OK]    TMP112 ready");
        // Optionally set higher conversion rate, default is 4Hz which is plenty
    }

    Serial.println("\nSetup complete.");
    Serial.println("Type 'S' to start binary streaming, 'P' to pause.");

    // Start the streaming task on Core 1 (default core for Arduino loop)
    // We pass the gSensorOk array so the streaming task doesn't poll disconnected sensors,
    // which prevents hardware SPI timeouts from ruining our 100Hz framerate!
    MagSense::Core::StreamingTask::begin(kSensors, gSensorOk, &tmp112, 100);
}

void loop() {
    // Update streaming task. On ESP32 this just handles serial commands,
    // on AVR/Mega it also manually pumps the data streaming loop.
    MagSense::Core::StreamingTask::update();
    
#if defined(ESP32)
    delay(10); // Yield to IDLE task
#endif
}
