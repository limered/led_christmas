#pragma once
#include <Arduino.h>
#include "config.h"
#include "lcd.h"
#include "touch.h"

// Phase 4 PoC: touchscreen UI with left/right buttons that enumerate the 1D
// animation stack, plus a settings view (cogwheel) holding the global config
// controls — speed / fade / hue sliders and the special/demo/late checkboxes.
// The config is global: switching animations never touches it, and changes
// made on the settings page apply to all animations. Drawing uses Arduino_GFX's
// builtin GLCD font (6x8 cell) with size scaling; centering is computed
// manually (no text-datum feature).
//
// Animation view (portrait 172x320):
//   header  y 0..27    "led_christmas" + demo tag while demo mode is on
//   info    y 30..222  "n/10" counter, big animation name, fingertip dot trail
//   buttons y 240..315  "<" prev, cogwheel (settings), ">" next — 50 px each
// Settings view:
//   header  y 0..27    "settings" + demo tag
//   sliders y 34..174   speed / fade / hue (label+value row, 16 px track)
//   checks  y 186..222  special / demo / late
//   back    y 232..307  full-width "back" button
namespace ui_colors
{
  constexpr uint16_t BG = 0x0000;       // black
  constexpr uint16_t TEXT = 0xFFFF;     // white
  constexpr uint16_t NAME = 0x07FF;     // cyan
  constexpr uint16_t HEADER = 0x8410;   // gray
  constexpr uint16_t HINT = 0x4A69;     // dim gray
  constexpr uint16_t DEMO_TAG = 0xFFE0; // yellow
  constexpr uint16_t DIVIDER = 0x2124;  // dark gray
  constexpr uint16_t BTN_FILL = 0x10A2; // dark slate
  constexpr uint16_t BTN_EDGE = 0x7BCF; // light gray
  constexpr uint16_t BTN_ARROW = 0xFFFF;
  constexpr uint16_t BTN_PRESSED = 0x07E0; // green fill while held / slider fill
  constexpr uint16_t FINGER = 0xFFE0;      // fingertip dot trail
}

namespace ui_geometry
{
  // Animation view
  constexpr uint16_t HEADER_H = 28;
  constexpr uint16_t INFO_TOP = 31;
  constexpr uint16_t INFO_BOTTOM = 222;
  constexpr uint16_t COUNTER_Y = 58;
  constexpr uint16_t NAME_CY = 118;
  constexpr uint16_t HINT_Y = 205;
  constexpr uint16_t BTN_TOP = 240;
  constexpr uint16_t BTN_H = 76;
  constexpr uint16_t BTN_W = 50; // three buttons: 4..53, 62..111, 120..169
  constexpr uint16_t BTN_L_X = 4;
  constexpr uint16_t BTN_C_X = 62;
  constexpr uint16_t BTN_R_X = 120;
  constexpr uint16_t BTN_ZONE_L = 58; // hit zones meet at the gap midpoints
  constexpr uint16_t BTN_ZONE_R = 116;

  // Settings view
  constexpr uint16_t SET_HDR_H = 28;
  constexpr uint16_t SET_SLIDER0_Y = 34; // three 44 px blocks: 34, 82, 130
  constexpr uint16_t SET_SLIDER_STEP = 48;
  constexpr uint16_t SLIDER_BLOCK_H = 44;
  constexpr uint16_t TRACK_X = 6;
  constexpr uint16_t TRACK_W = 160;
  constexpr uint16_t SET_CHECK_Y = 186;
  constexpr uint16_t SET_BACK_TOP = 232;
  constexpr uint16_t SET_BACK_H = 76;
}

class Ui
{
public:
  inline void begin()
  {
    drawAll();
  }

