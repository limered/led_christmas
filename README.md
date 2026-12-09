# led_christmas

A 200-pixel WS2812 goose costume driven by an **ESP32-S3** with a 1.47"
touchscreen LCD (Heemol / Waveshare ESP32-S3-Touch-LCD-1.47). The suit shows
non-interactive light animations, and lets a person paint on it or play small
games live from the touchscreen.

```
front panel 5×10   right wing 50 px   back panel 5×10   left wing 50 px
       └────────────── 200-pixel WS2812 chain, GPIO4 ──────────────┘
```

Front and back panels mirror one 5×10 canvas so both spectators see the same
upright show; the wings are raw chain segments.

## Build & flash

```sh
pio run -e s3_lcd            # build
pio run -e s3_lcd -t upload  # flash (USB-C, native USB)
pio device monitor           # 115200 baud serial
```

If upload fails: hold **BOOT**, tap **RESET**, release BOOT → download mode.
Flash and draw tests use different power paths — never plug laptop USB while
the powerbank feeds the board (details in MIGRATION.md §4).

## Repo layout

| Path | What |
|---|---|
| `src/main.cpp` | the only translation unit: run-state machine (animations ↔ interactive mode), frame loops |
| `src/config.h` | typed runtime config + animation registry (names/indices) |
| `src/renderer.h` | NeoPixelBus strip driver: mirrored canvas `setPixel`, span world `setSpan`, raw chain `setChain` |
| `src/layout.h` | costume layout: panel/wing chain ranges, panel serpentine |
| `src/animations1d.h`, `src/Animations.h` | the 1D and 2D animation sets (all user-reviewed) |
| `src/ui.h` | touchscreen UI: pages, play view, settings, exit button |
| `src/touch.h` | AXS5106L touch driver (I²C 0x63) |
| `src/touch_stream.h` | touch event normalizer (Press/Move/Release) |
| `src/modes.h` | interactive-mode contract + registry |
| `src/drawing.h` | drawing mode (user-owned implementation) |
| `src/lcd.h`, `src/my_colors.h` | LCD bring-up + backlight PWM; shared color palette + hue shift |

## Docs

* [`docs/interactive-modes.md`](docs/interactive-modes.md) — design doc for the
  interactive-mode work (mode contract, play view, drawing, deferred game ideas)
* [`CONTEXT.md`](CONTEXT.md) — project glossary (the words we use)
* [`MIGRATION.md`](MIGRATION.md) — frozen record of the ESP8266 → ESP32-S3
  migration, hardware facts (pin map, power), and bench lessons

## Hardware

Board: ESP32-S3, 16 MB flash / 8 MB PSRAM, USB-C native. Strip data on GPIO4
(header pin 17). LCD via Arduino_GFX (vendor-verified transport); touch
AXS5106L over I²C. Power: strip on its own 5 V supply with both-ends
injection, board via header VBUS, common ground. Full details and the wiring
history live in MIGRATION.md.
