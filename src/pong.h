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

namespace pong {
struct Paddle {
  uint8_t seat;
  uint8_t x;
  uint8_t y;
  float width = 1.5f;
  uint8_t has_hit = 0;
  float power_time = 0.0;

  Paddle(uint8_t s) {
    seat = s;
    if (s == 0) {
      y = 0;
    } else {
      y = layout::PANEL_H - 1;
    }
  }
};

struct Ball {
  Vec2 pos;
  Vec2 dir;
  float speed = 4.0f;
  float freeze = 0;
};

struct Field {
  float w;
  float h;
};

struct Score {
  uint8_t front = 0;
  uint8_t back = 0;
  uint8_t winner_score = 5;
};

RgbColor backbuffer[layout::PANEL_W][layout::PANEL_H];

// ---- the game (YOURS — replace everything between these markers) ----
constexpr uint32_t PONG_SKELETON_WIN_MS = 15000;
uint32_t gameMs = 0;

Paddle front_paddle = Paddle(arena::FRONT);
Paddle back_paddle = Paddle(arena::BACK);
Ball ball;
Field field;
Score score;

// HELPERS
// Blit the shared field to BOTH panels — front upright, back rotated 180°:
// field (x, y) -> front span (x, y); back span (SPAN_W-1-x, PANEL_H-1-y).
// The rotation puts the back player's paddle (field TOP row) at the BOTTOM
// of their view and mirrors left/right, so the field is drawn once and each
// player reads it their own way.
inline void blit() {
  for (uint8_t x = 0; x < layout::PANEL_W; x++)
    for (uint8_t y = 0; y < layout::PANEL_H; y++) {
      RgbColor col = backbuffer[x][y];
      renderer.setSpan(x, y, col);             // front, upright
      renderer.setSpan(layout::SPAN_W - 1 - x, // back, 180° turned
                       layout::PANEL_H - 1 - y, col);
      backbuffer[x][y] = black;
    }
}

inline int8_t clamp(int8_t n, int8_t l, int8_t r) { return max(min(n, r), l); }

void spawn_ball() {
  ball.pos = Vec2(2, 4);
  long r = random(2);
  ball.dir = r < 1 ? ball.pos - Vec2(front_paddle.x, front_paddle.y)
                   : ball.pos - Vec2(back_paddle.x, back_paddle.y);
  ball.dir.Normalize();
  ball.freeze = 1.0f;
  ball.speed = 4.0f;
}

// ANIMATION
inline void move_paddle(Paddle *p, Button b) {
  if (b == Button::LEFT) {
    p->x += 1;
  } else if (b == Button::RIGHT) {
    p->x -= 1;
  }
  p->x = clamp(p->x, 0, layout::PANEL_W - 1);
}

void animate(float dt) {
  ButtonEvent e;
  bool front_power = false;
  bool back_power = false;
  while (controllerStream.next(e)) {
    if (e.kind == ButtonKind::Release) {
      continue;
    }
    if (e.seat == arena::FRONT) {
      move_paddle(&front_paddle, e.button);
      if (e.button == Button::ACTION) {
        front_paddle.power_time = 0.2f;
      }
    }
    if (e.seat == arena::BACK) {
      if (e.button == Button::LEFT){
        move_paddle(&back_paddle, Button::RIGHT);
      }else if (e.button == Button::RIGHT){
        move_paddle(&back_paddle, Button::LEFT);
      }
      if (e.button == Button::ACTION){
        back_paddle.power_time = 0.2f;
      }
    }
  }

  // animate ball
  if (ball.freeze <= 0) {
    ball.pos += ball.dir * ball.speed * dt;
  }
  ball.freeze -= dt;

  if (ball.pos.x < 0) {
    ball.pos.x = 0;
    ball.dir.x = -ball.dir.x;
  }
  if (ball.pos.x > layout::PANEL_W - 1) {
    ball.pos.x = layout::PANEL_W - 1;
    ball.dir.x = -ball.dir.x;
  }

  Vec2 front_p_to_b = ball.pos - Vec2(front_paddle.x, front_paddle.y);
  Vec2 back_p_to_b = ball.pos - Vec2(back_paddle.x, back_paddle.y);
  if (front_p_to_b.Len() < front_paddle.width) {
    front_p_to_b.y = front_p_to_b.y > 0 ? front_p_to_b.y : -front_p_to_b.y;
    ball.dir = front_p_to_b;
    ball.dir.Normalize();
    front_paddle.has_hit = 5;
    if (front_paddle.power_time > 0) {
      ball.dir *= 5.0f;
      front_paddle.has_hit = 15;
      front_paddle.power_time = 0;
    }
  };
  if (back_p_to_b.Len() < back_paddle.width) {
    back_p_to_b.y = back_p_to_b.y < 0 ? back_p_to_b.y : -back_p_to_b.y;
    ball.dir = back_p_to_b;
    ball.dir.Normalize();
    back_paddle.has_hit = 5;
    if (back_paddle.power_time > 0) {
      ball.dir *= 5.0f;
      back_paddle.has_hit = 15;
      back_paddle.power_time = 0;
    }
  };

  front_paddle.power_time -= dt;
  back_paddle.power_time -= dt;

  if (ball.pos.y < 0) {
    spawn_ball();
    score.front += 1;
    arena::publishScore(score.front, score.back); // phones show the score
  }
  if (ball.pos.y > layout::PANEL_H - 1) {
    spawn_ball();
    score.back += 1;
    arena::publishScore(score.front, score.back); // phones show the score
  }

  ball.speed += dt * 0.2;
}

// RENDERING
inline void render() {

  backbuffer[front_paddle.x][front_paddle.y] =
      front_paddle.has_hit > 0 ? blue : yellow;
  front_paddle.has_hit =
      clamp(front_paddle.has_hit, 0, front_paddle.has_hit - 1);

  backbuffer[back_paddle.x][back_paddle.y] =
      back_paddle.has_hit > 0 ? blue : yellow;
  back_paddle.has_hit = clamp(back_paddle.has_hit, 0, back_paddle.has_hit - 1);

  // draw ball
  backbuffer[int(ball.pos.x)][int(ball.pos.y)] =
      ball.freeze > 0 ? magenta : red;
}

void gameStart() {
  config.fade = 0.9f;
  score.front = 0;
  score.back = 0;
  arena::publishScore(score.front, score.back); // phones start at 0:0

  gameMs = 0;
  lcd->fillScreen(0x000000U);

  spawn_ball();
}

void gameTick(float dt) {
  gameMs += dt * 1000.0f;

  animate(dt);
  render();

  RgbColor wing(18, 18, 18);
  for (uint8_t x = 0; x < 40; x++) {
    renderer.setChain(x + 50, wing);
    renderer.setChain(x + 150, wing);
  }

  blit();

  if (score.front >= score.winner_score){
    arena::win(arena::FRONT);
  }
  if (score.back >= score.winner_score){
    arena::win(arena::BACK);
  }
  // if (gameMs >= PONG_SKELETON_WIN_MS)
  //   arena::win(arena::FRONT); // PLACEHOLDER result so banner/standings run
}

void gameStop() {
  // Park state (placeholder: nothing to park yet)
}
// ---- end of the user's section (placeholder) ----

// ---- mode plumbing (framework-shaped glue, identical for every game) ----
arena::ArenaGame game = {"pong", 60, gameStart, gameTick, gameStop};

inline void begin() { arena::enter(&game); }
inline void tick(TouchStream &ts, float dt) {
  (void)ts;
  arena::tick(dt);
}
inline void end() { arena::leave(); }
} // namespace pong
