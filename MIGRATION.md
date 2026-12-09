# MIGRATION.md — NodeMCU ESP8266 → ESP32-S3 1.47" Touch LCD

Migration plan for moving this project from the Wemos/NodeMCU ESP8266 setup to the
**Heemol ESP32-S3 Entwicklungsboard mit 1,47 Zoll Touch-Screen (8 MB PSRAM / 16 MB Flash, 172×320)**
and replacing the web UI with a touchscreen UI for the LED strip modes.

**Status: frozen as the migration record (2026-12-09).** The migration is
complete. Work after it (interactive modes: drawing, games) is new development
and lives in [`docs/interactive-modes.md`](docs/interactive-modes.md); the
project entry point is [`README.md`](README.md).

---

## 1. Current state

| | |
|---|---|
| Target platform | `espressif8266`, board `d1`, 1 MB linker script |
| LED strip | 45× WS2812 (GRB), NeoPixelBus `Neo800KbpsMethod`, data on GPIO2 |
| Control | SoftAP `GINGERBEAR` + `ESP8266WebServer` web form (`src/interface.h`) |
| Animations | 10 modes in `src/animations1d.h`, driven from `main.cpp` at 30 fps |
| Power | Strip on separate 5 V supply, board powered via `Vin` pin, common GND |

## 2. Target hardware (verified facts)

Heemol does not publish its own docs. The board is a rebrand of the Waveshare/Spotpear
**ESP32-S3-Touch-LCD-1.47** design — **confirmed: 22-pin header touch variant**.

| | |
|---|---|
| AKA | Waveshare `ESP32-S3-Touch-LCD-1.47` |
| USB | USB-C, **native USB** (no CH340) |
| LCD driver | JD9853 / ST7789, SPI, 172×320, **X-offset 34** |
| Touch | AXS5106L, I²C @ **0x63** ✅ *confirmed on hardware via I²C scan* |
| Header | 22-pin (pin-out in §2.1) |
| Extras | Li-ion charger (ETA6098) + battery pad, BOOT + RESET buttons |

### 2.1 Pin map (confirmed, from schematic)

| Function | GPIO | | Function | GPIO |
|---|---|---|---|---|
| LCD_CS | 21 | | TF SD_D2 | 13 |
| LCD_SCLK | 38 | | TF SD_D3 | 14 |
| LCD_MOSI | 39 | | TF CMD | 15 |
| LCD_RST | 40 | | TF CLK | 16 |
| LCD_DC | 45 | | TF D0 | 17 |
| LCD_BL | 46 | | TF D1 | 18 |
| TP_SCL | 41 | | ESP_TXD | 43 |
| TP_SDA | 42 | | ESP_RXD | 44 |
| TP_RST | 47 | | BOOT | 0 |
| TP_INT | 48 | | BAT_ADC | 12 |

Header `P1` (22-pin):

| Pin | Net | | Pin | Net |
|---|---|---|---|---|
| 1 | **VBUS (5 V in)** | | 2 | VBAT (Li-ion charger input) |
| 3 | GND | | 4 | GND |
| 5 | ESP_TXD | | 6 | 3V3 |
| 7 | ESP_RXD | | 8 | — |
| 9 | EN | | 10 | TP_SCL (GPIO41) |
| 11 | GPIO1 | | 12 | TP_SDA (GPIO42) |
| 13 | GPIO2 | | 14 | GPIO11 |
| 15 | GPIO3 | | 16 | GPIO10 |
| 17 | **GPIO4** ⬅ strip data | | 18 | GPIO9 |
| 19 | **GPIO5** ⬅ alt. strip data | | 20 | GPIO8 |
| 21 | GPIO6 | | 22 | GPIO7 |

**LED strip data line: use GPIO4 (pin 17) or GPIO5 (pin 19).**
Avoid GPIO 0/3 (strapping) and 45/46 (used by LCD anyway).

### 2.2 Power architecture (verified on schematic)

```
5V in (USB or header VBUS pin, same net) → ME6217C33M5G LDO (800 mA max) → 3.3 V rail
```

* Board draw worst case (WiFi TX + backlight + touch): ~400–500 mA → OK.
* **VBUS rail has no series diode** → USB and header-5V are directly paralleled.
  Use **one source at a time**: USB power while flashing/serial, header power when deployed.
* ⚠️ Header pin 2 is **VBAT** (Li-ion charger input) — **not** a 5 V input. Use pin 1 (VBUS).
* Planned wiring: strip keeps its separate 5 V supply; board 5 V = pin 1 (VBUS), GND = pin 3/4,
  **common GND between strip supply and board** (same as the NodeMCU `Vin` setup).
  *Optional:* tap the strip supply for the board too (needs ~5 V/4 A total) — not required.
* Strip signal: 3.3 V data into 5 V strip. Works over short runs; reliable option =
  74AHCT125 level shifter. Add ~330 Ω series resistor at strip data input (damps line
  reflections and caps clamp current through pixel #1's protection diode during
  hot-plug / power-sequence events — the classic first-pixel killer in costumes) and a
  1000 µF cap across the strip supply.
* **Performance tether (board handed to a helper, strip hidden in costume):**
  Scheme-A topology — powerbank in the wearer's pocket, split to strip (short, inside)
  and long tether (5 V + GND + DATA) to the board in the helper's hand. Prefer A over
  two ports here: the board draws < 100 mA (auto-off zone on a dedicated port) and
  port renegotiation would reboot the board mid-show. DATA is the fragile signal on
  long runs: ≤ 1 m usually fine; 1–3 m → **74AHCT125 level shifter at the strip end**
  (mandatory in this setup, powered from strip 5 V, re-drives to clean 5 V);
  > 3 m or unreliable → RS485 differential pair. Use 24 AWG+, twisted DATA+GND pair
  (cat5 trick: one pair for 5 V+GND, one for DATA+GND), JST connector + strain relief
  at the board end. Tether disconnect = strip freezes on last frame (latched), stays lit.
