#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// Controller events — the phone side of the mode input seam
// (docs/interactive-modes.md "The seam"). Fed from the WebSocket handler,
// which runs in the async_tcp task, while the arena game drains in loop()
// — so unlike TouchStream (fed and drained from loop(), lock-free by
// construction) this is a FreeRTOS queue.
//
// Fixed three-button protocol (standing rule, CONTEXT.md "Phone
// controller"): every game controls with exactly LEFT / RIGHT / ACTION.
// Press AND release both travel; hold-to-repeat is the game's own
// dt-based business — the protocol stays dumb.

enum class ButtonKind : uint8_t
{
  Press,
  Release
};

enum class Button : uint8_t
{
  LEFT,
  RIGHT,
  ACTION
};

struct ButtonEvent
{
  uint8_t seat;      // 0 = front, 1 = back (arena::FRONT / arena::BACK)
  Button button;
  ButtonKind kind;
  uint32_t ms; // millis() at referee receipt — powerhit timing reads this
};

class ControllerStream
{
public:
  inline void ensure()
  {
    if (queue)
      return;
    queue = xQueueCreate(CAPACITY, sizeof(ButtonEvent));
  }

  // From the WS handler (async task). false = queue full, event dropped —
  // a stale button sample is worth less than the freshest one (same
  // policy as TouchStream's ring overflow).
  inline bool feed(const ButtonEvent &e)
  {
    return queue && xQueueSend(queue, &e, 0) == pdTRUE;
  }

  // From the game's tick. Returns false when no event is pending.
  inline bool next(ButtonEvent &out)
  {
    return queue && xQueueReceive(queue, &out, 0) == pdTRUE;
  }

private:
  static constexpr uint8_t CAPACITY = 16;
  QueueHandle_t queue = nullptr;
};

ControllerStream controllerStream; // single definition (header-only project: main.cpp is the only TU)
