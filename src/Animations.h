#pragma once
#include "Arduino.h"
#include "my_colors.h" // shared palette + nextColor/useHsl/hueShift — the UI drives these
#include "renderer.h"

// Shared
uint8_t posX = 0;
uint8_t posY = 0;

Coord vLine[8] = {Coord(0, 0), Coord(0, 1), Coord(0, 2), Coord(0, 3),
                  Coord(0, 4), Coord(0, 5), Coord(0, 6), Coord(0, 7)};

Coord hLine[25] = {
    Coord(0, 0),  Coord(1, 0),  Coord(2, 0),  Coord(3, 0),  Coord(4, 0),
    Coord(5, 0),  Coord(6, 0),  Coord(7, 0),  Coord(8, 0),  Coord(9, 0),
    Coord(10, 0), Coord(11, 0), Coord(12, 0), Coord(13, 0), Coord(14, 0),
    Coord(15, 0), Coord(16, 0), Coord(17, 0), Coord(18, 0), Coord(19, 0),
    Coord(20, 0), Coord(21, 0), Coord(22, 0), Coord(23, 0), Coord(24, 0)};

///////////////////
// Color (shared)
//////////////////
// The palette (green/red/.../white at full level), colors[], nextColor(),
// hueShiftColor/hueShiftSpeed/useHsl/ShiftHue all come from my_colors.h —
// this library previously carried its own dimmer copy (maxC = 80), which
// collided with the shared one and ignored the UI's special/HSL toggle.
// Library-local color extras only (Sparkle's maxL went with its drop):
RgbColor darkGreen(0, 127, 0);

/////////////////////////////////
// PartyLine
////////////////////////////////
uint8_t lineMode = 0;
void nextLineMode() { lineMode = (lineMode + 1) % 4; }
void PartyLine(Renderer *renderer) {
  HslColor col = useHsl ? hueShiftColor : HslColor(colors[pColors]);
  if (lineMode == 0) {
    renderer->draw(hLine, renderer->frameWidth, Coord(0, posY), col);
    if (posY >= renderer->frameHeight - 1) {
      nextLineMode();
      nextColor();
    } else {
      posY++;
    }
  } else if (lineMode == 1) {
    renderer->draw(vLine, renderer->frameHeight, Coord(posX, 0), col);
    if (posX >= renderer->frameWidth - 1) {
      nextLineMode();
      nextColor();
    } else {
      posX++;
    }
  } else if (lineMode == 2) {
    renderer->draw(hLine, renderer->frameWidth, Coord(0, posY), col);
    if (posY <= 0) {
      nextLineMode();
      nextColor();
    } else {
      posY--;
    }
  } else if (lineMode == 3) {
    renderer->draw(vLine, renderer->frameHeight, Coord(posX, 0), col);
    if (posX <= 0) {
      nextLineMode();
      nextColor();
    } else {
      posX--;
    }
  }
};

////////////////////////////////
// Sparkle — dropped 2026-12-08 (review): duplicate of the 1D sparkler.
///////////////////////////////

//////////////////////////
// Runner
/////////////////////////

uint8_t runnerX1 = 0;
uint8_t runnerX2 = 0;
uint8_t runnerX3 = 0;
uint8_t runnerY = 0;

void Runner(Renderer *renderer) {
  auto col = useHsl ? hueShiftColor : colors[pColors];
  renderer->setPixel(runnerX1, runnerY, col);
  renderer->setPixel(runnerX2, runnerY, col);
  renderer->setPixel(runnerX3, runnerY, col);

  runnerY++;
  if (runnerY >= renderer->frameHeight) {
    runnerY = 0;
    runnerX1++;
    runnerX1 = runnerX1 % renderer->frameWidth;
    runnerX2 = (runnerX1 + 8) % renderer->frameWidth;
    runnerX3 = (runnerX1 + 17) % renderer->frameWidth;
    nextColor();
  }
}

