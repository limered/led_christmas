#pragma once
#include <Arduino.h>
#include "config.h"
#include "lcd.h"
#include "touch.h"
#include "touch_stream.h"
#include "modes.h"

// Touchscreen UI (Phase 6): top-level pages selected by a horizontal flick
// on the free info area, plus the framework side of interactive modes.
//
// Pages (portrait 172x320):
//   Animation view
//     header  y 0..27    "led_christmas" + demo tag while demo mode is on
//     info    y 30..222  "n/23" counter, big animation name, fingertip trail
//     buttons y 240..315  "<" prev, cogwheel (settings), ">" next — 50 px each
//   Play view — same layout, one entry per interactive mode (modes.h registry):
//     header "play", counter "n/m", big mode name, center button = START
//   Settings view (cogwheel from the animation page): speed / fade / hue
//     sliders, special/demo/late checkboxes, full-width back button. Global
//     config: applies to all animations; interactive modes read fade/speed
//     through the framework and own their other behavior.
//
// Input model: touch polls (~2 ms) feed touchStream, which normalizes them
// into Press/Move/Release events (settle-window semantics from Phase 4).
// Page handlers act on events; button zones latch at the press edge, so
// re-fire jitter can never re-evaluate a zone mid-touch (the class of bug
// behind the old spurious-settings opens, whose root cause — power-draw
// freezing the UI — was fixed separately on the bench).
//
// Flick: a horizontal drag on the free info area that covers FLICK_MIN_DIST
// px within FLICK_MAX_MS, horizontally dominant, flips between the animation
// and play pages. Slow drags keep the fingertip trail.
//
// While a mode runs (modeRunning, set by main.cpp): this class stops acting
// as a menu. It keeps polling at ~2 ms, feeds touchStream for the mode's
// tick to drain, owns the exit button — a clean tap in the top-right corner
// sets exitRequest (BOOT button does the same) — and draws that button over
// the mode's screen after every tick (drawExitOverlay). Taps starting in the
// exit zone never reach the mode (touchStream pressFilter).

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
  // Shared page geometry (animation + play views)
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

  // Flick pager (BENCH: tune against real flicks)
  constexpr uint16_t FLICK_MIN_DIST = 40; // px of horizontal travel
  constexpr uint16_t FLICK_MAX_MS = 400;  // whole-gesture time budget

  // Exit button (framework-owned while a mode runs; touch zone > glyph)
  constexpr int16_t EXIT_X = 144, EXIT_Y = 2, EXIT_W = 26, EXIT_H = 26;
  const TouchZone EXIT_ZONE = {142, 0, 30, 30};

  // BOOT button (GPIO0, strapping pin; LOW while pressed) as the hardware
  // exit. Confirmed after BOOT_CONFIRM_MS of continuity to debounce.
  constexpr uint8_t BOOT_PIN = 0;
  constexpr uint16_t BOOT_CONFIRM_MS = 50;

  // Settings view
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
  bool exitRequest = false; // set here, consumed+cleared by main
  int8_t playRequest = -1;  // set by START, consumed+cleared by main (-1 none)

  inline void begin()
  {
    drawPage();
  }

  // Poll the touch panel and dispatch. Called at ~2 ms inside the frame
  // delay (a 13 fps frame is ~77 ms — level-polling once per frame missed
  // most taps, the Phase 4 lesson).
  inline void service()
  {
    TouchPoint t;
    bool down = touch.read(t);
    touchStream.feed(down, t.x, t.y);

    pollBoot();

    if (modeRunning)
    {
      // Menu duties while a mode owns the screen: the exit tap and the
      // swallow of the touch that started the mode. Everything else stays
      // in the stream for the mode's tick to drain.
      if (touchStream.takeTap())
        exitRequest = true;
      if (swallowTouch)
      {
        TouchEvent e;
        while (touchStream.next(e))
          if (e.kind == TouchEventKind::Release)
          {
            swallowTouch = false;
            break;
          }
      }
      return;
    }

    followExternalChanges();

    TouchEvent e;
    while (touchStream.next(e))
      handlePageEvent(e);

    // Hold-to-repeat on prev/next, paced (the old re-fire-driven repeat,
    // now time-based — the stream emits one Press per physical touch).
    if (heldZone && heldZone != 2 && touchStream.down())
      actButton(heldZone);
  }

  // main.cpp hands the screen over to a mode / takes it back.
  inline void setModeRunning(bool running)
  {
    modeRunning = running;
    touchStream.pressFilter = running ? &Ui::exitZoneFilter : nullptr;
    if (running)
    {
      // The touch that started the mode may still be down — swallow its
      // tail so its moves never reach the mode.
      swallowTouch = touchStream.down();
    }
    else
    {
      // Back to the play view: fresh page state. A stray touch still down
      // has no owner here (its move/release events are ignored).
      swallowTouch = false;
      heldZone = 0;
      pressActiveFree = false;
      settingsPressZone = 0;
      settingsActionDone = false;
      drawPage();
    }
  }

  // Redraw the exit button over the mode's screen (call after each tick so
  // the mode cannot paint over it).
  inline void drawExitOverlay()
  {
    lcd->fillRect(ui_geometry::EXIT_X, ui_geometry::EXIT_Y,
                  ui_geometry::EXIT_W, ui_geometry::EXIT_H, ui_colors::BG);
    lcd->drawLine(ui_geometry::EXIT_X + 6, ui_geometry::EXIT_Y + 6,
                  ui_geometry::EXIT_X + ui_geometry::EXIT_W - 7,
                  ui_geometry::EXIT_Y + ui_geometry::EXIT_H - 7, ui_colors::TEXT);
    lcd->drawLine(ui_geometry::EXIT_X + ui_geometry::EXIT_W - 7,
                  ui_geometry::EXIT_Y + 6,
                  ui_geometry::EXIT_X + 6,
                  ui_geometry::EXIT_Y + ui_geometry::EXIT_H - 7, ui_colors::TEXT);
  }

