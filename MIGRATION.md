# MIGRATION.md — NodeMCU ESP8266 → ESP32-S3 1.47" Touch LCD

Migration plan for moving this project from the Wemos/NodeMCU ESP8266 setup to the
**Heemol ESP32-S3 Entwicklungsboard mit 1,47 Zoll Touch-Screen (8 MB PSRAM / 16 MB Flash, 172×320)**
and replacing the web UI with a touchscreen UI for the LED strip modes.

**Status: planning. Nothing implemented yet.**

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
  (~1.2–1.5 A typical, ~3 A peaks).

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
* Smoke test: flash `runner` animation, confirm colors/order (GRB feature is already correct).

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

## 8. Phase 5 — Integration

1. Run animations in `loop()` as today; service the touch/LVGL task in parallel
   (`delay(1000/fps)` timing already allows a few ms of UI work per frame; if LVGL needs
   more, move rendering to a FreeRTOS task on the second core).
2. Backlight pin (BL) — drive PWM for a "night mode" tied to the existing late-night flag.
3. Optional battery/charger behavior later (BAT_ADC on GPIO12, ETA6098 charger).

---

## 9. Phase 6 (optional) — Drawing & game modes on the duck

Context: 200 px, 1 LED / 10 cm, on the HULG big white goose onesie (Amazon B0DPDFTD7M).
Wings (sleeves) and body are **2D patches**, not 1D icing-style paths like the
gingerbread; exact placement is decided when the costume is built — the software stays
layout-agnostic in the meantime.

### 9.1 Step 1 (demo): drawing / pattern mode (layout-agnostic)

* The demo must work **before the physical layout exists**: `Renderer(w, h)` already
  models a 2D canvas (serpentine `setPixel(x, y)`), and 2D primitives exist in
  `Animations.h` (`Coord`, `vLine`, `hLine`). The 10 existing 1D animations keep working
  (canvas treated as a single row or per-region rows).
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
* Game loop pinned to core 1, strip/touch housekeeping core 0, no WiFi during play.
* Touch via INT pin (GPIO48) → queue → drained each tick.
* `clearDegradation` fade = free motion trails; `saveMode` scaling = brightness cap
  for battery/eyes.
* One RMT channel per strip (S3: RMT 0–3; default method occupies RMT1).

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
- [ ] LCD shows seller demo / LVGL hello world with correct colors (offset right)
- [ ] Touch selects animation; sliders change speed/fade/hue
- [ ] Demo mode cycles animations from the touchscreen
- [ ] Late-night flag dims strip (and backlight, if implemented)
- [ ] Board powered via VBUS pin from strip-side 5 V (no USB), stable over hours

## 11. References

* Waveshare ESP32-S3-Touch-LCD-1.47 wiki + schematic (`files.waveshare.com`)
* Spotpear ESP32-S3-LCD-1.47 wiki + schematic (`spotpear.com`, `files.waveshare.com`)
* NeoPixelBus ESP32 RMT methods (`NeoEsp32RmtMethod.h`)
* Waveshare demo: LVGL 8.3.10, `LCD_Init()`, `Set_Backlight()` examples
* AXS5106L Arduino library: `github.com/toto04/axs5106l` (from Waveshare's example)
* AXS5106L ESP-IDF driver reference: `github.com/mydazy/esp_lcd_touch_axs5106l` (I²C 0x63, register-compatible with AXS15231B)