////////////////////////////////////
// Ants
////////////////////////////////////
struct Ant {
  float x;
  float y;
  float dx;
  float dy;
  float ax;
  float ay;
  float speed;
  Ant(Coord p, Coord d, float s) {
    x = p.x;
    y = p.y;
    dx = d.x;
    dy = d.y;
    speed = s;
  };
};

Ant antA(Coord(2, 2), Coord(1, 0), 0.01f);
Ant antB(Coord(7, 2), Coord(0, 1), 0.05f);
Ant antC(Coord(7, 7), Coord(-1, 0), 0.04f);
Ant antD(Coord(2, 7), Coord(0, -1), 0.076f);

float Len(float x, float y) { return sqrtf(x * x + y * y); };
const float maxAntSpeed = 2.0f;
void UpdateAnt(Ant *ant, Renderer *renderer) {
  ant->x += ant->dx;
  ant->y += ant->dy;

  ant->dx += ant->ax * ant->speed;
  ant->dy += ant->ay * ant->speed;

  ant->dx = min(ant->dx, maxAntSpeed) * 0.8f;
  ant->dy = min(ant->dy, maxAntSpeed) * 0.8f;

  ant->ax = random(4.0f) - 2.0f;
  ant->ay = random(4.0f) - 2.0f;

  if (ant->x < 0) {
    ant->x = renderer->frameWidth * 2 - 1;
  }
  if (ant->y < 0) {
    ant->y = renderer->frameHeight - 1;
  }
  if (ant->x > renderer->frameWidth * 2) {
    ant->x = 0 + 1;
  }
  if (ant->y > renderer->frameHeight) {
    ant->y = 0 + 1;
  }
}

// Ants roam a wrap-around world spanning both panels (setSpan, 2026-12-08):
void Ants(Renderer *renderer) {

  UpdateAnt(&antA, renderer);
  UpdateAnt(&antB, renderer);
  UpdateAnt(&antC, renderer);
  UpdateAnt(&antD, renderer);

  renderer->setSpan(antA.x, antA.y, (useHsl) ? RgbColor(hueShiftColor) : red);
  renderer->setSpan(antB.x, antB.y, (useHsl) ? RgbColor(hueShiftColor) : green);
  renderer->setSpan(antC.x, antC.y, (useHsl) ? RgbColor(hueShiftColor) : blue);
  renderer->setSpan(antD.x, antD.y,
                    (useHsl) ? RgbColor(hueShiftColor) : yellow);
  renderer->setSpan(antA.x, antD.y, (useHsl) ? RgbColor(hueShiftColor) : cyan);
  renderer->setSpan(antB.x, antC.y,
                    (useHsl) ? RgbColor(hueShiftColor) : magenta);
}

//////////////////////////
// Rain
//////////////////////////
// Rain — ported 2026-12-08 to the 5x10 mirrored canvas: drops fall DOWN
// now (one per column, y marching 9 -> 0, respawning at the top). Same
// idea otherwise: one random drop steps per frame, so columns fall at
// independent random speeds. 10 = off-panel sentinel.
uint8_t rainYs[layout::PANEL_W] = {10, 10, 10, 10, 10};

void RainOnMe(Renderer *renderer) {
  uint8_t p = random(renderer->frameWidth);
  rainYs[p] = rainYs[p] - 1 < 0 ? 10 : rainYs[p] - 1;
  HslColor col(white);
  for (uint8_t i = 0; i < renderer->frameWidth; i++) {
    if (rainYs[i] < 10) {
      if (useHsl) {
        col = HslColor(hueShiftColor);
        col.H += i / 50.0f;
      }
      renderer->setPixel(i, rainYs[i], col);
    }
  }
}

////////////////////////
// Feuerwerk
// Feuerwerk — ported 2026-12-08 to the portrait canvas: the projectile
// launches UP from a random bottom column and explodes into the expanding
// ring; the radius-2 sprite already fits the 5-wide panel. Draws go
// through setSpan/drawSpan: a launch lights ONE panel — front or back by
// random — instead of mirroring (2026-12-08, user choice).
////////////////////////

