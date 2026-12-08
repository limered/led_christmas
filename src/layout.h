#pragma once
#include <Arduino.h>

// Costume strip layout (MIGRATION.md §6/§9.5) — 200 px in chain order:
//
//   [0..49]    front screen  5x10, serpentine in columns: enters at the
//              bottom-right corner (pixel 1), runs 10 UP the right edge,
//              then 10 down / up / down / up across to the top-left (pixel 50)
//   [50..99]   right arm (wing)
//   [100..149] back screen   same pattern as the front, as seen facing the back
//   [150..199] left arm (wing)
//
// Pixel numbers above are 1-based as spoken; indices in code are 0-based.
//
// Orientation details still to confirm on the bench (the §9.5 wiring note):
// which corner of the back panel the chain actually enters, and which end of
// each wing holds its first pixel. The flat-color layout_test proves the
// region boundaries; re-verify the panel serpentine before any 2D content
// depends on it — this file is the only place that needs to change.
namespace layout
{
  constexpr uint16_t PIXEL_COUNT = 200;

  constexpr uint8_t PANEL_W = 5;  // columns, left->right as seen facing the panel
  constexpr uint8_t PANEL_H = 10; // rows, bottom->top
  constexpr uint8_t PANEL_PIXELS = PANEL_W * PANEL_H; // 50
  constexpr uint8_t WING_PIXELS = 50;

  constexpr uint16_t FRONT_START = 0;
  constexpr uint16_t WING_R_START = 50;
  constexpr uint16_t BACK_START = 100;
  constexpr uint16_t WING_L_START = 150;

  // Wrap-around span world (Renderer.setSpan): both panels side by side in
  // body-circumference order — sprites can cross the seam between them.
  constexpr uint8_t SPAN_W = PANEL_W * 2; // 10 columns

  // Physical index of a panel cell (panelStart = FRONT_START or BACK_START).
  // x: 0..4 left->right as seen facing the panel, y: 0..9 bottom->top.
  // Serpentine in columns: the chain enters bottom-right, first run goes UP,
  // so even columns (0, 2, 4) run bottom->top and odd ones top->bottom.
  inline uint16_t panelPixel(uint16_t panelStart, uint8_t x, uint8_t y)
  {
    uint8_t col = PANEL_W - 1 - x;                    // chain enters on the right
    uint8_t s = (col & 1) == 0 ? y : PANEL_H - 1 - y; // even col: bottom->top
    return panelStart + col * PANEL_H + s;
  }
}
