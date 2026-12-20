#pragma once
#include "snips.hpp"
namespace bp {
// Geometry of one link in the supplied splitStrands/strandTube model.
// Endpoints stay in piece coordinates until the moving camera projects them.
struct Strand {
  float u, y, limit, radius, sag, neck, flat, twist;
  int kind;
  float snap = -1;
  struct Section {
    float fraction, drop, radius;
  };
  Section at(float t, float span, float age, bool rightTip = false) const {
    const float thick = 1 - .85f * clamp01(span / limit);
    const float r =
        radius * (.35f + .65f * thick) * (.85f + .3f * sinf(t * 9 + twist));
    if (age < 0) {
      float wave = sinf(3.14159265f * t);
      return {t, sag * wave * std::min(.12f, span * .3f) * (.4f + .6f * thick),
              r * (1 - neck * (1 - thick) * wave * wave)};
    }
    const float tip = 2 * std::min(t, 1 - t), back = 1 - easeOut(age / .24f);
    float d = .5f * std::min(.98f, tip) * back;
    return {t > .5f || (t == .5f && rightTip) ? 1 - d : d,
            .05f * sinf(tip * 1.5707963f) * (1 - back) * sag,
            tip > .999f ? 0 : r * (1 - .8f * tip)};
  }
};
struct TearMesh {
  std::array<Strand, 53> links{};
  int count = 0;
  bool bin = false, rust = false;
  bool scissors() const { return rust && !bin; }
  float elapsed = 0, after = 0, pinch = 0, wedge = 0;
  // splitShape: local opening behind the blade, compression under its tip.
  // edge is distance behind the cutting front in cells, d is distance inward.
  struct Bend {
    float outward, lower;
  };
  Bend deform(float edge, float d, float top, float u, bool face) const {
    float width = edge <= 0    ? 0
                  : edge < .5f ? sqrtf(2 * edge)
                               : std::min(1.6f, 1 + .7f * (edge - .5f));
    float tooth = 1 + .17f * sinf(31 * u) + .09f * sinf(57 * u);
    float split = .018f * width * tooth * (.9f + .1f * top) *
                  (face ? .45f : 1.f) * expf(-d / (face ? .24f : .5f));
    float contact = wedge * expf(-edge * edge / .0289f - d / .22f) *
                    smooth((edge + .05f) / .05f);
    float pressure = pinch * expf(-edge * edge / .0196f - d / .12f);
    return {split + contact + .55f * pressure, pressure * (1.35f * top - .35f)};
  }
  void init(int lo, int hi, bool rescue, bool rusty, unsigned seed) {
    pinch = wedge = 0;
    bin = rescue;
    rust = rusty;
    auto random = [&]() {
      seed = 1664525u * seed + 1013904223u;
      return (seed >> 8) / 16777216.f;
    };
    const float density = scissors() ? 6.f : rust ? 2.6f : bin ? 7.5f : 5.f;
    count =
        std::clamp(int(std::round((hi - lo) * density)), 2, int(links.size()));
    for (int i = 0; i < count; i++) {
      float u = lo + .06f + (hi - lo - .12f) * (i + random() * .85f) / count;
      float y = .07f + .24f * powf(random(), .8f);
      float limit = (.035f + .17f * random()) * (rust ? 1.6f : 1.7f);
      if (!bin)
        limit = .96f;
      else if (i % 3 == 0)
        limit = .9f;
      links[i] = {u,
                  y,
                  limit,
                  .014f + .028f * random(),
                  .3f + .7f * random(),
                  .55f + .37f * random(),
                  .5f + .5f * random(),
                  6.283185f * random(),
                  int(3 * random())};
    }
  }
  float peel() const {
    if (bin || rust)
      return smoother(after / .4f);
    return .12f * easeOut((elapsed - 2.65f) / .25f) +
           .33f * powf(clamp01((elapsed - 3.6f) / .85f), 2) +
           .55f * smoother(after / .4f);
  }
  float gap() const {
    float k = clamp01((elapsed - 3.6f) / .85f);
    return .2f * smooth((elapsed - .88f) / .15f) +
           2 * (.07f * easeOut((elapsed - 2.65f) / .25f) + .17f * k * k +
                .24f * easeOut(after / .25f));
  }
};
} // namespace bp
