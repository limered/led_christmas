# Interactive modes — design doc

Living design for the work that started after the migration completed
(MIGRATION.md §9 sketched it; this document owns it now). Decisions marked
*settled* were made in design sessions on 2026-12-09.

**Status (2026-12-09):** drawing mode complete, bench-verified and frozen.
The games design was settled in a grill session the same day: **arena-first**
(the old "games wait for the controller" loop is broken deliberately),
**pong** as the first game, party-tournament standings. The build handoff is
"Games — the arena" below. Ownership split for the arena build: **the user
writes `pong.h`**; the agent writes the framework side (`arena.h`,
`standings.h`, webapp/WS).

The device runs two kinds of software on the strip:

* **Animations** — non-interactive light modes, enumerated on the touch UI,
  driven entirely by `config`. They stand on their own; interactive work never
  changes how they run.
* **Interactive modes** — a person drives the strip live: **drawing** today,
  **games** now (pong first). Each implements the mode contract and appears on
  the **play view**.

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
* **Adding a game**: write the game against the contract *and the arena seam*
  (below), include it from `modes.h`, add a row to `modes[]`. It appears on
  the play view automatically.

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

## Games — the arena (settled 2026-12-09, grill session)

**Party model:** the device hosts a tournament. Players join by phone, enter
a name, and play; each finished game's winner gains **+1** in the
**standings**; the night's overall winner is whoever tops the standings.
Deliberately out of the model: no event lifecycle, no reset UI, no rotation
logic, no queue — one standings table, seats fill organically, wiping
storage is the event boundary (see CONTEXT.md: Event = unmodeled).

**First game: pong** — and it stays as a real game, not a throwaway debug
demo. Portrait pong: one shared virtual field (5 wide × 10 tall), **your
paddle on the bottom row, the opponent's paddle on the top row**; each
player's panel shows the field their way (back panel rotated 180°, so both
paddles sit at their owner's bottom). Action = **powerhit**: pressed within a
bench-tuned window around the paddle contact, the return leaves faster and
steeper. Timing compares against referee-receipt time (`ms` on the button
event), so WebSocket latency lands inside the window. Ball past your bottom
paddle = opponent's point; **first to 5** wins (all tuning is pong's, on the
bench).

**As built (2026-12-11, bench-verified with a tester):** the paddle is ONE
visible pixel — fairness comes from a **hit radius of 1.5** (the ball
bounces off the paddle's neighborhood, not pixel-perfect). **Powerhit** is
a plain timer: activate shortly before contact or at contact. And the
**ball speeds up the longer the game runs** (rally escalation — new against
the sketch above).

**Score on phones + banner show (2026-12-11):** the game publishes its
match score via the new seam call `arena.publishScore(front, back)` — the
referee relays it as `SC <front> <back>` and the webapp shows a score bar
(names + numbers) during GAME and BANNER. The winner banner also plays the
game's own **Firework animation on the strip**: 3 launches at random
columns spread over the note (launch-budget gate in Animations.h; the
animation path itself is unchanged — budget 255 = as before).

### Ordering flip: why the controller comes first

The doc previously deferred the phone controller "until real games exist" —
and deferred arena games until the controller: a deadlock. Broken by building
the **arena slice** first: softAP + webapp + WS hub, lobby, referee,
ControllerStream, standings — with pong riding it as the first real game.
After the slice, content (more games) is additive: a new `modes[]` row plus
the game file.

### Ownership split (settled 2026-12-09)

| User writes | Agent writes |
|---|---|
| `pong.h` — field, physics, powerhit, match score, game LCD, and ALL strip rendering (`setSpan` per-panel views incl. the 180° back view, `setChain` wings — same as drawing) | `arena.h` — seats/referee state machine, lobby + winner banner LCD screens, ControllerStream, WS hub + webapp + join QR |
| every future game: own file + own `modes[]` row; the **three-button rule** (every game controls with exactly left / right / action) | `standings.h` — the NVS standings blob |
| pong bench tuning: first-to-5, paddle width, ball speed, powerhit window/effect | play-view integration; **no renderer changes needed** |

### The seam (what `pong.h` writes against)

```cpp
// ---- the game's side: an ArenaGame, handed to arena on mode entry ----
struct ArenaGame {
  const char *name;        // play view + lobby
  uint8_t fps;             // pacing while the game runs
  void (*start)();         // both seats armed (READY) -> game on
  void (*tick)(float dt);  // drain controllers, update field, draw LCD + strip
  void (*stop)();          // game over or voided: park state (survives re-entry)
};

// ---- what arena.h hands the game ----
//   arena.controllers   ControllerStream& — ButtonEvent{seat, button
//                       (LEFT/RIGHT/ACTION), kind (Press/Release),
//                       ms = referee receipt time (powerhit timing reads this)}
//   arena.win(seat)     call once when the win threshold is crossed — the
//                       arena takes over: banner, +1, back to READY/lobby
//   arena.publishScore(front, back)  publish the match score — phones
//                       render it during the match (`SC <front> <back>`)
```

* The mode row still goes into `modes[]` (per-game modes — no inner selection
  screen; that is what the modes list was for). `pong::begin/tick/end`
  delegate to `arena`, which routes by phase: **lobby and banner are arena's
  LCD screens; the game LCD is pong's** (the exit button stays
  framework-drawn over any of it).
