#pragma once
#include <Arduino.h>
#include "touch_stream.h"
#include "renderer.h"
#include "my_colors.h"
#include "lcd.h"

// Drawing — interactive mode stub (Phase 6 step 1). THE FRAMEWORK (modes.h /
// ui.h / main.cpp) hands this contract over; everything inside the namespace
// is the drawing implementation, owned by the user.
//
// Contract (see modes.h): begin() on entry, tick(stream, dt) once per frame,
// end() on exit. The framework fade-clears the strip right before tick() and
// renders after it — redraw everything that should persist, every tick.
//
// v1 behavior (user design, settled 2026-12-09):
//   * finger position paints the 5x10 mirrored canvas — both panels show it
//   * a back buffer holds the drawing; every tick redraws it, so strokes stay
//     regardless of the fade slider
//   * stroke color = hueShiftColor at paint time: the hue shift drifts the
//     color while you draw and each cell freezes at the color it had. The
//     hue slider is the drift speed (0 = monochrome) — no color picker UI.
//   * deletion/erase UI: TODO — user-built (the top-right corner is reserved
//     for the framework's exit button; taps starting there never reach tick())
//   * wings: TODO — user-built via renderer.setChain over
//     layout::WING_R_START / layout::WING_L_START (the framework leaves them
//     to decay dark while a mode runs)
//
// Tunables marked BENCH: the LCD->canvas mapping orientation needs the panel
// serpentine re-check (MIGRATION.md §6) — flip constants until drawn cells
// land where the finger is, on both panels.

extern Renderer renderer; // defined in main.cpp

namespace drawing
{
  // ---- back buffer: the drawing survives mode switches until erased ----
  bool painted[layout::PANEL_W][layout::PANEL_H] = {};
  RgbColor cellColor[layout::PANEL_W][layout::PANEL_H];

  // ---- LCD -> canvas mapping (BENCH: verify orientation) ----
  inline int16_t cellX(int16_t lcdX)
  {
    return map(lcdX, 0, 171, 0, layout::PANEL_W - 1);
  }
  inline int16_t cellY(int16_t lcdY)
  {
    // LCD y runs down; the canvas y runs bottom->top (upright show)
    return layout::PANEL_H - 1 - map(lcdY, 0, 319, 0, layout::PANEL_H - 1);
  }

  // Redraw the whole buffer onto the mirrored canvas.
  inline void blit()
  {
    for (uint8_t x = 0; x < layout::PANEL_W; x++)
      for (uint8_t y = 0; y < layout::PANEL_H; y++)
        if (painted[x][y])
          renderer.setPixel(x, y, cellColor[x][y]);
  }

  inline void paint(int16_t cx, int16_t cy)
  {
    if (cx < 0 || cx >= layout::PANEL_W || cy < 0 || cy >= layout::PANEL_H)
      return;
    painted[cx][cy] = true;
    cellColor[cx][cy] = hueShiftColor; // frozen at paint time
    renderer.setPixel(cx, cy, cellColor[cx][cy]);
  }

  // ---- contract ----
  inline void begin()
  {
    // Take over the LCD: minimal control canvas for now (erase UI and
    // anything richer is the user's to add). The framework draws the exit
    // button on top after every tick.
    lcd->fillScreen(0x000000U);
    lcd->setTextSize(2);
    lcd->setTextColor(0xFFFF, 0x0000);
    lcd->setCursor(6, 6);
    lcd->print("drawing");
    lcd->setTextSize(1);
    lcd->setTextColor(0x4A69, 0x0000);
    lcd->setCursor(6, 300);
    lcd->print("draw with your finger");

    blit(); // re-entering with an old drawing? show it again
  }

  inline void tick(TouchStream &ts, float dt)
  {
    (void)dt;
    blit(); // persistence comes from the buffer, not the strip

    TouchEvent e;
    while (ts.next(e))
    {
      if (e.kind == TouchEventKind::Press || e.kind == TouchEventKind::Move)
        paint(cellX(e.x), cellY(e.y));
    }
  }

  inline void end()
  {
    // Keep the buffer: re-entering drawing resumes the picture. Clearing it
    // is the deletion mode's job (user-built).
  }
}
