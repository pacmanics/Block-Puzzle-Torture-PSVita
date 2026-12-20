#include "sound.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace bp {
namespace {
constexpr int releaseFrames = 900;
}
bool Mixer::load(const char *path) {
  auto f = fopen(path, "rb");
  if (!f)
    return false;
  unsigned key, size, count = 0;
  while (fread(&key, 4, 1, f)) {
    if (key >= clips.size() || !fread(&size, 4, 1, f) || !size ||
        size > 1000000 || !clips[key].empty())
      break;
    clips[key].resize(size);
    if (fread(clips[key].data(), 2, size, f) != size)
      break;
    count++;
  }
  fclose(f);
  // Piano notes 33..84 in minor thirds, then one clip per effect.
  if (count != 18 + SoundCount)
    return false;
  for (int note = 33; note <= 84; note += 3)
    if (clips[note].empty())
      return false;
  return std::all_of(clips.begin() + effectBase, clips.end(),
                     [](const auto &clip) { return !clip.empty(); });
}
void Mixer::send(Sound s, float gain) {
  if (unsigned(s) < SoundCount)
    queue(s, gain, events.size() - 1);
}
void Mixer::stopEntranceSounds() {
  // Reserve one slot for the stop command even during a burst of effects.
  queue(SoundCount, 0, events.size());
}
void Mixer::queue(Sound s, float gain, unsigned capacity) {
  unsigned i = input.load();
  if (i - output.load() >= capacity)
    return;
  events[i % events.size()] = {s, gain};
  input.store(i + 1);
}
float Mixer::random() {
  seed = 1664525u * seed + 1013904223u;
  return (seed >> 8) / 16777216.f;
}
void Mixer::play(int key, float rate, float gain, float duration, float hz,
                 float noise) {
  Voice &v = voices[head++ % voices.size()];
  v = {};
  if (key >= 0) {
    v.sample = &clips[key];
    v.rate = .5f * rate;
    v.piano = key < effectBase;
  }
  v.freq = hz;
  v.noise = noise;
  v.gain = gain;
  v.left = v.duration = int(48000 * duration);
}
void Mixer::music() {
  constexpr int notes[][6] = {
      {37, 53, 56, 60, 63, 73}, {34, 56, 60, 61, 65, 70},
      {39, 54, 58, 61, 65, 75}, {32, 54, 58, 61, 65, 77},
      {42, 53, 56, 58, 61, 73}, {41, 56, 60, 63, 65, 72},
      {37, 60, 63, 65, 68, 80}};
  constexpr int seq[] = {0, 1, 2, 3, 4, 5, 2, 6, 4, 3, 5, 1, 2, 3, 0, 6};
  auto c = notes[seq[(tick / 8) % 16]];
  auto note = [&](int m, float v) {
    int sample = std::clamp(((m + 1) / 3) * 3, 33, 84);
    play(sample, std::exp2((m - sample) / 12.f), v, 3.8f);
  };
  if (tick % 8 == 0)
    note(c[0], .54f);
  if (tick % 2 == 0)
    note(c[1 + (tick / 2) % 4], .38f);
  if (random() < .36f)
    note(c[5], .26f);
  tick++;
  countdown = 22500;
}
void Mixer::effect(Sound s, float gain) {
  if (unsigned(s) >= SoundCount)
    return;
  int key = effectBase + int(s);
  float rate = 1.06f + .08f * random();
  play(key, rate, gain * (s == Buzz || s == Step ? .3f : .86f),
       clips[key].size() / (24000.f * rate));
}
void Mixer::mix(int16_t *dst, int frames) {
  if (paused.load()) {
    std::fill(dst, dst + frames, 0);
    return;
  }
  while (output.load() != input.load()) {
    auto i = output.load();
    auto cue = events[i % events.size()];
    if (cue.sound == SoundCount) {
      for (auto &voice : voices)
        if (voice.sample == &clips[effectBase + Step] ||
            voice.sample == &clips[effectBase + Skid] ||
            voice.sample == &clips[effectBase + Trip] ||
            voice.sample == &clips[effectBase + Bonk])
          voice.left = std::min(voice.left, releaseFrames);
    } else {
      effect(cue.sound, cue.gain);
    }
    output.store(i + 1);
  }
  float mv = master.load() * .0001f, mg = mv * bgm.load(), fg = mv * fx.load();
  for (int i = 0; i < frames; i++) {
    if (--countdown <= 0)
      music();
    float sum = 0;
    for (auto &v : voices)
      if (v.left > 0) {
        float value;
        if (v.sample) {
          int j = int(v.pos);
          if (j + 1 >= int(v.sample->size())) {
            v.left = 0;
            continue;
          }
          auto &a = *v.sample;
          value = (a[j] + (a[j + 1] - a[j]) * (v.pos - j)) / 32768.f;
          v.pos += v.rate;
        } else {
          v.phase += v.freq * .000130899694f;
          v.freq *= .99991f;
          value = ((1 - v.noise) * std::sin(v.phase) +
                   v.noise * (2 * random() - 1)) *
                  v.left / v.duration;
        }
        float fade =
            std::min({1.f, float(v.left) / releaseFrames, (v.duration - v.left) / 80.f});
        sum += value * fade * v.gain * (v.piano ? mg : fg);
        v.left--;
      }
    dst[i] = int16_t(sum / (1 + std::abs(sum)) * 32760);
  }
}
} // namespace bp
