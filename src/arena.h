#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <ESPAsyncWebServer.h>
#include <qrcode.h>
#include "lcd.h"
#include "standings.h"
#include "controller_stream.h"
#include "webapp.h"
#include "Animations.h" // the winner-banner show reuses the game's Firework

extern Renderer renderer; // defined in main.cpp

// The arena (docs/interactive-modes.md "Games — the arena", settled
// 2026-12-09): the device is the referee. It holds all match state, serves
// the phone webapp over the softAP, and talks to the controllers directly —
// phones never sync with each other.
//
// Phases (CONTEXT.md "Lobby"/"Ready"/"Void game"):
//   LOBBY  seats open/claimed, standings, join QR — arena's LCD screen
//   READY  both seats named; the game starts when BOTH players arm (tap
//          POWER) — the rematch gate too
//   GAME   arenaGame hooks run; the game owns the LCD and the strip
//   BANNER win note (winner +1, standings) / VOID note (seat left mid-game,
//          no score) — timed, then lands in READY (both seats claimed) or
//          LOBBY
//
// Referee-serialized scoring: the first arena::win() call wins; a same-
// instant double-cross resolves by arrival order. Draws do not exist.
//
// Seats fill organically (URL /front, /back — no rotation, no queue). A
// disconnect voids a running match immediately.
//
// Seat liveness (bench lesson 2026-12-10): a page frozen into the back-
// forward cache keeps its TCP ALIVE — no disconnect event ever fires, so
// socket state cannot be the source of truth. Seats are held by CLAIMS
// (J), every client proves liveness with a keepalive (K, 2 s), and a claim
// silent > CLAIM_TIMEOUT_MS is treated as the player leaving.
//
// THIS FILE is the agent's side of the ownership split; pong.h (the game)
// is the user's.

namespace arena
{
  namespace colors
  {
    constexpr uint16_t BG = 0x0000, TEXT = 0xFFFF, GRAY = 0x8410,
                       HINT = 0x4A69, GREEN = 0x07E0, CYAN = 0x07FF,
                       YELLOW = 0xFFE0;
  }

  // ---- the seam (what pong.h writes against) ----
  struct ArenaGame
  {
    const char *name;       // play view + lobby
    uint8_t fps;            // pacing while the game runs
    void (*start)();        // both seats armed -> game on
    void (*tick)(float dt); // drain controllers, update field, draw LCD + strip
    void (*stop)();         // game over or voided: park state (survives re-entry)
  };

  enum class Phase : uint8_t
  {
    LOBBY,
    READY,
    GAME,
    BANNER, // win note
    VOID    // seat left mid-game note
  };

  constexpr uint8_t FRONT = 0, BACK = 1;
  constexpr uint32_t NOTE_MS = 4000;      // BANNER/VOID note duration
  constexpr uint32_t CLAIM_TIMEOUT_MS = 6000; // silent claim = player gone
  constexpr const char *AP_SSID = "HONK";

  struct Seat
  {
    uint32_t claimerId = 0; // ws client id of the claimer; 0 = unclaimed
    char name[standings::NAME_LEN + 1] = "";
    bool armed = false;
    uint32_t lastSeenMs = 0; // last K/J/B from the claimer (staleness check)
  };

  Seat seats[2];
  Phase phase = Phase::LOBBY;
  ArenaGame *game = nullptr;
  char noteName[standings::NAME_LEN + 1] = "";
  uint32_t noteUntilMs = 0, noteStartMs = 0;
  uint8_t bannerLaunchNo = 0;  // winner show: launches fired so far (3 max)
  uint32_t bannerNextMs = 0;
  bool radioUp = false;
  bool lcdDirty = true;
  uint32_t lastCleanupMs = 0, lastBeatMs = 0;
  uint32_t httpHits = 0, wsConnects = 0; // bench diagnostics (lobby heartbeat)

  AsyncWebServer server(80);
  AsyncWebSocket ws("/ws");

