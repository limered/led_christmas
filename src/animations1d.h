#include "Arduino.h"
#include "renderer.h"
#include "my_colors.h"

#pragma once

/**
 *
 * Singleline animations
 *
 */

// Runner — dropped 2026-12-09 (user): redundant with runner_front_to_back,
// runner_multi, runner_2d and ants.
uint8_t runner_position = 0; // shared with runner_front_to_back
uint8_t runner_direction = 1;
void runner_front_to_back(Renderer *renderer){

  renderer->setChain(runner_position, current_color());

  runner_position += runner_direction;
  if(runner_position >= pixelCount || runner_position <= 0){
    runner_direction *= -1;
    nextColor();
  }
}

// Sparkler
void sparkler(Renderer *renderer)
{
  if(useHsl)
    renderer->setChain(random(pixelCount), hueShiftColor);
  else
    renderer->setChain(random(pixelCount), white);
}


// Breather
float breather_strength = 0.0;
bool breather_color_switched = false;
void breather(Renderer *renderer)
{
  float sinVal = sin(renderer->timeSinceStart);
  breather_strength = sinVal * 0.5 + 0.5;

  HslColor color = current_color();
  color.L = breather_strength;
  renderer->clear(color);

  if(breather_strength < 0.005 && !breather_color_switched){
    nextColor();
    breather_color_switched = true;
  }
  if(breather_strength > 0.45){
    breather_color_switched = false;
  }
}


// Loading — rewritten 2026-12-09 (user): a full-suit load/unload sweep
// instead of the gingerbread zone loader (whose leg zones were empty and
// whose waist/button/arm offsets meant nothing on the duck). Phase one
// fills the chain 0 -> 199, phase two erases it 0 -> 199 again; the sweep
// color changes at each phase switch. "From 0" = the front screen's first
// pixel (bottom-right corner), along the chain through the right arm, the
// back screen, and out the left arm.
uint16_t loadingCursor = 0;    // chain index the sweep has reached
bool loadingUnloading = false; // false: filling, true: erasing

void loading(Renderer *renderer)
{
  if (!loadingUnloading)
  {
    // fill sweep: everything up to and including the cursor is lit
    for (uint16_t i = 0; i <= loadingCursor && i < pixelCount; i++)
      renderer->setChain(i, current_color());
  }
  else
  {
    // erase sweep: everything up to the cursor is dark, the rest stays lit
    // (the tail is redrawn every frame because clear() fades the buffer)
    for (uint16_t i = loadingCursor; i < pixelCount; i++)
      renderer->setChain(i, current_color());
    for (uint16_t i = 0; i < loadingCursor && i < pixelCount; i++)
      renderer->setChain(i, black);
  }

  loadingCursor++;
  if (loadingCursor >= pixelCount)
  {
    // Color changes only when the suit empties (user 2026-12-09): the
    // fully-lit erasing phase keeps the fill's color.
    bool finishedErasing = loadingUnloading;
    loadingCursor = 0;
    loadingUnloading = !loadingUnloading;
    if (finishedErasing)
      nextColor();
  }
}

// moving dot
uint8_t dot_position = 0;
void moving_dot(Renderer *renderer)
{
  uint8_t move_command = random(3);
  uint8_t direction = move_command == 0 ? -1 : move_command == 2 ? 1 : 0;

  uint8_t turbo = random(5);
  if(random(40) == 1){
    nextColor();
  }

  dot_position = dot_position + direction * (turbo == 1 ? 3 : 1);
  if(dot_position > pixelCount - 1){
    dot_position = 0;
  }
  if(dot_position < 0){
    dot_position = pixelCount - 1;
  }
  renderer->setChain(dot_position, current_color());
}


// conway
uint8_t conway_positions[pixelCount] = {0};
uint8_t conway_buffer[pixelCount] = {0};
uint8_t conway_iterations = 0;

void conway_init(Renderer *renderer){
  for(uint8_t i = 0; i < pixelCount; i++){
    conway_positions[i] = random(2);
  }
}

uint8_t get_cell(int index){
  // Correct circular indexing. The old version read past the 45-entry arrays at
  // the right edge and mapped the left-edge underflow (255) to the wrong cell;
  // modulo wrapping fixes both without changing the visual style.
  index = ((index % pixelCount) + pixelCount) % pixelCount;
  return conway_positions[index];
}

uint8_t calculate_alive(uint8_t index){
  auto c = get_cell(index - 1) + get_cell(index + 1) + get_cell(index - 2) + get_cell(index + 2);
  if(get_cell(index) == 1){
    return c == 4 || c == 2 ? 1 : 0;
  }else{
    return c == 2 || c == 3 ? 1 : 0;
  }
}