Coord firework_circle[] = {Coord(-1, 2),  Coord(0, 2),  Coord(1, 2),
                           Coord(-2, 1),  Coord(-2, 0), Coord(-2, -1),
                           Coord(2, 1),   Coord(2, 0),  Coord(2, -1),
                           Coord(-1, -2), Coord(0, -2), Coord(1, -2)};

Coord firework_coord(5, 0);
uint8_t mode = 0;
uint8_t trail_duration = 5;
float fire_animation_delta;

// Launch budget: 255 = unlimited (the animation path never touches it). The
// arena's winner-banner show sets a small count and re-arms each scheduled
// launch — after the budget runs out the state machine idles (mode 2)
// instead of auto-relaunching.
uint8_t firework_budget = 255;

void GoToMode0() {
  if (firework_budget == 0) {
    mode = 2; // show over — idle until the next scheduled launch
    return;
  }
  if (firework_budget != 255)
    firework_budget--;
  mode = 0;
  firework_coord.x = random(layout::SPAN_W); // launch column: either panel
  firework_coord.y = 0;
  trail_duration = random(7) + 2; // explode between rows 2..8
  nextColor();
}

float firework_scale_t = 0.0;
float firework_scale_delta = 0.1;
float firework_rotation = 0.0;
float firework_scale_size = 1.1;
float firework_scale_mod_x = 1.0;
float firework_scale_mod_y = 1.0;

void GoToMode1() {
  mode = 1;
  firework_scale_t = 0;
  firework_scale_delta = random(10) + 20;
  firework_scale_delta = float(1.0) / firework_scale_delta;
  firework_rotation = (random(360) / 180.0) * PI;
  firework_scale_size = (random(6) + 9) * 0.1;
  firework_scale_mod_x = (6 + random(8)) * 0.1;
  firework_scale_mod_y = (6 + random(8)) * 0.1;
}

void Firework(Renderer *renderer) {
  if (mode == 2)
    return; // idle — between/before banner-show launches
  if (mode == 0) {
    // rise from the launch column: y marches up, explode at trail_duration
    int newY = (firework_coord.y + 1) > 9 ? 0 : firework_coord.y + 1;
    firework_coord.y = newY;

    renderer->setSpan(firework_coord.x, firework_coord.y, white);
    if (newY >= trail_duration) {
      GoToMode1();
    }
  } else if (mode == 1) {
    firework_scale_t += firework_scale_delta;
    float t = firework_scale_size - powf(1.0 - firework_scale_t, 5);

    RgbColor col =
        (useHsl) ? RgbColor(hueShiftColor) : RgbColor(colors[pColors]);
    col = col.Dim(255 * (firework_scale_size - t));

    renderer->drawSpan(firework_circle, 12, firework_coord, col,
                       t * firework_scale_mod_x, t * firework_scale_mod_y,
                       firework_rotation);

    if (firework_scale_t > 1.0) {
      GoToMode0();
    }
  }
}

////////////////////////////////
// Color Wheel
////////////////////////////////

// Color Wheel — ported 2026-12-08 to the portrait canvas: five rotating
// rays from the panel center; rays shortened to fit the 5-wide panel
// (horizontal rays clip at the edges, vertical ones span most of the
// height). Also fixes the original's draw(wheelLine, 13, ...) reading
// one entry past the 12-entry array.
Coord wheelLine[] = {Coord(0, 0), Coord(1, 0), Coord(2, 0), Coord(3, 0)};

float numRays = 5.0;
float rotationSpeed = 0.1;
float angleStep = 2 * PI / numRays;
Coord center = Coord(2, 7); // user: center ~3-4 px higher than the middle

void ColorWheel(Renderer *renderer) {
  float animationStart =
      fmodf(renderer->framesSinceStart * rotationSpeed, 2 * PI);

  for (int i = 0; i < numRays; i++) {
    float angle = i * angleStep;
    float animationAngle = fmodf(animationStart + angle, 2 * PI);

    HslColor color = HslColor(colors[i]);
    if (useHsl) {
      color.H += hueShiftColor.H;
    }

    renderer->draw(wheelLine, 4, center, color, 1, 1, animationAngle);
  }
}

