# led_christmas

A 200-pixel WS2812 goose costume driven by an ESP32-S3 with a 1.47" touch LCD:
non-interactive light shows, finger-painting on the costume, and small games,
all selected from the touchscreen.

## Language

### Modes

**Animation**:
A non-interactive light mode that runs on its own from the strip config; the
device enumerates 23 of them (plus bench slots above the enumeration).
_Avoid_: mode (alone — interactive modes are also "modes"), effect, pattern

**Interactive mode**:
A mode where a person drives the strip live through the touchscreen LCD
(drawing, games). Runs under a begin/tick/end contract instead of the
animation loop.
_Avoid_: app, activity

**Game**:
An interactive mode with rules and an objective (duck-hunt style). A subset of
interactive modes — drawing is one, games are not the only kind.
_Avoid_: mini-game

**Drawing**:
The interactive mode where the finger paints on the virtual canvas. Not a game.
_Avoid_: paint mode, freehand

**Demo**:
The auto-cycling random walk that re-randomizes animation and params every
~15 s. Animations only — it never selects or disturbs interactive modes; starting
any interactive mode turns it off.
_Avoid_: demo mode (redundant), screensaver

### UI surfaces

**Play view**:
The top-level selection UI for interactive modes, laid out like the animation
page; its center button is START instead of the settings cog.
_Avoid_: game selection UI, game menu, launcher

**Page**:
A top-level screen of the LCD UI (animations page, play page). A fast
horizontal flick on the free info area flips between pages; the ◀/▶ buttons
step within a page.
_Avoid_: tab, screen (ambiguous with the physical display)

### Costume geography

**Panel**:
One 5×10 pixel patch (front or back of the costume); both show the mirrored
canvas upright for spectators.
_Avoid_: screen (that's the LCD), board

**Wings**:
The two 50-pixel arm chains (right = chain 50..99, left = chain 150..199).
They sit outside the panel canvas; interactive modes drive them directly via
the chain API and decide what they show (framework leaves them to decay dark).
_Avoid_: arms, sleeves

**Span**:
The 10-wide wrap-around world of both panels side by side in body-circumference
order, so sprites cross the seam at the wearer's left side.
_Avoid_: wrap canvas, panorama

**Bench slot**:
An animation index above the enumeration (full-white test, layout check) that
demo and the UI never pick; selected only by setting the index directly.
_Avoid_: test mode, hidden mode
