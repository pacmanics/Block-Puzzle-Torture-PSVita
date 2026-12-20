#include "view.hpp"
#include "cinematic.hpp"
#include <cassert>
#include <cstdio>
using namespace bp;
int main() {
  // Check that the sampled film ends at the original, distinct floor slots.
  auto *film = std::fopen("build/assets/kiln-motion.dat", "rb");
  assert(film);
  uint32_t sizes[3]{};
  assert(std::fread(sizes, sizeof(uint32_t), 3, film) == 3);
  assert(sizes[0] == 94 && sizes[1] == 111 && sizes[2] > 2);
  std::vector<std::array<float, 2>> slots(sizes[2]);
  assert(std::fread(slots.data(), sizeof(slots[0]), slots.size(), film) == slots.size());
  for (unsigned i = 0; i < sizes[0] + sizes[1]; ++i) {
    KilnFrame frame{};
    assert(std::fread(&frame, sizeof(frame), 1, film) == 1);
    auto camera = SceneCamera::look(frame.eye, frame.eye + frame.forward, 600);
    auto local = camera.local(frame.tile);
    assert(std::isfinite(local.z) && local.z > .1f);
  }
  for (const auto &slot : slots) {
    std::array<KilnFrame, 20> frames{};
    assert(std::fread(frames.data(), sizeof(frames[0]), frames.size(), film) == frames.size());
    assert(frames[0].tile.y > 1);
    assert(frames[18].tile.x == slot[0] && frames[18].tile.z == slot[1]);
    assert(frames[18].tile.y == 0 && frames[19].tile.y == 0);
  }
  assert(std::hypot(slots[0][0] - slots[1][0], slots[0][1] - slots[1][1]) == 2);
  assert(std::fgetc(film) == EOF && std::fclose(film) == 0);
  for (int cells = 4; cells <= 7; ++cells)
    assert(std::abs(tileThickness(cells) / (4.f / cells) - .34f) < .001f);
  Board three;
  static_cast<Level &>(three) = loadLevel(3, false);
  auto initial = layout(three);
  assert(three.put(1, {0, 0}) && three.put(0, {1, 1}));
  auto placed = layout(three);
  assert(placed[0].scale == unit && placed[1].scale == unit);
  for (int i : {2, 3, 4}) {
    assert(initial[i].x == placed[i].x && initial[i].y == placed[i].y &&
           initial[i].scale == placed[i].scale);
    assert(std::abs(placed[i].scale / unit - .43f) < .001f);
  }
  float home = initial[2].scale;
  assert(carriedScale(three, {215, 247}, home) == unit);
  assert(carriedScale(three, {616, 240}, home) == home);
  float last = home;
  for (int x = 608; x >= 210; x--) {
    float current = carriedScale(three, {float(x), 240}, home);
    assert(current >= last - .001f && current - last < 1);
    last = current;
  }
  int cells = 0;
  for (int k = 0; k < 1700; k++) {
    Board b;
    static_cast<Level &>(b) = record(k);
    auto board = boardPose(b);
    bool bin = b.target != 0;
    for (int y = 0; y < b.n; y++)
      for (int x = 0; x < b.n; x++) {
        auto q = board.at(x + .5f, y + .5f);
        auto top = project(q.x, q.y, .34f * board.scale, bin);
        assert(top.x > 50 && top.x < (bin ? 455 : 365) && top.y > 115 &&
               top.y < (bin ? 449 : 395));
        auto local = board.local(plane(top, .34f * board.scale, bin));
        assert(std::abs(local.x - x - .5f) < .001f &&
               std::abs(local.y - y - .5f) < .001f);
      }
    auto poses = layout(b);
    for (int i = 0; b.valid(i); i++) {
      auto a = poses[i];
      assert(a.scale > 0);
      for (auto c : b.pieces[i].cells) {
        auto pt = a.at(c.x + .5f, c.y + .5f);
        auto screen = project(pt.x, pt.y, .34f * a.scale, bin);
        assert(screen.x > 365 && screen.x < (bin ? 861 : 745) &&
               screen.y > 56 && screen.y < 486);
        assert(pick(b, poses, screen) == i);
        cells++;
      }
    }
  }
  printf("%d selectable rack cells\n", cells);
}
