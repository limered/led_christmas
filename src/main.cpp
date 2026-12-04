// #include "Animations.h"
#include "animations1d.h"
#include "my_colors.h"
#include "config.h"

uint8_t fps = 30;
Renderer renderer(200, 1);

void setup()
{
  Serial.begin(115200);
  // Bounded wait: the old `while (!Serial);` would block forever on the
  // ESP32-S3's native USB until a terminal attaches.
  uint32_t serialWaitStart = millis();
  while (!Serial && millis() - serialWaitStart < 2000)
    ;

  Serial.println("[s3_lcd] booted - config ported from web form (Phase 2)");

  renderer.init();

  renderer.clear(black);
}

void loop()
{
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
    icing(&renderer);
    break;
  case 9:
    waves(&renderer);
    break;
  case 10:
    full_white_test(&renderer);
    break;
  default:
    // renderer.clear(red);
    strobo(&renderer);
    break;
  }


  fps = speed();
  renderer.render();
  delay(1000 / fps);
  renderer.framesSinceStart++;
  renderer.timeSinceStart += 1.0 / fps;

  useHsl = use_hsl();
  hueShiftSpeed = hue_shift_speed();
  ShiftHue();

  if(is_late()){
    renderer.saveMode = true;
  }
}