  // ---- seats ----
  inline int8_t seatOfClaimer(uint32_t cid)
  {
    for (uint8_t i = 0; i < 2; i++)
      if (seats[i].claimerId == cid && seats[i].name[0])
        return i;
    return -1;
  }

  inline bool seatClaimed(uint8_t i)
  {
    return seats[i].claimerId != 0 && seats[i].name[0] != 0;
  }

  inline bool bothClaimed() { return seatClaimed(FRONT) && seatClaimed(BACK); }

  inline void stampSeen(int8_t si)
  {
    if (si >= 0)
      seats[si].lastSeenMs = millis();
  }

#ifdef ARENA_BENCH
  // Device-held seats for the bench: named but unclaimed (claimerId 0 =
  // "held by the referee"), so a real phone takes a seat over by joining.
  // The staleness check never fires on them (seatClaimed() is false), so
  // they survive idle bench sessions.
  inline void ensureBenchSeats()
  {
    const char *names[2] = {"FRONT", "BACK"};
    for (uint8_t i = 0; i < 2; i++)
      if (!seats[i].name[0])
      {
        strcpy(seats[i].name, names[i]);
        seats[i].claimerId = 0;
        seats[i].armed = false;
      }
  }
#endif

  // ---- broadcasts (short text lines; the webapp parses them) ----
  //   S <state> [name]        phase change: LOBBY READY GAME BANNER <w> VOID <l>
  //   D <count> <list>        standings: NAME:wins,NAME:wins (desc)
  //   SC <front> <back>       match score (game -> referee -> phones)
  //   N <seat> <name|->       seat occupancy (claim / free)
  //   A <seat> <0|1>          arming state (READY only)
  //   E <text>                soft error note
  //   K                       keepalive (client -> referee, liveness proof)
  //   H <front|back|spec>     hello (pure greeting — tags hold nothing)
  //   J <front|back> <name>   claim a seat (rename allowed for the claimer)
  //   B <L|R|A> <1|0>         button press/release
  inline String seatLabel(uint8_t i)
  {
    // Device-held (bench) seats look OPEN to phones: claimerId 0 means the
    // referee holds the name and any phone may take the seat over.
    return seats[i].claimerId ? String(seats[i].name) : String("-");
  }

  inline String standingsLine()
  {
    char list[300];
    standings::format(list, sizeof(list));
    String s = "D ";
    s += standings::count;
    if (standings::count)
    {
      s += " ";
      s += list;
    }
    return s;
  }

  inline String phaseLine()
  {
    switch (phase)
    {
    case Phase::LOBBY:
      return "S LOBBY";
    case Phase::READY:
      return "S READY";
    case Phase::GAME:
      return "S GAME";
    case Phase::BANNER:
      return String("S BANNER ") + noteName;
    case Phase::VOID:
      return String("S VOID ") + noteName;
    }
    return "S LOBBY";
  }

  inline const char *phaseTag()
  {
    switch (phase)
    {
    case Phase::LOBBY:
      return "lobby";
    case Phase::READY:
      return "ready";
    case Phase::GAME:
      return "game";
    case Phase::BANNER:
      return "banner";
    case Phase::VOID:
      return "void";
    }
    return "?";
  }

  inline void textAll(const String &s) { ws.textAll(s); }

  inline void broadcastSeats()
  {
    textAll(String("N front ") + seatLabel(FRONT));
    textAll(String("N back ") + seatLabel(BACK));
  }

  inline void broadcastArmFlags()
  {
    textAll(String("A front ") + (seats[FRONT].armed ? '1' : '0'));
    textAll(String("A back ") + (seats[BACK].armed ? '1' : '0'));
  }

  inline void broadcastPhase()
  {
    textAll(phaseLine());
    if (phase == Phase::READY)
      broadcastArmFlags();
  }

  inline void broadcastStandings() { textAll(standingsLine()); }

