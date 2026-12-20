#pragma once
#include "game.hpp"
#include <cmath>
#include <cstdlib>
namespace bp {
inline float clamp01(float t) { return std::clamp(t, 0.f, 1.f); }
inline float smooth(float t) {
  t = clamp01(t);
  return t * t * (3 - 2 * t);
}
inline float smoother(float t) {
  t = clamp01(t);
  return t * t * t * (t * (t * 6 - 15) + 10);
}
inline float easeOut(float t) {
  t = 1 - clamp01(t);
  return 1 - t * t * t;
}
struct Snips {
  float length;
  int bites;
  static constexpr float interval = 1.87f;
  explicit Snips(float span)
      : length(span), bites(std::clamp(int(std::round(span / .75f)), 3, 4)) {}
  float duration() const { return .5f + (bites - 1) * interval + .92f; }
  struct Frame {
    float angle, pivot, front;
  };
  Frame at(float t, bool vertical) const {
    int i = std::clamp(int((t - .5f) / interval), 0, bites - 1);
    float tau = t - .5f - i * interval, bite = length / bites;
    float rise = .16f / (vertical ? cosf(.66f) : 1.f),
          offset = rise / tanf(.475f);
    auto angle = [&](float k) { return 2 * atanf(rise / (offset + k * bite)); };
    float pv = i * bite - offset;
    float open = .95f;
    if (tau < 0) {
      float u = smooth(t / .5f);
      open = .2f + .4f * u;
      pv = -1.6f + (pv + 1.6f) * u;
    } else if (tau < .28f) {
      float u = smooth(tau / .28f);
      open += (1 - u) * ((i ? angle(1) : .6f) - open);
      if (i)
        pv -= (1 - u) * bite;
    } else {
      auto ramp = [&](float start, float len) {
        float u = clamp01((tau - start) / len);
        return u * u;
      };
      open +=
          (angle(.3f) - .95f) * ramp(.28f, .11f) +
          (angle(.62f) - angle(.3f)) * ramp(.59f, .11f) +
          ((i + 1 == bites ? .03f : angle(1)) - angle(.62f)) * ramp(.85f, .07f);
    }
    float front =
        i * bite +
        (tau < .28f ? 0
                    : std::clamp(rise / tanf(open * .5f) - offset, 0.f, bite));
    return {open, pv, front / length};
  }
};
struct RescueCut {
  struct Bite {
    float start, chewEnd, lurch, snap, finish;
    int chews;
    bool slip;
  };
  struct Pull {
    float start, len, front, gap;
  };
  Bite bites[6]{};
  Pull pulls[17]{};
  int count = 0;
  float duration = 0;
  float init(float span, bool tear) {
    auto rnd = [](float a, float b) {
      return a + (b - a) * float(std::rand()) / RAND_MAX;
    };
    count = 0;
    if (tear) {
      duration = 0;
      auto add = [&](float len, float front, float gap) {
        pulls[count++] = {duration, len, front, gap};
        duration += len;
      };
      float f1 = rnd(.05f, .09f), f2 = rnd(.24f, .32f), f3 = rnd(.46f, .56f),
            f4 = rnd(.8f, .88f);
      add(rnd(.9f, 1.15f), 0, 0);
      add(.28f, f1, .34f);
      add(.36f, f1, .1f);
      add(rnd(.5f, .7f), f1, .1f);
      add(.26f, f2, .55f);
      add(.4f, f2, .42f);
      add(rnd(.5f, .7f), f2, .42f);
      add(rnd(1, 1.3f), f3, .7f);
      add(rnd(.4f, .55f), f3, .7f);
      add(.3f, f4, 1);
      add(rnd(.35f, .5f), f4, .94f);
      add(.42f, 1, 1.05f);
      add(.57f, 1, 1.17f);
      add(.18f, 1, .685f);
      add(1.03f, 1, .685f);
      add(.68f, 1, 1.13f);
      add(.61f, 1, 1.29f);
    } else {
      count = span > 1 ? 6 : 5;
      int stuck = 1 + std::rand() % (count - 2);
      duration = .55f;
      for (int i = 0; i < count; i++) {
        bool last = i + 1 == count,
             slip = i == stuck || (count == 6 && i == (stuck <= 2 ? 4 : 1));
        int chews = last || slip ? 3 : 2;
        float end = duration + .70f + chews * .205f,
              lurch = end + (slip ? .48f : 0), snap = lurch + .145f;
        float finish = snap + (last   ? 1.48f * .96f
                               : slip ? .71f
                                      : rnd(.42f, .56f));
        bites[i] = {duration, end, lurch, snap, finish, chews, slip};
        duration = finish;
      }
    }
    return duration;
  }
  Snips::Frame rusty(float t, float span, bool vertical) const {
    int i = 0;
    while (i + 1 < count && t >= bites[i].finish)
      i++;
    auto &b = bites[i];
    float tau = t - b.start;
    float step = span / count, rise = .16f / (vertical ? cosf(.66f) : 1.f),
          offset = rise / tanf(.4275f);
    float pivot = i * step - offset, touch = 2 * atanf(rise / (.05f + offset));
    float end = i + 1 == count ? .04f : 2 * atanf(rise / (step + offset));
    float open = .855f, k = 0;
    if (tau < 0) {
      float u = smooth(t / .55f);
      open = .3f + .555f * u;
      pivot = -1.6f + (pivot + 1.6f) * u;
    } else if (tau < .28f && i) {
      float u = smoother(tau / .28f);
      open = .855f + (end - .855f) * (1 - u);
      pivot -= step * (1 - u);
    } else if (tau < .70f)
      open += (touch - open) * smooth((tau - .28f) / .42f);
    else if (t < b.chewEnd) {
      float phase = (tau - .7f) / .205f, e = phase - floorf(phase);
      open = touch - .05f * sinf(e * 3.141593f) + .035f * sinf(e * 12.56637f);
      k = .16f * (floorf(phase) + smooth(e));
    } else {
      float u = clamp01((t - b.lurch) / .145f);
      u *= u;
      k = .16f * b.chews + (1 - .16f * b.chews) * u;
      open = touch + (end - touch) * u;
      if (t < b.lurch)
        open -= .23f * sinf(3.141593f * (t - b.chewEnd) / .48f);
    }
    float from = float(i) / count,
          to = i + 1 == count ? .94f : float(i + 1) / count;
    return {open, pivot, t >= duration ? 1.f : from + (to - from) * k};
  }
};
} // namespace bp
