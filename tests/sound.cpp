#include "sound.hpp"
#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <vector>

static std::vector<int16_t> render(bp::Sound sound, int fx = 90) {
  bp::Mixer mixer;
  assert(mixer.load("build/assets/sound.dat"));
  mixer.bgm = 0;
  mixer.fx = fx;
  mixer.send(sound);
  std::vector<int16_t> samples(48000 * 5 / 2);
  mixer.mix(samples.data(), samples.size());
  return samples;
}

static void checkVoices() {
  for (auto sound : {bp::Yelp, bp::YelpAlt, bp::Cry, bp::BinYelp, bp::BinCry,
                     bp::Chorus, bp::Sob, bp::Whimper, bp::Groan, bp::Moan,
                     bp::Pant, bp::Muffled}) {
    const auto samples = render(sound);
    // Compare each voice after removing most of its high frequencies.
    // Even the softer reactions should retain the high character of the cries.
    double total = 0, low = 0, tail = 0;
    int sum = 0, peak = 0;
    for (size_t i = 0; i < samples.size(); ++i) {
      int v = samples[i];
      peak = std::max(peak, std::abs(v));
      sum += v;
      if (i >= 48)
        sum -= samples[i - 48];
      low += (sum / 48.) * (sum / 48.);
      total += v * v;
      if (i >= 28800)
        tail += v * v;
    }
    assert(peak > 500 && peak < 9500);
    const bool cry = sound == bp::Yelp || sound == bp::YelpAlt ||
                     sound == bp::BinYelp || sound == bp::Cry ||
                     sound == bp::BinCry || sound == bp::Chorus;
    assert(low < (cry ? .044 : .13) * total);
    if (sound == bp::Yelp || sound == bp::YelpAlt || sound == bp::BinYelp)
      assert(tail < .01 * total);
    if (sound == bp::Cry || sound == bp::BinCry || sound == bp::Chorus)
      assert(tail > .05 * total);
  }
  assert(render(bp::Yelp) != render(bp::YelpAlt));
  auto muted = render(bp::Cry, 0);
  assert(std::all_of(muted.begin(), muted.end(), [](int16_t n) { return !n; }));
}

static void checkEntranceStop() {
  auto mixAfterSkip = [](bool withSob) {
    bp::Mixer mixer;
    assert(mixer.load("build/assets/sound.dat"));
    mixer.bgm = 0;
    int16_t block[1024];
    mixer.send(bp::Skid);
    mixer.mix(block, 1024);
    assert(std::any_of(block, block + 1024, [](int16_t n) { return n != 0; }));
    mixer.send(bp::Step);
    mixer.stopEntranceSounds();
    if (withSob)
      mixer.send(bp::Sob);
    mixer.mix(block, 1024);
    mixer.mix(block, 1024);
    return std::any_of(block, block + 1024, [](int16_t n) { return n != 0; });
  };
  assert(!mixAfterSkip(false));
  assert(mixAfterSkip(true));
}

int main() {
  checkVoices();
  checkEntranceStop();
  auto sobPeak = [](float gain) {
    bp::Mixer mixer;
    assert(mixer.load("build/assets/sound.dat"));
    mixer.bgm = 0;
    mixer.send(bp::Sob, gain);
    int peak = 0;
    int16_t samples[512];
    for (int i = 0; i < 110; ++i) {
      mixer.mix(samples, 512);
      for (int sample : samples)
        peak = std::max(peak, std::abs(sample));
    }
    return peak;
  };
  auto quiet = sobPeak(.5f), pickup = sobPeak(.7f);
  assert(quiet > 0 && pickup > quiet && pickup < sobPeak(1));
  bp::Mixer m;
  assert(!m.load("does-not-exist"));
  assert(m.load("build/assets/sound.dat"));
  int16_t block[512];
  m.send(bp::Cry);
  bool audible = false;
  for (int i = 0; i < 240; ++i) {
    if (i % 20 == 0)
      m.send(bp::Sound(i / 20 % 11));
    m.mix(block, 512);
    audible |=
        std::any_of(block, block + 512, [](int16_t n) { return n != 0; });
  }
  assert(audible);
  m.paused = true;
  m.mix(block, 512);
  assert(std::all_of(block, block + 512, [](int16_t n) { return n == 0; }));
}