////////////////////////////////
// Stacker
////////////////////////////////

Coord horizontalLine[] = {
    Coord(0, 0), Coord(0, 1), Coord(0, 2), Coord(0, 3),
    Coord(0, 4), Coord(0, 5), Coord(0, 6), Coord(0, 7),
};

// Stacker — ported 2026-12-08 to the portrait canvas: rows stack UP from
// the bottom while the moving piece falls from the top row; when it
// reaches the stack it locks in and a new piece drops. The horizontalLine
// above stays for the not-yet-ported LinearWaves/LineRace.
Coord stackPiece[] = {
    Coord(0, 0), Coord(1, 0), Coord(2, 0), Coord(3, 0), Coord(4, 0),
};

HslColor stackColors[layout::PANEL_H];

size_t stackHeight = 0;
size_t stackAnimationPos = layout::PANEL_H - 1;
size_t stackColorPointer = 0;

void Stacker(Renderer *renderer) {
  for (size_t i = 0; i < stackHeight; i++) {
    if (useHsl) {
      renderer->draw(stackPiece, layout::PANEL_W, Coord(0, i), stackColors[i]);
    } else {
      renderer->draw(stackPiece, layout::PANEL_W, Coord(0, i),
                     colors[stackColorPointer]);
    }
  }

  if (useHsl) {
    renderer->draw(stackPiece, layout::PANEL_W, Coord(0, stackAnimationPos--),
                   stackColors[stackHeight]);
  } else {
    renderer->draw(stackPiece, layout::PANEL_W, Coord(0, stackAnimationPos--),
                   colors[stackColorPointer]);
  }

  if (stackAnimationPos <= stackHeight) {
    stackAnimationPos = layout::PANEL_H - 1;
    stackHeight++;
    if (stackHeight > layout::PANEL_H - 1) {
      stackHeight = 0;
      stackColorPointer = (stackColorPointer + 1) % 6;
    } else {
      stackColors[stackHeight] = hueShiftColor;
    }
  }
}

////////////////////////////////
// Linear Waves
////////////////////////////////

// Linear Waves — ported 2026-12-08 to the portrait canvas: a wall of
// full-width rows (stackPiece) with a dark band sweeping DOWN, instead
// of vertical lines with a gap sweeping right. Same rhythm otherwise:
// the wall goes fully lit briefly when the band exits at the bottom,
// then the band re-enters at the top; the wall color drifts to the hue
// wheel after a few sweeps.

float waveCoord = 13;
size_t waveColorCounter = 0;
HslColor currentWaveColor = blue;

void LinearWaves(Renderer *renderer) {
  for (uint8_t i = 0; i < renderer->frameHeight; i++) {
    auto color = useHsl ? hueShiftColor : currentWaveColor;
    int absolute = int(waveCoord - i);
    if (absolute <= 4 && absolute >= 0) {
      continue;
    }

    renderer->draw(stackPiece, layout::PANEL_W, Coord(0, i), color);
  }

  waveCoord -= 0.5;
  if (waveCoord < -5) {
    waveCoord = 13;

    if (waveColorCounter++ > 2) {
      waveColorCounter = 0;
      currentWaveColor = hueShiftColor;
    }
  }
}

////////////////////////////////
// Fire
////////////////////////////////

// Fire — ported 2026-12-08 to the 5x10 mirrored canvas: flames burn UP now
// (x = column, y = flame height), canvas-wide column count, sparks capped
// at the panel top. Composition: flames fill the lower rows, embers rise
// into the top rows.
size_t firePositions[layout::PANEL_W] = {0};
size_t sparkPositions[layout::PANEL_W] = {0};

