#pragma once
#include <Arduino.h>
#include "touch_stream.h"
#include "drawing.h"
#include "pong.h"

// Interactive-mode contract (Phase 6, settled 2026-12-09):
//
// Every interactive mode (drawing, games) implements three hooks and joins
// the registry below. main.cpp runs the active mode's frame loop; ui.h routes
// input. The framework clears the strip with the fade right before tick()
// and renders after it — a mode redraws what should persist each tick.
//
//   begin()            once on entry — init state, take over the LCD
//   tick(stream, dt)   once per frame at the mode's fps; drain touch events
//                      from the stream, drive the strip via `renderer`
//                      (extern below, defined in main.cpp), draw your own
//                      LCD screen. dt = real seconds since the last tick.
//   end()              once on exit — cleanup; state you keep survives until
//                      the mode is entered again
//
// Framework-owned, always on (no mode can opt out):
//   * the late cap: renderer.saveMode + backlight dimming follow config.late
//   * the exit button: top-right LCD corner — a clean tap there (or the BOOT
//     button) returns to the play view; its taps never reach tick()
//
// Per-mode knobs:
//   fps       frame pacing; touch stays polled at ~2 ms regardless
//   hueShift  opt in to ShiftHue() running while the mode is active — the
//             hue wheel advances and hueShiftColor drifts (drawing uses it
//             as its stroke-color cycler). Speed = the hue slider, so 0
//             freezes the color.
//
// Global params that keep applying: fade() and speed() drive the framework's
// clear/frame pacing exactly as in the animation path; a mode that redraws
// its full picture every tick is immune to them (drawing's back buffer is).
//
// Adding a game: write game.h against this contract, include it below, add
// a row to modes[] — it appears on the play view automatically.

extern Renderer renderer; // defined in main.cpp

struct InteractiveMode
{
  const char *name;
  uint8_t fps;   // frame rate while the mode runs
  bool hueShift; // run the global hue shift while active
  void (*begin)();
  void (*tick)(TouchStream &, float dt);
  void (*end)();
};

const InteractiveMode modes[] = {
    {"drawing", 30, true, drawing::begin, drawing::tick, drawing::end},
    {"pong", 60, false, pong::begin, pong::tick, pong::end},
    // next games join here (play view order = table order)
};
const uint8_t mode_count = sizeof(modes) / sizeof(modes[0]);
