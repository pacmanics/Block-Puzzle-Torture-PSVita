#pragma once
#include "game.hpp"
namespace bp {
struct Guide {
  int index = -1;
  Cell goal{};
  Seam cut{};
};
// Search for a tiling that preserves the user's placements before asking
// for a removal. Each bit represents a real cell, including irregular boards.
inline Guide recommend(const Board &b, int selected) {
  Guide plan;
  int need = 0;
  uint64_t occupied = 0;
  for (int k = 0; k < b.n * b.n; k++)
    if (b.mask[k])
      occupied |= 1ull << k;
  for (int i = 0; b.valid(i); i++) {
    auto &p = b.pieces[i];
    if (p.trash)
      continue;
    if (p.pos.valid()) {
      for (auto c : p.cells)
        occupied |= 1ull << ((p.pos.y + c.y) * b.n + p.pos.x + c.x);
      if (p.pos != p.goal && (plan.index < 0 || plan.index != selected))
        plan = {i};
    } else if (p.guide.axis)
      need++;
  }
  bool remove = plan.index >= 0;
  if (b.full() && !b.target) {
    for (int i = 0; b.valid(i); i++)
      if (!b.pieces[i].trash && !b.pieces[i].pos.valid())
        return {i};
  }
  if (!remove) {
    for (int phase = 0; phase < 2 && plan.index < 0; phase++)
      for (int i = 0; b.valid(i); i++) {
        auto &p = b.pieces[i];
        if (p.trash || p.pos.valid())
          continue;
        if (phase == 0 && p.goal.valid() && b.fits(i, p.goal)) {
          if (plan.index >= 0 && i != selected &&
              (!b.target || !b.pieces[plan.index].part || p.part))
            continue;
          plan = {i, p.goal};
        } else if (phase == 1 && (plan.index < 0 || i == selected) &&
                   p.guide.axis && need <= b.cuts)
          plan = {i, {}, p.guide};
        else
          continue;
        if (i == selected)
          break;
      }
  }
  if (b.target || (!remove && plan.index >= 0 && !need))
    return plan;
  struct Option {
    uint64_t mask;
    int index;
    Cell pos;
  };
  std::array<std::vector<Option>, 49> cover;
  for (int i = 0; b.valid(i) && i < 64; i++) {
    auto &p = b.pieces[i];
    if (p.trash || p.pos.valid())
      continue;
    for (int y = 0; y <= b.n - p.h; y++)
      for (int x = 0; x <= b.n - p.w; x++) {
        uint64_t mask = 0;
        for (auto c : p.cells)
          mask |= 1ull << ((y + c.y) * b.n + x + c.x);
        if (!(mask & occupied))
          for (auto c : p.cells)
            cover[(y + c.y) * b.n + x + c.x].push_back({mask, i, {x, y}});
      }
  }
  int budget = 90000;
  Guide choice;
  auto fill = [&](auto &&self, uint64_t board, uint64_t used) -> bool {
    if (--budget < 0)
      return false;
    int best = -1, minCount = INT32_MAX;
    for (int k = 0; k < b.n * b.n; k++)
      if (!(board >> k & 1)) {
        int n = 0;
        for (auto &o : cover[k])
          if (!(o.mask & board) && !(used >> o.index & 1))
            n++;
        if (!n)
          return false;
        if (n < minCount) {
          best = k;
          minCount = n;
          if (n == 1)
            break;
        }
      }
    if (best < 0)
      return true;
    for (auto &o : cover[best])
      if (!(o.mask & board) && !(used >> o.index & 1) &&
          self(self, board | o.mask, used | (1ull << o.index))) {
        if (choice.index < 0 || choice.index != selected)
          choice = {o.index, o.pos};
        return true;
      }
    return false;
  };
  return fill(fill, occupied, 0) && choice.index >= 0 ? choice : plan;
}
} // namespace bp