void Fire(Renderer *renderer) {
  float baseHue = useHsl ? hueShiftColor.H : 0.0;
  float hueDelta = useHsl ? 90.0 : 45.0; // 45: the body top reaches a clear
                                         // orange; embers continue the ramp

  // randomize flame heights and draw (x = column, y = flame height)
  for (uint8_t i = 0; i < renderer->frameWidth; i++) {
    firePositions[i] = random(4) + 1; // flame body: rows 1..4 of 10
    for (uint8_t j = 0; j <= firePositions[i]; j++) {
      HslColor color = HslColor(red);
      color.H = baseHue + ((hueDelta * (j / 10.0)) / 360.0);
      renderer->setPixel(i, j, color);
    }

    // jagged tips: some columns lick a dim, increasingly orange tongue
    // above the body; the frame fade turns repeated hits into flicker
    if (random(5) < 2) {
      uint8_t tongue = random(3) + 1; // 1..3 rows above the body tip
      for (uint8_t k = 1; k <= tongue; k++) {
        uint8_t row = firePositions[i] + k;
        if (row >= renderer->frameHeight)
          break;
        HslColor t = HslColor(red);
        t.H = baseHue + ((hueDelta * (row / 10.0)) / 360.0);
        t.L = 0.5f - k * 0.12f; // dims as it rises
        renderer->setPixel(i, row, t);
      }
    }
  }

  // add sparks above the tallest flame
  if (random(20) == 1) {
    uint8_t maxHeight = 0;
    uint8_t coord = 0;
    for (uint8_t i = 0; i < renderer->frameWidth; i++) {
      if (firePositions[i] > maxHeight) {
        maxHeight = firePositions[i];
        coord = i;
      }
    }
    sparkPositions[coord] = maxHeight + 1;
  }

  // render rising sparks
  for (uint8_t i = 0; i < renderer->frameWidth; i++) {
    if (sparkPositions[i] == 0)
      continue;
    auto color = HslColor(red);
    // color.H = baseHue + ((hueDelta * (sparkPositions[i] / 10.0)) / 360.0); //
    // same ramp as the flames — the old (pos-10)/14 calibration underflowed
    // size_t below row 10
    renderer->setPixel(i, sparkPositions[i], color);
    if (random(5) == 1) {
      sparkPositions[i]++;
      if (random(15) == 1 || sparkPositions[i] >= renderer->frameHeight)
        sparkPositions[i] = 0;
    }
  }
}

////////////////////////////////
// Line Race
////////////////////////////////

// Line Race — ported 2026-12-08 to the portrait canvas: five columns,
// each with a comet racing DOWN its 10-row track at random speed (the
// original raced 4-tail streaks down 8-row lines). Heads start staggered
// near the top; tails trail above the falling heads.
Coord racePiece[] = {Coord(0, 0), Coord(0, -1), Coord(0, -2), Coord(0, -3),
                     Coord(0, -4)};

size_t lineRaceLines[layout::PANEL_W] = {9, 7, 5, 3, 1};

void LineRace(Renderer *renderer) {
  for (uint8_t i = 0; i < renderer->frameWidth; i++) {
    HslColor col = useHsl ? hueShiftColor : HslColor(colors[i % 6]);
    renderer->draw(racePiece, 5, Coord(i, lineRaceLines[i]), col);

    if (random(4) < 1)
      lineRaceLines[i] =
          (lineRaceLines[i] + layout::PANEL_H - 1) % layout::PANEL_H;
  }
}

////////////////////////////////
// Tannenbaum
////////////////////////////////
// Tannenbaum — re-authored 2026-12-08 for the 5x10 mirrored canvas (the
// original sprite was 10 wide): a layered fir with a trunk, plus two
// light strings drawn together — the old tree/lights function split
// produced one static image anyway. All light dots sit on tree pixels.
Coord tree[] = {// trunk
                Coord(2, 0), Coord(2, 1),
                // bottom tier
                Coord(0, 2), Coord(1, 2), Coord(2, 2), Coord(3, 2), Coord(4, 2),
                Coord(0, 3), Coord(1, 3), Coord(2, 3), Coord(3, 3), Coord(4, 3),
                // middle tier
                Coord(1, 4), Coord(2, 4), Coord(3, 4), Coord(0, 5), Coord(1, 5),
                Coord(2, 5), Coord(3, 5), Coord(4, 5),
                // upper tier
                Coord(1, 6), Coord(2, 6), Coord(3, 6), Coord(0, 7), Coord(1, 7),
                Coord(2, 7), Coord(3, 7), Coord(4, 7), Coord(1, 8), Coord(2, 8),
                Coord(3, 8),
                // tip
                Coord(2, 9)};
