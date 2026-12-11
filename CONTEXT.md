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

### Arena

**Arena**:
The two-sided play setup: front and back panels show each player their own
view, wings stay ambient, and the LCD runs the lobby. One referee runs the
whole thing; players join by phone.
_Avoid_: versus mode, two-sided mode

**Referee**:
The device's role in the arena: it holds all match state (including hidden
info), adjudicates results, and talks to the controllers directly. Phones
never sync with each other; no server is in the path.
_Avoid_: game engine, server

**Seat**:
One of the two arena player slots (/front = front panel, /back = back panel
— the URLs say where to stand), joined by URL from the phone controller.
Seats fill organically — whoever wants to play joins; no rotation logic, no
queue. A game needs two real players; an unfilled seat just waits.
_Avoid_: slot (already means animation bench slots), player (the person, not the place)

**Phone controller**:
A phone joined to the device's WiFi, running the webapp the device serves,
acting as one player's input: name entry, then exactly three buttons —
left / right / action — for every game (standing design rule, to keep games
small). One radio while a game runs — WiFi only.
_Avoid_: remote, app

**Lobby**:
The LCD's arena surface between games: seat status, standings, join hint.
Owned by the arena mode like any mode's LCD screen.
_Avoid_: scoreboard (umbrella word), menu

**Standings**:
The persistent name → wins table of the current event: each finished game's
winner gains +1, and the name entered at join is the identity — matched
case-insensitively after trimming, so a returning player re-attaches to their
points from any phone. Exactly one table on the device — no reset UI, no
archives; wiping storage starts the next event fresh.
_Avoid_: scoreboard (also means the LCD view and the in-game readout),
leaderboard, high score

**Void game**:
A match that ends without a result because a seat emptied mid-game: no +1,
no draw, the lobby resumes. Draws do not exist — the referee adjudicates in
arrival order, so a match always resolves or voids.
_Avoid_: abandoned game, walkover, forfeit, draw, tie

**Ready**:
The arming step between lobby and game: with both seats named, each phone
shows READY and the game starts only when both players tap action — the same
gate every rematch passes through. Keeps the moment of start in the players'
hands in a hectic room.
_Avoid_: auto-start, countdown (the short serve delay inside the game is
not the gate)

**Powerhit**:
The action button pressed within a timing window around paddle contact —
the return leaves harder. Timing is judged against referee receipt time,
so connection latency lands inside the window.
_Avoid_: smash, boost, special

**Event**:
One gathering's play session — deliberately NOT modeled: the device keeps a
single standings table with no lifecycle. If a second event ever needs
separating, the plan is dump-and-reset.
_Avoid_: tournament, season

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