  // Poll the touch panel and dispatch by view. Idle cost: one GPIO read
  // (touch.read gates on the latched INT edge / INT level).
  //
  // Hold behavior on the animation view: the chip re-fires INT while a finger
  // stays on the panel, so a hold arrives as rapid press/release cycles.
  // Actions are rate-limited to one step per REPEAT_INTERVAL_MS (hold = slow
  // enumeration), and the pressed highlight clears only after the finger has
  // been up for SETTLE_MS so the visual does not flicker with the re-fires.
  // After a view switch the active touch is swallowed until it settles, so it
  // cannot leak into the other view's controls.
  inline void service()
  {
    TouchPoint t;
    bool down = touch.read(t);

    // Animation view follows external changes (demo-mode cycling).
    if (view == View::Animation &&
        (config.animationIndex != drawnIndex || config.demo != drawnDemo))
    {
      if (config.demo != drawnDemo)
        drawHeader();
      drawInfo();
    }

    if (swallow)
    {
      if (down)
        lastDownMs = millis();
      else if (pressActive && millis() - lastDownMs > SETTLE_MS)
      {
        swallow = false;
        pressActive = false;
        wasDown = false;
        settingsActionDone = false;
        settingsPressZone = 0;
      }
      return;
    }

    if (view == View::Animation)
      serviceAnimationTouch(t, down);
    else
      serviceSettingsTouch(t, down);
  }

private:
  enum class View : uint8_t
  {
    Animation,
    Settings
  };

  // One animation step per press; while held, at most one per interval.
  static constexpr uint32_t REPEAT_INTERVAL_MS = 200;
  // The finger counts as released once it has been up this long (the chip
  // re-fires INT in quick bursts while held; shorter up-gaps are ignored).
  static constexpr uint32_t SETTLE_MS = 100;

  View view = View::Animation;
  bool swallow = false;
  bool wasDown = false;
  bool pressActive = false; // a press is in play until the finger settles up
  uint32_t lastDownMs = 0;
  bool lastPressOnButton = false;
  uint8_t heldButtonDrawn = 0; // 0 none, 1 left, 2 center, 3 right
  uint32_t lastActionMs = 0;
  bool settingsActionDone = false; // one toggle/back action per physical touch
  uint8_t settingsPressZone = 0;   // 0 none, 1..3 sliders, 4 checks, 5 back
  int16_t lastDotX = -1, lastDotY = -1;
  int16_t drawnIndex = -1;
  bool drawnDemo = false;

  // A button press switches demo mode off: the demo random walk would
  // otherwise re-randomize the animation (and its params) every ~15 s and
  // fight the manual selection.
  inline void selectPrev()
  {
    config.demo = false;
    config.animationIndex = (config.animationIndex + animation_count - 1) % animation_count;
  }
  inline void selectNext()
  {
    config.demo = false;
    config.animationIndex = (config.animationIndex + 1) % animation_count;
  }

  // Hold-repeat pacing: true at most once per REPEAT_INTERVAL_MS.
  inline bool paced()
  {
    if (millis() - lastActionMs >= REPEAT_INTERVAL_MS)
    {
      lastActionMs = millis();
      return true;
    }
    return false;
  }

  inline bool inButtonBand(int16_t y)
  {
    return y >= ui_geometry::BTN_TOP - 8 &&
           y <= ui_geometry::BTN_TOP + ui_geometry::BTN_H + 8;
  }

  // ---- animation view touch ----
  inline void serviceAnimationTouch(TouchPoint &t, bool down)
  {
    if (down)
    {
      lastDownMs = millis();
      pressActive = true;
      if (!wasDown)
      {
        // Press edge — also the repeat mechanism while held (each brief
        // up-gap re-arms this branch on the next read).
        wasDown = true;
        if (inButtonBand(t.y))
        {
          lastPressOnButton = true;
          if (t.x < ui_geometry::BTN_ZONE_L)
          {
            if (paced())
              selectPrev();
            markHeld(1);
          }
          else if (t.x < ui_geometry::BTN_ZONE_R)
          {
            openSettings();
            return;
          }
          else
          {
            if (paced())
              selectNext();
            markHeld(3);
          }
        }
        else
        {
          lastPressOnButton = false;
        }
      }
      else if (!lastPressOnButton)
      {
        // Fingertip trail while dragging over the free info area.
        if (t.y > ui_geometry::INFO_TOP && t.y < ui_geometry::INFO_BOTTOM &&
            (t.x != lastDotX || t.y != lastDotY))
        {
          lastDotX = t.x;
          lastDotY = t.y;
          lcd->fillCircle(t.x, t.y, 4, ui_colors::FINGER);
        }
      }
    }
    else if (pressActive && millis() - lastDownMs > SETTLE_MS)
    {
      // Settled release: the finger has been up for SETTLE_MS. Keyed on
      // pressActive (not wasDown) — wasDown clears on the first up-poll so
      // hold re-fires count as fresh press edges.
      pressActive = false;
      if (heldButtonDrawn)
      {
        heldButtonDrawn = 0;
        drawButtons(); // un-highlight
      }
      else
      {
        drawInfo(); // wipe the fingertip trail
      }
    }
    wasDown = down;
  }