  // The game publishes the match score (seam extension, 2026-12-11): the
  // referee relays it to the phones as `SC <front> <back>`; phones render
  // it during the match. Reset is the game's business — it publishes 0:0
  // at start.
  uint8_t scoreFront = 0, scoreBack = 0;
  inline void publishScore(uint8_t front, uint8_t back)
  {
    scoreFront = front;
    scoreBack = back;
    textAll(String("SC ") + scoreFront + " " + scoreBack);
  }

  // ---- game transitions ----
  inline void leaveGame()
  {
    if (game && game->stop)
      game->stop();
  }

  inline void landAfterNote()
  {
#ifdef ARENA_BENCH
    // Bench loop: restore device-held seats and re-enter the game at once —
    // no READY gate in bench mode (nothing to arm).
    ensureBenchSeats();
    phase = Phase::GAME;
    lcdDirty = false;
    broadcastPhase();
    if (game && game->start)
      game->start();
    return;
#endif
    if (bothClaimed())
    {
      phase = Phase::READY;
      seats[FRONT].armed = seats[BACK].armed = false;
    }
    else
    {
      phase = Phase::LOBBY;
    }
    lcdDirty = true;
    broadcastPhase();
  }

  inline void enterGame()
  {
    phase = Phase::GAME;
    lcdDirty = false; // the game owns the LCD from its first tick
    broadcastPhase();
    Serial.println("[arena] GAME on");
    if (game && game->start)
      game->start();
  }

  // The game's single report (the seam): first call wins — referee
  // serialization, no tie state exists.
  inline void win(uint8_t seat)
  {
    if (phase != Phase::GAME || seat > BACK || !seats[seat].name[0])
      return;
    leaveGame(); // the game ends here — tick() will no longer be called
    // Bench wins skip the standings: FRONT/BACK placeholder names must not
    // pollute the party table.
    const char *stored = seats[seat].name;
#ifndef ARENA_BENCH
    stored = standings::addWin(seats[seat].name);
#endif
    strncpy(noteName, stored ? stored : seats[seat].name, sizeof(noteName) - 1);
    noteName[sizeof(noteName) - 1] = 0;
    phase = Phase::BANNER;
    noteStartMs = millis();
    noteUntilMs = noteStartMs + NOTE_MS;
    // Victory show: 3 firework launches at random positions (GoToMode0
    // randomizes the column across both panels), spread over the note.
    bannerLaunchNo = 0;
    bannerNextMs = noteStartMs + 400;
    lcdDirty = true;
    Serial.printf("[arena] WIN %s (+1)\n", noteName);
    broadcastPhase();
    broadcastStandings();
  }

  inline void freeSeat(uint8_t i)
  {
    seats[i].claimerId = 0;
    seats[i].name[0] = 0;
    seats[i].armed = false;
    broadcastSeats();
  }

  // Consequences of a seat emptying (disconnect or staleness): void a
  // running match immediately (settled), else just re-render.
  inline void seatLeft(uint8_t i)
  {
    strncpy(noteName, seats[i].name, sizeof(noteName) - 1);
    noteName[sizeof(noteName) - 1] = 0;
    freeSeat(i);
    Serial.printf("[arena] %s left (%s)\n", i == FRONT ? "front" : "back", noteName);
    if (phase == Phase::GAME)
    {
      leaveGame();
      phase = Phase::VOID;
      noteUntilMs = millis() + NOTE_MS;
      lcdDirty = true;
      Serial.println("[arena] VOID - no score");
      broadcastPhase();
    }
    else if (phase == Phase::READY)
    {
      phase = Phase::LOBBY;
      lcdDirty = true;
      broadcastPhase();
    }
    else
    {
      lcdDirty = true;
    }
  }

  inline void onClientGone(uint32_t cid)
  {
    int8_t si = seatOfClaimer(cid);
    if (si >= 0)
      seatLeft(si);
  }

