#pragma once
#include <Arduino.h>
#include <Wire.h>

// AXS5106L capacitive touch controller, I²C @ 0x63 — minimal driver, just what
// the PoC UI needs: single-touch position read. Register protocol cross-checked
// against Waveshare's own Arduino AXS5106L library (C6 1.47 demo, ported as
// github.com/toto04/axs5106l) and the ESP-IDF driver
// github.com/mydazy/esp_lcd_touch_axs5106l (register-compatible with AXS15231B).
// The chip uses register auto-increment addressing: write the register, then
// read the data — never raw register dumps (MIGRATION.md §7).
namespace touch_pins
{
  constexpr uint8_t TP_SDA = 42;
  constexpr uint8_t TP_SCL = 41;
  constexpr uint8_t TP_RST = 47;
  constexpr uint8_t TP_INT = 48; // active low while touched
  constexpr uint8_t I2C_ADDR = 0x63;
}

// Touch registers (AXS5106L / AXS15231B layout).
namespace touch_regs
{
  constexpr uint8_t DATA = 0x01;   // 6-byte frame: gesture, count, XH, XL, YH, YL
  constexpr uint8_t FW_VER = 0x05; // 2 bytes, big-endian
  constexpr uint8_t CHIP_ID = 0x08; // 3 bytes
  constexpr uint8_t SOFT_RESET = 0xF0; // write {B3 55 AA 34 01}
}

// Orientation fixups applied to raw coordinates. Bench-check against the
// on-screen fingertip trail / serial log and flip as needed (the vendor
// driver mirrors X at rotation 0; ours is unverified until tested).
constexpr bool TOUCH_SWAP_XY = false;
constexpr bool TOUCH_MIRROR_X = true;
constexpr bool TOUCH_MIRROR_Y = false;

struct TouchPoint
{
  bool down = false;
  int16_t x = 0, y = 0; // mapped to screen coordinates
  uint16_t rawX = 0, rawY = 0;
};

// INT edge latch: a tap shorter than the poll period still latches here
// (same approach as the vendor demo's falling-edge interrupt flag).
static volatile bool s_touchIntFlag = false;
static void IRAM_ATTR s_touchIntIsr()
{
  s_touchIntFlag = true;
}

class TouchAXS5106L
{
public:
  // Hardware reset pulse — runs BEFORE panel init, with the vendor demo's
  // timing (200 ms low, 300 ms before first access). Pulsed early so that
  // even if GPIO47 were wired to the panel reset on this rebrand (a suspect
  // for the persistent-gray symptom), the panel init that follows still
  // works, and no reset line is ever touched after panel init.
  inline void preReset()
  {
    pinMode(touch_pins::TP_RST, OUTPUT);
    digitalWrite(touch_pins::TP_RST, LOW);
    delay(200);
    digitalWrite(touch_pins::TP_RST, HIGH);
    delay(300);
  }

  // Bus init (vendor demo: Arduino default 100 kHz) + I2C soft reset + chip-ID
  // check. The hardware pulse already happened in preReset(); the mydazy-style
  // soft reset re-establishes the chip without touching any reset line.
  inline bool begin()
  {
    pinMode(touch_pins::TP_INT, INPUT_PULLUP); // INT: active low while touched
    Wire.begin(touch_pins::TP_SDA, touch_pins::TP_SCL);

    static const uint8_t softReset[] = {0xB3, 0x55, 0xAA, 0x34, 0x01};
    writeReg(touch_regs::SOFT_RESET, softReset, sizeof(softReset)); // best effort
    delay(50);

    for (int attempt = 0; attempt < 5; attempt++)
    {
      uint8_t id[3] = {0, 0, 0};
      if (readReg(touch_regs::CHIP_ID, id, 3))
      {
        uint8_t anyBit = id[0] | id[1] | id[2];
        uint8_t allBits = id[0] & id[1] & id[2];
        if (anyBit != 0 && allBits != 0xFF)
        {
          uint8_t fw[2] = {0, 0};
          uint16_t fwVersion = 0;
          if (readReg(touch_regs::FW_VER, fw, 2))
            fwVersion = ((uint16_t)fw[0] << 8) | fw[1];
          Serial.printf("[touch] AXS5106L alive: chip ID %02X%02X%02X, fw %u\n",
                        id[0], id[1], id[2], fwVersion);
          // Latch touch-start edges so taps shorter than one animation frame
          // are not missed by the level-polling in read().
          attachInterrupt(digitalPinToInterrupt(touch_pins::TP_INT), s_touchIntIsr, FALLING);
          alive = true;
          return true;
        }
      }
      Serial.printf("[touch] ID attempt %d: %02X %02X %02X\n", attempt + 1, id[0], id[1], id[2]);
      delay(100);
    }
    scanBus();
    Serial.println("[touch] AXS5106L not responding — buttons disabled");
    return false;
  }

