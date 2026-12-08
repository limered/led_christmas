// #include "Animations.h"
#include "animations1d.h"
#include "my_colors.h"
#include "config.h"
#include "touch.h"
#include "ui.h"
#include "Animations.h"

uint8_t fps = 30;
// The 2D canvas: 5x10, mirrored to both panels (canvas decision 2026-12-07).
Renderer renderer(layout::PANEL_W, layout::PANEL_H);

void setup()
{
  Serial.begin(115200);
  // Bounded wait: the old `while (!Serial);` would block forever on the
  // ESP32-S3's native USB until a terminal attaches.
  uint32_t serialWaitStart = millis();
  while (!Serial && millis() - serialWaitStart < 2000)
    ;

  Serial.println("[s3_lcd] booted - Phase 5: touch UI in the animation loop, backlight PWM night mode");

  // Touch reset happens before panel init; no reset line is touched after it.
  touch.preReset();
  lcdSetup();
  touch.begin();

  ui.begin();

  renderer.init();

  renderer.clear(black);
}

void loop()
{
  ui.service(); // poll touch / buttons; updates config.animationIndex

  renderer.clearDegradation = fade();
  renderer.clear();

  if (is_demo()){
    progress_demo_switcher();
  }

  switch (animation_index())
  {
  case 0:
    runner(&renderer);
    break;
  case 1:
    runner_front_to_back(&renderer);
    break;
  case 2:
    sparkler(&renderer);
    break;
  case 3:
    breather(&renderer);
    break;
  case 4:
    loading(&renderer);
    break;
  case 5:
    moving_dot(&renderer);
    break;
  case 6:
    conway(&renderer);
    break;
  case 7:
    runner_multi(&renderer);
    break;
  case 8:
    waves(&renderer);
    break;
  case 9: // 2D: partyline — kept 2026-12-08, panels only (full-chain variant: later idea)
    PartyLine(&renderer);
    break;
  case 10: // 2D: runner_2d — kept 2026-12-08, panels only
    Runner(&renderer);
    break;
  case 11: // 2D: ants — kept 2026-12-08, spans both panels (setSpan)
    Ants(&renderer);
    break;
  case 12: // 2D: fire — kept 2026-12-08, mirrored canvas (tuned: orange ramp, tongues)
    Fire(&renderer);
    break;
  case 13: // 2D: rain — kept 2026-12-08, mirrored canvas (portrait port)
    RainOnMe(&renderer);
    break;
  case 14: // 2D: firework — kept 2026-12-08, span canvas (launches either panel)
    Firework(&renderer);
    break;
  case 15: // 2D: stacker — kept 2026-12-08, mirrored canvas (portrait port)
    Stacker(&renderer);
    break;
  case 16: // 2D: linear_waves — kept 2026-12-08, mirrored canvas (portrait port)
    LinearWaves(&renderer);
    break;
  case 17: // 2D: line_race — kept 2026-12-08, mirrored canvas (portrait port)
    LineRace(&renderer);
    break;
  case 18: // 2D: color_wheel — kept 2026-12-08, mirrored canvas (portrait port)
    ColorWheel(&renderer);
    break;
  case 19: // 2D: mandala — kept 2026-12-08, renamed from Circle (portrait port)
    Circle(&renderer);
    break;
  case 20: // 2D: tunnel — kept 2026-12-08, mirrored canvas (portrait port)
    Tunnel(&renderer);
    break;
  case 21: // 2D: tannenbaum — kept 2026-12-08, re-authored 5x10 fir + lights
    Tannenbaum(&renderer);
    break;
  case 22: // 2D: star — kept 2026-12-08, user's three-sprite flipbook
    Star(&renderer);
    break;
  case 23: // 2D: heart — kept 2026-12-09, user's center-pulse rewrite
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