  // ---- protocol ----
  inline void handleLine(uint32_t cid, const String &line)
  {
    int sp = line.indexOf(' ');
    String cmd = sp < 0 ? line : line.substring(0, sp);
    String arg = sp < 0 ? String() : line.substring(sp + 1);
    arg.trim();

    if (cmd == "H")
    { // hello: which URL am I on? Pure greeting — nothing is tagged, so a
      // frozen page can never hold a seat hostage.
      AsyncWebSocketClient *c = ws.client(cid);
      if (!c)
        return;
      c->text(standingsLine());
      c->text(phaseLine());
      c->text(String("SC ") + scoreFront + " " + scoreBack);
      broadcastSeats();
      int8_t want = arg == "front" ? FRONT : arg == "back" ? BACK : -1;
      if (want >= 0 && seatClaimed(want))
        c->text(String("E seat taken by ") + seats[want].name);
      return;
    }

    if (cmd == "K")
    { // keepalive: the page's liveness proof (frozen pages stop sending)
      stampSeen(seatOfClaimer(cid));
      return;
    }

    if (cmd == "J")
    { // claim a seat: "J <front|back> <name>"
      int sp2 = arg.indexOf(' ');
      if (sp2 < 0)
        return;
      String want = arg.substring(0, sp2);
      String nmRaw = arg.substring(sp2 + 1);
      nmRaw.trim();
      uint8_t w = want == "front" ? FRONT : want == "back" ? BACK : 255;
      if (w == 255)
        return;
      if (seatClaimed(w) && seats[w].claimerId != cid)
      {
        AsyncWebSocketClient *c = ws.client(cid);
        if (c)
          c->text(String("E seat taken by ") + seats[w].name);
        return;
      }
      char nm[standings::NAME_LEN + 1];
      if (standings::normalize(nmRaw.c_str(), nm) == 0)
      {
        AsyncWebSocketClient *c = ws.client(cid);
        if (c)
          c->text("E name: 1-5 letters/digits");
        return;
      }
      seats[w].claimerId = cid;
      strcpy(seats[w].name, nm);
      seats[w].armed = false;
      seats[w].lastSeenMs = millis();
      lcdDirty = true;
      Serial.printf("[arena] %s claimed by %s (cid %u)\n",
                    w == FRONT ? "front" : "back", nm, (unsigned)cid);
      broadcastSeats();
      if (phase == Phase::LOBBY)
      {
        if (bothClaimed())
        {
          phase = Phase::READY;
          seats[FRONT].armed = seats[BACK].armed = false;
          broadcastPhase();
          Serial.println("[arena] READY - waiting for both to arm");
        }
        else
        {
          // Re-send the phase so the joining phone re-renders into the
          // "waiting for the other player" view (N lines go first, so
          // seatState is fresh when the S line lands).
          broadcastPhase();
        }
      }
      else if (phase == Phase::GAME || phase == Phase::BANNER || phase == Phase::VOID)
      {
        // Mid-game claim (bench takeover): tell the claimer which phase is
        // running so their UI lands on the buttons, not the join view.
        AsyncWebSocketClient *me = ws.client(cid);
        if (me)
          me->text(phaseLine());
      }
      return;
    }

    if (cmd == "B")
    { // button press/release (arming in READY, game input in GAME)
      int sp2 = arg.indexOf(' ');
      if (sp2 < 0)
        return;
      String b = arg.substring(0, sp2);
      String pv = arg.substring(sp2 + 1);
      pv.trim();
      bool pressed = pv == "1";
      int8_t si = seatOfClaimer(cid);
      stampSeen(si);

      if (phase == Phase::READY)
      {
        // ACTION press = arming (consumed by the referee, not streamed)
        if (b == "A" && pressed && si >= 0 && !seats[si].armed)
        {
          seats[si].armed = true;
          broadcastArmFlags();
          lcdDirty = true;
          Serial.printf("[arena] %s armed\n", si == FRONT ? "front" : "back");
          if (seats[FRONT].armed && seats[BACK].armed)
            enterGame();
        }
      }
      else if (phase == Phase::GAME && si >= 0)
      {
        Button btn = b == "L" ? Button::LEFT : b == "R" ? Button::RIGHT
                                                       : Button::ACTION;
        controllerStream.feed(ButtonEvent{(uint8_t)si, btn,
                                          pressed ? ButtonKind::Press : ButtonKind::Release,
                                          millis()});
      }
    }
  }

