#pragma once
#include "save.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>
namespace bp {
struct Cell {
  int x = -1, y = -1;
  bool operator==(Cell q) const { return x == q.x && y == q.y; }
  bool operator!=(Cell q) const { return !(*this == q); }
  bool valid() const { return x >= 0 && y >= 0; }
  Cell operator+(Cell q) const { return {x + q.x, y + q.y}; }
  Cell operator-(Cell q) const { return {x - q.x, y - q.y}; }
};
using Cells = std::vector<Cell>;
inline bool has(const Cells &v, Cell c) {
  return std::find(v.begin(), v.end(), c) != v.end();
}
constexpr Cell dirs[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
struct Seam {
  int axis = 0, k = 0;
};
struct Piece {
  Cells cells;
  int w = 0, h = 0, id = 0, color = 0;
  bool bySide = false, cuttable = true, face = true, part = false,
       trash = false;
  Cell pos, goal;
  int discardOrder = 0;
  Seam guide, wound;
  Cells keep, exposed;
  Cell normalize();
  struct Face {
    float x = 0, y = 0, width = 0;
  };
  mutable Face faceRect{};
  Face decal{}; // Original features translated into fragment coordinates.
  struct Shoulder {
    float x = -1, y = -1;
  };
  std::array<Shoulder, 2> presetShoulders{};
  bool presetDecal = false;
  Face features() const;
  Cell center() const;
  Seam stroke(float x, float y, float u, float v) const;
  std::vector<Piece> split(Seam seam) const;
};
struct Level {
  int n = 0, cuts = 0, target = 0;
  std::array<int, 49> mask{};
  std::vector<Piece> pieces;
};
Level record(int index);
Level generate(int number);
Level loadLevel(int number, bool bin);
struct Move {
  int i;
  Cell old;
};
struct Board : Level {
  std::vector<Move> undo;
  std::vector<std::pair<int, Seam>> seams;
  bool fits(int i, Cell at) const;
  bool put(int i, Cell at);
  bool back();
  bool cut(int i, Seam seam);
  bool discard(int i);
  int used() const;
  bool full() const;
  bool complete() const;
  bool valid(int i) const { return i >= 0 && i < int(pieces.size()); }
};
struct Settings {
  int speed = 580, precision = 130, lang = 0, volume = 80, music = 55,
      effects = 90;
  bool toggle = false, overlay = false, classic = false;
};
struct Layer {
  int n = 0;
  std::array<uint16_t, 28> edge{};
  float height() const { return .104f + 1.28f / n; }
  static Layer capture(const Board &);
};
struct Refuse {
  Piece piece;
  int age = 0;
  float scale = .32f;
};
struct Tower {
  std::vector<Refuse> pile;
  int merged = 0;
  void collect(const Board &, std::vector<Refuse> &) const;
  std::vector<Layer> layers;
  Board top;
  int level = 0;
  float height = .34f;
  void append(int, const Board &);
  void migrate(int frontier);
};
struct FiredTile {
  static constexpr uint8_t defect = 254, missing = 255;
  int n = 0;
  std::array<uint8_t, 49> cells{};
  static FiredTile capture(const Board &);
};
struct Game {
  Tower tower;
  std::vector<std::pair<int, FiredTile>> firedTiles;
  int level = 1, frontier = 1, binLevel = 1, binFrontier = 1;
  bool bin = false;
  Settings prefs;
  Board boards[2];
  Board &board() { return boards[bin]; }
  const Board &board() const { return boards[bin]; }
  int number() const { return bin ? binLevel : level; }
  bool start(int num, bool rescue);
  bool next();
  void recordTile();
  FiredTile firedTile(int round) const;
  vita::Snapshot checkpoint() const;
  vita::Snapshot save() const;
  bool restore(const vita::Snapshot &data);
};
} // namespace bp
