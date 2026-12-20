#include "game.hpp"
#include "pile.hpp"
#include "view.hpp"
#include <cmath>
#include <cstdio>
namespace bp {
Cell Piece::normalize() {
  faceRect = {};
  Cell low{999, 999};
  for (auto c : cells) {
    low.x = std::min(low.x, c.x);
    low.y = std::min(low.y, c.y);
  }
  w = h = 0;
  for (auto &c : cells) {
    c = c - low;
    w = std::max(w, c.x + 1);
    h = std::max(h, c.y + 1);
  }
  return low;
}
Piece::Face Piece::features() const {
  if (faceRect.width > 0)
    return faceRect;
  float gx = 0, gy = 0;
  for (auto c : cells) {
    gx += c.x + .5f;
    gy += c.y + .5f;
  }
  gx /= cells.size();
  gy /= cells.size();
  float best = -100.f;
  for (int ix = 0; ix <= w * 2; ix++)
    for (int iy = 0; iy <= h * 2; iy++) {
      float cx = ix * .5f, cy = iy * .5f;
      auto covers = [&](float a) {
        for (int x = int(floorf(cx - a - .15f)); x < int(ceilf(cx + a + .15f));
             x++)
          for (int y = int(floorf(cy - .75f * a - .15f));
               y < int(ceilf(cy + .75f * a + .15f)); y++)
            if (!has(cells, {x, y}))
              return false;
        return true;
      };
      if (!covers(.12f))
        continue;
      float lo = .12f, hi = .82f;
      for (int i = 0; i < 14; i++) {
        float mid = (lo + hi) * .5f;
        if (covers(mid))
          lo = mid;
        else
          hi = mid;
      }
      float score =
          lo - std::hypot(cx - gx, cy - gy) * .04f + (cy > gy ? .004f : 0);
      if (score > best) {
        best = score;
        faceRect = {cx, cy, std::min(1.55f, 2 * lo)};
      }
    }
  return faceRect;
}
Cell Piece::center() const {
  auto f = features();
  return {int(f.x - .0001f), int(f.y - .0001f)};
}
Seam Piece::stroke(float x, float y, float u, float v) const {
  if (!std::isfinite(x + y + u + v) || std::hypot(x - u, y - v) < .55f)
    return {};
  bool vertical = std::abs(x - u) < std::abs(y - v);
  if (vertical) {
    std::swap(x, y);
    std::swap(u, v);
  }
  float mid = std::floor((y + v) * .5f + .5f);
  if (mid < 1 || mid >= (vertical ? w : h))
    return {};
  for (auto c : cells) {
    int a = vertical ? c.y : c.x, b = vertical ? c.x : c.y;
    if (b == mid && a + .5f >= std::min(x, u) - .35f &&
        a + .5f <= std::max(x, u) + .35f &&
        has(cells, c + (vertical ? Cell{-1, 0} : Cell{0, -1})))
      return {vertical ? 1 : 2, b};
  }
  return {};
}
std::vector<Piece> Piece::split(Seam s) const {
  if (!cuttable || (s.axis != 1 && s.axis != 2) || s.k < 1 ||
      s.k >= (s.axis == 1 ? w : h))
    return {};
  auto side = [&](Cell c) { return (s.axis == 1 ? c.x : c.y) >= s.k; };
  Cells seen;
  std::vector<Piece> out;
  for (auto origin : cells) {
    if (has(seen, origin))
      continue;
    Piece q;
    q.color = color;
    q.id = id;
    q.part = true;
    q.cuttable = false;
    Cells pending{origin};
    seen.push_back(origin);
    while (!pending.empty()) {
      auto c = pending.back();
      pending.pop_back();
      q.cells.push_back(c);
      for (auto d : dirs) {
        auto n = c + d;
        if (side(n) == side(origin) && has(cells, n) && !has(seen, n)) {
          seen.push_back(n);
          pending.push_back(n);
        }
      }
    }
    Cell originOffset = q.normalize();
    q.decal = features();
    q.decal.x -= originOffset.x;
    q.decal.y -= originOffset.y;
    q.face =
        face && std::any_of(q.cells.begin(), q.cells.end(), [&](Cell c) {
          return std::abs(c.x + .5f - q.decal.x) < .5f + .5f * q.decal.width &&
                 std::abs(c.y + .5f - q.decal.y) < .5f + .375f * q.decal.width;
        });
    for (auto c : q.cells) {
      Cell orig = c + originOffset;
      bool right = side(orig);
      Cell across =
          s.axis == 1 ? Cell{right ? -1 : 1, 0} : Cell{0, right ? -1 : 1};
      if (side(orig + across) != right && has(cells, orig + across))
        q.exposed.push_back(c);
    }
    q.wound = {s.axis, s.k - (s.axis == 1 ? originOffset.x : originOffset.y)};
    size_t kept = bySide ? size_t(side(origin)) : out.size();
    if (s.axis == guide.axis && s.k == guide.k && kept < keep.size())
      q.goal = keep[kept];
    out.push_back(q);
  }
  return out;
}
Level record(int index) {
  if (index < 0 || index >= 2084)
    return {};
#ifdef __vita__
  FILE *f = fopen("app0:levels.dat", "rb");
#else
  FILE *f = fopen("build/assets/levels.dat", "rb");
#endif
  if (!f)
    return {};
  uint32_t offset[2];
  uint8_t data[4096];
  bool ok = fseek(f, index * 4, SEEK_SET) == 0 && fread(offset, 4, 2, f) == 2 &&
            offset[1] > offset[0] && offset[1] - offset[0] <= sizeof(data);
  size_t size = ok ? offset[1] - offset[0] : 0;
  ok = ok && !fseek(f, offset[0], SEEK_SET) && fread(data, 1, size, f) == size;
  fclose(f);
  if (!ok)
    return {};
  size_t cursor = 0;
  auto byte = [&]() -> int {
    if (cursor >= size) {
      ok = false;
      return 0;
    }
    return data[cursor++];
  };
  auto cell = [&] {
    Cell c{byte(), byte()};
    return c.x == 255 ? Cell{} : c;
  };
  Level l;
  l.n = byte();
  l.cuts = byte();
  l.target = byte();
  int count = byte();
  if (l.n < 4 || l.n > 7 || !count || count > 49)
    return {};
  for (int i = 0; i < l.n * l.n; i++)
    l.mask[i] = byte();
  for (int i = 0; i < count; i++) {
    Piece q;
    q.bySide = index < 128;
    q.id = i;
    q.color = byte();
    q.cuttable = byte();
    q.face = byte();
    int partFlags = byte();
    q.part = partFlags & 1;
    q.presetDecal = partFlags & 2;
    q.guide = {byte(), byte()};
    q.goal = cell();
    for (int j = byte(); j > 0; j--) {
      int k = byte();
      if (k >= 49)
        return {};
      if (k >= int(q.keep.size()))
        q.keep.resize(k + 1);
      q.keep[k] = cell();
    }
    for (int j = byte(); j > 0; j--) {
      auto c = cell();
      if (!c.valid() || c.x > 6 || c.y > 6 || has(q.cells, c))
        return {};
      q.cells.push_back(c);
    }
    if (!ok || q.cells.empty() || q.color >= 12)
      return {};
    q.normalize();
    if (q.presetDecal) {
      auto coord = [&] {
        int lo = byte(), hi = byte();
        return (lo + 256 * (hi < 128 ? hi : hi - 256)) / 256.f;
      };
      q.decal = {coord(), coord(), coord()};
      int arms = byte();
      if (!q.part || !q.face || q.decal.width <= 0 || q.decal.width > 1.56f ||
          arms > 3)
        return {};
      for (int i = 0; i < 2; i++)
        if (arms & (1 << i)) {
          auto &a = q.presetShoulders[i];
          a = {coord(), coord()};
          if (!has(q.cells, {int(floorf(a.x)), int(floorf(a.y))}))
            return {};
        }
    } else if (q.part && q.face) {
      q.decal = q.features();
    }
    l.pieces.push_back(q);
  }
  return cursor == size ? l : Level{};
}
Level loadLevel(int n, bool bin) {
  if (n < 1)
    return {};
  if (!bin)
    return n <= 128 ? record(n - 1) : generate(n);
  int cycle = n <= 200 ? 0 : (n - 201) / 196;
  Level l = record(128 + (n <= 200 ? n - 1 : 200 + (n - 201) % 1372));
  for (auto &q : l.pieces)
    q.color = (q.color + 49 * (cycle / 7)) % 12;
  return l;
}
bool Board::fits(int i, Cell at) const {
  if (!valid(i) || pieces[i].trash || !at.valid() || at.x >= n || at.y >= n)
    return false;
  for (auto c : pieces[i].cells) {
    auto t = c + at;
    if (t.x >= n || t.y >= n || mask[t.y * n + t.x])
      return false;
    for (auto &q : pieces)
      if (&q != &pieces[i] && q.pos.valid() && has(q.cells, t - q.pos))
        return false;
  }
  return true;
}
bool Board::put(int i, Cell at) {
  if (!valid(i) || pieces[i].trash || pieces[i].pos == at ||
      (at != Cell{} && !fits(i, at)))
    return false;
  undo.push_back({i, pieces[i].pos});
  pieces[i].pos = at;
  return true;
}
bool Board::back() {
  if (undo.empty())
    return false;
  auto m = undo.back();
  if (m.old.valid() && !fits(m.i, m.old))
    return false;
  pieces[m.i].pos = m.old;
  undo.pop_back();
  return true;
}
bool Board::cut(int i, Seam seam) {
  if (!valid(i) || cuts < 1 || pieces[i].pos.valid() || pieces[i].trash)
    return false;
  auto parts = pieces[i].split(seam);
  if (parts.size() < 2)
    return false;
  seams.emplace_back(i, seam);
  --cuts;
  // performCut starts a new placement history after a successful split.
  undo.clear();
  pieces[i] = parts[0];
  pieces.insert(pieces.end(), parts.begin() + 1, parts.end());
  return true;
}
bool Board::full() const {
  if (!n)
    return false;
  int left = std::count(mask.begin(), mask.begin() + n * n, 0);
  for (auto &q : pieces)
    if (q.pos.valid())
      left -= int(q.cells.size());
  return left == 0;
}
int Board::used() const {
  uint64_t ids = 0;
  for (auto &q : pieces)
    if (q.pos.valid())
      ids |= uint64_t(1) << q.id;
  return __builtin_popcountll(ids);
}
bool Board::complete() const {
  if (!full())
    return false;
  if (target)
    return used() >= target;
  for (auto &q : pieces)
    if (!q.pos.valid() && !q.trash)
      return false;
  return true;
}
bool Board::discard(int i) {
  if (target || !valid(i) || pieces[i].pos.valid() || pieces[i].trash ||
      !full())
    return false;
  pieces[i].discardOrder =
      1 + std::count_if(pieces.begin(), pieces.end(),
                        [](const Piece &p) { return p.trash; });
  pieces[i].trash = true;
  undo.clear();
  return true;
}
bool Game::start(int num, bool rescue) {
  if (num < 1 || num > (rescue ? binFrontier : frontier) ||
      (rescue && frontier < 20))
    return false;
  Level l = loadLevel(num, rescue);
  if (!l.n)
    return false;
  bin = rescue;
  (bin ? binLevel : level) = num;
  board() = {};
  static_cast<Level &>(board()) = std::move(l);
  return true;
}
Layer Layer::capture(const Board &b) {
  Layer layer;
  layer.n = b.n;
  int index = 0;
  for (auto &p : b.pieces)
    if (p.pos.valid()) {
      uint16_t code = 16 * (index++) + p.color;
      for (auto cell : p.cells) {
        auto c = cell + p.pos;
        if (c.y == 0)
          layer.edge[c.x] = code;
        if (c.y == b.n - 1)
          layer.edge[b.n + c.x] = code;
        if (c.x == 0)
          layer.edge[2 * b.n + c.y] = code;
        if (c.x == b.n - 1)
          layer.edge[3 * b.n + c.y] = code;
      }
    }
  return layer;
}
void Tower::collect(const Board &b, std::vector<Refuse> &items) const {
  float rack = .43f;
  layout(b, &rack);
  size_t old = items.size();
  for (const auto &p : b.pieces)
    if (p.trash)
      items.push_back(
          {p, 0, std::round(rack * .72f / .961162f * 10000) / 10000});
  std::stable_sort(items.begin() + old, items.end(), [](auto &a, auto &b) {
    return a.piece.discardOrder < b.piece.discardOrder;
  });
}
void Tower::append(int number, const Board &b) {
  if (!b.complete() || b.target)
    return;
  collect(b, pile);
  BinPile stack;
  auto compact = [&](float limit) {
    stack.rebuild(pile, merged, limit);
    pile.erase(pile.begin(), pile.begin() + (stack.merged - merged));
    merged = stack.merged;
  };
  compact(2.82f);
  for (auto &q : pile)
    q.age = std::min(q.age + 1, 11);
  compact(2.12f);
  layers.push_back(Layer::capture(b));
  height += layers.back().height();
  top = b;
  top.undo.clear();
  level = number;
}
void Tower::migrate(int frontier) {
  // Old saves only knew the frontier. Recover the known answers once.
  if (!layers.empty())
    return;
  for (int i = 1; i < frontier; i++) {
    Board b;
    static_cast<Level &>(b) = loadLevel(i, false);
    if (!b.n)
      break;
    for (int j = 0; b.valid(j); j++) {
      auto guide = b.pieces[j].guide;
      if (guide.axis)
        b.cut(j, guide);
    }
    for (auto &p : b.pieces) {
      p.pos = p.goal;
      p.trash = !p.pos.valid();
    }
    append(i, b);
  }
}
bool Game::next() {
  if (!board().complete() || number() == INT32_MAX)
    return false;
  if (!bin)
    tower.append(level, board());
  auto &f = bin ? binFrontier : frontier;
  f = std::max(f, number() + 1);
  return start(f, bin);
}
FiredTile FiredTile::capture(const Board &board) {
  FiredTile tile;
  tile.n = board.n;
  tile.cells.fill(defect);
  for (int i = 0; i < board.n * board.n; ++i)
    if (board.mask[i] == 1)
      tile.cells[i] = missing;
  for (const auto &piece : board.pieces)
    if (piece.pos.valid())
      for (auto cell : piece.cells) {
        auto at = cell + piece.pos;
        tile.cells[at.y * board.n + at.x] = uint8_t(piece.id);
      }
  return tile;
}
void Game::recordTile() {
  auto it = std::lower_bound(firedTiles.begin(), firedTiles.end(), binLevel,
                             [](const auto &item, int n) { return item.first < n; });
  auto tile = FiredTile::capture(board());
  if (it != firedTiles.end() && it->first == binLevel)
    it->second = tile;
  else
    firedTiles.emplace(it, binLevel, tile);
}
FiredTile Game::firedTile(int round) const {
  auto it = std::lower_bound(firedTiles.begin(), firedTiles.end(), round,
                             [](const auto &item, int n) { return item.first < n; });
  if (it != firedTiles.end() && it->first == round)
    return it->second;
  // Older saves kept the round number only. Use its reference cast.
  Board b;
  static_cast<Level &>(b) = loadLevel(round, true);
  for (int i = 0; b.valid(i); ++i)
    if (auto guide = b.pieces[i].guide; guide.axis)
      b.cut(i, guide);
  for (int i = 0; b.valid(i); ++i)
    if (b.pieces[i].goal.valid())
      b.put(i, b.pieces[i].goal);
  return FiredTile::capture(b);
}
vita::Snapshot Game::checkpoint() const {
  Game next;
  next.prefs = prefs;
  next.tower = tower;
  next.firedTiles = firedTiles;
  if (!bin)
    next.tower.append(level, boards[0]);
  next.frontier = frontier;
  next.binFrontier = binFrontier;
  if (boards[0].complete() && level < INT32_MAX)
    next.frontier = std::max(frontier, level + 1);
  if (boards[1].complete() && binLevel < INT32_MAX)
    next.binFrontier = std::max(binFrontier, binLevel + 1);
  if (!next.start(next.frontier, false))
    return {};
  if (boards[1].n && !next.start(next.binFrontier, true))
    return {};
  next.bin = bin;
  return next.save();
}
vita::Snapshot Game::save() const {
  vita::Snapshot data;
  auto put = [&](unsigned v) {
    for (int i = 0; i < 4; i++) {
      data.push_back(v & 255);
      v >>= 8;
    }
  };
  put(!firedTiles.empty() ? 0x35565042 : tower.pile.empty() ? 0x32565042
                                                       : 0x34565042);
  for (int v :
       {level, frontier, binLevel, binFrontier, int(bin), prefs.speed,
        prefs.precision, prefs.lang, prefs.volume, prefs.music, prefs.effects,
        int(prefs.toggle), int(prefs.overlay), int(prefs.classic)})
    put(v);
  put(tower.layers.size());
  for (auto &layer : tower.layers) {
    put(layer.n);
    for (int j = 0; j < 4 * layer.n; j++) {
      unsigned code = layer.edge[j];
      data.push_back(code & 255);
      data.push_back(code >> 8);
    }
  }
  put(tower.level);
  for (auto ptr : {&boards[0], &boards[1], &tower.top}) {
    const auto &b = *ptr;
    put(b.n);
    if (!b.n)
      continue;
    put(b.seams.size());
    for (auto [i, s] : b.seams) {
      put(i);
      put(s.axis);
      put(s.k);
    }
    put(b.pieces.size());
    for (auto &q : b.pieces) {
      put(q.pos.x + 1);
      put(q.pos.y + 1);
      put(q.trash);
    }
    put(b.undo.size());
    for (auto &m : b.undo) {
      put(m.i);
      put(m.old.x + 1);
      put(m.old.y + 1);
    }
  }
  if (!tower.pile.empty() || !firedTiles.empty()) {
    put(tower.pile.size());
    put(tower.merged);
    for (const auto &item : tower.pile) {
      const auto &p = item.piece;
      put(item.age);
      put(unsigned(std::round(item.scale * 10000)));
      put(p.color);
      put(p.face);
      put(p.cells.size());
      for (auto c : p.cells)
        data.push_back(c.y * 7 + c.x);
    }
  }
  if (!firedTiles.empty()) {
    put(firedTiles.size());
    for (const auto &[round, tile] : firedTiles) {
      put(round);
      put(tile.n);
      data.insert(data.end(), tile.cells.begin(), tile.cells.begin() + tile.n * tile.n);
    }
  }
  return data;
}
bool Game::restore(const vita::Snapshot &data) {
  size_t cursor = 0;
  bool ok = true;
  auto get = [&](unsigned high = INT32_MAX) -> int {
    if (cursor + 4 > data.size()) {
      ok = false;
      return 0;
    }
    unsigned v = 0;
    for (int j = 0; j < 4; j++)
      v |= unsigned(data[cursor++]) << (8 * j);
    if (v > high) {
      ok = false;
      return 0;
    }
    return int(v);
  };
  int version = get();
  if (version != 0x35565042 && version != 0x34565042 &&
      version != 0x33565042 && version != 0x32565042 &&
      version != 0x31565042)
    return false;
  Game g;
  g.level = get();
  g.frontier = get();
  g.binLevel = get();
  g.binFrontier = get();
  bool active = get(1);
  g.prefs = {get(1500), get(600),     get(6),       get(100),    get(100),
             get(100),  bool(get(1)), bool(get(1)), bool(get(1))};
  if (!ok || !g.prefs.speed || !g.prefs.precision || g.binLevel < 1 ||
      g.binLevel > g.binFrontier || g.level < 1 || g.level > g.frontier)
    return false;
  bool legacy = version == 0x31565042;
  if (!legacy) {
    int count = get(data.size() / 36);
    for (int i = 0; i < count; i++) {
      Layer layer;
      layer.n = get(7);
      if (!ok || layer.n < 4 || cursor + 8 * layer.n > data.size())
        return false;
      for (int j = 0; j < layer.n * 4; j++) {
        unsigned code = data[cursor] + 256u * data[cursor + 1];
        cursor += 2;
        if (code / 16 >= 49 || code % 16 >= 12)
          return false;
        layer.edge[j] = code;
      }
      g.tower.height += layer.height();
      g.tower.layers.push_back(layer);
    }
    g.tower.level = get(g.frontier);
    if (!ok || bool(count) != bool(g.tower.level))
      return false;
  }
  for (int k = 0; k < (legacy ? 2 : 3); k++) {
    int n = get(7);
    if (!n) {
      if (!k || (k == 1 && active) || (k == 2 && g.tower.level))
        return false;
      continue;
    }
    if (k == 2) {
      if (!g.tower.level)
        return false;
      static_cast<Level &>(g.tower.top) = loadLevel(g.tower.level, false);
    } else if (!g.start(k ? g.binLevel : g.level, k))
      return false;
    auto &b = k == 2 ? g.tower.top : g.board();
    if (b.n != n)
      return false;
    for (int left = get(2); left > 0; --left) {
      int i = get();
      Seam s{get(2), get(6)};
      if (!b.cut(i, s))
        return false;
    }
    if (get() != int(b.pieces.size()))
      return false;
    std::vector<int> trash;
    for (int i = 0; i < int(b.pieces.size()); i++) {
      Cell c{get(n) - 1, get(n) - 1};
      if (c != Cell{} && !b.put(i, c))
        return false;
      if (get(1))
        trash.push_back(i);
    }
    for (int i : trash)
      if (!b.discard(i))
        return false;
    b.undo.clear();
    for (int left = get(data.size() / 12); left > 0; --left) {
      int i = get();
      Cell old{get(n) - 1, get(n) - 1};
      if (!ok || !b.valid(i) || b.pieces[i].trash ||
          (old != Cell{} && (!old.valid() || old.x + b.pieces[i].w > n ||
                             old.y + b.pieces[i].h > n)))
        return false;
      b.undo.push_back({i, old});
    }
  }
  if (version >= 0x33565042) {
    int count = get(20);
    if (!count && version < 0x35565042)
      return false;
    if (version >= 0x34565042)
      g.tower.merged = get(10000000);
    for (int i = 0; i < count; i++) {
      Refuse item;
      item.age = get(11);
      if (version >= 0x34565042) {
        item.scale = get(5000) / 10000.f;
        if (item.scale < .05f)
          return false;
      }
      auto &piece = item.piece;
      piece.color = get(11);
      piece.face = get(1);
      int size = get(49);
      if (!ok || !size || cursor + size > data.size())
        return false;
      for (int j = 0; j < size; j++) {
        int id = data[cursor++];
        Cell c{id % 7, id / 7};
        if (id >= 49 || has(piece.cells, c))
          return false;
        piece.cells.push_back(c);
      }
      if (piece.normalize() != Cell{0, 0})
        return false;
      piece.trash = true;
      g.tower.pile.push_back(std::move(item));
    }
  } else if (g.tower.level) {
    // V2 retained the precise discarded fragments of the last board only.
    for (const auto &p : g.tower.top.pieces)
      if (p.trash)
        if (g.tower.pile.size() < 20)
          g.tower.pile.push_back({p, 1});
    for (auto &q : g.tower.pile)
      q.age = 1;
  }
  if (version == 0x35565042) {
    int count = get(data.size() / 24), prior = 0;
    for (int i = 0; i < count; ++i) {
      int round = get(g.binFrontier);
      FiredTile tile;
      tile.n = get(7);
      if (!ok || round <= prior || tile.n < 4 || cursor + tile.n * tile.n > data.size())
        return false;
      tile.cells.fill(FiredTile::defect);
      for (int j = 0; j < tile.n * tile.n; ++j) {
        auto value = data[cursor++];
        if (value >= 49 && value < FiredTile::defect)
          return false;
        tile.cells[j] = value;
      }
      g.firedTiles.emplace_back(round, tile);
      prior = round;
    }
  }
  if (!ok || cursor != data.size())
    return false;
  if (g.tower.level &&
      (!g.tower.top.complete() || g.tower.top.n != g.tower.layers.back().n ||
       Layer::capture(g.tower.top).edge != g.tower.layers.back().edge))
    return false;
  g.bin = active;
  *this = std::move(g);
  return true;
}
} // namespace bp