  inline void onWsEvent(AsyncWebSocket *, AsyncWebSocketClient *client,
                        AwsEventType type, void *arg, uint8_t *data, size_t len)
  {
    if (type == WS_EVT_CONNECT)
    {
      wsConnects++;
      lcdDirty = true; // live client count on the lobby
      Serial.printf("[arena] ws %u connected\n", (unsigned)client->id());
    }
    else if (type == WS_EVT_DISCONNECT)
    {
      Serial.printf("[arena] ws %u gone\n", (unsigned)client->id());
      lcdDirty = true;
      onClientGone((uint32_t)client->id());
    }
    else if (type == WS_EVT_DATA)
    {
      AwsFrameInfo *info = (AwsFrameInfo *)arg;
      if (!(info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT))
        return;
      String line;
      line.reserve(len);
      for (size_t i = 0; i < len; i++)
        line += (char)data[i];
      handleLine(client->id(), line);
    }
  }

  // ---- radio + http ----
  inline void serveApp(AsyncWebServerRequest *r)
  {
    httpHits++;
    // Never cached: a stale webapp from an older flash is a debugging trap.
    AsyncWebServerResponse *res = r->beginResponse(
        200, "text/html", (const uint8_t *)WEBAPP_HTML, sizeof(WEBAPP_HTML) - 1);
    res->addHeader("Cache-Control", "no-store");
    r->send(res);
  }

  inline void installRoutes()
  {
    static bool done = false;
    if (done)
      return;
    done = true;
    server.on("/", HTTP_GET, serveApp);
    server.on("/front", HTTP_GET, serveApp);
    server.on("/back", HTTP_GET, serveApp);
    server.onNotFound(serveApp); // any path = spectator app
    ws.onEvent(onWsEvent);
    server.addHandler(&ws);
  }

  // Mode entry (pong::begin delegates here). Boots the radio on first use;
  // one radio while a game runs — WiFi only, BLE stays off.
  inline void enter(ArenaGame *g)
  {
    game = g;
    phase = Phase::LOBBY;
    noteName[0] = 0;
    lcdDirty = true;
    controllerStream.ensure();
    standings::begin();
    if (!radioUp)
    {
      installRoutes();
      WiFi.mode(WIFI_AP);
      bool apOk = WiFi.softAP(AP_SSID); // open network — nothing to protect
      IPAddress apIp = WiFi.softAPIP();
      bool mdnsOk = MDNS.begin("honk");
      if (mdnsOk)
        MDNS.addService("http", "tcp", 80);
      server.begin();
      radioUp = true;
      Serial.printf("[arena] softAP ok=%d ip=%s mdns=%d - honk.local/front\n",
                    apOk, apIp.toString().c_str(), mdnsOk);
    }
#ifdef ARENA_BENCH
    // Bench fast boot: no lobby ceremony — straight to the game so
    // rendering can be iterated flash → running in seconds. Phones are
    // optional: a joining phone claims a device-held seat live.
    ensureBenchSeats();
    enterGame();
#endif
  }

  // Mode exit (pong::end delegates here): radio off, animation resumes.
  inline void leave()
  {
    if (phase == Phase::GAME)
      leaveGame();
    phase = Phase::LOBBY;
    for (auto &s : seats)
    {
      s.claimerId = 0;
      s.name[0] = 0;
      s.armed = false;
    }
    if (radioUp)
    {
      server.end();
      MDNS.end();
      WiFi.mode(WIFI_OFF);
      radioUp = false;
      Serial.println("[arena] radio off");
    }
  }

