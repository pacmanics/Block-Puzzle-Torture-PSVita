#pragma once
#include "game.hpp"
#include <cmath>

namespace bp {
// Bin-local coordinates. The rim has radius 1 and lies 3 units above the floor.
struct Landing {
  const Piece *piece;
  int age;
  float x, y, z, scale, pitch, roll, yaw, compression;
};

struct BinPile {
  std::vector<Landing> layers;
  float top = 0;
  int merged = 0;

  // Use the same samples as pieceSamples, restOn and hmStamp. Seed each
  // orientation by discard order so compaction never spins the survivors.
  void rebuild(const std::vector<Refuse> &items, int buried, float ceiling) {
    merged = buried;
    size_t start = 0;
    do {
      layers.clear();
      float sludge = std::min(.62f, .18f + .01f * merged);
      top = sludge;
      std::array<float, 32 * 32> grid;
      grid.fill(sludge - .035f);
      for (size_t i = start; i < items.size(); ++i) {
        const auto &p = items[i].piece;
        int age = items[i].age;
        unsigned seed = (unsigned(buried + i) + 1) * 2654435761u + p.color;
        auto random = [&] {
          seed = 1664525u * seed + 1013904223u;
          return (seed >> 8) / 16777216.f;
        };
        float settle = age < 2 ? 1.f : age < 4 ? .45f : .12f;
        float pitch = (random() - .5f) * .44f * settle;
        float roll = (random() - .5f) * .44f * settle;
        float yaw = random() * 6.2831853f;
        float scale = std::min(items[i].scale, 1.80f / hypotf(p.w, p.h));
        float angle = random() * 6.2831853f;
        float radius =
            sqrtf(random()) * (.91f - .5f * hypotf(p.w, p.h) * scale);
        float x = radius * cosf(angle), z = radius * sinf(angle);
        float sy = 1 - .25f * std::clamp((age - 3) / 8.f, 0.f, 1.f);
        float cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll),
              sr = sinf(roll), ch = cosf(yaw), sh = sinf(yaw);
        float y = -100.f;
        auto samples = [&](bool stamp) {
          for (auto c : p.cells)
            for (float a : {.08f, .36f, .64f, .92f})
              for (float b : {.08f, .36f, .64f, .92f})
                for (float h : {.02f, .34f}) {
                  float u = (c.x + a - p.w * .5f) * scale;
                  float v = (c.y + b - p.h * .5f) * scale;
                  float w = (h - .17f) * scale * sy;
                  float depth = v * cp + w * sp, lift = w * cp - v * sp;
                  float side = u * cr - lift * sr;
                  float height = u * sr + lift * cr + .17f * scale;
                  int col = int((1 + x + side * ch + depth * sh) * 16);
                  int row = int((1 + z + depth * ch - side * sh) * 16);
                  if (!stamp) {
                    float base = col < 0 || row < 0 || col >= 32 || row >= 32
                                     ? sludge
                                     : grid[row * 32 + col];
                    y = std::max(y, base - height);
                  } else {
                    top = std::max(top, y + height);
                    for (int j = std::max(0, row - 1);
                         j <= std::min(31, row + 1); ++j)
                      for (int k = std::max(0, col - 1);
                           k <= std::min(31, col + 1); ++k) {
                        auto &value = grid[j * 32 + k];
                        value = std::max(value, y + height);
                      }
                  }
                }
        };
        samples(false);
        y -= std::clamp(.09f * (age - 3), 0.f, .5f) * .68f * scale;
        samples(true);
        layers.push_back({&p, age, x, y, z, scale, pitch, roll, yaw, sy - 1});
      }
      if (layers.size() <= 1 || (top <= ceiling && layers.size() <= 20))
        break;
      ++start;
      ++merged;
    } while (true);
  }
};
} // namespace bp