const uint8_t treeSize = sizeof(tree) / sizeof(tree[0]);

Coord lights[] = {Coord(2, 9), Coord(1, 8), Coord(0, 6),
                  Coord(2, 5), Coord(4, 4), Coord(2, 3)};
Coord lights2[] = {Coord(3, 8), Coord(3, 7), Coord(4, 6),
                   Coord(1, 4), Coord(3, 3), Coord(0, 2)};

void Tannenbaum(Renderer *renderer) {
  renderer->draw(tree, treeSize, Coord(0, 0), darkGreen);

  HslColor lineCol = useHsl ? hueShiftColor : HslColor(red);
  HslColor line2Col = useHsl ? hueShiftColor : HslColor(red);
  line2Col.H += 0.5;
  renderer->draw(lights, 6, Coord(0, 0), lineCol);
  renderer->draw(lights2, 6, Coord(0, 0), line2Col);
}

/////////////////////////
// Heart + HslBlock — dropped 2026-12-08 (review): the heart sprite reads
// odd at 5 px width and the bouncing movement earns nothing — user verdict.
/////////////////////////

/////////////////////////////
// BM Logo — dropped 2026-12-08 (review): a BMW emblem makes no sense on
// a goose — user verdict, unbenched.
/////////////////////////////

//////////////////////////////
// Star
//////////////////////////////

// Star — user rewrite 2026-12-08: three discrete sprites (full / mid /
// near-vertical) flipbook-stepped by floor(abs(sin)*4), each sprite's
// coords scaled by min(s, 1) for sub-step easing, with a per-pixel
// intensity pattern twinkling the yellow. Float scaling of a 9-wide
// sprite looked bad on the 5-wide screen — discrete frames replaced it.
/////////////////////////////

Coord small_star[] = {
    Coord(0, 2),   Coord(-1, 1),  Coord(0, 1),   Coord(1, 1),
    Coord(-2, 0),  Coord(-1, 0),  Coord(0, 0),   Coord(1, 0),
    Coord(2, 0),   Coord(-1, -1), Coord(0, -1),  Coord(1, -1),
    Coord(-1, -2), Coord(1, -2),  Coord(-2, -3), Coord(2, -3)};

Coord small_star_2[] = {
    Coord(0, 2),  Coord(0, 1),  Coord(0, 1),   Coord(0, 1),
    Coord(-1, 0), Coord(0, 0),  Coord(0, 0),   Coord(0, 0),
    Coord(1, 0),  Coord(0, -1), Coord(0, -1),  Coord(0, -1),
    Coord(0, -2), Coord(0, -2), Coord(-1, -3), Coord(1, -3)};

Coord small_star_3[] = {Coord(0, 2),  Coord(0, 1),  Coord(0, 1),  Coord(0, 1),
                        Coord(0, 0),  Coord(0, 0),  Coord(0, 0),  Coord(0, 0),
                        Coord(0, 0),  Coord(0, -1), Coord(0, -1), Coord(0, -1),
                        Coord(0, -2), Coord(0, -2), Coord(0, -3), Coord(0, -3)};

float intensity[] = {1.0, 0.1, 1.0, 0.1, 1.0, 1.0, 1.0, 1.0,
                     1.0, 0.1, 1.0, 0.1, 1.0, 1.0, 0.1, 0.1};

