#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
namespace vita {
struct Point {
  float x = 0, y = 0;
};
struct Rect {
  int x, y, w, h;
};
struct Layout {
  Rect board{16, 56, 464, 464}, rack{496, 56, 448, 368},
      tools{496, 432, 448, 88}, header{16, 0, 928, 48};
  Point cell(int col, int row, int n) const {
    float pitch = float(board.w) / n;
    return {board.x + (col + .5f) * pitch, board.y + (row + .5f) * pitch};
  }
};
struct Range {
  int lo, hi;
  float map(int v, int extent) const {
    if (hi <= lo)
      return 0;
    return float(std::clamp(v, lo, hi) - lo) * (extent - 1) / (hi - lo);
  }
};
enum class Direction { none, left, right, up, down };
constexpr unsigned Confirm = 1, Back = 2, Cut = 4, Hint = 8, Undo = 16;
struct Pad {
  Direction direction = Direction::none;
  unsigned buttons = 0;
};
inline Direction direction(int x, int y, int stickX, int stickY) {
  if (!x && !y) {
    if (std::max(std::abs(stickX), std::abs(stickY)) < 45)
      return Direction::none;
    x = stickX;
    y = stickY;
  }
  if (std::abs(y) > std::abs(x))
    return y < 0 ? Direction::up : Direction::down;
  return x < 0 ? Direction::left : Direction::right;
}
struct PadRepeat {
  Direction held = Direction::none;
  unsigned buttons = 0;
  bool waitNeutral = false;
  float untilRepeat = 0;

  Pad step(Pad raw, float dt, bool enabled) {
    Pad fire{Direction::none, raw.buttons & ~buttons};
    buttons = raw.buttons;
    if (!enabled) {
      waitNeutral = raw.direction != Direction::none;
      held = Direction::none;
      return {};
    }
    if (raw.direction == Direction::none) {
      waitNeutral = false;
      held = Direction::none;
    } else if (!waitNeutral) {
      if (held != raw.direction) {
        held = fire.direction = raw.direction;
        untilRepeat = .29f;
      } else if ((untilRepeat -= dt) <= 0) {
        fire.direction = held;
        untilRepeat = .095f;
      }
    }
    return fire;
  }
};
inline Point directionVector(Direction d) {
  return {float((d == Direction::right) - (d == Direction::left)),
          float((d == Direction::down) - (d == Direction::up))};
}
inline float focusScore(Point from, Point to, Direction direction) {
  auto d = directionVector(direction);
  float x = to.x - from.x, y = to.y - from.y;
  float forward = x * d.x + y * d.y;
  float across = std::abs(y * d.x - x * d.y);
  return forward > 1 ? forward + 2.8f * across : INFINITY;
}
enum class Event { idle, move, press, release, cancel };
struct Contact {
  int id;
  Point pos;
};
struct Sample {
  std::array<Contact, 8> fingers{};
  int count = 0;
  Pad pad{};
  bool start = false, select = false;
  bool interrupted = false, touchLost = false;
};
struct Shortcuts {
  bool startHeld = false, selectHeld = false;
  void edges(Sample &s) {
    bool a = s.start, b = s.select;
    s.start = a && !startHeld;
    s.select = b && !selectHeld && !a;
    startHeld = a;
    selectHeld = b;
  }
};
class Pointer {
  int finger = -1;
  bool waitClear = false;

public:
  Point pos{480, 272};
  Event step(const Sample &s) {
    if (s.interrupted || s.touchLost || s.count < 0 ||
        s.count > int(s.fingers.size())) {
      waitClear = true;
      bool active = finger >= 0;
      finger = -1;
      return active ? Event::cancel : Event::idle;
    }
    if (waitClear) {
      waitClear = s.count != 0;
      return Event::idle;
    }
    if (finger >= 0) {
      for (int i = 0; i < s.count; i++)
        if (s.fingers[i].id == finger) {
          pos = s.fingers[i].pos;
          return Event::move;
        }
      finger = -1;
      waitClear = s.count != 0;
      return Event::release;
    }
    if (!s.count)
      return Event::idle;
    finger = s.fingers[0].id;
    pos = s.fingers[0].pos;
    return Event::press;
  }
};
} // namespace vita
