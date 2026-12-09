# Interactive modes — design doc

Living design for the work that started after the migration completed
(MIGRATION.md §9 sketched it; this document owns it now). Decisions marked
*settled* were made in a design session on 2026-12-09.

**Status (2026-12-09):** drawing mode complete, bench-verified and frozen —
the mode list stays drawing-only until a game exists. Next up: game setup
(this doc is the handoff for that context).

The device runs two kinds of software on the strip:

* **Animations** — non-interactive light modes, enumerated on the touch UI,
  driven entirely by `config`. They stand on their own; interactive work never
  changes how they run.
* **Interactive modes** — a person drives the strip live: **drawing** today,
  **games** later. Each implements the mode contract and appears on the
  **play view**.

## The mode contract (`src/modes.h`)

```cpp
struct InteractiveMode {
  const char *name;  // shown on the play view
  uint8_t fps;       // frame pacing; touch stays polled at ~2 ms regardless
  bool hueShift;     // opt in to the global hue shift while active
  void (*begin)();   // once on entry: init state, take over the LCD
  void (*tick)(TouchStream &, float dt); // once per frame
  void (*end)();     // once on exit: cleanup; kept state survives re-entry
};
```

* `main.cpp` runs the active mode's frame loop and holds the run state
  (runtime-only: boot always lands on the animations page; leaving a mode
  resumes the last animation).
* The framework fade-clears the strip right before `tick()` and renders after
  it — a mode redraws what should persist each tick. Persistence comes from
  the mode's own model (drawing's back buffer), not the strip.
* **Adding a game**: write `game.h` against the contract, include it from
  `modes.h`, add a row to `modes[]`. It appears on the play view
  automatically.

### Ownership split (settled)

| Owned by the framework, always | Owned by the mode |
|---|---|
| `late` cap: `renderer.saveMode` + backlight dim follow `config.late` — no mode can bright-strobe a powerbank | the strip content (canvas `setPixel`, span `setSpan`, raw chain `setChain` — wings included) |
| fade/speed globals keep applying (`clearDegradation = fade()`; frame pacing at the mode's fps) | its own LCD screen (drawn every tick; the exit button is drawn over it) |
| exit button: top-right LCD corner + BOOT button | deletion/erase UI and every in-mode control |
| hue shift, only when the mode opted in (`hueShift`); speed = the hue slider (0 freezes the color) | touch handling via the event stream |

The exit button's taps never reach the mode: `ui` installs a press filter on
the touch stream while a mode runs. A press starting in the corner zone is
consumed; if it settles without leaving the zone it becomes one clean exit
tap. A stroke dragging through the corner passes through to the mode
untouched.

## Touch event stream (`src/touch_stream.h`)

The AXS5106L re-fires INT in bursts while a finger stays down. The stream
(`touchStream`, fed by `ui.service()` at ~2 ms) normalizes raw polls into:

* **Press** — once per physical touch (re-fires do *not* re-press; up-gaps
  under `SETTLE_MS` keep the touch active)
* **Move** — position changes, throttled to `MOVE_MIN` px
* **Release** — after the finger has been up for `SETTLE_MS`

Button zones latch at the press edge, so jitter can never re-evaluate a zone
mid-touch. Hold-to-repeat on prev/next is time-paced (`REPEAT_INTERVAL_MS`),
independent of the chip's re-fire pattern.

## UI structure (`src/ui.h`)

**Pages**: the top-level screens are the *animations page* and the *play
page*, selected by a horizontal **flick** on the free info area
(`FLICK_MIN_DIST` px within `FLICK_MAX_MS`, horizontally dominant — bench
tunable). Slow drags keep the fingertip trail. The settings view is reached
from the animations page's cog, as before.

**Play view**: mirrors the animations page exactly — header `play` +
demo tag, "n/m" counter, big mode name, ◀ / **START** / ▶ (the center button
is a green start button instead of the cog). Pressing START:

* turns demo off (a running demo would keep flipping animations behind the
  menu's back — same rationale as the animations page's first tap),
* hands the mode the LCD and the touch stream, swallowing the tail of the
  START touch so no stray move reaches the mode.

Demo mode stays on while *browsing* the play view — the show keeps running
behind the menu. Demo never selects interactive modes by itself.

## Drawing mode (`src/drawing.h`) — done (user-implemented, 2026-12-09)

The first interactive mode, finished on the bench. Final behavior:

* Finger position paints the 5×10 mirrored canvas — both panels show it.
* A **back buffer** holds the drawing; every tick redraws it, so strokes
  persist regardless of the fade slider. It is cleared when the mode ends
  (`end()` calls `clear()`), so the drawing lives only while the mode runs —
  remove that one call to make drawings survive re-entry instead.
* **No eraser** (decision: keep the interaction simple) — leaving and
  re-entering the mode is the erase. The top-right LCD corner stays reserved
  for the framework's exit button; taps starting there never reach `tick()`.
* **Stroke color is pinned at touch start**: each stroke takes
  `hueShiftColor` at its press and freezes it for the whole stroke. The hue
  slider is the drift speed between strokes (0 = monochrome) — no color
  picker UI.
* The **wings glow faintly** every tick: `hueShiftColor` at lightness 0.1,
  written via `renderer.setChain`. Deliberately only the outer 40 of each
  wing's 50 px light up — the remaining 10 px are the wing base running down
  the body sides, and lighting them during drawing was distracting.
* LCD→canvas mapping, bench-verified: x inverted (the drawing mirrored
  without it), y upright, and bands mapped over the exclusive size (172/320)
  after the rightmost column turned out to be a single LCD pixel wide under
  the naive last-index mapping (see `cellX`/`cellY`).

For future game timing, `renderer.framesSinceStart` / `timeSinceStart` now
also advance in the mode frame loop, matching the animation loop's time base.

## Deferred until real games exist

* **Phone controller** (from MIGRATION.md §9.4): WiFi softAP + UDP is the
  chosen game-control radio — direct link, no router hop, ~30–55 ms
  end-to-end; WebSocket hub for web apps (~50–100 ms) is fine for casual
  games; BLE is plan B; a server is never in the realtime path. Only one
  radio active during play. Onboard touch remains the primary self-play
  input (drawing).
* **Two-sided arena** (from §9.5): ESP32 = referee, WebSocket hub on the
  softAP, roles via URL (`/p1` front, `/p2` back), panels as per-player views
  through the layout regions, wings as ambient aura, LCD as lobby/scoreboard.
  Game candidates on 5×10 per side: ship-sinking (battleship-like),
  competitive mini-Tetris, dual snake / stack tower.
* Power for the arena: inject 5 V+GND at each panel root, don't chain power
  through the wings to reach the back panel.

## Bench verification (Phase 6)

* [ ] Flick flips pages both ways; slow drags still draw the trail
* [ ] Play view shows `drawing 1/1`; START inverts while pressed
* [x] START enters drawing, demo turns off, animation resumes on exit
* [x] Finger paints the mirrored canvas on both panels — bench-verified
      2026-12-09: `cellX` needed the inversion (drawing mirrored without it),
      `cellY` upright; a follow-up finding — the rightmost column stayed dark
      even when drawn on — fixed by mapping bands over the exclusive size
      (172/320) instead of the last index (171/319), which had squeezed the
      extreme cell to one LCD pixel of touch range
* [ ] ✕ tap exits; a stroke dragging through the corner does not
* [ ] BOOT exits
* [x] Wings glow faintly while drawing runs (hue color at L = 0.1) —
      implemented in the final drawing mode, 2026-12-09
* [ ] Settings sliders still work from the animations page
