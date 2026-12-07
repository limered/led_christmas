#pragma once
#include <Arduino.h>
#include <Arduino_GFX_Library.h>

// 1.47" LCD (JD9853, 172x320, 4-wire SPI) on the ESP32-S3-Touch-LCD-1.47.
// Pin map: MIGRATION.md §2.1 (confirmed from schematic and vendor demo).
namespace lcd_pins
{
  constexpr uint8_t CS = 21;   // LCD_CS
  constexpr uint8_t SCLK = 38; // LCD_SCLK
  constexpr uint8_t MOSI = 39; // LCD_MOSI
  constexpr uint8_t DC = 45;   // LCD_DC
  constexpr uint8_t RST = 40;  // LCD_RST
  constexpr uint8_t BL = 46;   // LCD_BL (PWM backlight, see backlight below)
}

// Display stack = the vendor-verified one (Waveshare ESP32-S3-Touch-LCD-1.47
// demo): Arduino_GFX's Arduino_ST7789 drives the JD9853 panel with the generic
// ST7789 init plus X-offset 34, and their own lcd_reg_init() register load on
// top. This is the transport the control experiment (src/vendor_lcd_test.cpp)
// proved working on this board — LovyanGFX compiled fine but its SPI writes
// never reached the panel (persistent gray = un-driven panel; 2026-12-07).
// Revisit LovyanGFX in Phase 6 if sprite rendering is wanted.
Arduino_DataBus *lcdBus = new Arduino_ESP32SPI(
    lcd_pins::DC, lcd_pins::CS, lcd_pins::SCLK, lcd_pins::MOSI);

Arduino_GFX *lcd = new Arduino_ST7789(
    lcdBus, lcd_pins::RST, 0 /* rotation */, false /* IPS */,
    172 /* width */, 320 /* height */,
    34 /* col_offset1 */, 0 /* row_offset1 */,
    34 /* col_offset2 */, 0 /* row_offset2 */);

// Verbatim from Waveshare's demo (03_lvgl_arduino_v8.ino): the JD9853 register
// load applied after the generic Arduino_ST7789 init.
static void lcdVendorInit()
{
  static const uint8_t init_operations[] = {
      BEGIN_WRITE,
      WRITE_COMMAND_8, 0x11, // sleep out
      END_WRITE,
      DELAY, 120,

      BEGIN_WRITE,
      WRITE_C8_D16, 0xDF, 0x98, 0x53,
      WRITE_C8_D8, 0xB2, 0x23,

      WRITE_COMMAND_8, 0xB7,
      WRITE_BYTES, 4,
      0x00, 0x47, 0x00, 0x6F,

      WRITE_COMMAND_8, 0xBB,
      WRITE_BYTES, 6,
      0x1C, 0x1A, 0x55, 0x73, 0x63, 0xF0,

      WRITE_C8_D16, 0xC0, 0x44, 0xA4,
      WRITE_C8_D8, 0xC1, 0x16,

      WRITE_COMMAND_8, 0xC3,
      WRITE_BYTES, 8,
      0x7D, 0x07, 0x14, 0x06, 0xCF, 0x71, 0x72, 0x77,

      WRITE_COMMAND_8, 0xC4,
      WRITE_BYTES, 12,
      0x00, 0x00, 0xA0, 0x79, 0x0B, 0x0A, 0x16, 0x79, 0x0B, 0x0A, 0x16, 0x82,

      WRITE_COMMAND_8, 0xC8,
      WRITE_BYTES, 32,
      0x3F, 0x32, 0x29, 0x29, 0x27, 0x2B, 0x27, 0x28, 0x28, 0x26, 0x25, 0x17, 0x12, 0x0D, 0x04, 0x00, 0x3F, 0x32, 0x29, 0x29, 0x27, 0x2B, 0x27, 0x28, 0x28, 0x26, 0x25, 0x17, 0x12, 0x0D, 0x04, 0x00,

      WRITE_COMMAND_8, 0xD0,
      WRITE_BYTES, 5,
      0x04, 0x06, 0x6B, 0x0F, 0x00,

      WRITE_C8_D16, 0xD7, 0x00, 0x30,
      WRITE_C8_D8, 0xE6, 0x14,
      WRITE_C8_D8, 0xDE, 0x01,

      WRITE_COMMAND_8, 0xB7,
      WRITE_BYTES, 5,
      0x03, 0x13, 0xEF, 0x35, 0x35,

      WRITE_COMMAND_8, 0xC1,
      WRITE_BYTES, 3,
      0x14, 0x15, 0xC0,

      WRITE_C8_D16, 0xC2, 0x06, 0x3A,
      WRITE_C8_D16, 0xC4, 0x72, 0x12,
      WRITE_C8_D8, 0xBE, 0x00,
      WRITE_C8_D8, 0xDE, 0x02,

      WRITE_COMMAND_8, 0xE5,
      WRITE_BYTES, 3,
      0x00, 0x02, 0x00,

      WRITE_COMMAND_8, 0xE5,
      WRITE_BYTES, 3,
      0x01, 0x02, 0x00,

      WRITE_C8_D8, 0xDE, 0x00,
      WRITE_C8_D8, 0x35, 0x00,
      WRITE_C8_D8, 0x3A, 0x05,

      WRITE_COMMAND_8, 0x2A,
      WRITE_BYTES, 4,
      0x00, 0x22, 0x00, 0xCD,

      WRITE_COMMAND_8, 0x2B,
      WRITE_BYTES, 4,
      0x00, 0x00, 0x01, 0x3F,

      WRITE_C8_D8, 0xDE, 0x02,

      WRITE_COMMAND_8, 0xE5,
      WRITE_BYTES, 3,
      0x00, 0x02, 0x00,

      WRITE_C8_D8, 0xDE, 0x00,
      WRITE_C8_D8, 0x36, 0x00,
      WRITE_COMMAND_8, 0x21,
      END_WRITE,

      DELAY, 10,

      BEGIN_WRITE,
      WRITE_COMMAND_8, 0x29, // display on
      END_WRITE};
  lcdBus->batchOperation(init_operations, sizeof(init_operations));
}