Coord star[] = {
    Coord(0, 8),  Coord(-1, 7), Coord(0, 7),  Coord(1, 7),  Coord(-1, 6),
    Coord(0, 6),  Coord(1, 6),  Coord(-2, 5), Coord(-1, 5), Coord(0, 5),
    Coord(1, 5),  Coord(2, 5),  Coord(-2, 4), Coord(-1, 4), Coord(0, 4),
    Coord(1, 4),  Coord(2, 4),  Coord(-2, 3), Coord(-1, 3), Coord(0, 3),
    Coord(1, 3),  Coord(2, 3),  Coord(-2, 2), Coord(-1, 2), Coord(0, 2),
    Coord(1, 2),  Coord(2, 2),  Coord(-2, 1), Coord(0, 1),  Coord(2, 1),
    Coord(-2, 0), Coord(0, 0),  Coord(2, 0)};
const uint8_t starSize = sizeof(small_star) / sizeof(small_star[0]);
Coord pos = Coord(2, 7);

void Star(Renderer *renderer) {
  float s = useHsl ? 3 : abs(sinf(renderer->framesSinceStart / 10.0f) * 4.0f);
  Coord *current_star = floor(s) <= 1.0   ? small_star_3
                        : floor(s) <= 2.0 ? small_star_2
                                          : small_star;
  for (uint8_t i = 0; i < starSize; i++) {
    auto x = current_star[i].x;
    auto y = current_star[i].y;
    auto star_col = RgbColor(yellow);
    star_col.R = intensity[i] * 255;
    star_col.G = intensity[i] * 255;
    renderer->setPixel(x + pos.x, y + pos.y, star_col);
  }
}

//////////////////////////////
// Big Heart
//////////////////////////////

// Big Heart — ported 2026-12-08 in the star's flipbook style (user: no
// float scaling on the small screen): two discrete heart sprites beat
// with the sin phase — small and full, red, centered on the panel.
Coord heart_pos = Coord(2, 7);

Coord dot[] = {Coord(0, 0)};

Coord heart_small[] = {Coord(0, 0), Coord(1, 0),  Coord(-1, 0),
                       Coord(1, 1), Coord(-1, 1), Coord(0, -1)};

Coord heart_full[] = {Coord(-1, 2),  Coord(1, 2),  Coord(-2, 1), Coord(-1, 1),
                      Coord(0, 1),   Coord(1, 1),  Coord(2, 1),  Coord(-2, 0),
                      Coord(-1, 0),  Coord(0, 0),  Coord(1, 0),  Coord(2, 0),
                      Coord(-1, -1), Coord(0, -1), Coord(1, -1), Coord(0, -2)};
const uint8_t heartFullSize = sizeof(heart_full) / sizeof(heart_full[0]);

void BigHeart(Renderer *renderer) {
  float s = floor(abs(sinf(renderer->framesSinceStart / 13.0f) * 5.0f));

  Coord *heart = s <= 1.0   ? dot
                 : s <= 2.0 ? dot
                 : s <= 3.0 ? heart_small
                            : heart_full;
  uint8_t n = s <= 1.0 ? 0 : s <= 2.0 ? 1 : s <= 3.0 ? 6 : heartFullSize;
  for (uint8_t i = 0; i < n; i++)
    renderer->setPixel(heart[i].x + heart_pos.x, heart[i].y + heart_pos.y, red);
}

////////////////////////////
// Circle — ported 2026-12-08 to the portrait canvas: the two rotating
// three-fold candy mandala needs no other change; its center moves to the
// panel middle (horizontal wings clip at the 5-wide edges).
Coord candy[] = {Coord(0, 0), Coord(0, 1), Coord(-1, 1), Coord(-1, 2),
                 Coord(0, 3), Coord(0, 4), Coord(1, 4)};

const float TAU = 2 * PI;
const float thirdTau = TAU * 0.33f;
const float sixthTau = thirdTau * 0.5f;
float sinThirdTau = sinf(thirdTau);
float cosThirdTau = cosf(thirdTau);

