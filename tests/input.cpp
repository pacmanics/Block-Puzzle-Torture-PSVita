#include "input.hpp"
#include "audio.hpp"
#include <cassert>
using namespace vita;
int main() {
  float bus[] = {.25f, -.25f}, samples[] = {.5f, -.5f};
  for (auto cue : {Cue::flies, Cue::lid, Cue::landing, Cue::placement,
                   Cue::voice, Cue::other}) {
    float previous = bus[0];
    mixVoice(cue, samples, bus, 2, .125f);
    assert(bus[0] == previous + .0625f);
    mixVoice(Cue::idleBinKnock, samples, bus, 2, 1);
    assert(bus[0] == previous + .0625f && bus[1] == -bus[0]);
  }
  Range x{12, 1911}, y{10, 1097};
  assert(x.map(0, 960) == 0 && x.map(1911, 960) == 959 &&
         y.map(2000, 544) == 543);
  Range invalid{4, 4};
  assert(invalid.map(200, 960) == 0);
  Layout layout;
  for (auto r : {layout.board, layout.rack, layout.tools, layout.header}) {
    assert(r.x >= 0 && r.y >= 0 && r.x + r.w <= 960 && r.y + r.h <= 544);
  }
  assert(layout.board.x + layout.board.w <= layout.rack.x &&
         layout.rack.y + layout.rack.h <= layout.tools.y);
  for (int n = 1; n <= 16; ++n)
    for (int j = 0; j < n; ++j)
      for (int i = 0; i < n; ++i) {
        auto p = layout.cell(i, j, n);
        assert(p.x >= 16 && p.x < 480 && p.y >= 56 && p.y < 520);
      }
  Shortcuts keys;
  Sample key;
  key.start = true;
  keys.edges(key);
  assert(key.start);
  key.start = true;
  keys.edges(key);
  assert(!key.start);
  key.select = true;
  keys.edges(key);
  assert(key.select);
  key.select = true;
  keys.edges(key);
  assert(!key.select);
  key = {};
  keys.edges(key);
  key.select = true;
  keys.edges(key);
  assert(key.select);
  assert(direction(0, 0, 30, -35) == Direction::none);
  assert(direction(0, 0, -70, 32) == Direction::left);
  assert(direction(0, 1, -70, 32) == Direction::down);
  PadRepeat repeat;
  Pad right{Direction::right, Confirm};
  auto first = repeat.step(right, 0, true);
  assert(first.direction == Direction::right && first.buttons == Confirm);
  assert(repeat.step(right, .1f, true).direction == Direction::none);
  auto held = repeat.step(right, .2f, true);
  assert(held.direction == Direction::right && held.buttons == 0);
  assert(repeat.step(right, .2f, false).direction == Direction::none);
  assert(repeat.step(right, .2f, true).direction == Direction::none);
  repeat.step({}, .01f, true);
  first = repeat.step(right, .01f, true);
  assert(first.direction == Direction::right && first.buttons == Confirm);
  assert(focusScore({0, 0}, {40, 0}, Direction::right) <
         focusScore({0, 0}, {20, 40}, Direction::right));
  assert(!std::isfinite(focusScore({0, 0}, {-40, 0}, Direction::right)));
  Pointer p;
  Sample s;
  auto tick = [&] { return p.step(s); };
  assert(tick() == Event::idle);
  s.count = 1;
  s.fingers[0] = {3, {15, 18}};
  assert(tick() == Event::press);
  s.count = 2;
  s.fingers[1] = {3, {55, 90}};
  s.fingers[0].id = 2;
  assert(tick() == Event::move && p.pos.x == 55);
  s.count = 1;
  assert(tick() == Event::release && tick() == Event::idle);
  s.count = 0;
  tick();
  s.count = 1;
  assert(tick() == Event::press);
  s.touchLost = true;
  assert(tick() == Event::cancel);
  s.touchLost = false;
  assert(tick() == Event::idle);
  s.count = 0;
  tick();
  s.count = 9;
  assert(tick() == Event::idle);
}