* **Powerbank option (test phase / costume):** preferred = ONE port (highest 5 V-amp
  rating, not wattage) feeding board + strip in parallel — common ground by
  construction, no port-renegotiation glitches, auto-off satisfied. Two ports also
  works (bank grounds are internally common): connect the strip port first, keep
  data + GND in the control cable, and rely on total draw keeping the bank awake.
  45 px test strip peaks ~2.7 A (strobo full white) + board ≈ 0.3 A → use a
  5 V/3 A-class port. Board has 5.1 kΩ CC pulldowns (verified on schematic) → any
  USB-C port works without PD negotiation. For the 200 px duck on a powerbank:
  full white (12 A) is impossible — keep the brightness cap ~20–25 %
  (~1.2–1.5 A typical, ~3 A peaks). **Measured (2026-12-09):** 6–7 h of bench
  running (late cap on, mixed modes) cost ~40 % of the powerbank → ≈ 6 %/h,
  roughly 15–17 h per full charge at this usage.

---

## 3. Gap overview

| Area | Status | Effort |
|---|---|---|
| Build config (`platformio.ini`) | ❌ ESP8266-specific | small |
| WiFi/WebServer includes | ❌ ESP8266 headers | trivial |
| `uint8` bare typedef | ❌ doesn't exist in ESP32 core | trivial |
| Serial via native USB | ⚠️ needs CDC flags + `while(!Serial)` fix | trivial |
| NeoPixelBus strip code | ✅ compiles on S3 as-is (`Neo800KbpsMethod` → RMT1) | change pin only |
| Animations / renderer logic | ✅ unchanged | none |
| Web UI | 🔁 **dropped (decision)** — `interface.h` stays as reference for animations/configs | replaced by touch UI config |
| Display + touch + UI | ❌ not in repo yet | **main work** |

---

## 4. Phase 1 — Build environment ✅ done

Replace `platformio.ini` (old contents preserved as comment; full history in git):

```ini
[env:s3_lcd]
platform = espressif32@6.13.0      ; arduino-esp32 core 2.0.17 — NeoPixelBus-compatible
board = esp32-s3-devkitc-1
framework = arduino
board_build.partitions = default_16MB.csv
board_upload.flash_size = 16MB
board_build.arduino.memory_type = qio_opi   ; QSPI flash + 8 MB OCTAL PSRAM (S3R8)
board_build.flash_mode = qio
board_build.psram_type = opi
build_flags =
    -DBOARD_HAS_PSRAM
    -DARDUINO_USB_CDC_ON_BOOT=1
    -DARDUINO_USB_MODE=1
monitor_speed = 115200
lib_deps =
    makuna/NeoPixelBus@^2.7.0
```

*Flash method:* if upload fails, hold **BOOT**, tap **RESET**, release BOOT → download mode.

**Flashing workflow lessons (2026-12-04, verified the hard way):**
* Board is powered via header VBUS pin from the powerbank rail (Scheme A on a
  breadboard: strip start + strip end + 1000 µF all on one rail). **Never plug the
  laptop USB-C in while the powerbank feeds VBUS** — two sources on one net, no
  series diode → the laptop port backfeed-cycles the device (re-enumeration every
  few seconds; on battery even more aggressively). All of the day's esptool sync
  failures ("No serial data received") trace to this.
* Correct workflow: **flash = pull the VBUS jumper, board on laptop USB only (the
  strip stays powerbank-fed and latched dark); draw test = restore the VBUS jumper,
  laptop unplugged.**
* Board and LTE modem swap `ttyACM*` nodes by enumeration order (a laptop restart
  re-rolls the dice — board can land on ttyACM0 or ttyACM1). Verify the node via
  `udevadm info -q property -n /dev/ttyACM* | grep ID_VENDOR_ID` (Espressif = 303a)
  before flashing.
* Permanent udev rule fixes perms across re-enumerations and shields from
  ModemManager: `SUBSYSTEM=="tty", ATTRS{idVendor}=="303a", MODE="0666",
  ENV{ID_MM_DEVICE_IGNORE}="1"` in `/etc/udev/rules.d/99-espressif.rules`.