  inline void markHeld(uint8_t side) // 1 left, 2 center, 3 right
  {
    if (heldButtonDrawn != side)
    {
      if (heldButtonDrawn) // stale highlight from a prior tap
        drawButtons();
      heldButtonDrawn = side;
      drawButton(side - 1, true);
    }
  }

  // ---- settings view touch ----
  // Zone semantics: the zone is captured once per physical touch (sticky
  // until it settles) — the chip re-fires INT while held, and recomputing
  // the zone on those re-fires would let a drifting finger trigger a
  // checkbox. Checkboxes and back act exactly once per touch; sliders scrub
  // on every poll (edge polls included — with the re-fire cycles, waiting
  // for consecutive down-polls would almost never scrub).
  inline void serviceSettingsTouch(TouchPoint &t, bool down)
  {
    if (down)
    {
      lastDownMs = millis();
      pressActive = true;
      if (!wasDown)
      {
        wasDown = true;
        if (settingsPressZone == 0)
          settingsPressZone = zoneAt(t);

        if (settingsPressZone == 5) // back
        {
          if (!settingsActionDone)
          {
            settingsActionDone = true;
            goAnimation();
            return;
          }
        }
        else if (settingsPressZone == 4) // checkboxes: one toggle per touch
        {
          if (!settingsActionDone)
          {
            settingsActionDone = true;
            uint8_t i = t.x < 57 ? 0 : (t.x < 114 ? 1 : 2);
            if (i == 0)
              config.useHsl = !config.useHsl;
            else if (i == 1)
              config.demo = !config.demo;
            else
              config.late = !config.late;
            drawChecks();
          }
        }
      }
      if (settingsPressZone >= 1 && settingsPressZone <= 3) // slider scrub
      {
        uint8_t i = settingsPressZone - 1;
        int before = sliderInt(i);
        float frac = (t.x - ui_geometry::TRACK_X) / (float)(ui_geometry::TRACK_W - 1);
        setSliderFrac(i, frac);
        if (sliderInt(i) != before)
          drawSlider(i);
      }
    }
    else if (pressActive && millis() - lastDownMs > SETTLE_MS)
    {
      pressActive = false;
      settingsActionDone = false;
      settingsPressZone = 0;
    }
    wasDown = down;
  }

  // Which settings control the touch started in.
  inline uint8_t zoneAt(TouchPoint &t)
  {
    if (t.y >= ui_geometry::SET_BACK_TOP - 4)
      return 5;
    if (t.y >= ui_geometry::SET_CHECK_Y - 4 && t.y <= ui_geometry::SET_CHECK_Y + 34)
      return 4;
    for (uint8_t i = 0; i < 3; i++)
    {
      int16_t y = sliderY(i);
      if (t.y >= y - 2 && t.y <= y + ui_geometry::SLIDER_BLOCK_H)
        return i + 1;
    }
    return 0;
  }

  // ---- view switching ----
  // Both transitions reset the settings touch state: a stale press zone
  // (e.g. "back") leaking into the next settings visit made every touch
  // there close the view again.
  inline void openSettings()
  {
    view = View::Settings;
    settingsActionDone = false;
    settingsPressZone = 0;
    drawSettings();
    swallow = true;
    pressActive = true;
    lastDownMs = millis();
  }

  inline void goAnimation()
  {
    view = View::Animation;
    settingsActionDone = false;
    settingsPressZone = 0;
    drawAll();
    swallow = true;
    pressActive = true;
    lastDownMs = millis();
  }

  // ---- config <-> slider mapping ----
  inline float sliderFrac(uint8_t i)
  {
    if (i == 0)
      return (config.speed - 10) / 110.0f;
    if (i == 1)
      return config.fade / 0.9f;
    return config.hueShiftSpeed / 0.6f;
  }

  inline void setSliderFrac(uint8_t i, float frac)
  {
    if (frac < 0)
      frac = 0;
    if (frac > 1)
      frac = 1;
    if (i == 0)
      config.speed = (uint8_t)lroundf(10 + frac * 110);
    else if (i == 1)
      config.fade = lroundf(frac * 90) / 100.0f;
    else
      config.hueShiftSpeed = lroundf(frac * 60) / 100.0f;
  }

