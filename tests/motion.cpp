#include "motion.hpp"
#include "fluid.hpp"
#include "guide.hpp"
#include "pile.hpp"
#include "tear.hpp"
#include <cassert>
#include <cstdio>
using namespace bp;
int main() {
  RackFlight rack{false, .45f}, part{true, .45f};
  assert(rack.landed() && !part.landed() && rack.painLeft() == 0);
  part.elapsed = .1375f;
  assert(std::abs(part.arc() - .9f * std::sqrt(.5f)) < .0001f);
  assert(std::abs(part.travel() - .15625f) < .0001f);
  part.elapsed = .55f;
  assert(part.landed() && part.arc() == 0 && part.painLeft() == 1.6f);
  part.elapsed = RackFlight::cameraTime;
  assert(std::abs(part.painLeft() - 1.3f) < .0001f);
  part.elapsed = 2.16f;
  assert(part.painLeft() == 0);
  for (int hz : {30, 60, 120}) {
    Reaction fragment;
    auto &body = fragment.limbs;
    float dt = 1.f / hz;
    fragment.lift(true, {});
    body.animate(dt, false, false, true, true, false, false);
    assert(body.gesture == Gesture::Clutch);
    fragment.follow({-300, 300}, dt);
    assert(body.roll == .3f && body.pitch == .25f);
    for (int frame = 0; frame < hz; ++frame) {
      assert(!fragment.advance(dt, false));
      fragment.follow({-300, 300}, dt);
      if (frame == hz / 2)
        assert(fragment.pain > 0);
    }
    assert(fragment.pain == 0 && body.roll < .001f);
    fragment.place(3);
    body.animate(dt, true, false, false, true, false, false);
    assert(body.arms > 0 && body.arms < 1 && body.roll == 0);
    for (int frame = 0; frame < hz / 2; ++frame)
      body.animate(dt, true, false, false, true, false, false);
    assert(body.arms < .02f && body.legs < .02f);
    assert(!fragment.advance(.5f, true) && fragment.pain == 0);
    assert(fragment.advance(2.51f, true) && fragment.pain > .5f);
    body.animate(dt, true, true, false, true, false, false);
    assert(body.gesture == Gesture::Half && body.arms > .02f &&
           body.legs < .02f);
    fragment.lift(true, {});
    body.animate(dt, true, false, true, true, false, false);
    assert(fragment.pain == .6f && body.legs > .02f &&
           body.gesture == Gesture::Clutch);
    fragment.lift(false, {});
    body.animate(dt, false, false, true, false, false, false);
    assert(fragment.pain == 0 && body.gesture == Gesture::Cheer);
    body.animate(dt, false, false, true, true, true, false);
    assert(body.gesture == Gesture::Reach);
  }
  for (int n = 1; n <= 7; n++)
    for (bool vertical : {false, true}) {
      Snips snips(n);
      float last = 0;
      for (int i = 0; i < 1000; i++) {
        auto frame = snips.at(snips.duration() * i / 999, vertical);
        assert(frame.front >= last - .0001f && frame.front <= 1.0001f);
        assert(frame.angle > .029f && frame.angle <= .951f);
        last = frame.front;
      }
      assert(std::abs(1 - last) < .001f);
    }
  for (int j = 0; j < 100; j++) {
    RescueCut rescue;
    float length = j % 2 + 1;
    float duration = rescue.init(length, false);
    float prev = 0;
    for (int step = 0; step <= 1000; step++) {
      auto q = rescue.rusty(duration * step / 1000, length, true);
      assert(q.front >= prev - .001f && q.front <= 1.001f && q.angle > 0);
      prev = q.front;
    }
    assert(rescue.init(length, true) > 8 && rescue.count == 17);
  }
  for (int fps : {30, 60, 120}) {
    Fluid::Pulse clock;
    for (int pass = 0; pass < 2; ++pass) {
      int drops = 0;
      for (int frame = 0; frame < 60 * fps; ++frame)
        drops += clock.rackDrop(true, 1.f / fps);
      assert(drops == 13);
      assert(!clock.rackDrop(false, 1.f / fps));
      assert(clock.resting == 0);
    }
  }
  Fluid particles;
  assert(Fluid::surface(0, 0, false) == .2f);
  assert(Fluid::surface(2.2f, 0, false) == .405f);
  assert(Fluid::surface(-3, 0, false) == 0);
  particles.add(0, 0, 1.3f, 1, 0, 1, .08f);
  particles.tick(.1f, false);
  assert(particles.count == 1 && fabsf(particles.drops[0].x - .1f) < .0001f);
  for (int i = 0; i < 120; i++)
    particles.tick(1.f / 60, false);
  assert(particles.count == 0 && particles.spots == 1);
  auto mark = particles.pools[0];
  particles.land({mark.x, mark.z, 0, 0, 0, 0, .03f, 0, false}, mark.h);
  assert(particles.spots == 1 && particles.pools[0].age >= .15f);
  for (int i = 0; i < 300; i++) {
    particles.burst(i % 7, i % 5, 1.1f, 35, 1);
    particles.tick(.033f, false);
    assert(particles.count <= 360 && particles.spots <= 81);
  }
  for (int i = 0; i < 180; i++)
    particles.tick(1.f / 60, false);
  assert(!particles.count);
  for (int i = 0; i < particles.spots; i++) {
    auto &pool = particles.pools[i];
    assert(pool.variant >= 0 && pool.variant < 8 && pool.r > 0 &&
           std::isfinite(pool.rotation));
  }
  TearMesh mesh;
  mesh.pinch = .061f;
  mesh.wedge = .026f;
  assert(mesh.deform(-.1f, 0, 1, 0, false).outward < .025f);
  assert(mesh.deform(0, 0, 1, 0, false).lower > .06f);
  assert(mesh.deform(.12f, 0, 1, 0, false).outward >
         mesh.deform(.8f, 0, 1, 0, false).outward);
  // After pressure releases, measure only the widening behind the blade.
  mesh.pinch = mesh.wedge = 0;
  assert(mesh.deform(.8f, 0, 1, 0, false).outward >
         mesh.deform(.12f, 0, 1, 0, false).outward);
  assert(mesh.deform(.6f, 0, 1, 0, false).outward >
         mesh.deform(.6f, 0, 1, 0, true).outward);
  for (int n = 1; n <= 7; n++) {
    for (int mode = 0; mode < 3; mode++) {
      mesh.init(0, n, mode != 0, mode == 2, n + mode);
      assert(mesh.count <= int(mesh.links.size()));
      for (int i = 0; i < mesh.count; i++) {
        auto &link = mesh.links[i];
        assert(link.u > 0 && link.u < n);
        assert(link.at(.5f, .8f, -1).radius < link.at(.5f, .01f, -1).radius);
        assert(link.at(.4f, .8f, .24f).fraction == 0);
        assert(link.at(.6f, .8f, .24f).fraction == 1);
        assert(link.at(.5f, .8f, .1f).radius == 0);
        for (int tick = 0; tick <= 24; ++tick) {
          float age = tick * .01f;
          auto left = link.at(.5f, .8f, age, false);
          auto right = link.at(.5f, .8f, age, true);
          assert(left.fraction < .5f && right.fraction > .5f);
          assert(fabsf(left.fraction + right.fraction - 1.f) < 1e-6f);
        }
      }
    }
  }
  BinPile pile;
  Piece slab;
  slab.cells = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
  slab.normalize();
  std::vector<Refuse> pieces(1, {slab, 0, .45f});
  pile.rebuild(pieces, 0, 2.12f);
  assert(pile.top > .18f && pile.top < .7f);
  float low = pile.top;
  pieces.resize(5, pieces.front());
  pile.rebuild(pieces, 0, 2.12f);
  assert(pile.top > low);
  float fresh = pile.top;
  for (auto &q : pieces)
    q.age = 10;
  pile.rebuild(pieces, 0, 2.12f);
  assert(pile.top < fresh);
  pieces.resize(21, {slab, 0, .45f});
  pile.rebuild(pieces, 0, 2.12f);
  assert(pile.merged > 1 && pile.top <= 2.12f);
  assert(pile.layers.front().piece == &pieces[pile.merged].piece);
  assert(pile.layers.back().piece == &pieces.back().piece);
  Game game;
  game.frontier = 20;
  assert(game.start(20, false));
  auto bytes = game.save();
  bytes[3] = '1';
  bytes.erase(bytes.begin() + 60, bytes.begin() + 68);
  bytes.resize(bytes.size() - 4);
  Game legacy;
  assert(legacy.restore(bytes));
  legacy.tower.migrate(legacy.frontier);
  assert(legacy.tower.level == 19 && legacy.tower.layers.size() == 19);
  Game saved;
  assert(saved.restore(legacy.checkpoint()));
  assert(saved.tower.top.complete() && saved.tower.layers.size() == 19);
  assert(saved.tower.layers.back().edge ==
         Layer::capture(saved.tower.top).edge);
  assert(!saved.tower.pile.empty() && saved.tower.pile.size() <= 20);
  assert(saved.tower.pile.size() == legacy.tower.pile.size());
  assert(saved.tower.merged == legacy.tower.merged);
  for (size_t i = 0; i < saved.tower.pile.size(); i++) {
    auto &a = saved.tower.pile[i], &b = legacy.tower.pile[i];
    assert(a.age == b.age && a.scale == b.scale &&
           a.piece.cells == b.piece.cells && a.piece.color == b.piece.color);
  }
  auto truncated = saved.save();
  truncated.pop_back();
  assert(!saved.restore(truncated));
  auto bad = saved.save();
  bad[64] = 0;
  assert(!saved.restore(bad));
  for (int n = 1; n <= 20; n++) {
    assert(game.start(n, false));
    auto &b = game.board();
    auto poses = layout(b);
    for (int i = 0; b.valid(i); i++) {
      auto &p = b.pieces[i];
      if (p.goal.valid()) {
        auto g = recommend(b, i);
        assert(g.index == i && b.fits(i, g.goal));
      }
      Runner initial;
      initial.init(p, poses[i], .5f);
      for (float step : {1.f / 60, 1.f / 24}) {
        Runner run = initial;
        for (float t = 0; t < 6.5f; t += step) {
          Point previous = run.pos;
          run.update(t, step);
          assert(distance(previous, run.pos) < (run.speed + 4) * step + .001f);
          assert(std::isfinite(run.clearance(p)) && run.clearance(p) >= 0);
          if (run.skid >= 0) {
            Runner direct = initial;
            direct.update(t, step);
            assert(distance(run.pos, direct.pos) < .0001f);
          }
          assert(std::isfinite(run.pos.x + run.pos.y + run.heading));
        }
        assert(run.pant > .9f && distance(run.pos, run.path.back()) < .001f);
      }
    }
  }
  for (int level = 1; level <= 30; level++) {
    game.binFrontier = level;
    assert(game.start(level, true));
    auto &b = game.board();
    for (int step = 0; step < 64 && !b.complete(); step++) {
      auto g = recommend(b, -1);
      assert(b.valid(g.index));
      if (g.cut.axis)
        assert(b.cut(g.index, g.cut));
      else
        assert(g.goal.valid() && b.put(g.index, g.goal));
    }
    assert(b.complete());
  }
  puts("Runner paths, snips, guided bin play and legacy tower recovery passed");
}