// Backlight PWM (Phase 5): GPIO46 drives the panel backlight, active high
// (bench-verified polarity from the vendor demo). LEDC channel 0 @ 20 kHz,
// 10-bit duty — above the visible-flicker band, and LEDC is independent of the
// RMT channel NeoPixelBus occupies. "Late" mode dims the screen to NIGHT_DUTY
// instead of hard-cutting it, so the UI stays operable after dark. Duty ramps
// one step per loop() call: toggling "late" crossfades over ~0.5 s at 30 fps,
// and at boot the screen fades up from dark to the configured level (soft
// power-on — config.late defaults true, so the costume boots dim).
namespace backlight
{
  constexpr uint8_t PIN = lcd_pins::BL;
  constexpr uint8_t CHANNEL = 0;
  constexpr uint32_t FREQ_HZ = 20000;
  constexpr uint8_t BITS = 10;
  constexpr uint16_t MAX_DUTY = (1 << BITS) - 1;          // 1023 = full brightness
  constexpr uint16_t NIGHT_DUTY = MAX_DUTY * 15 / 100;    // late-mode level (~15 %)
  constexpr uint16_t RAMP_STEP = 64;                      // duty change per loop() call

  uint16_t duty = 0; // dark until the first apply() ramp lands on the target

  inline void setup()
  {
    ledcSetup(CHANNEL, FREQ_HZ, BITS);
    ledcAttachPin(PIN, CHANNEL);
    ledcWrite(CHANNEL, duty);
  }

  // Step the duty toward the target level; call once per frame.
  inline void apply(bool night)
  {
    uint16_t target = night ? NIGHT_DUTY : MAX_DUTY;
    if (duty == target)
      return;
    int32_t step = target > duty ? RAMP_STEP : -(int32_t)RAMP_STEP;
    int32_t next = (int32_t)duty + step;
    if ((step > 0 && next > target) || (step < 0 && next < target))
      next = target; // land exactly on the target, no overshoot
    duty = (uint16_t)next;
    ledcWrite(CHANNEL, duty);
  }
}

// Bring-up, mirroring the vendor demo's order: manual reset pulse, bus+panel
// init, vendor register load, rotation, backlight on. (The gray-splash
// backlight self-test used during bring-up was removed after bench
// verification on 2026-12-07.)
inline bool lcdSetup()
{
  pinMode(lcd_pins::RST, OUTPUT); // vendor demo resets on GPIO40 before begin()
  digitalWrite(lcd_pins::RST, LOW);
  delay(10);
  digitalWrite(lcd_pins::RST, HIGH);

  bool ok = lcd->begin(); // bus init + generic ST7789 init (also pulses RST)
  if (!ok)
    Serial.println("[lcd] panel init FAILED");
  lcdVendorInit();
  lcd->setRotation(0); // portrait: 172 wide x 320 tall

  lcd->fillScreen(0x000000U);
  backlight::setup(); // PWM attached dark; loop() ramps to the configured level
  return ok;
}