  // ---- LCD screens (arena's: lobby / ready / banner-void notes) ----
  // Full redraw per phase ENTRY + on change (event-driven, WS callbacks set
  // lcdDirty) — no per-frame LCD cost outside the game.
  inline void centered(const char *s, int16_t cy, uint8_t size, uint16_t fg,
                       uint16_t bg, int16_t cx = 86)
  {
    int16_t w = (int16_t)strlen(s) * 6 * size;
    lcd->setTextSize(size);
    lcd->setTextColor(fg, bg);
    lcd->setCursor(cx - w / 2, cy - 4 * size);
    lcd->print(s);
  }

  inline void header(const char *title)
  {
    lcd->setTextSize(1);
    lcd->setTextColor(colors::GRAY, colors::BG);
    lcd->setCursor(6, 8);
    lcd->print(title);
    lcd->drawFastHLine(0, 28, 172, colors::GRAY);
  }

  inline void drawWiFiQR(int16_t x0, int16_t y0)
  {
    // Version 2 (25x25), ECC LOW: "WIFI:T:nopass;S:HONK;;" is 22 bytes,
    // v2-L holds 32. One QR does the WiFi join; the seat URLs stay as text
    // beside it (a QR can't reliably do WiFi join AND URL).
    QRCode q;
    static uint8_t data[79]; // qrcode_getBufferSize(2)
    qrcode_initText(&q, data, 2, ECC_LOW, "WIFI:T:nopass;S:HONK;;");
    const uint8_t S = 4;
    for (uint8_t y = 0; y < q.size; y++)
      for (uint8_t x = 0; x < q.size; x++)
        if (qrcode_getModule(&q, x, y))
          lcd->fillRect(x0 + x * S, y0 + y * S, S, S, colors::BG);
  }

  inline void standingsBlock(int16_t y0)
  {
    lcd->setTextSize(1);
    lcd->setTextColor(colors::GRAY, colors::BG);
    lcd->setCursor(6, y0);
    lcd->print("standings");
    standings::Entry rows[5];
    uint8_t n = standings::top(rows, 5);
    for (uint8_t i = 0; i < n; i++)
    {
      lcd->setTextColor(colors::TEXT, colors::BG);
      lcd->setCursor(14, y0 + 14 + i * 12);
      lcd->printf("%u. %-5s %u", i + 1, rows[i].name, rows[i].wins);
    }
  }

  inline void seatText(uint8_t i, int16_t y)
  {
    lcd->setTextSize(1);
    lcd->setTextColor(colors::GRAY, colors::BG);
    lcd->setCursor(6, y);
    lcd->print(i == FRONT ? "front " : "back  ");
    lcd->setTextColor(seats[i].name[0] ? colors::CYAN : colors::HINT, colors::BG);
    lcd->print(seats[i].name[0] ? seats[i].name : "open");
  }

  inline void drawLobby()
  {
    lcd->fillScreen(colors::BG);
    header("arena");
    // Live client count next to the title (updates via lcdDirty on ws
    // connect/disconnect) — instant "is anyone on?" read while hosting.
    lcd->setTextSize(1);
    lcd->setTextColor(colors::GRAY, colors::BG);
    lcd->setCursor(112, 8);
    lcd->printf("ws %u", ws.count());
    lcd->fillRect(20, 34, 132, 132, 0xFFFF); // white card + quiet zone
    drawWiFiQR(36, 50);
    seatText(FRONT, 176);
    seatText(BACK, 190);
    standingsBlock(208);
    lcd->setTextSize(1);
    lcd->setTextColor(colors::HINT, colors::BG);
    // Scheme spelled out: browsers upgrade bare hostnames to https, and the
    // device has no TLS — the single most likely join failure at a party.
    lcd->setCursor(6, 296);
    lcd->print("http://honk.local/front");
    lcd->setCursor(6, 308);
    lcd->printf("http://%s/back", WiFi.softAPIP().toString().c_str());
  }