* Strip rendering is fully the game's: front panel = span columns 0..4
  upright, back = span columns 5..9 — the 180° per-player view is a
  coordinate remap before `setSpan` (a Tetris-style game needs no rotation).
  Wings are the game's, via `setChain`.
* The onboard touch stream still flows to the mode (contract unchanged);
  arena games ignore it.
* A disconnect voids the match at the referee: `stop()` is called, `tick()`
  stops, nobody scores.

### Flow state machine

```
LOBBY (LCD: seats, standings top-5, join QR + seat URLs; phones: name entry)
  -> both seats named -> READY (each phone shows READY; game starts only
      when BOTH players tap action — the rematch gate; the start moment
      stays in the players' hands in a hectic room)
  -> GAME (short serve delay is inside the game)
  -> arena.win(seat) -> BANNER (winner + standings, brief) -> +1 written
      -> both seats still occupied -> READY again; seat empty -> LOBBY
Disconnect mid-game -> immediate VOID (no +1, no result) -> LOBBY
Exit (✕ corner / BOOT) -> mode ends as usual -> radio off, animation resumes
```

Referee-serialized scoring (settled): the referee processes results in
arrival order — the first threshold crossing wins; a same-instant double-win
resolves by which message landed first (tens of ms of network jitter,
party-fair). **Draws do not exist.**

### Phone side (webapp + WS)

* **Stack:** `ESP32Async/ESPAsyncWebServer @ 3.12.1` + `ESP32Async/AsyncTCP @
  3.6.1` — the maintained fork, verified against arduino-esp32 2.0.17 (its
  own CI builds this core generation). `AsyncWebSocket` rides the **same
  port 80** as the webapp. Webapp = gzipped HTML/JS served from PROGMEM
  (`beginResponse_P` + `Content-Encoding: gzip`). `ws.cleanupClients()` goes
  in the loop; per-client queue-full discards (v3.11+ default) — fine for
  two phones.
* **Seats by URL:** `honk.local/front` and `honk.local/back` — the URLs say
  where to stand. Third+ phones get a read-only lobby/standings view.
* **Fixed three-button protocol** (standing rule, keeps games small): phones
  send `{seat, button, press|release}`; joining is `J <seat> <name>`. No
  generic button vocabulary. Hold to-repeat is the game's own dt-based
  business — the protocol stays dumb.
* **Seat liveness** (bench lesson, 2026-12-10): a page frozen into the
  back-forward cache keeps its TCP alive — no disconnect event ever fires,
  so socket state cannot decide seat ownership. Seats are held by
  **claims**; every client sends a keepalive (`K`) every 2 s, and a claim
  silent >6 s is treated as the player leaving — void mid-game, seat freed
  otherwise (bench-tunable `CLAIM_TIMEOUT_MS` in arena.h).
* **Webapp UI** (English): name entry (≤5 chars alphanumeric; dropdown =
  phone localStorage ∪ the device-served standings names — a returning
  player finds themselves on any phone), READY view, button row
  **LEFT · POWER · RIGHT** (user-specified order), game-over + standings
  views.
* **Names** are the standings identity: matched case-insensitively after
  trimming ("MAX" = "max"); first-seen casing kept for display.

### Join experience

