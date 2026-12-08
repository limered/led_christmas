#pragma once
#include <Arduino.h>

// Typed runtime configuration — replaces the web-form state machine from
// interface.h (kept in the repo as reference only, no longer compiled).
// Values mirror the original web-form defaults exactly; the touch UI (Phase 4)
// writes these instead of the old form. Phase 2 port: behavior-preserving.

struct Config {
  uint8_t speed = 30;          // fps 10..120 (old default string "60")
  float fade = 0.5f;           // clearDegradation 0.0..0.9
  float hueShiftSpeed = 0.01f; // hue speed 0.0..0.6
  bool useHsl = false; // "Special Mode" checkbox (old default "usehsl_" -> off)
  bool demo = true;    // "Demo Mode" on (old web-form default)
  bool late = true;    // save-mode cap ON by default — mitigation for the power
                       // glitch (§10)
  uint8_t animationIndex =
      0; // start mode: runner_front_to_back (was index 1 before runner dropped)
};

Config
    config; // single definition (header-only project: main.cpp is the only TU)

// Animation registry — names kept identical to interface.h (reference + future
// UI parity)
const char *animation_names[] = {"runner_front_to_back",
                                 "sparkler",
                                 "breather",
                                 "loading",
                                 "moving_dot",
                                 "conway",
                                 "runner_multi",
                                 "waves",
                                 "partyline",
                                 "runner_2d",
                                 "ants",
                                 "fire",
                                 "rain",
                                 "firework",
                                 "stacker",
                                 "linear_waves",
                                 "line_race",
                                 "color_wheel",
                                 "mandala",
                                 "tunnel",
                                 "tannenbaum",
                                 "star",
                                 "heart"};
const uint8_t animation_count = 23;

// Bench slots sit above the enumeration (UI and demo never pick them);
// derived from animation_count so keepers joining the list don't renumber
// them. Selected by setting config.animationIndex directly (temporary
// default in config.h).
const uint8_t bench_full_white = animation_count + 1;  // full-white draw test
const uint8_t bench_layout_test = animation_count + 2; // layout check
const uint8_t bench_proof = animation_count + 3; // current review candidate

// Same name/semantics as interface.h: index of the selected animation,
// or 255 (= default case in main.cpp -> strobo) for out-of-range values.
// 0..animation_count-1 = enumerated modes; the bench_* slots in config.h sit
// above the enumeration (full-white draw test, layout check, current 2D
// review proof) — demo and the UI never pick them.
uint8_t animation_index() {
  return config.animationIndex <= bench_proof ? config.animationIndex : 255;
}

// Getters — same names and semantics as interface.h so main.cpp ports 1:1.
uint8_t speed() {
  return config.speed
             ? config.speed
             : 30; // guard: speed 0 would make delay(1000/fps) undefined
}

float fade() { return config.fade; }

float hue_shift_speed() { return config.hueShiftSpeed; }

bool use_hsl() { return config.useHsl; }

bool is_demo() { return config.demo; }

bool is_late() { return config.late; }

// Demo mode random walk — ported from interface.h, semantics identical.
// One deliberate fix: pDemoAnimations started at 10 in interface.h, which read
// animation_names[10] out of bounds (undefined behavior) on the first switch;
// it now starts at 0 (runner).
uint8_t pDemoAnimations = 0;
float switchTimer = 0;
float switchTime = 15;

void progress_demo_switcher() {
  if (switchTimer > switchTime) {
    switchTimer = 0;
    config.speed = random(10, 30);
    config.fade = random(40, 90) / 100.0f;
    config.hueShiftSpeed = 0.01f;
    config.useHsl = random(4) < 1;
    pDemoAnimations = (pDemoAnimations + random(1, 4)) % animation_count;
    config.animationIndex = pDemoAnimations;
  } else {
    switchTimer += 1.0f / speed();
  }
}
