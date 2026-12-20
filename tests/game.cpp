#include "game.hpp"
#include <cassert>
#include <cstdio>
using namespace bp;
int main() {
  Piece square;
  square.cells = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
  square.normalize();
  for (int axis : {1, 2}) {
    auto halves = square.split({axis, 1});
    assert(halves.size() == 2);
    for (auto &half : halves) {
      assert(half.exposed.size() == 2);
      assert(half.face && half.decal.width == square.features().width);
      assert(has(half.cells, half.center()));
    }
  }
  Board history;
  history.n = 4;
  history.cuts = 1;
  history.pieces = {square, square};
  assert(history.put(0, {0, 0}));
  assert(!history.cut(1, {1, 3}) && history.undo.size() == 1);
  assert(history.cut(1, {1, 1}));
  assert(!history.back() && history.pieces.front().pos.valid());
  assert(history.put(1, {2, 0}) && history.back());
  Piece elbow;
  elbow.cells = {{0, 0}, {0, 1}, {0, 2}, {1, 2}};
  elbow.normalize();
  auto parts = elbow.split({1, 1});
  assert(parts.size() == 2);
  assert(parts[0].exposed.size() == 1 && parts[1].exposed.size() == 1);
  assert((parts[0].exposed[0] == Cell{0, 2}));
  // The purple and red bodies in Bin 2 arrive with only their inherited faces.
  auto rescue = loadLevel(2, true);
  for (int i : {1, 7}) {
    const auto &p = rescue.pieces.at(i);
    assert(p.part && p.face && p.presetDecal && p.decal.width > 0);
    assert(p.presetShoulders[0].x >= 0);
    assert((p.presetShoulders[1].x >= 0) == (i == 1));
  }
  int splits = 0;
  Tower accumulated;
  for (int mode = 0; mode < 2; mode++)
    for (int level = 1; level <= (mode ? 1572 : 360); level++) {
      Game g;
      g.frontier = mode ? 20 : level;
      g.binFrontier = level;
      if (mode)
        assert(g.start(20, false));
      assert(g.start(level, mode));
      auto &b = g.board();
      if (!mode && level <= 128) {
        auto gen = generate(level);
        assert(gen.pieces.size() == b.pieces.size());
        for (unsigned i = 0; i < gen.pieces.size(); i++) {
          auto &p = gen.pieces[i];
          auto &q = b.pieces[i];
          if (p.cells != q.cells || p.color != q.color || p.goal != q.goal ||
              p.guide.axis != q.guide.axis || p.guide.k != q.guide.k) {
            printf(
                "Mismatch %d %u: guide %d %d vs %d %d, goal %d %d vs %d %d\n",
                level, i, p.guide.axis, p.guide.k, q.guide.axis, q.guide.k,
                p.goal.x, p.goal.y, q.goal.x, q.goal.y);
            for (auto c : p.cells)
              printf("%d%d ", c.x, c.y);
            puts("");
            for (auto c : q.cells)
              printf("%d%d ", c.x, c.y);
            puts("");
            return 1;
          }
        }
      }
      for (int i = 0; b.valid(i); i++) {
        auto q = b.pieces[i];
        assert(!b.fits(i, {b.n, b.n}));
        assert(!q.stroke(0, 0, 0, 0).axis);
        if (!q.guide.axis)
          continue;
        float k = q.guide.k;
        Seam s = q.guide.axis == 1 ? q.stroke(k, -1, k, q.h + 1)
                                   : q.stroke(-1, k, q.w + 1, k);
        int area = 0;
        for (auto &p : q.split(s))
          area += p.cells.size();
        assert(area == int(q.cells.size()));
        assert(b.cut(i, s) && !b.cut(i, s));
        splits++;
      }
      for (int i = 0; b.valid(i); i++)
        if (b.pieces[i].goal.valid()) {
          auto pos = b.pieces[i].goal;
          assert(b.put(i, pos));
          assert(b.back());
          assert(b.put(i, pos));
          if (level == 1 && !b.complete()) {
            Game midway;
            assert(midway.restore(g.checkpoint()) && midway.number() == 1 &&
                   midway.board().used() == 0);
          }
        }
      if (!b.full()) {
        printf("Incomplete %d %d\n", mode, level);
        return 2;
      }
      if (!mode)
        for (int i = 0; b.valid(i); i++)
          if (!b.pieces[i].pos.valid())
            assert(b.discard(i));
      assert(b.complete());
      if (!mode) {
        g.tower = accumulated;
        accumulated.append(level, b);
      } else {
        g.recordTile();
      }
      Game resume;
      assert(resume.restore(g.checkpoint()) && resume.number() == level + 1 &&
             resume.bin == bool(mode) && resume.board().undo.empty());
      if (mode) {
        auto tile = FiredTile::capture(b);
        assert(resume.firedTiles.size() == 1);
        assert(resume.firedTile(level).n == tile.n &&
               resume.firedTile(level).cells == tile.cells);
      }
      {
        Game restored;
        auto bytes = g.save();
        if (!restored.restore(bytes) || restored.save() != bytes) {
          fprintf(stderr, "restore failed %d %d\n", mode, level);
          return 3;
        }
        bytes.pop_back();
        assert(!restored.restore(bytes));
      }
      assert(g.next());
      if (!mode) {
        assert(resume.tower.layers.size() == size_t(level));
        assert(resume.tower.height == accumulated.height &&
               g.tower.height == accumulated.height);
        assert(resume.tower.layers.back().edge ==
               accumulated.layers.back().edge);
        assert(resume.tower.pile.size() == accumulated.pile.size());
      }
    }
  printf("1932 original plans completed, %d splits\n", splits);
}