* SoftAP **HONK**, open (nothing on a goose to protect; GINGERBEAR — the
  2024-era web-form rig's SSID — is retired). mDNS `honk.local`
  (ESPmDNS works in AP mode).
* The LCD lobby shows a **WiFi join-QR** (`WIFI:T:nopass;S:HONK;;`) so a
  camera scan joins the network in one step, with the seat URLs in large
  text beside it. One QR cannot reliably do WiFi join AND URL — QR does the
  network, the text does the address.

### Standings storage

* **NVS (Preferences), one blob** — the whole standings table — rewritten at
  each game end. Power-cut-safe by design: a mid-party battery swap cannot
  corrupt it. SD was rejected for exactly this (FAT is fragile under this
  project's routine abrupt power cuts, and PC-readability is redundant —
  phones and the LCD show standings live). The TF card stays a later idea
  for webapp hosting / image assets, out of the standings path.
* Write volume trivial: tens of small writes per party vs decades of NVS
  wear headroom.

### Bench fast boot (`env:s3_bench`)

Iteration accelerator (added 2026-12-10): `pio run -e s3_bench -t upload`
builds the same firmware with `-DARENA_BENCH` — the device **boots straight
into pong** with **device-held seats** (named FRONT/BACK, unclaimed, so any
phone takes a seat over by joining) and skips the lobby and READY arming
entirely: flash → game running, **no phones needed for rendering checks**.
Banner wins are shown but do not touch the standings (no FRONT/BACK
pollution). A win/void note lands back in the game at once instead of the
lobby. Party firmware stays `env:s3_lcd` — the bench paths don't compile
there. Phone shortcut: `/front#MAX` auto-joins (bookmark it).

### Still true from the old deferred list

* Latency: WS hub first (50–100 ms, equal for both players — fair); native
  UDP apps are the later low-latency upgrade if a game ever needs it. One
  radio during play — WiFi only, BLE off.
* Wiring: inject 5 V+GND at each panel root (front, back, wing roots) —
  don't chain power through the wings to reach the back panel.
* Future game candidates (content, additive): mini-Tetris on the 5-wide
  well, battleship-like with hidden info in the referee, dual snake / stack
  tower. Ghost AI (referee plays an empty seat) is the first post-slice
  feature.

## Bench verification

### Phase 6 — drawing (2026-12-09, complete)

* [x] Flick flips pages both ways; slow drags still draw the trail
* [x] Play view shows `drawing 1/1`; START inverts while pressed
* [x] START enters drawing, demo turns off, animation resumes on exit
* [x] Finger paints the mirrored canvas on both panels — bench-verified
      2026-12-09: `cellX` needed the inversion (drawing mirrored without it),
      `cellY` upright; a follow-up finding — the rightmost column stayed dark
      even when drawn on — fixed by mapping bands over the exclusive size
      (172/320) instead of the last index (171/319), which had squeezed the
      extreme cell to one LCD pixel of touch range
* [x] ✕ tap exits; a stroke dragging through the corner does not
* [x] BOOT exits
* [x] Wings glow faintly while drawing runs (hue color at L = 0.1) —
      implemented in the final drawing mode, 2026-12-09
* [x] Settings sliders still work from the animations page

### Phase 7 — arena slice (open)

* [ ] `modes[]` gains `pong`; play view shows it after drawing; START
      handover works (demo off, LCD/touch handed over)
* [ ] Entering pong boots softAP **HONK**; leaving the mode stops the radio;
      the last animation resumes
* [ ] Webapp loads at `honk.local` (phone + laptop); WS connects on port 80
* [ ] WiFi QR on the LCD lobby joins a phone to HONK in one scan
* [ ] Seat URLs `/front` + `/back` land the right phones in the right seats;
      a third phone gets the read-only lobby
* [ ] Name entry: ≤5 chars enforced; localStorage dropdown persists;
      device-served names appear; "MAX" merges with "max"
* [ ] READY: the game starts only when both players arm; rematch re-arms
      through READY
* [ ] ControllerStream: press/release events reach the game with the right
      seat and referee-receipt `ms`
* [x] pong (2026-12-11): paddles answer left/right; powerhit timer; P2's
      panel shows the 180° view; wings run the game's animations — played
      with a tester. Full-match first-to-5 scoring through `arena::win` not
      yet re-verified with the real game (that path was verified via the
      scaffold's auto-win)
* [ ] `arena.win(seat)` → banner → +1 in the standings → READY/lobby per
      seat occupancy
* [ ] Standings survive a power pull (NVS); top-5 shows on LCD lobby + webapp
* [ ] Disconnect mid-game → immediate void, no +1, lobby resumes
* [ ] ✕/BOOT exits from any phase; `late` cap + backlight still follow
      `config.late` during the arena
* [ ] Demo never selects pong (existing rule)
