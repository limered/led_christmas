#pragma once
#include <Arduino.h>

// Touch event stream — normalizes the AXS5106L's raw polls (fed at ~2 ms by
// ui.service()) into the events the page UI and the interactive modes
// consume:
//
//   Press    first down of a physical touch. The chip re-fires INT in bursts
//            while a finger stays down, but up-gaps shorter than SETTLE_MS
//            keep the touch active — re-fires do NOT produce new presses.
//   Move     position change while down, throttled to MOVE_MIN px per event.
//   Release  the finger has been up for SETTLE_MS (the settle window swallows
//            the chip's re-fire up-gaps).
//
// Consumers drain the same ring; only one consumer is active at a time (the
// page UI while no mode runs, the running mode otherwise — main.cpp owns the
// switch). Ring overflow drops the OLDEST events: a stale sample is worth
// less than the freshest one.
//
// Reserved-zone presses: pressFilter (installed by the UI while a mode runs)
// lets the framework keep a touch for itself (the exit button). A press
// starting inside the returned zone emits nothing; if the touch stays inside
// the zone until it settles, takeTap() reports one clean tap for the
// framework to act on. Dragging out of the zone cancels the tap — the stroke
// belongs to the mode, it just loses the part that started in the corner.

enum class TouchEventKind : uint8_t
{
  Press,
  Move,
  Release
};

struct TouchEvent
{
  TouchEventKind kind;
  int16_t x, y;   // position at the event
  int16_t dx, dy; // delta since the previous down sample (0 for Press/Release)
  uint32_t ms;    // millis() at the poll that produced the event
};

struct TouchZone
{
  int16_t x, y, w, h;
  inline bool contains(int16_t px, int16_t py) const
  {
    return px >= x && px < x + w && py >= y && py < y + h;
  }
};

class TouchStream
{
public:
  static constexpr uint32_t SETTLE_MS = 100; // same window the Phase 4 UI used
  static constexpr int16_t MOVE_MIN = 2;     // px between emitted moves
  static constexpr uint8_t CAPACITY = 24;    // one 30 fps frame is ~17 polls

  // Press-edge filter: return a zone to consume the whole touch (framework
  // button), or nullptr to pass the touch through to consumers.
  const TouchZone *(*pressFilter)(int16_t x, int16_t y) = nullptr;

  inline void feed(bool down, int16_t x, int16_t y)
  {
    uint32_t now = millis();
    if (down)
    {
      lastDownMs = now;
      if (!active)
      {
        active = true;
        lastX = x;
        lastY = y;
        const TouchZone *z = pressFilter ? pressFilter(x, y) : nullptr;
        if (z)
        {
          swallowed = true;
          swallowZone = *z;
          swallowLeft = false;
        }
        else
        {
          emit(TouchEventKind::Press, x, y, 0, 0, now);
        }
        return;
      }
      if (swallowed)
      {
        if (!swallowZone.contains(x, y))
          swallowLeft = true; // left the reserved zone: never a tap
        return;
      }
      int16_t dx = x - lastX, dy = y - lastY;
      if (dx >= MOVE_MIN || dx <= -MOVE_MIN || dy >= MOVE_MIN || dy <= -MOVE_MIN)
      {
        emit(TouchEventKind::Move, x, y, dx, dy, now);
        lastX = x;
        lastY = y;
      }
    }
    else if (active && now - lastDownMs > SETTLE_MS)
    {
      // Settled release: the finger has been up for SETTLE_MS.
      if (swallowed)
      {
        if (!swallowLeft)
          swallowTap = true; // clean press+release inside the reserved zone
        swallowed = false;
      }
      else
      {
        emit(TouchEventKind::Release, lastX, lastY, 0, 0, now);
      }
      active = false;
    }
  }

  // True while a finger is down (settle window included) — used to decide
  // whether a transition still has an ongoing touch to swallow.
  inline bool down() const { return active; }

  inline bool available() const { return count > 0; }

  inline bool next(TouchEvent &out)
  {
    if (count == 0)
      return false;
    out = ring[head];
    head = (head + 1) % CAPACITY;
    count--;
    return true;
  }

  // True once per reserved-zone touch that settled as a clean tap; reading
  // clears the flag.
  inline bool takeTap()
  {
    bool t = swallowTap;
    swallowTap = false;
    return t;
  }

private:
  inline void emit(TouchEventKind kind, int16_t x, int16_t y, int16_t dx, int16_t dy, uint32_t ms)
  {
    if (count == CAPACITY) // drop oldest
    {
      head = (head + 1) % CAPACITY;
      count--;
    }
    ring[(head + count) % CAPACITY] = TouchEvent{kind, x, y, dx, dy, ms};
    count++;
  }

  TouchEvent ring[CAPACITY];
  uint8_t head = 0, count = 0;
  bool active = false;
  uint32_t lastDownMs = 0;
  int16_t lastX = 0, lastY = 0;
  bool swallowed = false;
  bool swallowLeft = false;
  bool swallowTap = false;
  TouchZone swallowZone = {0, 0, 0, 0};
};

TouchStream touchStream; // single definition (header-only project: main.cpp is the only TU)
