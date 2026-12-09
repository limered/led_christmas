#pragma once
#include "lcd.h"
#include "my_colors.h"
#include "renderer.h"
#include "touch_stream.h"
#include <Arduino.h>

// Drawing — interactive mode (Phase 6 step 1), user-implemented and
// bench-finished 2026-12-09. THE FRAMEWORK (modes.h / ui.h / main.cpp) hands
// this contract over; everything inside the namespace is the drawing
// implementation, owned by the user.
//
// Contract (see modes.h): begin() on entry, tick(stream, dt) once per frame,
// end() on exit. The framework fade-clears the strip right before tick() and
// renders after it — redraw everything that should persist, every tick.
//
// Final behavior (bench-driven, 2026-12-09):
//   * finger position paints the 5x10 mirrored canvas — both panels show it
//   * a back buffer holds the drawing; every tick redraws it, so strokes stay
//     regardless of the fade slider. end() clears the buffer: leaving the
//     mode is the erase — no eraser UI (decision: keep the interaction
//     simple). The top-right corner stays reserved for the framework's exit
//     button; taps starting there never reach tick()
//   * stroke color pinned at touch start: each stroke takes hueShiftColor at
//     its press and freezes it for the whole stroke. The hue slider is the
//     drift speed between strokes (0 = monochrome) — no color picker UI
//   * wings glow faintly every tick: hueShiftColor at L = 0.1, written via
//     renderer.setChain over the wing chain ranges
//
// LCD->canvas mapping verified on the bench (2026-12-09): x inverted
// (the drawing mirrored without it), y upright.

extern Renderer renderer; // defined in main.cpp

namespace drawing {
// ---- back buffer: redrawn every tick, cleared on exit ----
bool painted[layout::PANEL_W][layout::PANEL_H] = {};
RgbColor cellColor[layout::PANEL_W][layout::PANEL_H];

// ---- LCD -> canvas mapping (bench-verified 2026-12-09: x needs the
// inversion — the drawing mirrored without it; y upright. Bands map over
// the exclusive size (172/320), NOT the last index: map() truncates, so an
// input max of 171/319 squeezes the extreme cell down to a single LCD
// pixel — the rightmost column only lit at lcdX == 171.) ----
inline int16_t cellX(int16_t lcdX) {
  return layout::PANEL_W - 1 - map(lcdX, 0, 172, 0, layout::PANEL_W);
}
inline int16_t cellY(int16_t lcdY) {
  // LCD y runs down; the canvas y runs bottom->top (upright show)
  return layout::PANEL_H - 1 - map(lcdY, 0, 320, 0, layout::PANEL_H);
}

// Redraw the whole buffer onto the mirrored canvas.
inline void blit() {
  for (uint8_t x = 0; x < layout::PANEL_W; x++)
    for (uint8_t y = 0; y < layout::PANEL_H; y++)
      if (painted[x][y])
        renderer.setPixel(x, y, cellColor[x][y]);
}

// Wings glow faintly (L 0.1) while drawing runs — but only the outer 40 of
// each wing's 50 px: the remaining 10 px are the wing BASE running down the
// body sides, and lighting them during drawing was distracting
// (intentional — not an off-by-ten bug).
void colorWings(){
  HslColor wingColor = hueShiftColor; 
  wingColor.L = 0.1f;
  for (uint8_t x = 0; x < 40; x++){
    renderer.setChain(x + 50, wingColor);
    renderer.setChain(x + 150, wingColor);
  }
}

inline void paint(int16_t cx, int16_t cy, HslColor color) {
  if (cx < 0 || cx >= layout::PANEL_W || cy < 0 || cy >= layout::PANEL_H)
    return;
  painted[cx][cy] = true;
  cellColor[cx][cy] = color; // frozen at paint start time
}

inline void clear() {
  for (uint8_t x = 0; x < layout::PANEL_W; x++)
    for (uint8_t y = 0; y < layout::PANEL_H; y++) {
      painted[x][y] = false;
      cellColor[x][y] = black;
    };
}

// ---- contract ----
inline void begin() {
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

auto color = black;
void tick(TouchStream &ts, float dt) {
  (void)dt;


  TouchEvent e;
  while (ts.next(e)) {
    if (e.kind == TouchEventKind::Press){
      color = hueShiftColor; // set the color on first touch
    }
    if (e.kind == TouchEventKind::Press || e.kind == TouchEventKind::Move)
      paint(cellX(e.x), cellY(e.y), color);
  }

  colorWings();

  blit(); // persistence comes from the buffer, not the strip
}

inline void end() {
  // clear buffer
  clear();
}
} // namespace drawing