  inline int sliderInt(uint8_t i)
  {
    if (i == 0)
      return config.speed;
    if (i == 1)
      return (int)lroundf(config.fade * 100);
    return (int)lroundf(config.hueShiftSpeed * 100);
  }

  inline void sliderValueText(uint8_t i, char *buf, size_t n)
  {
    if (i == 0)
    {
      snprintf(buf, n, "%u", (unsigned)config.speed);
      return;
    }
    float v = i == 1 ? config.fade : config.hueShiftSpeed;
    int whole = (int)v;
    int cents = (int)lroundf((v - whole) * 100.0f);
    if (cents >= 100)
    {
      whole++;
      cents = 0;
    }
    snprintf(buf, n, "%u.%02u", (unsigned)whole, (unsigned)cents);
  }

  inline int16_t sliderY(uint8_t i)
  {
    return ui_geometry::SET_SLIDER0_Y + i * ui_geometry::SET_SLIDER_STEP;
  }

  // ---- drawing ----
  inline void drawAll()
  {
    lcd->fillScreen(ui_colors::BG);
    drawHeader();
    drawInfo();
    drawButtons();
  }

  inline void drawHeader()
  {
    lcd->fillRect(0, 0, 172, ui_geometry::HEADER_H, ui_colors::BG);
    lcd->drawFastHLine(0, ui_geometry::HEADER_H, 172, ui_colors::DIVIDER);

    lcd->setTextSize(1);
    lcd->setTextColor(ui_colors::HEADER, ui_colors::BG);
    lcd->setCursor(6, ui_geometry::HEADER_H / 2 - 4);
    lcd->print("led_christmas");
    if (config.demo)
    {
      lcd->setTextColor(ui_colors::DEMO_TAG, ui_colors::BG);
      lcd->setCursor(166 - 4 * 6, ui_geometry::HEADER_H / 2 - 4); // right-aligned
      lcd->print("demo");
    }
  }

  // Centered text with the builtin GLCD font (6 px per char, 8 px cell at
  // scale 1). cy is the vertical center; cx the horizontal center (default
  // screen center).
  inline void drawCentered(const char *s, int16_t cy, uint8_t size, uint16_t fg, uint16_t bg, int16_t cx = 86)
  {
    int16_t w = (int16_t)strlen(s) * 6 * size;
    lcd->setTextSize(size);
    lcd->setTextColor(fg, bg);
    lcd->setCursor(cx - w / 2, cy - 4 * size);
    lcd->print(s);
  }

  inline void drawInfo()
  {
    drawnIndex = config.animationIndex;
    drawnDemo = config.demo;

    // Erase the info area (also removes any fingertip trail).
    lcd->fillRect(0, ui_geometry::INFO_TOP, 172,
                  ui_geometry::INFO_BOTTOM - ui_geometry::INFO_TOP, ui_colors::BG);

    // Counter "n/10" — bench indices (10, 11) sit outside the enumeration.
    char counter[12];
    if (config.animationIndex < animation_count)
      snprintf(counter, sizeof(counter), "%u/%u", config.animationIndex + 1, animation_count);
    else
      snprintf(counter, sizeof(counter), "test %u", config.animationIndex);
    drawCentered(counter, ui_geometry::COUNTER_Y, 2, ui_colors::TEXT, ui_colors::BG);

    drawName();

    drawCentered("< prev   cog   next >", ui_geometry::HINT_Y, 1, ui_colors::HINT, ui_colors::BG);
  }