void conway(Renderer *renderer){
  if(renderer->framesSinceStart % 5 != 0){
    for(uint8_t i = 0; i < pixelCount; i++){
      if(conway_positions[i] == 1){
        renderer->setChain(i, current_color());
      }
    }
    return;
  }
  conway_iterations++;
  bool still_alive = false;
  for(uint8_t i = 0; i < pixelCount; i++){
    conway_buffer[i] = calculate_alive(i);
    still_alive = still_alive || conway_buffer[i] == 1;
  }
  bool changes = false;
  for(uint8_t i = 0; i < pixelCount; i++){
    changes = changes || conway_positions[i] != conway_buffer[i];
    conway_positions[i] = conway_buffer[i];
    if(conway_positions[i] == 1){
      renderer->setChain(i, current_color());
    }
    conway_buffer[i] = 0;
  }
  if(!still_alive || !changes || conway_iterations > 60){
    conway_iterations = 0;
    conway_init(renderer);
    nextColor();
  }
}

// runner multi — adapted 2026-12-08: zones are now the costume's four
// regions from layout.h (one dot per region → whole costume lit), replacing
// the gingerbread zone table whose zero-length leg zones parked a static dot
// at chain 0. All zones are 50 px, so each dot advances on its own frame
// cadence (1/2/3/5) to keep the original's independent rhythms.
const uint16_t runnerZoneStart[4] = {
    layout::FRONT_START, layout::WING_R_START, layout::BACK_START, layout::WING_L_START};
const uint16_t runnerZoneLen[4] = {
    layout::PANEL_PIXELS, layout::WING_PIXELS, layout::PANEL_PIXELS, layout::WING_PIXELS};
const uint8_t runnerZoneAdvance[4] = {1, 2, 3, 5}; // advance every k-th frame
uint16_t runnerZonePos[4] = {0, 0, 0, 0};

void runner_multi(Renderer *renderer)
{
  for (uint8_t i = 0; i < 4; i++)
  {
    if (renderer->framesSinceStart % runnerZoneAdvance[i] == 0)
      runnerZonePos[i] = (runnerZonePos[i] + 1) % runnerZoneLen[i];
    auto color_id = (pColors + i) % 6;
    renderer->setChain(runnerZoneStart[i] + runnerZonePos[i], colors[color_id]);
  }

  if(random(30) == 1){
    nextColor();
  }
}

// rudolph
void rudolph(Renderer *renderer)
{
  renderer->setChain(36, red);
  renderer->setChain(37, red);
}

// icing — dropped 2026-12-08 (review): a full-bright strip flood makes no
// sense on the duck, and its power draw was the reliable trigger for the
// spurious settings-open glitch (§10 known bug).

// waves
float wave_coord = 0;
void waves(Renderer *renderer)
{
  wave_coord += 0.1;
  for(uint8_t i = 0; i < pixelCount; i++){
    float y = sin(i * 0.1 + wave_coord) * 0.5 + 0.5;
    renderer->setChain(i, HslColor(y, 1.0, 0.5));
  }
}

// strobo
void strobo(Renderer *renderer)
{
  if(renderer->framesSinceStart % 5 == 0){
    renderer->clear(current_color());
  }else{
    renderer->clear(black);
  }

  if(random(60) == 1){
    nextColor();
  }
}

// white draw test (bench): constant white at a set level for power/wiring tests.
// 255 ≈ 12 A demand at 200 px; 191 = 75 % ≈ 9 A. The supply self-limits via voltage
// sag — the visible channel dropout maps the rail voltage along the strip
// (blue dies first ≈ 3.5 V, then green ≈ 3.3 V, red survives everywhere).
// Select with config.animationIndex = bench_full_white (config.h constant).
static const uint8_t draw_test_level = 255;  // 255 = full-draw worst case (≈ 12 A at 200 px)
void full_white_test(Renderer *renderer)
{
  renderer->clear(RgbColor(draw_test_level, draw_test_level, draw_test_level));
}

// Layout check (bench): paints the four costume regions in four palette
// colors so the physical mapping can be verified at a glance —
// front screen green (px 1-50), right arm red (51-100), back screen blue
// (101-150), left arm yellow (151-200). Flat fills: this proves the region
// boundaries in chain order, not the serpentine INSIDE a panel (that needs a
// coordinate/gradient test before 2D content). Select with
// config.animationIndex = bench_layout_test (config.h constant).
void layout_test(Renderer *renderer)
{
  for (uint16_t i = 0; i < layout::PANEL_PIXELS; i++)
    renderer->setChain(layout::FRONT_START + i, green);
  for (uint16_t i = 0; i < layout::WING_PIXELS; i++)
    renderer->setChain(layout::WING_R_START + i, red);
  for (uint16_t i = 0; i < layout::PANEL_PIXELS; i++)
    renderer->setChain(layout::BACK_START + i, blue);
  for (uint16_t i = 0; i < layout::WING_PIXELS; i++)
    renderer->setChain(layout::WING_L_START + i, yellow);
}