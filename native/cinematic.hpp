#pragma once
#include "motion.hpp"

namespace bp {
struct ScenePoint {
  float x, y, z;
  ScenePoint operator+(ScenePoint p) const {
    return {x + p.x, y + p.y, z + p.z};
  }
  ScenePoint operator-(ScenePoint p) const {
    return {x - p.x, y - p.y, z - p.z};
  }
  ScenePoint operator*(float f) const { return {x * f, y * f, z * f}; }
};
inline ScenePoint between(ScenePoint a, ScenePoint b, float t) {
  return a + (b - a) * t;
}
inline float dot(ScenePoint a, ScenePoint b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline ScenePoint cross(ScenePoint a, ScenePoint b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline ScenePoint normalized(ScenePoint p) {
  return p * (1.f / std::sqrt(std::max(.000001f, dot(p, p))));
}
struct SceneCamera {
  ScenePoint at, right, up, forward;
  float focal;
  static SceneCamera look(ScenePoint eye, ScenePoint target, float focal) {
    auto front = normalized(target - eye);
    auto horizontal = cross(front, {0, 1, 0});
    auto right = dot(horizontal, horizontal) > .000001f ? normalized(horizontal)
                                                        : ScenePoint{1, 0, 0};
    return {eye, right, cross(right, front), front, focal};
  }
  ScenePoint local(ScenePoint p) const {
    auto q = p - at;
    return {dot(q, right), dot(q, up), dot(q, forward)};
  }
  Point screen(ScenePoint q) const {
    return {480 + focal * q.x / q.z, 272 - focal * q.y / q.z};
  }
};
constexpr float tileThickness(int cells) { return 4.f * .34f / cells; }
constexpr float kilnFlightTime = 3.9f, kilnFiringTime = 4.62f;
constexpr float kilnLandingTime = 1.75f, kilnBeatTime = 3.3f;
struct KilnFrame {
  ScenePoint eye, forward;
  float fov;
  ScenePoint tile, rotation;
  float visible;
};
struct GlazeFrame {
  KilnFrame pose;
  std::array<float, 169> height;
  std::array<ScenePoint, 52> stream;
  float heightAt(float x, float z) const;
};
struct KilnPlayback {
  std::array<KilnFrame, 94> flight{};
  std::array<KilnFrame, 111> firing{};
  std::array<KilnFrame, 20> landing{};
  std::vector<GlazeFrame> pouring, rising;
  std::vector<std::pair<ScenePoint, FiredTile>> laid;
  bool ready = false;
  void prepare(const Game &);
  GlazeFrame glaze(float time, bool rise) const;
  float pourTime() const { return pouring.size() / 24.f; }
  float riseTime() const { return rising.size() / 24.f; }
};
} // namespace bp