  // Poll one touch frame. No-op until begin() has confirmed the chip. The
  // gate is the latched INT edge OR the INT level, so both held touches and
  // taps shorter than the poll period register. Idle cost: one GPIO read.
  inline bool read(TouchPoint &out)
  {
    out.down = false;
    if (!alive)
      return false;
    if (!s_touchIntFlag && digitalRead(touch_pins::TP_INT) == HIGH)
      return false;
    s_touchIntFlag = false; // consume the latched edge

    uint8_t buf[6] = {0};
    if (!readReg(touch_regs::DATA, buf, 6))
      return false;

    uint8_t count = buf[1];
    if (count == 0)
      return false;

    uint16_t rawX = ((uint16_t)(buf[2] & 0x0F) << 8) | buf[3];
    uint16_t rawY = ((uint16_t)(buf[4] & 0x0F) << 8) | buf[5];
    if (rawX == 0xFFF && rawY == 0xFFF) // all-ones invalid frame (mydazy)
      return false;

    out.rawX = rawX;
    out.rawY = rawY;

    uint16_t sx = TOUCH_SWAP_XY ? rawY : rawX;
    uint16_t sy = TOUCH_SWAP_XY ? rawX : rawY;
    if (TOUCH_MIRROR_X)
      sx = (sx < 172) ? 171 - sx : 0;
    if (TOUCH_MIRROR_Y)
      sy = (sy < 320) ? 319 - sy : 0;
    out.x = sx > 171 ? 171 : sx;
    out.y = sy > 319 ? 319 : sy;
    out.down = true;
    return true;
  }

private:
  bool alive = false;

  // Last-resort diagnostic: which addresses ACK on the bus. Distinguishes a
  // dead bus / ribbon seat (nothing ACKs) from a chip that is present but
  // did not pass the ID check.
  inline void scanBus()
  {
    Serial.print("[touch] I2C scan:");
    uint8_t found = 0;
    for (uint8_t addr = 0x03; addr < 0x78; addr++)
    {
      Wire.beginTransmission(addr);
      if (Wire.endTransmission() == 0)
      {
        Serial.printf(" 0x%02X", addr);
        found++;
      }
    }
    if (found == 0)
      Serial.println(" none ACKed - bus dead or chip held in reset (check the ribbon seating)");
    else
      Serial.println();
  }

  inline bool writeReg(uint8_t reg, const uint8_t *data, size_t len)
  {
    Wire.beginTransmission(touch_pins::I2C_ADDR);
    Wire.write(reg);
    for (size_t i = 0; i < len; i++)
      Wire.write(data[i]);
    return Wire.endTransmission() == 0;
  }

  // Vendor-style register read: plain stop after addressing, then read.
  inline bool readReg(uint8_t reg, uint8_t *data, size_t len)
  {
    Wire.beginTransmission(touch_pins::I2C_ADDR);
    Wire.write(reg);
    if (Wire.endTransmission() != 0)
      return false;
    size_t got = Wire.requestFrom((uint8_t)touch_pins::I2C_ADDR, (uint8_t)len);
    if (got != len)
      return false;
    for (size_t i = 0; i < len; i++)
      data[i] = Wire.read();
    return true;
  }
};

TouchAXS5106L touch; // single definition (header-only project: main.cpp is the only TU)
