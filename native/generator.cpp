// Port of the supplied levelSpec, partition, withCuts and createLevelCast.
#include "game.hpp"
#include <cmath>
#include <numeric>
#include <set>
namespace bp {
namespace {
uint32_t hash32(uint32_t a) {
  a = (a ^ 0x9e3779b9u) * 0x85ebca6bu;
  a ^= a >> 13;
  a *= 0xc2b2ae35u;
  return a ^ (a >> 16);
}
struct Rng {
  uint32_t a;
  explicit Rng(uint32_t seed) : a(seed ? seed : 1) {}
  double operator()() {
    a += 0x6d2b79f5u;
    uint32_t t = (a ^ (a >> 15)) * (1 | a);
    t ^= t + (t ^ (t >> 7)) * (61 | t);
    return (t ^ (t >> 14)) / 4294967296.;
  }
  template <class T> void shuffle(std::vector<T> &v) {
    for (int i = int(v.size()) - 1; i > 0; --i) {
      int j = int((*this)() * (i + 1));
      std::swap(v[i], v[j]);
    }
  }
  int weighted(const std::vector<double> &ws) {
    double p = (*this)() * std::accumulate(ws.begin(), ws.end(), 0.);
    int i = 0;
    while (i + 1 < int(ws.size()) && p > ws[i])
      p -= ws[i++];
    return i;
  }
};
int tierOf(unsigned l) {
  if (l <= 18)
    return (l - 1) / 3;
  double x = Rng(hash32(l * 7919 + 13))(), acc = 0;
  int i = 0;
  for (double w : {.05, .07, .16, .2, .24, .28}) {
    acc += w;
    if (x < acc)
      return i;
    i++;
  }
  return 5;
}
Level baseData(int t, int s, int transform) {
  return record(1700 + t * 64 + s * 8 + transform);
}
uint64_t key(Piece p) {
  uint64_t best = UINT64_MAX;
  for (int k = 0; k < 8; ++k) {
    Piece a = p;
    for (auto &c : a.cells) {
      if (k & 1)
        std::swap(c.x, c.y);
      if (k & 2)
        c.x = -c.x;
      if (k & 4)
        c.y = -c.y;
    }
    a.normalize();
    uint64_t v = 0;
    for (auto c : a.cells)
      v |= 1ull << (c.y * 6 + c.x);
    best = std::min(best, v);
  }
  return best;
}
Piece decoy(int size, Rng &r) {
  for (int t = 0; t < 60; t++) {
    Piece p;
    p.cells = {{0, 0}};
    while (int(p.cells.size()) < size) {
      Cells cand;
      std::vector<double> weights;
      for (auto c : p.cells)
        for (auto d : dirs) {
          Cell q = c + d;
          if (has(p.cells, q))
            continue;
          int nb = 0;
          for (auto e : dirs)
            nb += has(p.cells, q + e);
          cand.push_back(q);
          weights.push_back(nb == 1 ? 1 : 2.2);
        }
      p.cells.push_back(cand[r.weighted(weights)]);
    }
    p.normalize();
    if (p.w <= 5 && p.h <= 5)
      return p;
  }
  Piece q;
  q.cells = {{0, 0}, {1, 0}, {2, 0}, {2, 1}};
  q.normalize();
  return q;
}
Level generateBase(int tier, uint32_t seed) {
  const int ns[] = {4, 4, 5, 5, 6, 7}, ks[] = {3, 4, 4, 5, 6, 7},
            ls[] = {2, 2, 2, 3, 3, 4};
  int n = ns[tier], k = ks[tier], N = n * n,
      maxSize = std::min(9, int(std::ceil(double(N) / k * 1.55)));
  Rng r(seed);
  for (int attempt = 0; attempt < 600; attempt++) {
    std::vector<int> order(N), owner(N, -1), size(k, 1), seeds;
    std::iota(order.begin(), order.end(), 0);
    r.shuffle(order);
    for (int dist = std::max(1, int(std::round(n / std::sqrt(k)))); dist >= 0;
         --dist) {
      seeds.clear();
      for (int c : order) {
        if (std::all_of(seeds.begin(), seeds.end(), [&](int s) {
              return std::abs(s % n - c % n) + std::abs(s / n - c / n) > dist;
            }))
          seeds.push_back(c);
        if (int(seeds.size()) == k)
          break;
      }
      if (int(seeds.size()) == k)
        break;
    }
    for (int i = 0; i < k; i++)
      owner[seeds[i]] = i;
    for (int left = N - k; left; --left) {
      Cells opts;
      std::vector<double> weights;
      for (int c = 0; c < N; c++)
        if (owner[c] < 0) {
          auto add = [&](int i) {
            int o = owner[i];
            if (o >= 0) {
              opts.push_back({o, c});
              weights.push_back(1 / std::pow(size[o], 1.7));
            }
          };
          if (c % n)
            add(c - 1);
          if (c % n < n - 1)
            add(c + 1);
          if (c >= n)
            add(c - n);
          if (c < N - n)
            add(c + n);
        }
      auto pick = opts[r.weighted(weights)];
      owner[pick.y] = pick.x;
      size[pick.x]++;
    }
    Level l;
    l.n = n;
    l.pieces.resize(k);
    std::set<uint64_t> keys;
    for (int i = 0; i < N; i++)
      l.pieces[owner[i]].cells.push_back({i % n, i / n});
    bool valid = true;
    for (auto &q : l.pieces) {
      q.goal = q.normalize();
      if (q.cells.size() < 3 || int(q.cells.size()) > maxSize || q.w > 5 ||
          q.h > 5) {
        valid = false;
        break;
      }
      keys.insert(key(q));
    }
    if (!valid || int(keys.size()) < k - 1)
      continue;
    for (int i = 0; i < ls[tier]; i++) {
      int len = size[int(r() * k)];
      len += r() < .5 ? 0 : r() < .5 ? -1 : 1;
      l.pieces.push_back(decoy(std::clamp(len, 3, maxSize), r));
    }
    return l;
  }
  return baseData(tier, seed % 8, seed % 8);
}
using Pieces = std::vector<Piece>;
bool modify(Pieces &pieces, Rng &r, bool merge) {
  std::vector<int> ids;
  for (int i = 0; i < int(pieces.size()); i++)
    if (pieces[i].goal.valid() && (merge || pieces[i].cells.size() <= 7))
      ids.push_back(i);
  r.shuffle(ids);
  if (merge) {
    for (int a = 0; a < int(ids.size()); a++)
      for (int b = a + 1; b < int(ids.size()); b++) {
        for (int flip : {0, 1}) {
          auto A = pieces[ids[flip ? b : a]], B = pieces[ids[flip ? a : b]];
          if (A.cells.size() + B.cells.size() > 10)
            continue;
          Piece q;
          for (auto c : A.cells)
            q.cells.push_back(c + A.goal);
          Cells right;
          for (auto c : B.cells)
            right.push_back(c + B.goal);
          for (int axis : {1, 2}) {
            Cell d = axis == 1 ? Cell{1, 0} : Cell{0, 1};
            if (axis == 1 ? A.goal.x + A.w != B.goal.x
                          : A.goal.y + A.h != B.goal.y)
              continue;
            if (!std::any_of(q.cells.begin(), q.cells.end(),
                             [&](Cell c) { return has(right, c + d); }))
              continue;
            if (flip)
              q.cells.insert(q.cells.begin(), right.begin(), right.end());
            else
              q.cells.insert(q.cells.end(), right.begin(), right.end());
            Cell origin = q.normalize();
            if (q.w > 5 || q.h > 5)
              break;
            q.guide = {axis,
                       axis == 1 ? B.goal.x - origin.x : B.goal.y - origin.y};
            q.keep = {A.goal, B.goal};
            pieces.erase(pieces.begin() + std::max(ids[a], ids[b]));
            pieces.erase(pieces.begin() + std::min(ids[a], ids[b]));
            pieces.push_back(q);
            return true;
          }
        }
      }
  } else
    for (int i : ids) {
      auto &p = pieces[i];
      std::vector<Cell> ds(std::begin(dirs), std::end(dirs));
      r.shuffle(ds);
      for (auto d : ds) {
        auto outside = [&](Cell a) {
          return d.x == 1    ? a.x >= p.w
                 : d.x == -1 ? a.x < 0
                 : d.y == 1  ? a.y >= p.h
                             : a.y < 0;
        };
        Cells starts;
        for (auto c : p.cells)
          if (outside(c + d))
            starts.push_back(c + d);
        for (int tr = 0; tr < 4; tr++) {
          int count = r() < .28 ? 1 : r() < .62 ? 2 : 3;
          Cells x{starts[int(r() * starts.size())]};
          while (int(x.size()) < count) {
            Cells options;
            for (auto c : x)
              for (auto dir : dirs)
                if (outside(c + dir) && !has(x, c + dir))
                  options.push_back(c + dir);
            x.push_back(options[int(r() * options.size())]);
          }
          Piece q;
          q.cells = p.cells;
          q.cells.insert(q.cells.end(), x.begin(), x.end());
          auto lo = q.normalize();
          if (q.w > 5 || q.h > 5)
            continue;
          q.guide = {d.x ? 1 : 2, d.x ? (d.x > 0 ? p.w : 0) - lo.x
                                      : (d.y > 0 ? p.h : 0) - lo.y};
          q.keep.resize(2);
          q.keep[d.x + d.y < 0] = p.goal;
          p = q;
          return true;
        }
      }
    }
  return false;
}
bool wholeSolution(int n, Pieces pieces) {
  std::stable_sort(pieces.begin(), pieces.end(), [](auto &a, auto &b) {
    return a.cells.size() > b.cells.size();
  });
  int nodes = 0;
  const uint64_t all = (1ull << (n * n)) - 1;
  auto solve = [&](auto &&self, uint64_t board, unsigned used) -> bool {
    if (++nodes > 40000)
      return false;
    if (board == all)
      return true;
    int i = __builtin_ctzll(all ^ board);
    int smallest = 99;
    for (unsigned j = 0; j < pieces.size(); ++j)
      if (!(used >> j & 1))
        smallest = std::min(smallest, int(pieces[j].cells.size()));
    uint64_t empty = all ^ board;
    while (empty) {
      uint64_t wave = empty & -empty;
      int area = 0;
      while (wave) {
        int t = __builtin_ctzll(wave);
        wave &= wave - 1;
        empty &= ~(1ull << t);
        area++;
        for (auto d : dirs) {
          Cell c = Cell{t % n, t / n} + d;
          if (c.valid() && c.x < n && c.y < n)
            wave |= empty & (1ull << (c.y * n + c.x));
        }
      }
      if (area < smallest)
        return false;
    }
    for (unsigned j = 0; j < pieces.size(); j++)
      if (!(used >> j & 1)) {
        auto &q = pieces[j];
        int x = n;
        for (auto c : q.cells)
          if (!c.y)
            x = std::min(x, c.x);
        Cell o{i % n - x, i / n};
        if (o.x < 0 || o.x + q.w > n || o.y + q.h > n)
          continue;
        uint64_t mask = 0;
        for (auto c : q.cells)
          mask |= 1ull << ((o.y + c.y) * n + o.x + c.x);
        if (!(mask & board) && self(self, board | mask, used | (1u << j)))
          return true;
        if (nodes > 40000)
          return false;
      }
    return false;
  };
  return solve(solve, 0, 0);
}
} // namespace
Level generate(int number) {
  unsigned L = number;
  int t = tierOf(L), idx = 0;
  for (unsigned i = 1; i < L && idx < 8; i++)
    idx += tierOf(i) == t;
  uint32_t seed = hash32(L * 977 + 3);
  Level base;
  if (idx < 8) {
    std::vector<int> order{0, 1, 2, 3, 4, 5, 6, 7};
    Rng(hash32(t * 101 + 7)).shuffle(order);
    base = baseData(t, order[idx], int(Rng(seed)() * 8));
  } else
    base = generateBase(t, seed);
  if (!base.n)
    return {};
  int need = L == 1 ? 0 : t >= 4 ? 2 : 1;
  Rng r(seed ^ 0x2c1b3c6d);
  bool done = !need;
  for (int s = 0; !done && s < 8; ++s) {
    Level source = s ? generateBase(t, hash32(seed + s * 7919)) : base;
    for (int attempt = 0; attempt < 30; attempt++) {
      auto pieces = source.pieces;
      int made = 0;
      while (made < need && ((r() < .3 && modify(pieces, r, true)) ||
                             modify(pieces, r, false)))
        ++made;
      if (made < need || wholeSolution(source.n, pieces))
        continue;
      base.pieces = std::move(pieces);
      done = true;
      break;
    }
  }
  base.cuts = need;
  Rng cast(seed ^ 0x5bd1e995);
  int first = int(cast() * 12);
  cast.shuffle(base.pieces);
  int id = 0;
  for (auto &q : base.pieces) {
    q.bySide = true;
    q.id = id;
    q.cuttable = true;
    q.face = true;
    q.color = (first + id++ * 5) % 12;
  }
  return base;
}
} // namespace bp
