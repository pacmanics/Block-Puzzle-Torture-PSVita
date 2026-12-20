#pragma once
#include "view.hpp"
#include <cmath>

namespace bp {
// Positions and velocities use board-centred world coordinates. They survive
// camera changes, so an airborne droplet never follows a dragged piece.
struct Fluid {
  struct Drop {
    float x, z, h, vx, vz, vh, r, age;
    bool secondary;
  };
  struct Pool {
    float x, z, h, r, age, rotation;
    int variant;
  };
  struct Pulse {
    float age = 0, drip = 0, beat = 0, echo = -1;
    Point previous{};
    bool dragging = false;
    float resting = 0;
    float residual = 0;
    // The discharge slows down without resetting the normal pulse on pickup.
    bool rackDrop(bool rack, float dt) {
      if (!rack) {
        resting = residual = 0;
        return false;
      }
      resting += dt;
      residual += dt * (.14f + 1.35f * expf(-resting / 4.f));
      if (residual < 1.f)
        return false;
      residual -= 1.f;
      return true;
    }
  };
  std::array<Drop, 360> drops{};
  std::array<Pool, 81> pools{};
  int count = 0, spots = 0;
  unsigned rng = 71321;
  float noise(float low, float high) {
    rng = rng * 1664525u + 1013904223u;
    return low + (high - low) * ((rng >> 8) / 16777216.f);
  }
  static float surface(float x, float z, bool bin) {
    float d = std::max(fabsf(x), fabsf(z));
    return bin || d <= 2.05f ? .2f : d <= 2.41f ? .405f : 0;
  }
  void add(float x, float z, float h, float vx, float vz, float vh, float size,
           bool secondary = false) {
    if (count == int(drops.size()))
      return;
    drops[count++] = {
        x, z, h, vx, vz, vh, size * (secondary ? .3f : .41f), 0, secondary};
  }
  void burst(float x, float z, float h, int n, float power) {
    for (int j = 0; j < n; j++) {
      float a = noise(0, 6.283185f), v = noise(.6f, 2.4f) * power;
      add(x + noise(-.05f, .05f), z + noise(-.05f, .05f), h, v * cosf(a),
          v * sinf(a), noise(1.2f, 3.4f) * power, noise(.048f, .104f));
    }
  }
  void land(const Drop &d, float h) {
    float r = std::min(h > .3f ? .1f : .3f, d.r * noise(2.35f, 3.9f));
    int least = 0;
    float value = 1e6f;
    for (int j = 0; j < spots; j++) {
      auto &p = pools[j];
      if (p.h == h && hypotf(p.x - d.x, p.z - d.z) < p.r * .95f + r * .6f) {
        p.r = std::min(h > .3f ? .13f : .32f, sqrtf(p.r * p.r + r * r * .45f));
        // Age drives the footprint's initial growth. Rewinding it on every
        // merged drop made an established pool shrink and flash.
        p.age = std::min(p.age, 12.f);
        return;
      }
      float score = p.r / (1 + p.age / 15);
      if (score < value) {
        value = score;
        least = j;
      }
    }
    if (spots == int(pools.size()) && value > r * .97f)
      return;
    bool tail = hypotf(d.vx, d.vz) > 1.5f;
    int slot = spots < int(pools.size()) ? spots++ : least;
    pools[slot] = {d.x,
                   d.z,
                   h,
                   r * (tail ? 1.25f : 1),
                   0,
                   tail ? atan2f(d.vz, d.vx) : noise(0, 6.283185f),
                   tail ? 5 + int(noise(0, 3)) : int(noise(0, 5))};
  }
  int tick(float dt, bool bin) {
    for (int j = 0; j < spots; j++)
      pools[j].age += dt;
    int impacts = 0;
    // Backward traversal keeps secondary drops out of their parent's time step.
    for (int i = count - 1; i >= 0; i--) {
      auto &d = drops[i];
      d.age += dt;
      d.x += d.vx * dt;
      d.z += d.vz * dt;
      d.h += (d.vh - 4.75f * dt) * dt;
      d.vh -= 9.5f * dt;
      float gy = surface(d.x, d.z, bin);
      if (d.h - d.r > gy + .004f && d.age < 6)
        continue;
      auto hit = d;
      drops[i] = drops[--count];
      if (hit.secondary || hit.age >= 6)
        continue;
      land(hit, gy);
      impacts++;
      if (hit.r > .01845f && hypotf(hit.vh, hypotf(hit.vx, hit.vz)) > 2.6f) {
        int n = 2 + int(noise(0, 3));
        for (int j = 0; j < n; j++) {
          float a = noise(0, 6.283185f), v = noise(.5f, 1.3f);
          add(hit.x, hit.z, gy + .025f, v * cosf(a) + hit.vx * .35f,
              v * sinf(a) + hit.vz * .35f, noise(.7f, 1.55f), hit.r * .85f,
              true);
        }
      }
    }
    return impacts;
  }
};
} // namespace bp