  // Animation name, wrapped at '_' boundaries to fit the screen (width
  // estimate: 6 px per char at scale 1). Tries the large size first and falls
  // back to the smaller one if a line still overflows.
  inline void drawName()
  {
    // Bench indices (10, 11) have no entry in animation_names — show a
    // placeholder instead of reading past the table.
    const char *name = config.animationIndex < animation_count
                           ? animation_names[config.animationIndex]
                           : "bench";
    const uint8_t candidates[] = {3, 2};
    const int16_t maxWidth = 164;

    for (uint8_t size : candidates)
    {
      char lines[4][24];
      uint8_t lineCount = 0;
      bool fits = true;

      // Greedy wrap: join '_'-separated tokens into lines while they fit.
      // A line is finalized before a token that would overflow it joins.
      const char *p = name;
      size_t len = 0;
      lines[0][0] = 0;
      for (;;)
      {
        const char *sep = strchr(p, '_');
        size_t tokLen = sep ? (size_t)(sep - p) : strlen(p);

        size_t joinLen = len + (len ? 1 : 0) + tokLen;
        if (joinLen + 1 <= sizeof(lines[0]))
        {
          if (len)
            lines[lineCount][len++] = '_';
          memcpy(lines[lineCount] + len, p, tokLen);
          len += tokLen;
          lines[lineCount][len] = 0;

          if ((int16_t)(len * 6 * size) > maxWidth)
          {
            if (len == tokLen) // token alone already overflows
            {
              fits = false;
              break;
            }
            // finalize everything before this token, retry token alone
            len -= tokLen + 1;
            lines[lineCount][len] = 0;
            ++lineCount;
            if (lineCount >= sizeof(lines) / sizeof(lines[0]))
            {
              fits = false;
              break;
            }
            memcpy(lines[lineCount], p, tokLen);
            len = tokLen;
            lines[lineCount][len] = 0;
            if ((int16_t)(len * 6 * size) > maxWidth)
            {
              fits = false;
              break;
            }
          }
        }
        else
        {
          fits = false;
          break;
        }

        if (!sep)
          break;
        p = sep + 1;
      }
      if (len && lineCount < (int)(sizeof(lines) / sizeof(lines[0])))
        ++lineCount;
      if (!fits || lineCount == 0)
        continue;

      int16_t spacing = 8 * size + 6;
      int16_t cy = ui_geometry::NAME_CY - (lineCount - 1) * spacing / 2;
      for (uint8_t i = 0; i < lineCount; i++)
        drawCentered(lines[i], cy + i * spacing, size, ui_colors::NAME, ui_colors::BG);
      return; // drawn with this size — done
    }
  }

  inline void drawButtons()
  {
    drawButton(0, false);
    drawButton(1, false);
    drawButton(2, false);
  }

  inline void drawButton(uint8_t which, bool pressed) // 0 left, 1 cog, 2 right
  {
    static const uint16_t xs[3] = {ui_geometry::BTN_L_X, ui_geometry::BTN_C_X, ui_geometry::BTN_R_X};
    uint16_t x = xs[which];
    uint16_t y = ui_geometry::BTN_TOP;
    uint16_t cy = y + ui_geometry::BTN_H / 2;

    lcd->fillRect(x - 2, y - 2, ui_geometry::BTN_W + 4, ui_geometry::BTN_H + 4, ui_colors::BG);
    uint16_t fill = pressed ? ui_colors::BTN_PRESSED : ui_colors::BTN_FILL;
    uint16_t edge = pressed ? ui_colors::BTN_PRESSED : ui_colors::BTN_EDGE;
    uint16_t glyph = pressed ? ui_colors::BG : ui_colors::BTN_ARROW;
    lcd->fillRect(x, y, ui_geometry::BTN_W, ui_geometry::BTN_H, fill);
    lcd->drawRect(x, y, ui_geometry::BTN_W, ui_geometry::BTN_H, edge);

    if (which == 0)
      lcd->fillTriangle(x + 36, cy - 14, x + 36, cy + 14, x + 14, cy, glyph); // points left
    else if (which == 2)
      lcd->fillTriangle(x + 12, cy - 14, x + 12, cy + 14, x + 36, cy, glyph); // points right
    else
      drawCog(x + ui_geometry::BTN_W / 2, cy, glyph, fill);
  }

  // Cog glyph: ring + hole + 8 round teeth at 45 deg steps.
  inline void drawCog(int16_t cx, int16_t cy, uint16_t color, uint16_t holeColor)
  {
    lcd->fillCircle(cx, cy, 11, color);
    lcd->fillCircle(cx, cy, 5, holeColor);
    static const int8_t teeth[8][2] = {
        {14, 0}, {10, 10}, {0, 14}, {-10, 10}, {-14, 0}, {-10, -10}, {0, -14}, {10, -10}};
    for (const auto &tp : teeth)
      lcd->fillCircle(cx + tp[0], cy + tp[1], 4, color);
  }