private:
  enum class Page : uint8_t
  {
    Animation,
    Play,
    Settings
  };

  static constexpr uint32_t REPEAT_INTERVAL_MS = 200; // hold-repeat pacing

  Page page = Page::Animation;
  bool modeRunning = false;
  bool swallowTouch = false;      // drop events until the touch settles
  uint8_t heldZone = 0;           // latched at press: 0 none, 1 left, 2 center, 3 right
  bool pressActiveFree = false;   // a free-area press (trail/flick) is in play
  int16_t pressX = 0, pressY = 0; // flick origin
  uint32_t pressMs = 0;
  uint32_t lastActionMs = 0;
  uint8_t modeIndex = 0;        // play view selection (runtime-only)
  uint8_t settingsPressZone = 0; // 0 none, 1..3 sliders, 4 checks, 5 back
  bool settingsActionDone = false;
  int16_t drawnIndex = -1;
  bool drawnDemo = false;
  uint32_t bootLowMs = 0;

  // ---- actions ----
  // A button press switches demo mode off on the animation page: the demo
  // random walk would otherwise re-randomize the animation every ~15 s and
  // fight the manual selection. Starting a mode does the same (a running
  // demo would keep flipping animations behind the play view's back).
  inline void selectPrevAnimation()
  {
    config.demo = false;
    config.animationIndex = (config.animationIndex + animation_count - 1) % animation_count;
  }
  inline void selectNextAnimation()
  {
    config.demo = false;
    config.animationIndex = (config.animationIndex + 1) % animation_count;
  }
  inline void stepMode(int8_t dir)
  {
    modeIndex = (modeIndex + mode_count + dir) % mode_count;
    drawInfo();
  }
  inline void startMode()
  {
    config.demo = false;
    playRequest = (int8_t)modeIndex; // main starts it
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

  // ---- page event handlers ----
  inline void handlePageEvent(TouchEvent &e)
  {
    if (swallowTouch)
    {
      // A view switch happened mid-touch: ignore it until it settles.
      if (e.kind == TouchEventKind::Release)
        swallowTouch = false;
      return;
    }

    switch (e.kind)
    {
    case TouchEventKind::Press:
      onPress(e);
      break;
    case TouchEventKind::Move:
      onMove(e);
      break;
    case TouchEventKind::Release:
      onRelease(e);
      break;
    }
  }

  inline void onPress(TouchEvent &e)
  {
    if (page == Page::Settings)
    {
      // Zone semantics: latched once per physical touch — a drifting finger
      // cannot retrigger a control (settings always worked this way).
      settingsActionDone = false;
      settingsPressZone = zoneAt(e.x, e.y);
      if (settingsPressZone == 5)
      {
        closeSettings();
        return;
      }
      if (settingsPressZone == 4)
      {
        if (!settingsActionDone)
        {
          settingsActionDone = true;
          toggleCheck(e.x);
        }
        return;
      }
      if (settingsPressZone >= 1 && settingsPressZone <= 3)
        scrubSlider(settingsPressZone - 1, e.x);
      return;
    }

    if (inButtonBand(e.y))
    {
      heldZone = e.x < ui_geometry::BTN_ZONE_L ? 1
               : e.x < ui_geometry::BTN_ZONE_R ? 2
                                               : 3;
      markHeld(heldZone);
      actButton(heldZone);
      return;
    }

    // Free info area: fingertip trail + flick tracking.
    pressActiveFree = true;
    pressX = e.x;
    pressY = e.y;
    pressMs = e.ms;
    drawDot(e.x, e.y);
  }

  inline void onMove(TouchEvent &e)
  {
    if (page == Page::Settings)
    {
      if (settingsPressZone >= 1 && settingsPressZone <= 3)
        scrubSlider(settingsPressZone - 1, e.x);
      return;
    }
    if (heldZone)
      return; // zone latched at press: drift does nothing
    if (pressActiveFree)
      drawDot(e.x, e.y);
  }

  inline void onRelease(TouchEvent &e)
  {
    if (page == Page::Settings)
    {
      settingsPressZone = 0;
      settingsActionDone = false;
      return;
    }
    if (heldZone)
    {
      heldZone = 0;
      drawButtons(); // un-highlight
      return;
    }
    if (pressActiveFree)
    {
      pressActiveFree = false;
      int16_t dx = e.x - pressX, dy = e.y - pressY;
      uint32_t dur = e.ms - pressMs;
      if (abs(dx) >= ui_geometry::FLICK_MIN_DIST && dur <= ui_geometry::FLICK_MAX_MS &&
          abs(dx) > 2 * abs(dy))
      {
        switchPage();
        return;
      }
      drawInfo(); // wipe the fingertip trail
    }
  }

  inline void actButton(uint8_t zone)
  {
    if (page == Page::Animation)
    {
      if (zone == 1 && paced())
        selectPrevAnimation();
      else if (zone == 3 && paced())
        selectNextAnimation();
      else if (zone == 2)
        openSettings();
    }
    else if (page == Page::Play)
    {
      if (zone == 1 && paced())
        stepMode(-1);
      else if (zone == 3 && paced())
        stepMode(1);
      else if (zone == 2)
        startMode();
    }
  }

  inline void markHeld(uint8_t side) // 1 left, 2 center, 3 right
  {
    if (heldZone != side)
    {
      if (heldZone) // stale highlight from a prior tap
        drawButtons();
      heldZone = side;
      drawButton(side - 1, true);
    }
  }

  inline void drawDot(int16_t x, int16_t y)
  {
    lcd->fillCircle(x, y, 4, ui_colors::FINGER);
  }

  // ---- settings helpers ----
  // Which settings control the touch started in.
  inline uint8_t zoneAt(int16_t x, int16_t y)
  {
    if (y >= ui_geometry::SET_BACK_TOP - 4)
      return 5;
    if (y >= ui_geometry::SET_CHECK_Y - 4 && y <= ui_geometry::SET_CHECK_Y + 34)
      return 4;
    for (uint8_t i = 0; i < 3; i++)
    {
      int16_t sy = sliderY(i);
      if (y >= sy - 2 && y <= sy + ui_geometry::SLIDER_BLOCK_H)
        return i + 1;
    }
    return 0;
  }

  inline void toggleCheck(int16_t x)
  {
    uint8_t i = x < 57 ? 0 : (x < 114 ? 1 : 2);
    if (i == 0)
      config.useHsl = !config.useHsl;
    else if (i == 1)
    {
      config.demo = !config.demo;
      drawHeader(); // keep the header tag honest (the old code left it stale)
    }
    else
      config.late = !config.late;
    drawChecks();
  }

  inline void scrubSlider(uint8_t i, int16_t x)
  {
    int before = sliderInt(i);
    float frac = (x - ui_geometry::TRACK_X) / (float)(ui_geometry::TRACK_W - 1);
    setSliderFrac(i, frac);
    if (sliderInt(i) != before)
      drawSlider(i);
  }

  // ---- view switching ----
  inline void openSettings()
  {
    page = Page::Settings;
    settingsActionDone = false;
    settingsPressZone = 0;
    drawSettings();
    swallowTouch = true; // the cog press is still in play
  }

  inline void closeSettings()
  {
    page = Page::Animation;
    settingsActionDone = false;
    settingsPressZone = 0;
    drawPage();
    swallowTouch = true; // the back press is still in play
  }

  inline void switchPage()
  {
    page = page == Page::Animation ? Page::Play : Page::Animation;
    drawPage();
  }

  // Keep the visible page honest about external changes (demo-mode cycling).
  inline void followExternalChanges()
  {
    if (page == Page::Animation &&
        (config.animationIndex != drawnIndex || config.demo != drawnDemo))
    {
      if (config.demo != drawnDemo)
        drawHeader();
      drawInfo();
    }
    else if (page == Page::Play && config.demo != drawnDemo)
    {
      drawnDemo = config.demo;
      drawHeader();
    }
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
  inline void drawPage()
  {
    if (page == Page::Settings)
    {
      drawSettings();
      return;
    }
    lcd->fillScreen(ui_colors::BG);
    drawHeader();
    drawInfo();
    drawButtons();
  }

  inline void drawHeader()
  {
    lcd->fillRect(0, 0, 172, ui_geometry::HEADER_H, ui_colors::BG);
    lcd->drawFastHLine(0, ui_geometry::HEADER_H, 172, ui_colors::DIVIDER);

    const char *title = page == Page::Play     ? "play"
                        : page == Page::Settings ? "settings"
                                                 : "led_christmas";
    lcd->setTextSize(1);
    lcd->setTextColor(ui_colors::HEADER, ui_colors::BG);
    lcd->setCursor(6, ui_geometry::HEADER_H / 2 - 4);
    lcd->print(title);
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

    char counter[12];
    const char *hint;
    if (page == Page::Play)
    {
      snprintf(counter, sizeof(counter), "%u/%u", modeIndex + 1, mode_count);
      hint = "< prev  start  next >";
    }
    else
    {
      // Bench indices sit outside the enumeration.
      if (config.animationIndex < animation_count)
        snprintf(counter, sizeof(counter), "%u/%u", config.animationIndex + 1, animation_count);
      else
        snprintf(counter, sizeof(counter), "test %u", config.animationIndex);
      hint = "< prev   cog   next >";
    }
    drawCentered(counter, ui_geometry::COUNTER_Y, 2, ui_colors::TEXT, ui_colors::BG);

    const char *name = page == Page::Play
                           ? modes[modeIndex].name
                           : (config.animationIndex < animation_count
                                  ? animation_names[config.animationIndex]
                                  : "bench");
    drawName(name);

    drawCentered(hint, ui_geometry::HINT_Y, 1, ui_colors::HINT, ui_colors::BG);
  }

  // Mode/animation name, wrapped at '_' boundaries to fit the screen (width
  // estimate: 6 px per char at scale 1). Tries the large size first and falls
  // back to the smaller one if a line still overflows.
  inline void drawName(const char *name)
  {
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

  inline void drawButton(uint8_t which, bool pressed) // 0 left, 1 center, 2 right
  {
    static const uint16_t xs[3] = {ui_geometry::BTN_L_X, ui_geometry::BTN_C_X, ui_geometry::BTN_R_X};
    uint16_t x = xs[which];
    uint16_t y = ui_geometry::BTN_TOP;
    uint16_t cy = y + ui_geometry::BTN_H / 2;

    lcd->fillRect(x - 2, y - 2, ui_geometry::BTN_W + 4, ui_geometry::BTN_H + 4, ui_colors::BG);

    if (which == 1 && page == Page::Play)
    {
      drawStart(x, y, pressed);
      return;
    }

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

  // Start button (play view center): green at rest, inverts while pressed.
  inline void drawStart(uint16_t x, uint16_t y, bool pressed)
  {
    uint16_t cy = y + ui_geometry::BTN_H / 2;
    uint16_t fill = pressed ? ui_colors::TEXT : ui_colors::BTN_PRESSED;
    uint16_t glyph = pressed ? ui_colors::BTN_PRESSED : ui_colors::TEXT;
    lcd->fillRect(x, y, ui_geometry::BTN_W, ui_geometry::BTN_H, fill);
    lcd->drawRect(x, y, ui_geometry::BTN_W, ui_geometry::BTN_H, fill);
    lcd->fillTriangle(x + 20, cy - 14, x + 20, cy + 14, x + 38, cy, glyph);
    drawCentered("start", y + ui_geometry::BTN_H - 12, 1, glyph, fill, x + ui_geometry::BTN_W / 2);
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
    drawHeader();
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

  // ---- exit input (framework-owned while a mode runs) ----
  // Press filter for touchStream: the top-right corner belongs to the exit
  // button; touches starting there never reach the mode.
  static const TouchZone *exitZoneFilter(int16_t x, int16_t y)
  {
    return ui_geometry::EXIT_ZONE.contains(x, y) ? &ui_geometry::EXIT_ZONE : nullptr;
  }

  inline void pollBoot()
  {
    if (!modeRunning)
    {
      bootLowMs = 0;
      return;
    }
    uint32_t now = millis();
    if (digitalRead(ui_geometry::BOOT_PIN) == LOW)
    {
      if (bootLowMs == 0)
        bootLowMs = now;
      else if (now - bootLowMs >= ui_geometry::BOOT_CONFIRM_MS)
        exitRequest = true;
    }
    else
    {
      bootLowMs = 0;
    }
  }
};

Ui ui; // single definition (header-only project: main.cpp is the only TU)
