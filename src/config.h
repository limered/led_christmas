#pragma once
#include <Arduino.h>

// Typed runtime configuration — replaces the web-form state machine from
// interface.h (kept in the repo as reference only, no longer compiled).
// Values mirror the original web-form defaults exactly; the touch UI (Phase 4)
// writes these instead of the old form. Phase 2 port: behavior-preserving.

struct Config
{
  uint8_t speed = 60;            // fps 10..120 (old default string "60")
  float fade = 0.7f;             // clearDegradation 0.0..0.9
  float hueShiftSpeed = 0.01f;   // hue speed 0.0..0.6
  bool useHsl = false;           // "Special Mode" checkbox (old default "usehsl_" -> off)
  bool demo = true;              // "Demo Mode" on (old web-form default)
  bool late = false;              // 50 % save-mode cap engaged — 200 px bench strip on a powerbank
  uint8_t animationIndex = 9;    // "waves"
};

Config config; // single definition (header-only project: main.cpp is the only TU)

// Animation registry — names kept identical to interface.h (reference + future UI parity)
const char *animation_names[] = {
    "runner",
    "runner_front_to_back",
    "sparkler",
    "breather",
    "loading",
    "moving_dot",
    "conway",
    "runner_multi",
    "icing",
    "waves"};
const uint8_t animation_count = 10;

// Same name/semantics as interface.h: index of the selected animation,
// or 255 (= default case in main.cpp -> strobo) for out-of-range values.
// 10 = full-white draw test, 11 = layout check, 12 = 2D canvas proof
// (bench-only — deliberately not in animation_names, so demo never picks
// them; select by setting config.animationIndex directly, e.g. a temporary
// default in config.h).
uint8_t animation_index()
{
  return config.animationIndex <= 12 ? config.animationIndex : 255;
}

// Getters — same names and semantics as interface.h so main.cpp ports 1:1.
uint8_t speed()
{
  return config.speed ? config.speed : 30; // guard: speed 0 would make delay(1000/fps) undefined
}

float fade()
{
  return config.fade;
}

float hue_shift_speed()
{
  return config.hueShiftSpeed;
}

bool use_hsl()
{
  return config.useHsl;
}

bool is_demo()
{
  return config.demo;
}

bool is_late()
{
  return config.late;
}

// Demo mode random walk — ported from interface.h, semantics identical.
// One deliberate fix: pDemoAnimations started at 10 in interface.h, which read
// animation_names[10] out of bounds (undefined behavior) on the first switch;
// it now starts at 0 (runner).
uint8_t pDemoAnimations = 0;
float switchTimer = 0;
float switchTime = 15;

void progress_demo_switcher()
{
  if (switchTimer > switchTime)
  {
    switchTimer = 0;
    config.speed = random(10, 30);
    config.fade = random(40, 90) / 100.0f;
    config.hueShiftSpeed = 0.01f;
    config.useHsl = random(4) < 1;
    pDemoAnimations = (pDemoAnimations + random(1, 4)) % 10;
    config.animationIndex = pDemoAnimations;
  }
  else
  {
    switchTimer += 1.0f / speed();
  }
}
