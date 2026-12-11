#include "Arduino.h"
#include <NeoPixelBus.h>

#pragma once

#include "layout.h"

// Strip length in pixels (bench test strip: 200 px duck wings) — file-scope constant
// so the animation code can size its buffers to the same length.
static const uint16_t pixelCount = 200;
static_assert(pixelCount == layout::PIXEL_COUNT,
              "renderer strip length must match the costume layout in layout.h");

struct Vec2 {
  float x, y;

  Vec2()
  {
    x = 0;
    y = 0;
  }
  Vec2(float _x, float _y)
  {
    x = _x;
    y = _y;
  };
  void Normalize()
  {
    float len = sqrtf(x * x + y * y);
    x /= len;
    y /= len;
  };
  float Len(){
    return sqrtf(x * x + y * y);
  };
  void Scale(float s)
  {
    x *= s;
    y *= s;
  };

  Vec2& operator*=(float s) { x *= s; y *= s; return *this; }
  Vec2& operator+=(Vec2 o) { x += o.x; y += o.y; return *this; }
  Vec2& operator-=(Vec2 o) { x -= o.x; y -= o.y; return *this; }
};

Vec2 operator*(Vec2 v, float s) { return v *= s; }
Vec2 operator*(float s, Vec2 v) { return v *= s; } 
Vec2 operator+(Vec2 a, Vec2 b) { return a += b; }
Vec2 operator-(Vec2 a, Vec2 b) { return a -= b; }

struct Coord
{
  int8_t x;
  int8_t y;
  Coord()
  {
    x = 0;
    y = 0;
  }
  Coord(uint8_t _x, uint8_t _y)
  {
    x = _x;
    y = _y;
  };
  void Normalize()
  {
    float len = sqrtf(x * x + y * y);
    x /= len;
    y /= len;
  };
  void Scale(float s)
  {
    x *= s;
    y *= s;
  };

  Coord& operator*=(double s) { x *= s; y *= s; return *this; }
  Coord& operator+=(Coord o) { x += o.x; y += o.y; return *this; }

};

Coord operator*(Coord v, double s) { return v *= s; }
Coord operator*(double s, Coord v) { return v *= s; } 

Coord operator+(Coord a, Coord b) { return a += b; }


class Renderer
{
  static const uint8_t pixelPin = 4; // strip data on header pin 17 (GPIO4) per MIGRATION.md §2.1
  uint8_t saveLightValue = 7;
  float savePercent = 0.5;
  // Wire order: this strip batch takes RGB on the wire. With the WS2812-
  // standard GRB order red and green displayed swapped (found 2026-12-08
  // via the fire experiment: code-green rendered red and vice versa, blue
  // correct). The old 45 px rig was GRB — the feature order is per-strip
  // hardware, and every palette-cycling animation masked the swap until
  // Fire pinned a known color.
  NeoPixelBus<NeoRgbFeature, Neo800KbpsMethod> strip;
  RgbColor frameBuffer[pixelCount];

public:
  Renderer(uint8_t w, uint8_t h)
      : strip(pixelCount, pixelPin)
  {
    frameWidth = w;
    frameHeight = h;
  }

  uint8_t frameWidth;
  uint8_t frameHeight;
  float clearDegradation = 0.7;
  u_int framesSinceStart = 0;
  float timeSinceStart = 0;
  bool saveMode = false;

  void init()
  {
    strip.Begin();
    strip.Show();
  }

  void clear()
  {
    for (size_t i = 0; i < pixelCount; i++)
    {
      int r = frameBuffer[i].R * clearDegradation;
      int g = frameBuffer[i].G * clearDegradation;
      int b = frameBuffer[i].B * clearDegradation;
      frameBuffer[i] = RgbColor(r, g, b);
    }
  }

  void clear(RgbColor col)
  {
    for (size_t i = 0; i < pixelCount; i++)
    {
      frameBuffer[i] = col;
    }
  }

  void render()
  {
    for (size_t i = 0; i < pixelCount; i++)
    {
      if (saveMode)
      {
        auto r = frameBuffer[i].R * savePercent;
        auto g = frameBuffer[i].G * savePercent;
        auto b = frameBuffer[i].B * savePercent;
        strip.SetPixelColor(i, RgbColor(r, g, b));
      }
      else
        strip.SetPixelColor(i, frameBuffer[i]);
    }
    strip.Show();
  }

  // 2D canvas write (canvas decision 2026-12-07): one PANEL_W x PANEL_H image,
  // written to BOTH panels so front and back spectators see the same upright
  // show. Coordinates are panel-local — x left->right, y bottom->top, as seen
  // facing each panel; layout::panelPixel holds the per-panel serpentine.
  // Out-of-canvas writes are dropped, as before. Float arguments from the 2D
  // library truncate to int, same as the old project.
  void setPixel(int x, int y, RgbColor col)
  {
    if (x < 0 || x > frameWidth - 1 || y < 0 || y > frameHeight - 1)
    {
      return;
    }
    frameBuffer[layout::panelPixel(layout::FRONT_START, x, y)] = col;
    frameBuffer[layout::panelPixel(layout::BACK_START, x, y)] = col;
  }

