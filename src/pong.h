#pragma once
#include "arena.h"
#include "lcd.h"
#include "renderer.h"
#include "touch_stream.h"
#include <Arduino.h>

// pong — the first arena game (portrait pong: shared virtual field, your
// paddle on the bottom row, the opponent's on the top row; the back panel
// shows the field rotated 180°; action = powerhit pressed within a window
// around paddle contact).
//
// ┌─ OWNERSHIP (docs/interactive-modes.md, settled 2026-12-09) ────────────┐
// │ THIS FILE IS THE USER'S. Everything below the "the game" line is the  │
// │ real pong to write. What's here now is a SCAFFOLD so the arena flow   │
// │ (lobby → join → ready → game → win/void → standings → rematch) is     │
// │ testable end-to-end before the game exists: a placeholder that shows  │
// │ live controller events and awards seat 0 after PONG_SKELETON_WIN_MS.  │
// │ Delete freely — the seam (arena::enter / arena::tick / arena::leave / │
// │ arena::win / controllerStream) is frozen and will not move.           │
// └───────────────────────────────────────────────────────────────────────┘

extern Renderer renderer; // defined in main.cpp

namespace pong
{

// ---- the game (YOURS — replace everything between these markers) ----
constexpr uint32_t PONG_SKELETON_WIN_MS = 15000;
uint32_t gameMs = 0;

void gameStart()
{
  gameMs = 0;
  lcd->fillScreen(0x000000U);
}

void gameTick(float dt)
{
  gameMs += dt * 1000.0f;

  // Drain the controllers — the entire input surface pong will use.
  ButtonEvent e;
  while (controllerStream.next(e))
  {
    const char *b = e.button == Button::LEFT    ? "LEFT"
                    : e.button == Button::RIGHT ? "RIGHT"
                                                : "POWER";
    lcd->setTextSize(1);
    lcd->setTextColor(0x07FFU, 0x000000U);
    lcd->setCursor(6, 280);
    lcd->printf("seat %-5s %-5s %-4s      ", e.seat == arena::FRONT ? "front" : "back",
                b, e.kind == ButtonKind::Press ? "down" : "up");
  }

  // Wings glow faintly (drawing's treatment) — proves setChain works in the
  // arena context; the real game decides its own wing show.
  RgbColor wing(18, 18, 18);
  for (uint8_t x = 0; x < 40; x++)
  {
    renderer.setChain(x + 50, wing);
    renderer.setChain(x + 150, wing);
  }

  if (gameMs >= PONG_SKELETON_WIN_MS)
    arena::win(arena::FRONT); // PLACEHOLDER result so banner/standings run
}

void gameStop()
{
  // Park state (placeholder: nothing to park yet)
}
// ---- end of the user's section (placeholder) ----

// ---- mode plumbing (framework-shaped glue, identical for every game) ----
arena::ArenaGame game = {"pong", 60, gameStart, gameTick, gameStop};

inline void begin() { arena::enter(&game); }
inline void tick(TouchStream &ts, float dt) { (void)ts; arena::tick(dt); }
inline void end() { arena::leave(); }
} // namespace pong