void Circle(Renderer *renderer) {
  Coord c(2, 4);
  float theta = ((renderer->framesSinceStart % 120) / 120.0f) * 6.29f;

  HslColor colA = useHsl ? hueShiftColor : HslColor(white);
  HslColor colB = useHsl ? hueShiftColor : HslColor(red);
  if (useHsl) {
    colB.H += 0.5f;
  }

  for (size_t i = 0; i < 7; i++) {
    auto rotX = candy[i].x * cosf(theta + sixthTau) -
                candy[i].y * sinf(theta + sixthTau);
    auto rotY = candy[i].x * sinf(theta + sixthTau) +
                candy[i].y * cosf(theta + sixthTau);
    renderer->setPixel(rotX + c.x, rotY + c.y, colA);

    auto rotX2 = rotX * cosThirdTau - rotY * sinThirdTau;
    auto rotY2 = rotX * sinThirdTau + rotY * cosThirdTau;
    renderer->setPixel(rotX2 + c.x, rotY2 + c.y, colA);

    rotX = rotX2 * cosThirdTau - rotY2 * sinThirdTau;
    rotY = rotX2 * sinThirdTau + rotY2 * cosThirdTau;
    renderer->setPixel(rotX + c.x, rotY + c.y, colA);
  }
  for (size_t i = 0; i < 7; i++) {
    auto rotX = candy[i].x * cosf(theta) - candy[i].y * sinf(theta);
    auto rotY = candy[i].x * sinf(theta) + candy[i].y * cosf(theta);
    renderer->setPixel(rotX + c.x, rotY + c.y, colB);

    auto rotX2 = rotX * cosThirdTau - rotY * sinThirdTau;
    auto rotY2 = rotX * sinThirdTau + rotY * cosThirdTau;
    renderer->setPixel(rotX2 + c.x, rotY2 + c.y, colB);

    rotX = rotX2 * cosThirdTau - rotY2 * sinThirdTau;
    rotY = rotX2 * sinThirdTau + rotY2 * cosThirdTau;
    renderer->setPixel(rotX + c.x, rotY + c.y, colB);
  }
}

///////////////////////
// Tunnel — ported 2026-12-08 to the portrait canvas: the zooming cross keeps
// its sprite and phase math; only the center moves to (2,5), so the vertical
// arms span the full panel height while the horizontal arms clip at the
// 5-wide edges.
///////////////////////

Coord tunnel[] = {Coord(-5, 4),  Coord(-4, 4),  Coord(-3, 4),  Coord(-2, 4),
                  Coord(-1, 4),  Coord(0, 4),   Coord(5, 4),   Coord(4, 4),
                  Coord(3, 4),   Coord(2, 4),   Coord(1, 4),   Coord(-5, -4),
                  Coord(-4, -4), Coord(-3, -4), Coord(-2, -4), Coord(-1, -4),
                  Coord(0, -4),  Coord(5, -4),  Coord(4, -4),  Coord(3, -4),
                  Coord(2, -4),  Coord(1, -4)};

void Tunnel(Renderer *renderer) {
  float cx = 2.0f;
  float cy = 5.0f;
  float theta = ((renderer->framesSinceStart % 30) / 30.0f);
  float s = theta * theta;
  for (size_t i = 0; i < 20; i++) {
    auto x = tunnel[i].x * s;
    auto y = tunnel[i].y * s;
    if (useHsl) {
      float rotX = x * cosf(theta * TAU) - y * sinf(theta * TAU);
      float rotY = x * sinf(theta * TAU) + y * cosf(theta * TAU);
      renderer->setPixel(rotX + cx, rotY + cy, hueShiftColor);
    } else {
      renderer->setPixel(x + cx, y + cy, colors[pColors]);
    }
  }

  theta = (((renderer->framesSinceStart + 15) % 30) / 30.0f);
  s = theta * theta;
  for (size_t i = 0; i < 20; i++) {
    auto x = tunnel[i].y * s;
    auto y = -tunnel[i].x * s;
    if (useHsl) {
      float rotX = x * cosf(theta * TAU) - y * sinf(theta * TAU);
      float rotY = x * sinf(theta * TAU) + y * cosf(theta * TAU);
      renderer->setPixel(rotX + cx, rotY + cy, hueShiftColor);
    } else {
      renderer->setPixel(x + cx, y + cy, colors[pColors]);
    }
  }
  if (renderer->framesSinceStart % 30 == 0) {
    nextColor();
  }
}