  // ---- settings drawing ----
  inline void drawSettings()
  {
    lcd->fillScreen(ui_colors::BG);
    lcd->fillRect(0, 0, 172, ui_geometry::SET_HDR_H, ui_colors::BG);
    lcd->drawFastHLine(0, ui_geometry::SET_HDR_H, 172, ui_colors::DIVIDER);
    lcd->setTextSize(1);
    lcd->setTextColor(ui_colors::HEADER, ui_colors::BG);
    lcd->setCursor(6, ui_geometry::SET_HDR_H / 2 - 4);
    lcd->print("settings");
    if (config.demo)
    {
      lcd->setTextColor(ui_colors::DEMO_TAG, ui_colors::BG);
      lcd->setCursor(166 - 4 * 6, ui_geometry::SET_HDR_H / 2 - 4);
      lcd->print("demo");
    }
    for (uint8_t i = 0; i < 3; i++)
      drawSlider(i);
    drawChecks();
    drawBack();
  }

  inline void drawSlider(uint8_t i)
  {
    int16_t y = sliderY(i);
    lcd->fillRect(0, y - 2, 172, ui_geometry::SLIDER_BLOCK_H + 4, ui_colors::BG);

    static const char *names[3] = {"speed", "fade", "hue"};
    char val[10];
    sliderValueText(i, val, sizeof(val));
    lcd->setTextSize(1);
    lcd->setTextColor(ui_colors::HEADER, ui_colors::BG);
    lcd->setCursor(ui_geometry::TRACK_X, y + 4);
    lcd->print(names[i]);
    lcd->setTextColor(ui_colors::TEXT, ui_colors::BG);
    lcd->setCursor(166 - (int16_t)strlen(val) * 6, y + 4);
    lcd->print(val);

    int16_t fx = (int16_t)lroundf(sliderFrac(i) * (ui_geometry::TRACK_W - 1));
    if (fx < 0)
      fx = 0;
    if (fx > ui_geometry::TRACK_W - 1)
      fx = ui_geometry::TRACK_W - 1;
    int16_t ty = y + 18;
    lcd->fillRect(ui_geometry::TRACK_X, ty, fx, 16, ui_colors::BTN_PRESSED);
    lcd->fillRect(ui_geometry::TRACK_X + fx, ty, ui_geometry::TRACK_W - fx, 16, ui_colors::BTN_FILL);
    lcd->drawRect(ui_geometry::TRACK_X, ty, ui_geometry::TRACK_W, 16, ui_colors::BTN_EDGE);
    int16_t thx = ui_geometry::TRACK_X + fx - 3;
    if (thx < ui_geometry::TRACK_X)
      thx = ui_geometry::TRACK_X;
    if (thx > ui_geometry::TRACK_X + ui_geometry::TRACK_W - 6)
      thx = ui_geometry::TRACK_X + ui_geometry::TRACK_W - 6;
    lcd->fillRect(thx, ty - 2, 6, 20, ui_colors::TEXT);
  }

  inline void drawChecks()
  {
    lcd->fillRect(0, ui_geometry::SET_CHECK_Y - 4, 172, 44, ui_colors::BG);
    static const char *labels[3] = {"special", "demo", "late"};
    const bool vals[3] = {config.useHsl, config.demo, config.late};
    for (uint8_t i = 0; i < 3; i++)
    {
      int16_t cx = 29 + i * 57;
      lcd->fillRect(cx - 8, ui_geometry::SET_CHECK_Y, 16, 16,
                    vals[i] ? ui_colors::BTN_PRESSED : ui_colors::BTN_FILL);
      lcd->drawRect(cx - 8, ui_geometry::SET_CHECK_Y, 16, 16,
                    vals[i] ? ui_colors::BTN_PRESSED : ui_colors::BTN_EDGE);
      drawCentered(labels[i], ui_geometry::SET_CHECK_Y + 26, 1, ui_colors::HEADER, ui_colors::BG, cx);
    }
  }

  inline void drawBack()
  {
    uint16_t y = ui_geometry::SET_BACK_TOP;
    uint16_t cy = y + ui_geometry::SET_BACK_H / 2;
    lcd->fillRect(4, y, 164, ui_geometry::SET_BACK_H, ui_colors::BTN_FILL);
    lcd->drawRect(4, y, 164, ui_geometry::SET_BACK_H, ui_colors::BTN_EDGE);
    lcd->fillTriangle(30, cy - 12, 30, cy + 12, 16, cy, ui_colors::BTN_ARROW);
    drawCentered("back", cy, 2, ui_colors::BTN_ARROW, ui_colors::BTN_FILL, 98);
  }
};

Ui ui; // single definition (header-only project: main.cpp is the only TU)