  // Raw chain write for the 1D animations: index 0..199 in physical order.
  // The old serpentine setPixel(x, 0, ...) on the (200, 1) canvas was exactly
  // this; the canvas is now the 5x10 panel pair, so 1D code addresses the
  // chain explicitly.
  void setChain(uint16_t index, RgbColor col)
  {
    if (index < pixelCount)
    {
      frameBuffer[index] = col;
    }
  }

  // Span canvas (2026-12-08): a 2 x PANEL_W wrap-around world — columns
  // 0..PANEL_W-1 = front panel, PANEL_W..2*PANEL_W-1 = back panel, column
  // order following the body circumference (the front's wearer-left edge
  // meets the back's wearer-left edge), so a sprite can walk off one panel
  // onto the other. Opt-in for animations that cross between screens; the
  // mirrored setPixel canvas above is unchanged.
  void setSpan(int x, int y, RgbColor col)
  {
    if (x < 0 || x >= 2 * frameWidth || y < 0 || y > frameHeight - 1)
      return;
    if (x < frameWidth)
      frameBuffer[layout::panelPixel(layout::FRONT_START, x, y)] = col;
    else
      frameBuffer[layout::panelPixel(layout::BACK_START, x - frameWidth, y)] = col;
  }

  void draw(Coord *coord, uint8_t size, Coord position, RgbColor color)
  {
    for (size_t i = 0; i < size; i++)
    {
      uint8_t x = coord[i].x + position.x;
      uint8_t y = coord[i].y + position.y;
      setPixel(x, y, color);
    }
  }

  void draw(Coord *coord, uint8_t size, Coord position, RgbColor color, float scaleX, float scaleY)
  {
    for (size_t i = 0; i < size; i++)
    {
      uint8_t x = coord[i].x * scaleX + position.x;
      uint8_t y = coord[i].y * scaleY + position.y;
      setPixel(x, y, color);
    }
  }

    void draw(Coord *coord, uint8_t size, Coord position, RgbColor color, float scaleX, float scaleY, float rot)
  {
    for (size_t i = 0; i < size; i++)
    {
      float rot_x = coord[i].x * cos( rot) - coord[i].y * sin(rot);
      float rot_y = coord[i].y * cos( rot) + coord[i].x * sin(rot);
      uint8_t x = rot_x * scaleX + position.x;
      uint8_t y = rot_y * scaleY + position.y;
      setPixel(x, y, color);
    }
  }

  // Span-canvas variant of the scaled/rotated draw: same math as draw(),
  // but points land on the wrap-around two-panel world (setSpan) instead
  // of the mirrored canvas. Off-world coords wrap through uint8_t and are
  // dropped by the bounds checks, same as draw().
  void drawSpan(Coord *coord, uint8_t size, Coord position, RgbColor color, float scaleX, float scaleY, float rot)
  {
    for (size_t i = 0; i < size; i++)
    {
      float rot_x = coord[i].x * cos( rot) - coord[i].y * sin(rot);
      float rot_y = coord[i].y * cos( rot) + coord[i].x * sin(rot);
      uint8_t x = rot_x * scaleX + position.x;
      uint8_t y = rot_y * scaleY + position.y;
      setSpan(x, y, color);
    }
  }

  static RgbColor randomColor()
  {
    return RgbColor(random(255), random(255), random(255));
  }
};

// three element pixels, in different order and speeds
// NeoPixelBus<NeoGrbwFeature, Neo800KbpsMethod> strip(PixelCount, PixelPin);
// NeoPixelBus<NeoRgbFeature, Neo400KbpsMethod> strip(PixelCount, PixelPin);

// For Esp8266, the Pin is omitted and it uses GPIO3 due to DMA hardware use.
// There are other Esp8266 alternative methods that provide more pin options, but also have
// other side effects.
// For details see wiki linked here https://github.com/Makuna/NeoPixelBus/wiki/ESP8266-NeoMethods.

// You can also use one of these for Esp8266,
// each having their own restrictions.
//
// These two are the same as above as the DMA method is the default.
// NOTE: These will ignore the PIN and use GPI03 pin.
// NeoPixelBus<NeoGrbFeature, NeoEsp8266Dma800KbpsMethod> strip(PixelCount, PixelPin);
// NeoPixelBus<NeoRgbFeature, NeoEsp8266Dma400KbpsMethod> strip(PixelCount, PixelPin);

// Uart method is good for the Esp-01 or other pin restricted modules.
// for details see wiki linked here https://github.com/Makuna/NeoPixelBus/wiki/ESP8266-NeoMethods.
// NOTE: These will ignore the PIN and use GPI02 pin.
// NeoPixelBus<NeoGrbFeature, NeoEsp8266Uart1800KbpsMethod> strip(PixelCount, PixelPin);
// NeoPixelBus<NeoRgbFeature, NeoEsp8266Uart1400KbpsMethod> strip(PixelCount, PixelPin);

// The bitbang method is really only good if you are not using WiFi features of the ESP.
// It works with all but pin 16.
// NeoPixelBus<NeoGrbFeature, NeoEsp8266BitBang800KbpsMethod> strip(PixelCount, PixelPin);
// NeoPixelBus<NeoRgbFeature, NeoEsp8266BitBang400KbpsMethod> strip(PixelCount, PixelPin);

// four element pixels, RGBW
// NeoPixelBus<NeoRgbwFeature, Neo800KbpsMethod> strip(PixelCount, PixelPin);