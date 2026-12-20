#pragma once
#include "snips.hpp"
#include "view.hpp"
#include <cstdlib>
namespace bp {
inline float distance(Point a, Point b) { return hypotf(a.x - b.x, a.y - b.y); }
inline Point blend(Point a, Point b, float u) {
  return {a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u};
}
enum class Gesture { Rest, Clutch, Cheer, Half, Reach, Droop };
// Position eases between the endpoints. Height follows elapsed time directly.
struct RackFlight {
  static constexpr float cameraTime = .85f;
  bool fragment;
  float elapsed;
  float duration() const { return fragment ? .55f : .45f; }
  bool landed() const { return elapsed >= duration(); }
  float progress() const { return clamp01(elapsed / duration()); }
  float travel() const { return smooth(progress()); }
  float arc() const {
    return landed() ? 0
                    : (fragment ? .9f : .25f) * sinf(progress() * 3.14159265f);
  }
  float painLeft() const {
    return fragment && landed() ? std::max(0.f, 1.6f - (elapsed - duration()))
                                : 0;
  }
};
struct Limbs {
  float arms = 1, legs = 1;
  Gesture gesture = Gesture::Rest;
  bool carried = false, flying = false, limp = false;
  float roll = 0, pitch = 0, height = 1;
  void rack(float t, bool watching, bool rescue) {
    gesture = watching && !rescue ? Gesture::Half : Gesture::Clutch;
    limp = !rescue;
    if (!rescue) {
      roll = sinf(t * 31) * .012f;
      height = .95f + .02f * sinf(t * 9);
    }
  }
  void animate(float dt, bool board, bool celebrating, bool moving, bool hurt,
               bool disposal, bool rescue) {
    carried = moving;
    limp = false;
    height = 1;
    if (!moving)
      roll = pitch = 0;
    float k = clamp01(dt * 14);
    arms += ((moving || !board || celebrating ? 1.f : 0.f) - arms) * k;
    legs += ((moving || !board ? 1.f : 0.f) - legs) * k;
    gesture = moving && disposal     ? Gesture::Reach
              : moving && hurt       ? Gesture::Clutch
              : moving && rescue     ? Gesture::Droop
              : moving               ? Gesture::Cheer
              : board && celebrating ? (hurt ? Gesture::Half : Gesture::Cheer)
                                     : Gesture::Rest;
  }
};
struct Reaction {
  Limbs limbs;
  int binStyle = -1;
  float pain = 0, wince = -1;
  Point last{}, speed{};
  void lift(bool injured, Point start) {
    pain = injured ? .6f : 0;
    last = start;
    speed = {};
  }
  void follow(Point position, float dt) {
    float scale = 1.f / (unit * std::max(.001f, dt));
    speed = blend(
        speed, {(position.x - last.x) * scale, (position.y - last.y) * scale},
        clamp01(10 * dt));
    last = position;
    limbs.roll = std::clamp(-speed.x * .04f, -.3f, .3f);
    limbs.pitch = std::clamp(speed.y * .03f, -.25f, .25f);
  }
  void place(float delay) {
    pain = .45f;
    wince = delay;
  }
  bool advance(float dt, bool resting) {
    pain = std::max(0.f, pain - dt);
    if (!resting || wince < 0)
      return false;
    wince -= dt;
    if (wince > 0)
      return false;
    pain = .55f;
    return true;
  }
};
struct Runner {
  std::array<Point, 5> path{};
  std::array<float, 301> arc{};
  float start = 0, speed = 0, trip = 0, phase = 0, heading = 0, seed = 0,
        radius = 0;
  Point pos{}, offset{};
  float hop = 0, pitch = 0, roll = 0, squash = 0, skid = -1, pant = -1;
  // Centripetal Catmull-Rom with extrapolated endpoints.
  Point sample(float u) const {
    int k = std::min(3, int(u * 4));
    auto b = path[k], c = path[k + 1], a = k ? path[k - 1] : blend(b, c, -1),
         d = k < 3 ? path[k + 2] : blend(c, b, -1);
    float l = sqrtf(distance(a, b)), m = sqrtf(distance(b, c)),
          r = sqrtf(distance(c, d)), t = m * (u * 4 - k);
    Point x = blend(a, b, 1 + t / l), y = blend(b, c, t / m),
          z = blend(c, d, (t - m) / r);
    return blend(blend(x, y, (l + t) / (l + m)), blend(y, z, t / (m + r)),
                 t / m);
  }
  Point along(float s) const {
    auto it = std::lower_bound(arc.begin() + 1, arc.end(), s);
    if (it == arc.end())
      return path[4];
    int i = int(it - arc.begin());
    return sample((i - 1 + (s - arc[i - 1]) / (arc[i] - arc[i - 1])) / 300.f);
  }
  void init(const Piece &p, Pose dest, float delay) {
    auto rnd = [](float a, float b) {
      return a + (b - a) * float(std::rand()) / RAND_MAX;
    };
    Point spot{(dest.x - ox + .5f * p.w * dest.scale) / unit,
               (dest.y - oy + .5f * p.h * dest.scale) / unit};
    pos = path[0] = {spot.x + rnd(-7, 7), -18 - rnd(16, 32)};
    path[1] = {(pos.x < 0 ? -1 : 1) * rnd(3.3f, 4.6f), -18};
    path[2] = {blend(path[1], spot, .6f).x + rnd(-1, 1), -9.38f - rnd(0, 3)};
    path[3] = {spot.x + rnd(-.4f, .4f), spot.y - 2.2f};
    path[4] = spot;
    for (int i = 1; i <= 300; i++)
      arc[i] =
          arc[i - 1] + distance(sample((i - 1) / 300.f), sample(i / 300.f));
    seed = rnd(0, 6.283f);
    radius = .5f * std::max(p.w, p.h) * dest.scale / unit;
    start = rnd(0, .55f) + delay;
    float run = rnd(3.6f, 4.6f) + delay - start;
    trip = rnd(0, 1) < .33f ? (run - .504f) * rnd(.3f, .6f) : 1000;
    speed = arc.back() / (run - (trip < run ? .504f : 0));
  }
  // The bottom of a tilted slab can be well below the centre of its feet.
  float clearance(const Piece &p) const {
    float ax = sinf(roll) * (1 - .43f * squash);
    float az = -sinf(pitch) * cosf(roll) * (1 - .43f * squash);
    float ay = cosf(pitch) * cosf(roll) * (1 + squash);
    float low = 0;
    for (auto c : p.cells) {
      float y = .17f - .17f * std::abs(ay) + ax * (c.x - p.w * .5f + (ax < 0)) +
                az * (c.y - p.h * .5f + (az < 0));
      low = std::min(low, y);
    }
    return -low;
  }
  void update(float clock, float dt) {
    float t = std::max(0.f, clock - start), fall = t - trip;
    float s = speed * (t - .45f * std::clamp(fall, 0.f, .42f) -
                       .95f * std::clamp(fall - .42f, 0.f, .3f));
    float left = arc.back() - s;
    if (left <= 1.5f) {
      // Integrate only the fraction of this frame after crossing the brake
      // mark.
      skid = (1.5f - left) / speed;
      float u = easeOut(skid / .5f);
      pos = along(arc.back() - 1.5f * (1 - u));
      heading *= expf(-12 * dt);
      hop = roll = squash = 0;
      pitch = -.28f * (1 - u);
      if (skid >= .5f) {
        pant = skid - .5f;
        squash = .065f * sinf(13 * pant) * (1 - clamp01(pant / .9f));
        heading = 0;
      }
      return;
    }
    pos = along(s);
    auto ahead = along(s + .1f);
    float angle = atan2f(ahead.x - pos.x, ahead.y - pos.y);
    heading += remainderf(angle - heading, 6.283185f) * std::min(1.f, 9 * dt);
    float weave = sinf(t * 4.2f + seed * 3) * .16f * (1 - .8f * s / arc.back());
    weave *= smooth((left - 1.5f) / .5f) * smooth(t / .1f);
    pos.x += weave * cosf(heading);
    pos.y -= weave * sinf(heading);
    phase = t * 6.283185f * (2.6f + .16f * speed);
    hop = std::abs(sinf(phase)) * .24f;
    roll = sinf(phase) * .12f;
    pitch = .16f + .05f * sinf(2 * phase);
    squash = .07f * sinf(2 * phase);
    float running = smooth((left - 1.5f) / .9f) * smooth(t / .09f);
    hop *= running;
    roll *= running;
    squash *= running;
    pitch = pitch * running - .28f * (1 - running) * smooth(t / .1f);
    if (fall >= 0 && fall < .72f) {
      roll = 0;
      pitch = 6.283185f * clamp01(fall / .42f);
      hop = fall < .42f ? .75f * sinf(3.141593f * fall / .42f)
                        : .3f * sinf(3.141593f * clamp01((fall - .6f) / .12f));
      squash = -.3f * smooth((fall - .42f) / .04f) *
               (1 - smooth((fall - .56f) / .04f));
    }
  }
};
} // namespace bp
