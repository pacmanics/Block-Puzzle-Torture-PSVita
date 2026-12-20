#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>
namespace bp {
enum Sound {
  Tap,
  Place,
  Wrong,
  Scissor,
  Tear,
  Drop,
  Lid,
  Win,
  Sob,
  Buzz,
  Lift,
  Undo,
  Motor,
  Open,
  Rip,
  Crunch,
  Groan,
  Drip,
  Fanfare,
  Land,
  Pour,
  Kiln,
  Tile,
  Saved,
  Whimper,
  Muffled,
  Dive,
  Sizzle,
  Chime,
  Rusty,
  Fiber,
  Step,
  Pant,
  Skid,
  Trip,
  Bonk,
  Whoosh,
  Yelp,
  Moan,
  Splat,
  Rise,
  Chorus,
  Boil,
  Ready,
  Heart,
  Cry,
  YelpAlt,
  BinYelp,
  BinCry,
  SoundCount
};
class Mixer {
  struct Voice {
    const std::vector<int16_t> *sample = nullptr;
    float pos = 0, rate = 1, gain = 0, freq = 0, noise = 0, phase = 0;
    int left = 0, duration = 0;
    bool piano = false;
  };
  std::array<Voice, 32> voices{};
  static constexpr int effectBase = 85;
  std::array<std::vector<int16_t>, effectBase + SoundCount> clips;
  unsigned seed = 123, head = 0, tick = 0;
  int countdown = 0;
  float random();
  void play(int key, float rate, float gain, float duration, float hz = 0,
            float noise = 0);
  void effect(Sound s, float gain);
  void queue(Sound s, float gain, unsigned capacity);
  void music();
  struct Cue {
    Sound sound;
    float gain;
  };
  std::array<Cue, 64> events{};
  std::atomic<unsigned> input{0}, output{0};

public:
  std::atomic<int> master{80}, fx{90}, bgm{55};
  std::atomic<bool> paused{false};
  bool load(const char *path);
  void send(Sound, float gain = 1);
  void stopEntranceSounds();
  void mix(int16_t *buffer, int frames);
};
} // namespace bp