**Platform selection lesson (verified by build):**
* Latest `espressif32` platforms (7.x–9.0.0) carry arduino-esp32 core 4.x = IDF 6, which
  **removed the legacy RMT driver** (`driver/rmt.h`) that NeoPixelBus ≤ 2.8.4 still uses
  (upstream issue #917, unresolved as of 2026-12). Build fails with
  `driver/rmt.h: No such file or directory` → don't use core-4.x platforms yet.
* Pinned 6.13.0 = core 2.0.17: NeoPixelBus 2.8.4 compiles clean, USB-CDC + octal PSRAM
  fully supported. Revisit the pin when NeoPixelBus ships a new-RMT-API release.
* Verify `pio run` passes for this env before touching source files.

## 5. Phase 2 — Source changes ✅ done

Ported behavior-preserving. Changes:

1. **`src/interface.h`** — kept in the repo **as reference only, no longer compiled**
   (the web UI is dropped). Replaced by new **`src/config.h`**: typed `Config` struct
   + the same getter names (`speed()`, `fade()`, `hue_shift_speed()`, `use_hsl()`,
   `is_demo()`, `is_late()`, `animation_index()`) so `main.cpp` ports 1:1.
   Defaults mirror the old web form exactly: speed 60, fade 0.7, hue 0.01,
   special/HSL off, **demo on** (old default string "demo"), late off, animation `waves`.
   The demo random-walk (`progress_demo_switcher`) moved here unchanged.
2. **`src/animations1d.h`** — 12 bare `uint8` → `uint8_t` (the typedef doesn't exist
   in the ESP32 core).
3. **`src/main.cpp`**
   * includes `config.h` instead of `interface.h`
   * WiFi softAP + web server code removed (no WiFi usage remains)
   * `while (!Serial);` → bounded 2 s wait (native USB CDC would otherwise hang
     until a terminal attaches)
   * one added boot banner line over serial (diagnostics only)
4. **`src/renderer.h`** — `pixelPin` 2 → 4 (strip data = header pin 17 / GPIO4, §2.1).
   Everything else untouched; `u_int` compiles as-is on core 2.0.17.

Deliberate micro-fixes (documented deviations from bit-exact old behavior):

* `pDemoAnimations` started at 10 in the old code, which read
  `animation_names[10]` **out of bounds** (undefined behavior) on the first demo
  switch — now starts at 0 (runner).
* `speed()` guards 0 → 30 (the old code could pass 0 to `delay(1000/fps)`, an
  undefined-division edge that was unreachable via the old form).

Verification: `pio run` SUCCESS (RAM 5.9 %, Flash 4.3 %), flashed to the board,
boot + serial output confirmed over USB CDC, animation loop running without panic.

## 6. Phase 3 — LED strip wiring (no code)

* Strip 5 V + GND → its own supply; add cap + series resistor (§2.2).
* **Costume specs (final):** 200 px WS2812, density 1 LED / 10 cm, on the HULG big white
  goose onesie (Amazon B0DPDFTD7M) — wings (sleeves), body front/back, possibly hood.
  Bench strip topology: **two 100 px segments joined by a connector** (no solder joints)
  — break suspect at px ~100 if the downstream strip ever stays dark; connector adds
  contact resistance → inject 5 V+GND at both strip ends. Surfaces are **2D patches**
  (rows of strip across the surface), not 1D icing-style
  paths like the gingerbread. Exact placement **not yet defined** — costume comes first.
* **Layout map abstraction:** one table mapping pixel index → (x, y) on a virtual canvas
  (+ optional region tags like `wingL`, `body`), authored after the costume is built.
  `Renderer.setPixel(x, y)`'s serpentine formula is just the default such map — the
  table generalizes it to arbitrary placement. Animations and drawing reference
  coordinates/regions, never raw indices → re-plumbing the costume touches exactly
  one file.
* **Chain assignment confirmed (2026-12-07):** front screen = px 1–50, right arm =
  51–100, back screen = 101–150, left arm = 151–200 (1-based). Both screens are
  **5×10, serpentine in columns**: the chain enters at the panel's bottom-right
  corner, runs 10 up, then 10 down / up / down / up, ending top-left — same
  pattern on the back panel, read as seen facing the back (bench to confirm).
  Implemented in `src/layout.h` (region constants + `panelPixel()` table for
  later 2D drawing; `renderer.h` asserts strip length == layout total).
  Bench check: `layout_test` (`config.animationIndex = 12`) paints the four
  regions green / red / blue / yellow from the palette, in chain order —
  proves the region boundaries; the serpentine INSIDE a panel needs a
  gradient/coordinate test before any 2D content.
* Power: 200 px × 60 mA = 12 A absolute max; at capped costume brightness
  (~25 %) average ~1 A, peaks ~3 A → 5 V/4 A-class supply.
  **⚠️ Voltage drop dominates at this length: inject 5 V at both wing roots
  (and mid-path if tips look dim), plus common GND to the board.**
* Strip data → chosen header GPIO.
* **Full-draw test result (bench, 2026-12-04):** full white on 200 px from a single
  feed point → no flicker, no brownout (the sag self-limits the load — the port
  holds), **but** the voltage drop kills channels along the strip: blue dies by
  ~px 50 (white → yellow-green), green starves toward the end (yellow → orange,
  rail ≈ 3.3 V). Single-point feed fails on *color*, not just brightness →
  both-ends injection is mandatory for white/near-white content; the color gradient
  doubles as a voltage map (white ≈ 5 V, yellow ≈ 3.5 V, orange ≈ 3.3 V).
* Board 5 V → header VBUS pin; board GND ↔ strip supply GND.
  * Smoke test: flash `runner` animation, confirm colors/order (GRB feature
  was already correct **on the old 45 px rig** — the 200 px costume strip
  turned out to be RGB wire order: red/green displayed swapped, found
  2026-12-08 via the fire experiment; `NeoRgbFeature` set in renderer.h.
  Palette-cycling animations masked the swap — red↔green and magenta↔cyan
  trade places seamlessly — only a pinned known color unmasked it).

## 7. Phase 4 — Display + touch layer (new code)

Add to `lib_deps` (choose when implementing):

| Role | Options | Notes |
|---|---|---|
| LCD driver | **LovyanGFX** (recommended), TFT_eSPI, Arduino_GFX | ST7789/JD9853 @ 172×320; must handle **X-offset 34** |
| Touch driver | **AXS5106L confirmed on hardware (I²C 0x63)** → `toto04/axs5106l` Arduino lib (derived from Waveshare's example), or vendor Waveshare's demo driver | LovyanGFX has no native AXS5106L support yet (open request #746) — touch reads via I²C, display via its own driver; glue them in the UI layer |
| UI | **LVGL 8.3.x** (what the seller demos use) | 172×320 RGB565 = 110 KB/frame — fits in SRAM; PSRAM available |

Pin config constants → §2.1.

**Shared state plan:** the touch UI writes into a typed config (`config.h`, replacing the
web form's `lastResult[]`): `animation_index`, `speed`, `fade`, `hue_shift_speed`,
`use_hsl`, `demo`, `late`. `main.cpp` and the animations consume it exactly as today.
Note: the AXS5106L uses register auto-increment addressing — read touch through its
driver, not raw `Wire` register dumps.

**UI parity with the old web form:** animation selector (10 modes), speed slider
(10–120), fade slider (0.0–0.9), hue-speed slider (0.0–0.6), "special mode" toggle,
demo mode toggle, "late night" toggle.

**Decision (resolved):** web UI is dropped. `interface.h` stays in the repo as the
reference for the animation list and the config parameters.

**Phase 4 PoC (implemented, bench test pending):** touchscreen UI reduced to two
buttons (◀ prev / ▶ next) that enumerate the 10 named 1D animations; every other
config param stays at its default. First button press turns demo mode off — the
demo random walk would otherwise re-randomize animation + params every ~15 s and
fight the manual selection. Files:

* `src/lcd.h` — display bring-up on **Arduino_GFX** (`moononournation/Arduino_GFX
  v1.5.9`, the version the Waveshare demo bundles): `Arduino_ST7789` with the
  vendor pin config (SPI2, DC 45 / CS 21 / SCK 38 / MOSI 39 / RST 40, 172×320,
  col-offset 34, IPS=false) plus Waveshare's own `lcd_reg_init()` JD9853
  register load, applied exactly in the demo's order. This is the transport
  the control experiment proved working on this board — the first PoC used
  LovyanGFX (same pins/mode/speed, init list mechanically verified
  byte-identical to the vendor's) and its writes never reached the panel
  (persistent gray = un-driven panel), so the PoC was ported to the vendor
  stack. Backlight GPIO46 driven HIGH (vendor demo polarity).
* `src/touch.h` — minimal AXS5106L driver over `Wire` (TP_SDA 42 / TP_SCL 41 /
  TP_RST 47 / TP_INT 48, **100 kHz — the vendor demo's default**; 400 kHz read
  attempts failed while the vendor path at 100 kHz works). Register protocol
  cross-checked against Waveshare's own Arduino AXS5106L library
  (github.com/toto04/axs5106l is a Rust port of it) and the mydazy ESP-IDF
  driver: reg 0x01 = 6-byte touch frame [gesture, count, XH, XL, YH, YL] with
  12-bit X/Y, reg 0x08 = 3-byte chip ID, reg 0xF0 {B3 55 AA 34 01} = soft
  reset. The poll is gated on INT (active low) and on a begin()-confirmed
  alive flag, so an idle frame costs one GPIO read. Touch-orientation
  constants (`TOUCH_SWAP_XY/_MIRROR_X/_MIRROR_Y`, default mirror-X = the
  vendor driver's rotation-0 mapping) get verified against the on-screen
  fingertip trail + the serial raw-coordinate log. Reset strategy:
  TP_RST is pulsed once *before* panel init (`touch.preReset()`, vendor
  timing 200 ms low / 300 ms); no reset line is ever touched after panel
  init (that would blank the panel), and begin() re-establishes the chip
  with the I²C soft reset instead. On failure begin() scans the bus and
  logs ACKed addresses — distinguishes a dead bus/ribbon seat (nothing
  ACKs) from a present-but-silent chip.
* `src/ui.h` — two views. **Animation view** (portrait): header with a "demo"
  tag while demo mode is on, "n/10" counter, animation name in the large font
  (wrapped at '_' boundaries), three 50 px buttons at the bottom (◀ prev /
  cogwheel / ▶ next) with a pressed highlight, fingertip dot trail over the
  free area; button hit zones are disjoint (they meet at the gap midpoints,
  x=58 and x=116). Taps wrap over indices 0..9 — full-white test and strobo
  stay outside the enumeration, same as the old web form. **Settings view**
  (cogwheel): speed slider (10–120 fps), fade slider (0.00–0.90), hue-shift
  slider (0.00–0.60) as drag-scrubbable tracks with live value readouts, and
  three checkboxes (special = useHsl, demo, late) — one toggle per physical
  touch — plus a full-width back button. The config is global: animation
  switches never touch it, and settings changes apply to all animations.
  View switches swallow the active touch until it settles so one tap cannot
  act in both views.
* `src/main.cpp` — boot order `touch.preReset() → lcdSetup() → touch.begin() →
  ui.begin()`; `ui.service()` polled every ~2 ms inside the frame delay. One
  fix against the old web-form behavior: `renderer.saveMode` now follows the
  late flag every frame, so un-checking "late" re-brightens the strip.
* `platformio.ini` — `lib_deps += moononournation/Arduino_GFX v1.5.9` (git tag;
  vendor-verified transport; LovyanGFX removed after its writes never reached
  the panel) + `-DDISABLE_COLOR_DEFINES` (keeps Arduino_GFX's BLACK/WHITE
  macros away from my_colors.h).

Bench verification (2026-12-07, PoC confirmed working):

* LCD bring-up, UI colors, touch and buttons all verified on the bench strip +
  200 px… (see checklist §10). Chip ID `510601`, fw `256`.
* First button tap disables demo mode (by design — the demo random walk would
  otherwise fight the manual selection).
* Touch orientation confirmed by behavior: raw X mirrored (vendor rotation-0
  mapping), Y upright; bottom taps land in the button band, ◀ steps back, ▶
  steps forward.
* **INT quirk:** the AXS5106L deasserts INT after each data read, so a held
  finger re-fires the falling edge repeatedly → the UI sees rapid press/release
  cycles while held. Turned into hold-to-repeat enumeration, **paced to one
  step per 200 ms** (`REPEAT_INTERVAL_MS` in ui.h — the ungated rate skipped
  through the list too fast to read names). The pressed-highlight visual is
  cleared only ~100 ms after the finger leaves (`SETTLE_MS`), so the chip's
  re-fire cycles don't flicker the button.
* Tap reliability: touch is polled every ~2 ms inside the frame delay (a
  13 fps frame is ~77 ms — level-polling once per frame missed most taps),
  plus an INT falling-edge ISR latch (same approach as the vendor demo).

**Bring-up lessons (2026-12-07):** the first PoC flash showed a dead screen;
root cause was the LCD ribbon cable — it had been unplugged to solder the
header feet and was re-seated badly. Diagnostics that pinned it down (the
vendor control experiment was removed 2026-12-07, after the PoC was verified):

* `src/vendor_lcd_test.cpp` + `[env:vendor_test]` (removed 2026-12-07) —
  Waveshare's own display
  bring-up (their demo code, verbatim, Arduino_GFX v1.5.9) as a control
  experiment: shows red text when panel, ribbon and routing are good.
* Boot splash in `lcdSetup()`: mid-gray fill (invert-invariant, so it proves
  panel init regardless of the invert flag) + backlight blink (reveals BL
  polarity).
* Strip-as-status during setup (dim blue → green → yellow) and a `[loop]`
  heartbeat — the proven-working strip reports which stage setup reached
  without a serial monitor.

Verified along the way: the PoC's LovyanGFX init list is byte-identical to
Waveshare's demo `lcd_reg_init()` (mechanically diffed); BL = GPIO46
active-high and LCD_RST = GPIO40 confirmed from the demo source; the touch
protocol matches their driver (reg 0x01 frame, X mirrored at rotation 0).
Re-seat lesson: FPC connectors fail silently — check contact side up/down,
full insertion, closed latch, pin-1 alignment, and solder splatter near the
connector (the touch I²C runs through the same ribbon, so a bad seat kills
screen AND touch together).

## 8. Phase 5 — Integration ✅ code done (bench verification pending)

1. Touch/UI serviced in parallel with the animation loop — already satisfied by
   the Phase 4 PoC: `ui.service()` is polled every ~2 ms inside the frame delay
   (plain Arduino_GFX drawing, no LVGL, so no second-core FreeRTOS task was
   needed; the heaviest UI redraw is `drawInfo()`, once per demo switch).
2. **Backlight PWM night mode (implemented 2026-12-07):** `src/lcd.h` namespace
   `backlight` drives GPIO46 (BL, active high — bench-verified polarity) with
   LEDC channel 0 @ 20 kHz, 10-bit duty (0..1023). The `late` flag now dims
   both outputs: the strip via `renderer.saveMode` (50 % cap, unchanged) and
   the screen via `backlight::apply(is_late())` each frame, down to
   `NIGHT_DUTY` = ~15 % of full — dimmed, not off, so the UI stays operable
   after dark. Duty ramps `RAMP_STEP` per `loop()` call (~0.5 s crossfade at
   30 fps); at boot the screen fades up from dark to the configured level
   (soft power-on — `config.late` defaults true, so the costume boots dim).
   Constants to tune on the bench: `NIGHT_DUTY`, `RAMP_STEP` in `lcd.h`.
3. Battery/charger behavior stays deferred (BAT_ADC on GPIO12, ETA6098).

Bench items still open (§10): settings sliders + demo/late toggles on
hardware, late-night dimming of strip AND screen, VBUS-powered stability.

---

## 9. Phase 6 (optional) — Drawing & game modes on the duck

> Kept for history: this section was written as part of the migration plan.
> The work itself now lives in
> [`docs/interactive-modes.md`](docs/interactive-modes.md) — that document
> owns the mode contract, play view, drawing design and the deferred
> arena/controller ideas.

Context: 200 px, 1 LED / 10 cm, on the HULG big white goose onesie (Amazon B0DPDFTD7M).
Wings (sleeves) and body are **2D patches**, not 1D icing-style paths like the
gingerbread; exact placement is decided when the costume is built — the software stays
layout-agnostic in the meantime.

### 9.1 Step 1 (demo): drawing / pattern mode (layout-agnostic)

* **2D canvas decided (2026-12-07):** one 5×10 canvas mirrored to BOTH panels —
  every spectator sees the same upright show (user decision; the later game can
  still write each panel separately). `Renderer.setPixel(x, y)` now writes that
  canvas through `layout::panelPixel()` (the old serpentine formula is gone),
  and the 1D animations address the raw chain via the new
  `Renderer.setChain(index, col)` — a mechanical, behavior-preserving port.
  `Animations.h` (the old 2D matrix library, previously not compiled anywhere)
  now builds against the shared `my_colors.h` palette — its private dimmer
  color copy (maxC = 80) collided with the shared module and ignored the UI's
  special/HSL toggle. Its animations are under review one by one
  (keep / adapt / drop) — **PartyLine: KEEP (2026-12-08)**, promoted to mode
  10 `partyline` in the enumeration (panels only; a full-chain variant
  sweeping wings too is an idea for later). **Sparkle (2D): DROP
  (2026-12-08)** — duplicate of the 1D `sparkler`. **Runner (2D): KEEP
  (2026-12-08)**, promoted to mode 11 `runner_2d`. **runner_multi (1D):
  ADAPT (2026-12-08)** — zones re-mapped to the four costume regions via
  layout.h (the gingerbread zone table had zero-length leg zones and a dot
  parked at chain 0); the 1D list is reviewed alongside the 2D library.
  **runner_multi (adapted): KEEP** — confirmed on the bench. **Ants: KEEP
  (2026-12-08)** — adapted to a 10-wide wrap-around span canvas
  (`Renderer.setSpan`): the four ants walk off one panel onto the other
  instead of mirroring; the seam follows the body circumference (wearer's
  left side), so watching a crossing doubles as the back-panel orientation
  check. Promoted to mode 12 `ants`. **HslBlock: DROP (2026-12-08)** — the
  5-px heart reads odd and the bouncing movement earns nothing (user
  verdict); heart sprite and block removed. Next review candidate: `Fire`,
  ported to the portrait canvas — flames burn up now (x = column, y = flame
  height), five columns, embers rising into the top rows; first of the
  re-authoring tier. Fire bench feedback (2026-12-08): a little too tall →
  flame tips now rows 1..4. It appeared GREEN with no visible sparks —
  root cause found: the ember hue formula's `sparkPositions[i] - 10`
  underflows size_t for every ember in the portrait range (all below row
  10), driving H to ≈ -8.5e6; NeoPixelBus's `_CalcColor` shifts t by ±1.0
  only once, so r/g/b leave [0,1] and the uint8_t casts are undefined
  behavior — arbitrary colors, in practice black (→ "no sparks"). Latent
  in the original library too (same calibration for sub-row-10 sparks).
  Embers now reuse the flame's hue ramp. **The green flames' actual root
  cause (2026-12-08, user experiment): the strip's wire order** — code-green
  rendered red and vice versa; the costume strip batch takes RGB on the
  wire, not the WS2812-standard GRB the old rig used. `NeoRgbFeature` set;
  every palette-cycling animation had masked the swap. The "no sparks" part
  was the separate ember-UB bug above. **icing (1D):
  DROP (2026-12-08)** — a full-bright strip flood makes no sense on the
  duck and was the reliable bug trigger; removed from the list (modes
  shift: waves 8, partyline 9, runner_2d 10, ants 11). **Fire: KEEP
  (2026-12-08)** after two tuning rounds (shorter flames, deeper orange
  ramp, jagged tongues) — promoted to mode 12 `fire`. Next review
  candidate: `RainOnMe`, ported to the portrait canvas — drops fall DOWN
  (one per column, y marching 9 → 0, respawning at the top; one random
  drop steps per frame). **Rain: KEEP (2026-12-08)** — promoted to mode 13
  `rain`. Next review candidate: `Firework`, ported to the portrait canvas
  — the projectile launches UP from a random bottom column and explodes
  into the expanding ring; the radius-2 sprite already fits the 5-wide
  panel untouched. **Firework: KEEP (2026-12-08)** — user moved it to the
  span canvas (`setSpan`/`drawSpan`, `layout::SPAN_W` added): launches and
  rings happen on ONE panel — front or back by random — instead of
  mirroring; promoted to mode 14 `firework`. Next review candidate:
  `Stacker`, ported to the portrait canvas — rows stack UP from the bottom
  while the piece falls from the top row and locks in on contact (its own
  5-wide `stackPiece`; `horizontalLine` stays for the unported
  LinearWaves/LineRace). **Stacker: KEEP (2026-12-08)** — promoted to mode
  15 `stacker`. Next review candidate: `LinearWaves`, ported to the
  portrait canvas — a wall of full-width rows (reuses `stackPiece`) with a
  dark band sweeping DOWN; the wall flashes fully lit when the band exits,
  then the band re-enters at the top, wall color drifting to the hue wheel
  after a few sweeps. **LinearWaves: KEEP (2026-12-08)** — promoted to mode
  16 `linear_waves`. **LineRace: KEEP (2026-12-08)** — promoted to mode 17
  `line_race`; five palette-colored comets racing DOWN their 10-row tracks
  at random speeds, tails trailing above the falling heads. **ColorWheel:
  KEEP (2026-12-08)** — promoted to mode 18 `color_wheel`; five rotating
  rays from the panel center, rays shortened to fit the 5-wide panel (the
  port also fixes the original's draw(wheelLine, 13, ...) reading one
  entry past its array). Bench tuning: the wheel center sits ~3 px above
  the panel middle (user, 2026-12-08). Next review candidate: `Circle`, ported to the
  portrait canvas — the two rotating three-fold candy mandala keeps its
  shape; only the center moves to the panel middle (horizontal wings clip
  at the 5-wide edges). **Circle: KEEP (2026-12-08)** — renamed to mode 19
  `mandala` (a nicer name). Next review candidate: `Tunnel`, ported to the
  portrait canvas — the zooming cross keeps its sprite and phase math; only
  the center moves to (2,5), so the vertical arms span the full panel
  height while the horizontal arms clip at the 5-wide edges. **Tunnel: KEEP
  (2026-12-08)** — "not the best, but ok" (user) — promoted to mode 20
  `tunnel`. **BmLogo: DROP (2026-12-08)** — a BMW emblem makes no sense on
  a goose (user verdict, unbenched); sprite and function removed. Next
  review candidate: `Tannenbaum`, re-authored for 5x10 — a layered fir
  with a trunk plus two light strings drawn together (the old tree/lights
  split produced one static image anyway; the 10-wide sprite was redone as
  a 27-px fir with all light dots on tree pixels). **Tannenbaum: KEEP
  (2026-12-08)** — promoted to mode 21 `tannenbaum`. Next review candidate:
  `Star`, re-authored for 5x10 — the original 9-wide silhouette (diamond
  body, wide mid rows, small feet) squeezed to 5 columns, keeping its
  horizontal breathing motion (x * sin; static with special on — the
  original never actually rotated despite the nickname). **Star: KEEP
  (2026-12-08)** — the user then rewrote it entirely: three discrete
  sprites (full / mid / near-vertical) flipbook-stepped by
  floor(abs(sin)*4) with per-pixel intensity twinkling, replacing float
  scaling ("looked weird on the small pixel screen") — promoted to mode 22
  `star`; the file got a formatter pass in the same stroke. BigHeart is
  ported in the same flipbook style as the next proof candidate — the last
  of the 2D library. **BigHeart: KEEP (2026-12-09)** — the user rebuilt it
  to pulse from the center: center-anchored sprites at (2,7) stepping
  nothing → dot → small → full → back with the sin phase — promoted to
  mode 23 `heart`. **The 2D library review is complete (2026-12-09):** of
  18 candidates, 15 kept (partyline, runner_2d, ants, fire, rain,
  firework, stacker, linear_waves, line_race, color_wheel, mandala,
  tunnel, tannenbaum, star, heart) and 3 dropped (sparkle, hslblock,
  bmlogo). The bench_proof slot is free again; next up is the 1D list
  review (all UI-selectable, no proof slot needed). The mirror
  itself is still to be verified on hardware.

**1D review progress (2026-12-09):** the user tested all 1D modes already.
**runner: DROP** — redundant with runner_front_to_back, runner_multi,
runner_2d and ants; removed (the enumeration renumbered: the start mode is
now index 0 `runner_front_to_back`, 23 modes total). **loading: ADAPT** —
rewritten as a full-suit load/unload sweep per the user: phase one fills
the chain 0 → 199, phase two erases it 0 → 199 again, sweep color changing
at each phase switch; the gingerbread zone loader (empty leg zones, dead
offsets) is gone together with its zone table. Tuning (2026-12-09): the
color changes only when the suit EMPTIES — the fully-lit erasing phase
keeps the fill's color. **The 1D review is complete (2026-12-09):** all
remaining modes keep their slots — runner_front_to_back, sparkler,
breather, moving_dot, conway, waves (runner_multi was kept earlier after
its region adaptation). Both animation reviews are now closed.
* **Paint mode:** LCD as the control canvas — finger position maps onto the virtual
  canvas via the layout map (mapping direction gets decided once the layout exists).
  Hue/speed/fade sliders from the web-form UI parity list stay.
* Frame budget is trivial at 200 px: 6 ms/strip-frame, async; touch ~0.3 ms;
  LCD partial ~4–8 ms → 30–60 fps comfortably.

### 9.2 Step 2 (later): small game that fits the canvas

* **Duck-hunt style idea:** a target (or cat!) moves across the virtual canvas —
  1D patrol along a wing or 2D wander on a patch; tap the LCD to shoot, hit maps to
  the nearest position on the layout map.
* Perceived input latency ~25–50 ms (touch report + tick + LCD push) — fine for this.
* Controls: drag on LCD to aim, tap to fire; or BOOT button as trigger.

### 9.3 Architecture notes

* **No LVGL for these modes** — direct LovyanGFX sprite rendering; LVGL only for a
  future menu, if at all.
* Game loop pinned to core 1, strip/touch housekeeping core 0; radio per §9.4
  (WiFi on when the phone controller is used, BLE then off — never both during play).
* Touch via INT pin (GPIO48) → queue → drained each tick.
* `clearDegradation` fade = free motion trails; `saveMode` scaling = brightness cap
  for battery/eyes.
* One RMT channel per strip (S3: RMT 0–3; default method occupies RMT1).

### 9.4 Wireless controller (phone) — latency budget

Phone as game controller (helper in front, or pocket phone while wearing):

| Control path | Transport | End-to-end | Verdict |
|---|---|---|---|
| Onboard touch (baseline) | direct | ~20–40 ms | reference — lowest latency |
| Phone app + WiFi UDP (ESP32 softAP) | 5–15 ms | ~30–55 ms | ✅ realtime-feeling |
| Web-app + WebSocket over softAP | 20–50 ms | ~50–100 ms | ✅ casual, zero install |
| Phone app + BLE write-without-response | 20–50 ms | ~40–80 ms | ⚠️ plan B |
| Web Bluetooth (Android Chrome only) | 30–100+ ms | ~60–130 ms | ⚠️ not iOS |
| Via an internet server | +20–150 ms | 80–250+ ms | ❌ not realtime |

Decisions: **WiFi softAP + UDP is the game-control radio** (direct link, no router hop;
softAP reference code lives in `interface.h`). BLE stays available for non-critical
side channels (battery telemetry, scores, mode switch) but only one radio active
during play (shared 2.4 GHz radio; running both adds jitter). S3 has no Bluetooth
Classic. **A server is not part of the realtime path** — direct device-to-phone only;
a server would only serve scoreboards/OTA/remote features. Onboard touch remains the
primary self-play input. WiFi radio costs ~80–150 mA (~15 % of the strip's capped
budget) — acceptable, remember in battery math.

### 9.5 Two-sided arena (front/back 5×10 panels)

Costume layout: **5×10 panel on the front, 5×10 on the back** (100 px total; wings get
the remaining 100). Game architecture:

* **ESP32 = referee.** One game engine holds all state (incl. hidden info); phones are
  dumb inputs. No phone-to-phone sync, no server in the path.
* **WebSocket hub on the ESP32 softAP** (webapp served from the ESP32, PROGMEM or
  LittleFS). Roles via URL (`/p1` = front, `/p2` = back). v1 = websockets; native UDP
  apps are the later low-latency upgrade (§9.4). WS latency 50–100 ms is fine for the
  target games and equal for both players → fair.
* **Panels = per-player views**: front panel = the front player's board, back = back
  player's. Rendering goes through the layout map regions (`front`, `back`), so chain
  order and serpentine direction are free parameters — photo-document each panel's
  pixel geometry during wiring (corner (0,0) + row direction).
* **Wings = ambient aura**: existing 1D animations keep running on `wingL`/`wingR`
  regions while the game uses `front`/`back`.
* **1.47" LCD = lobby/scoreboard**: game select, start/restart, scores, turn indicator.

Game candidates on 5×10 per side: ship-sinking (Battleship-like, turn-based, hidden
info in referee memory — perfect fit), competitive mini-Tetris (5-wide well, garbage
lines to the opponent, tight but playable), dual snake / stack tower as simpler
engines. Mirrored co-op (shared fleet, two shooters) is a one-line variant.

Wiring note: inject 5 V+GND at each panel root (front, back, wing roots) — don't chain
power through the wings to reach the back panel.

---

## 10. Verification checklist

- [x] Board variant confirmed: 22-pin touch variant (ESP32-S3-Touch-LCD-1.47 design)
- [x] Touch IC confirmed on hardware: **AXS5106L at I²C 0x63** (no CST816 present)
- [x] Upload over native USB works (no BOOT button needed, ~5 s flash)
- [x] `pio run` compiles clean for `[env:s3_lcd]` (Phase 1 + 2)
- [x] USB serial output visible (CDC on boot working)
- [x] Strip wired to GPIO4 (pin 17); 45 px PoC shows animations with correct colors
      (bench: 20 A-class powerbank, 22.5 W/5 V port — 2026-12-04)
- [x] 200 px strip test done (2026-12-04): both-ends injection via the breadboard rail;
      full white runs without flicker/brownout but the voltage gradient kills blue by
      mid-strip and starves green toward the tail (§6) — fine for colorful content,
      white needs shorter runs or more injection points; 75 % level shows the same hue
      gradient, just dimmer
- [x] LCD shows seller demo / LVGL hello world with correct colors (offset right)
      — verified 2026-12-07 via `env:vendor_test` (Waveshare demo bring-up shows
      text on this board); first blackout was a badly re-seated LCD ribbon
- [x] Phase 4 PoC flashed: LCD shows header / counter / name / two buttons with
      correct colors (verified 2026-12-07 on the vendor Arduino_GFX stack)
- [x] PoC touch orientation verified: ◀ = prev / ▶ = next, bottom band = buttons
      (raw X mirrored, Y upright — matches the vendor driver's rotation-0 map)
- [x] PoC left/right buttons enumerate the 10 1D animations; demo mode turns off
      on the first tap; hold repeats the step, paced to 5/s (REPEAT_INTERVAL_MS)
- [x] Touch selects animation; sliders change speed/fade/hue (cogwheel
      settings view: three sliders + special/demo/late checkboxes, global
      config) — verified 2026-12-09
- [x] Demo mode cycles animations from the touchscreen — verified 2026-12-09
- [x] Late-night flag dims strip (saveMode cap) and screen backlight
      (PWM night mode, ~15 % duty — implemented §8; now also the DEFAULT
      as power-glitch mitigation, 2026-12-08) — verified 2026-12-09
- [x] Board powered via VBUS pin from strip-side 5 V (no USB), stable over
      hours — verified 2026-12-09: 6–7 h bench running cost ~40 % of the
      powerbank (late cap on, mixed modes) → ≈ 6 %/h, roughly 15–17 h per
      full charge at this usage
- [x] Fire: KEEP (2026-12-08) after two tuning rounds — mode 11 `fire`
- [x] Rain: KEEP (2026-12-08) — mode 13 `rain`, portrait port praised
- [x] Firework: KEEP (2026-12-08) — moved to the span canvas, mode 14 `firework`
- [x] Stacker: KEEP (2026-12-08) — mode 15 `stacker`, portrait port
- [x] LinearWaves: KEEP (2026-12-08) — mode 16 `linear_waves`, portrait port
- [x] LineRace: KEEP (2026-12-08) — mode 17 `line_race`, portrait port
- [x] ColorWheel: KEEP (2026-12-08) — mode 18 `color_wheel`, portrait port
- [x] Circle: KEEP (2026-12-08) — renamed to mode 19 `mandala`, portrait port
- [x] Tunnel: KEEP (2026-12-08) — mode 20 `tunnel` ("not the best, but ok")
- [x] BmLogo: DROP (2026-12-08) — user verdict, unbenched
- [x] Tannenbaum: KEEP (2026-12-08) — mode 21 `tannenbaum`, re-authored fir
- [x] Star: KEEP (2026-12-08) — user flipbook rewrite, mode 22 `star`
- [x] BigHeart: KEEP (2026-12-09) — user center-pulse rewrite, mode 23
      `heart`; 2D library review COMPLETE (15 kept / 3 dropped)
- [x] 1D review complete (2026-12-09): runner dropped, loading rewritten
      as the full-suit sweep, all others keep their slots
- [x] layout_test verified on the costume (2026-12-07) — regions confirmed
- [x] PartyLine verified as mirrored: same upright sweep on front AND back
      panels — verified 2026-12-09 (mode 8 `partyline`)
- [x] Runner (2D) proof: KEEP verdict (2026-12-08) — mode 9 `runner_2d`
- [x] Ants: KEEP (2026-12-08), promoted to mode 10 `ants` — span seam
      verified 2026-12-09 (walks between the panels at the wearer's left)
- [x] runner_multi adapted to regions (mode 7): one dot per region, whole
      costume lit — confirmed on the bench, KEEP (2026-12-08)

### Known bug: spurious settings opens from arrow presses (RESOLVED 2026-12-09)

**Resolved (2026-12-09, user):** root cause was power draw — the UI froze
under it. The pre-diagnosis hypothesis below is kept for history. The
UI-side hardening (button zones latched at the press edge in the new event
stream) landed with the Phase 6 restructure regardless, so the jitter
mechanism can no longer re-evaluate a zone mid-touch.

After several ◀/▶ presses — and during long holds on an arrow — the UI opens
the settings view although the cog button was not pressed. Returning via
"back" works, but further presses keep glitching into settings until the
behavior stops by itself.

Likely mechanism (ui.h): the animation view re-evaluates the button zone on
EVERY press edge, and the AXS5106L re-fires INT in bursts while a finger
stays down — each burst re-arms a "fresh press" and re-reads X. The cog hit
zone (58..115) swallows the inter-button gaps (54..61, 112..119) and sits
right next to the arrows' zones, so small X jitter/drift while tapping or
holding can cross into it and fire openSettings(). The settings view does
not have this problem because it latches its zone per physical touch
(settingsPressZone).

**Bench evidence (2026-12-08):** the glitch correlates with strip power
draw — it fires when the whole strip shows a bright color (user example:
`icing`, now removed) and stops once the content dims. That supports an
electrical trigger (rail sag coupling into the touch front-end / INT line)
with the per-re-fire zone re-evaluation as the mechanism that turns a
glitch into a settings-open. Mitigation while testing: the `late`
save-mode cap is now the default (strip at 50 %). Root cause still open.

Candidate fixes (small): latch the animation-view zone per physical touch
(same mechanism as the settings view) and/or shrink the cog zone to the
actual button (62..111) with dead gaps. Logged for now — fix after the
review round or on request.

### Known bug: selector crash at `heart` (fixed 2026-12-09 by the user)

Cycling to `heart` rebooted the device ("index out of bounds"). Root
cause: `animation_names[]` in config.h was missing its `"heart"` entry
while `animation_count` said 23 — `drawName()` read one entry past the
array and printed through a garbage pointer the moment the selector
redrew at that index. The indexing logic and its guards were all correct;
the DATA was short. Lesson: when auditing array access, count the actual
array entries against the count constant — code-level guards can't catch
a short initializer. Fixed by the user (212ffe1); a config array/count
consistency check would have caught it at compile time if ever wanted.

## 11. References

* Waveshare ESP32-S3-Touch-LCD-1.47 wiki + schematic (`files.waveshare.com`)
* Spotpear ESP32-S3-LCD-1.47 wiki + schematic (`spotpear.com`, `files.waveshare.com`)
* NeoPixelBus ESP32 RMT methods (`NeoEsp32RmtMethod.h`)
* Waveshare demo: LVGL 8.3.10, `LCD_Init()`, `Set_Backlight()` examples
* AXS5106L Arduino library: `github.com/toto04/axs5106l` (from Waveshare's example)
* AXS5106L ESP-IDF driver reference: `github.com/mydazy/esp_lcd_touch_axs5106l` (I²C 0x63, register-compatible with AXS15231B)
