#include "animations1d.h"
#include "my_colors.h"
#include "config.h"
#include "touch.h"
#include "modes.h" // contract + registry (pulls drawing.h)
#include "ui.h"
#include "Animations.h"

uint8_t fps = 30;
// The 2D canvas: 5x10, mirrored to both panels (canvas decision 2026-12-07).
Renderer renderer(layout::PANEL_W, layout::PANEL_H);

// ---- mode state machine (Phase 6) ----
// Two run states: the animation loop (today's behavior, config-driven) and
// the active interactive mode (registry in modes.h). main owns the switch;
// ui owns the input and asks for transitions:
//   ui.playRequest  set by the play view's START -> startSelectedMode()
//   ui.exitRequest  set by the exit tap (top-right corner) or BOOT -> stopMode()
// Mode state is runtime-only: boot always lands on the animations page with
// animation index 0, and leaving a mode resumes the last animation.
bool inMode = false;
uint8_t activeMode = 0;
uint32_t lastModeTickMs = 0;

void startSelectedMode(uint8_t i)
{
  activeMode = i;
  inMode = true;
  lastModeTickMs = millis();
  modes[i].begin();
  ui.setModeRunning(true); // LCD handover + swallow the START touch tail
}

void stopMode()
{
  modes[activeMode].end();
  inMode = false;
  ui.setModeRunning(false); // redraws the play view
}

void setup()
{
  Serial.begin(115200);
  // Bounded wait: the old `while (!Serial);` would block forever on the
  // ESP32-S3's native USB until a terminal attaches.
  uint32_t serialWaitStart = millis();
  while (!Serial && millis() - serialWaitStart < 2000)
    ;

  Serial.println("[s3_lcd] booted - Phase 6: interactive modes (play view + drawing)");

  // BOOT button (GPIO0) reads as the hardware exit while a mode runs.
  pinMode(ui_geometry::BOOT_PIN, INPUT);

  // Touch reset happens before panel init; no reset line is touched after it.
  touch.preReset();
  lcdSetup();
  touch.begin();

  ui.begin();

  renderer.init();

  renderer.clear(black);

#ifdef ARENA_BENCH
  // Bench fast boot (env:s3_bench): straight into pong — rendering
  // iteration without the flick/START/join ceremony. Party firmware
  // (env:s3_lcd) never compiles this.
  for (uint8_t i = 0; i < mode_count; i++)
    if (strcmp(modes[i].name, "pong") == 0)
    {
      Serial.println("[bench] auto-start pong");
      startSelectedMode(i);
      break;
    }
#endif
}

void animationFrame();
void modeFrame();

void loop()
{
  if (inMode)
    modeFrame();
  else
    animationFrame();
}