  inline void seatReadyRow(uint8_t i, int16_t y)
  {
    lcd->setTextSize(2);
    lcd->setTextColor(colors::GRAY, colors::BG);
    lcd->setCursor(6, y);
    lcd->print(i == FRONT ? "front" : "back");
    lcd->setTextColor(seats[i].name[0] ? colors::CYAN : colors::HINT, colors::BG);
    lcd->setCursor(70, y);
    lcd->print(seats[i].name[0] ? seats[i].name : "open");
    if (seats[i].name[0])
    {
      if (seats[i].armed)
        lcd->fillCircle(160, y + 7, 6, colors::GREEN);
      else
        lcd->drawCircle(160, y + 7, 6, colors::GRAY);
    }
  }

  inline void drawReady()
  {
    lcd->fillScreen(colors::BG);
    header("arena ready");
    centered("tap POWER on", 110, 2, colors::TEXT, colors::BG);
    centered("both phones", 136, 2, colors::TEXT, colors::BG);
    seatReadyRow(FRONT, 210);
    seatReadyRow(BACK, 236);
  }

  inline void drawNoteScreen()
  {
    bool w = phase == Phase::BANNER;
    lcd->fillScreen(colors::BG);
    header(w ? "winner" : "void");
    if (w)
    {
      centered(noteName, 108, 3, colors::GREEN, colors::BG);
      centered("+1", 152, 2, colors::TEXT, colors::BG);
    }
    else
    {
      String s = String(noteName) + " left";
      centered(s.c_str(), 108, 2, colors::YELLOW, colors::BG);
      centered("void - no score", 152, 1, colors::HINT, colors::BG);
    }
    standingsBlock(208);
  }

  // ---- per-frame entry point (pong::tick delegates here) ----
  inline void tick(float dt)
  {
    uint32_t now = millis();
    if (now - lastCleanupMs > 1000)
    {
      lastCleanupMs = now;
      ws.cleanupClients(); // browser leaks exhaust the server otherwise
    }

    // Claim staleness: a claimer silent > CLAIM_TIMEOUT_MS has left (frozen
    // bfcache pages hold live TCP — liveness is the keepalive, not the
    // socket). Same consequences as a disconnect, including the mid-game
    // void.
    for (uint8_t i = 0; i < 2; i++)
      if (seatClaimed(i) && now - seats[i].lastSeenMs > CLAIM_TIMEOUT_MS)
        seatLeft(i);

    // Bench heartbeat (all phases — in GAME the claims would otherwise be
    // invisible to the serial monitor): "is the radio up, is anyone
    // reaching us, who holds the seats".
    if (now - lastBeatMs > 2000)
    {
      lastBeatMs = now;
      Serial.printf("[arena] %s | ws:%u http:%u heap:%u | F:%s B:%s\n",
                    phaseTag(), ws.count(), httpHits, ESP.getFreeHeap(),
                    seats[FRONT].name[0] ? seats[FRONT].name : "-",
                    seats[BACK].name[0] ? seats[BACK].name : "-");
    }

    // Winner banner: the strip plays the game's own Firework animation —
    // 3 launches at random positions, one per scheduled slot (budget gate
    // in Animations.h).
    if (phase == Phase::BANNER)
    {
      if (bannerLaunchNo < 3 && now >= bannerNextMs)
      {
        bannerLaunchNo++;
        bannerNextMs = now + 1400;
        firework_budget = 1; // exactly one launch per slot
        GoToMode0();
      }
      Firework(&renderer);
    }

    if ((phase == Phase::BANNER || phase == Phase::VOID) &&
        (int32_t)(now - noteUntilMs) >= 0)
      landAfterNote();

    if (phase == Phase::GAME)
    {
      if (game)
        game->tick(dt);
      return;
    }

    if (lcdDirty)
    {
      lcdDirty = false;
      if (phase == Phase::LOBBY)
        drawLobby();
      else if (phase == Phase::READY)
        drawReady();
      else
        drawNoteScreen();
    }
  }
} // namespace arena
