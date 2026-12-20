#pragma once
#include "game.hpp"
#include "input.hpp"
#include <cmath>
namespace bp {
using vita::Point;
struct Pose {
  float x, y, scale;
  Point local(Point p) const { return {(p.x - x) / scale, (p.y - y) / scale}; }
  Point at(float u, float v) const { return {x + scale * u, y + scale * v}; }
};
// Original landscape camera at 960 x 430, in units of 58 pixels per metre.
// The board surface is the reference plane for both rendering and picking.
constexpr float unit = 58, ox = 480 - 4.59227312f * unit,
                oy = 272 - .359395f * unit;
inline Point project(float x, float y, float h = 0, bool bin = false) {
  if (bin) {
    float u = (x - ox) / unit - 2.9f, d = 6.14558f - (y - oy) / unit,
          up = 16.996f - h / unit;
    float k = 1011.5f / (d * .3746066f + up * .9271839f);
    return {480 + u * k, 272 + (up * .3746066f - d * .9271839f) * k};
  }
  float z = y - 272, up = h - .1835221f * unit;
  float k = 1011.5f / (17.481f * unit - .544639f * z - .838671f * up);
  return {480 + (x - 480) * k, 272 + (.838671f * z - .544639f * up) * k};
}
inline Point plane(Point p, float h = 0, bool bin = false) {
  if (bin) {
    float vy = (p.y - 272) / 1011.5f;
    float depth = (16.996f - h / unit) / (.9271839f + vy * .3746066f);
    return {ox + unit * (2.9f + (p.x - 480) * depth / 1011.5f),
            oy + unit * (6.14558f - depth * (.3746066f - .9271839f * vy))};
  }
  float up = h - .1835221f * unit, v = (p.y - 272) / 1011.5f;
  float d = 17.481f * unit - .838671f * up;
  float z = (v * d + .544639f * up) / (.838671f + .544639f * v);
  return {480 + (p.x - 480) * (d - .544639f * z) / 1011.5f, 272 + z};
}
inline Pose boardPose(const Board &b) {
  return {ox - 2 * unit, oy - 2 * unit, 4 * unit / b.n};
}
// Grow continuously from the rack to the board over 1.7 cell widths.
inline float carriedScale(const Board &b, Point cursor, float home) {
  auto board = boardPose(b);
  auto q = board.local(plane(cursor, .34f * board.scale + 10, b.target != 0));
  float d = std::hypot(std::max({0.f, -q.x, q.x - b.n}),
                       std::max({0.f, -q.y, q.y - b.n}));
  float u = b.full() && !b.target ? 0.f : std::clamp(1 - d / 1.7f, 0.f, 1.f);
  return home + (board.scale - home) * u * u * (3 - 2 * u);
}
inline std::vector<Pose> layout(const Board &b, float *rackScale = nullptr) {
  auto board = boardPose(b);
  std::vector<Pose> result(b.pieces.size());
  // Rack slots belong to the whole cast, even when a block is on the
  // board or in the bin. Splits replace their parent slot in fragment order.
  std::vector<int> order;
  for (int i = 0; b.valid(i); i++)
    order.push_back(i);
  std::stable_sort(order.begin(), order.end(), [&](int a, int c) {
    return b.pieces[a].id < b.pieces[c].id;
  });
  // packRack/computeLayout, landscape branch. Preserve the cast order.
  struct Row {
    int begin, end;
    float w, h;
  };
  std::vector<Row> rows;
  rows.reserve(order.size());
  for (int step = 62; step >= 8; --step) {
    float s = step * .01f;
    rows.clear();
    float total = -.5f;
    for (int j = 0; j < int(order.size()); j++) {
      const auto &p = b.pieces[order[j]];
      float w = p.w * s + .22f, h = p.h * s + .2f;
      if (rows.empty() || rows.back().w + .42f + w > 5.4f)
        rows.push_back({j, j, -.42f, 0});
      auto &row = rows.back();
      row.w += w + .42f;
      row.h = std::max(row.h, h);
      row.end++;
    }
    for (auto &row : rows)
      total += row.h + .5f;
    if (total > 4.76f * .98f && step > 8)
      continue;
    if (rackScale)
      *rackScale = s;
    float z = -2.23f;
    for (auto row : rows) {
      float x = 3.38f + (5.4f - row.w) * .5f;
      for (int j = row.begin; j < row.end; j++) {
        int i = order[j];
        const auto &p = b.pieces[i];
        result[i] = {ox + unit * (x + .11f),
                     oy + unit * (z + (row.h - p.h * s) * .5f), s * unit};
        x += p.w * s + .64f;
      }
      z += row.h + .5f;
    }
    break;
  }
  for (int i = 0; b.valid(i); i++) {
    auto &p = b.pieces[i];
    if (p.trash)
      result[i] = {};
    else if (p.pos.valid()) {
      auto q = board.at(p.pos.x, p.pos.y);
      result[i] = {q.x, q.y, board.scale};
    }
  }
  return result;
}
inline int pick(const Board &b, const std::vector<Pose> &poses, Point p) {
  for (int i = int(poses.size()) - 1; i >= 0; i--) {
    auto a = poses[i];
    if (!a.scale)
      continue;
    for (float h : {.34f, .15f, 0.f}) {
      auto q = a.local(plane(p, h * a.scale, b.target != 0));
      if (has(b.pieces[i].cells, {int(std::floor(q.x)), int(std::floor(q.y))}))
        return i;
    }
  }
  return -1;
}
} // namespace bp