// The animation path — byte-identical behavior to Phase 5 (ui.service polling
// kept the same; the play view lives on this path too, with the strip still
// running the current animation behind the menu).
void animationFrame()
{
  ui.service(); // poll touch / buttons; updates config.animationIndex

  if (ui.playRequest >= 0)
  {
    uint8_t i = (uint8_t)ui.playRequest;
    ui.playRequest = -1;
    startSelectedMode(i);
    return;
  }

  renderer.clearDegradation = fade();
  renderer.clear();

  if (is_demo())
  {
    progress_demo_switcher();
  }

  switch (animation_index())
  {
  case 0:
    runner_front_to_back(&renderer);
    break;
  case 1:
    sparkler(&renderer);
    break;
  case 2:
    breather(&renderer);
    break;
  case 3:
    loading(&renderer);
    break;
  case 4:
    moving_dot(&renderer);
    break;
  case 5:
    conway(&renderer);
    break;
  case 6:
    runner_multi(&renderer);
    break;
  case 7:
    waves(&renderer);
    break;
  case 8: // 2D: partyline — kept 2026-12-08, panels only (full-chain variant: later idea)
    PartyLine(&renderer);
    break;
  case 9: // 2D: runner_2d — kept 2026-12-08, panels only
    Runner(&renderer);
    break;
  case 10: // 2D: ants — kept 2026-12-08, spans both panels (setSpan)
    Ants(&renderer);
    break;
  case 11: // 2D: fire — kept 2026-12-08, mirrored canvas (tuned: orange ramp, tongues)
    Fire(&renderer);
    break;
  case 12: // 2D: rain — kept 2026-12-08, mirrored canvas (portrait port)
    RainOnMe(&renderer);
    break;
  case 13: // 2D: firework — kept 2026-12-08, span canvas (launches either panel)
    firework_budget = 255; // the arena banner show borrows a budget; restore
    Firework(&renderer);
    break;
  case 14: // 2D: stacker — kept 2026-12-08, mirrored canvas (portrait port)
    Stacker(&renderer);
    break;
  case 15: // 2D: linear_waves — kept 2026-12-08, mirrored canvas (portrait port)
    LinearWaves(&renderer);
    break;
  case 16: // 2D: line_race — kept 2026-12-08, mirrored canvas (portrait port)
    LineRace(&renderer);
    break;
  case 17: // 2D: color_wheel — kept 2026-12-08, mirrored canvas (portrait port)
    ColorWheel(&renderer);
    break;
  case 18: // 2D: mandala — kept 2026-12-08, renamed from Circle (portrait port)
    Circle(&renderer);
    break;
  case 19: // 2D: tunnel — kept 2026-12-08, mirrored canvas (portrait port)
    Tunnel(&renderer);
    break;
  case 20: // 2D: tannenbaum — kept 2026-12-08, re-authored 5x10 fir + lights
    Tannenbaum(&renderer);
    break;
  case 21: // 2D: star — kept 2026-12-08, user's three-sprite flipbook
    Star(&renderer);
    break;
  case 22: // 2D: heart — kept 2026-12-09, user's center-pulse rewrite
    BigHeart(&renderer);
    break;
  case bench_full_white: // bench: full-white draw test
    full_white_test(&renderer);
    break;
  case bench_layout_test: // bench: layout check
    layout_test(&renderer);
    break;
  case bench_proof: // slot free — 2D review complete; next proofs go here
    break;
  default:
    // renderer.clear(red);
    strobo(&renderer);
    break;
  }

  fps = speed();
  renderer.render();
  // Poll the touch UI while waiting out the frame delay, so taps are not
  // missed between animation frames (at 13 fps a frame is ~77 ms).
  uint32_t frameStart = millis();
  while (millis() - frameStart < 1000 / fps)
  {
    ui.service();
    delay(2);
  }
  renderer.framesSinceStart++;
  renderer.timeSinceStart += 1.0 / fps;

  useHsl = use_hsl();
  hueShiftSpeed = hue_shift_speed();
  ShiftHue();

  // saveMode follows the late flag every frame so un-checking "late" in the
  // settings view re-brightens the strip; the backlight follows the same flag
  // (dims to NIGHT_DUTY instead of full brightness).
  renderer.saveMode = is_late();
  backlight::apply(is_late());
}

// The interactive-mode path. Framework-owned parts, every frame: fade-clear
// before tick / render after, the late cap (saveMode + backlight), the exit
// button overlay, and the hue shift — only when the mode opted in. A mode
// that redraws its full picture every tick is immune to the fade (drawing's
// back buffer is); one that doesn't gets fade trails for free.
void modeFrame()
{
  const InteractiveMode &m = modes[activeMode];

  ui.service(); // polls at ~2 ms cadence overall; feeds touchStream
  if (ui.exitRequest)
  {
    ui.exitRequest = false;
    stopMode();
    return;
  }

  uint32_t now = millis();
  float dt = (now - lastModeTickMs) / 1000.0f;
  lastModeTickMs = now;

  renderer.clearDegradation = fade();
  renderer.clear();

  m.tick(touchStream, dt); // drains the touch events accumulated since last tick

  if (m.hueShift)
  {
    useHsl = use_hsl(); // globals the palette math reads (same as the animation path)
    hueShiftSpeed = hue_shift_speed();
    ShiftHue();
  }

  ui.drawExitOverlay(); // the mode cannot paint over the exit button

  renderer.render();

  renderer.saveMode = is_late();
  backlight::apply(is_late());

  // Poll the UI while waiting out the frame at the mode's rate, so taps are
  // not missed between ticks (same lesson as the animation path).
  uint32_t frameStart = millis();
  while (millis() - frameStart < 1000 / m.fps)
  {
    ui.service();
    delay(2);
  }

  renderer.framesSinceStart++;
  renderer.timeSinceStart += dt;
}
