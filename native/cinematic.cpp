#include "cinematic.hpp"
#include "render.hpp"
#include <cstdio>

namespace bp {
namespace {
struct Face {
  std::array<ScenePoint, 4> p;
  Color tint;
  float depth;
};

class Scene {
  Render &r;
  const SceneCamera camera;
  std::array<Face, 900> faces;
  size_t count = 0;

public:
  Scene(Render &renderer, SceneCamera view) : r(renderer), camera(view) {}
  void face(ScenePoint a, ScenePoint b, ScenePoint c, ScenePoint d,
            Color tint) {
    if (count == faces.size())
      return;
    auto q = std::array{camera.local(a), camera.local(b), camera.local(c),
                        camera.local(d)};
    float depth = 0;
    for (auto v : q)
      depth += v.z * .25f;
    if (std::all_of(q.begin(), q.end(), [](auto v) { return v.z < .25f; }))
      return;
    faces[count++] = {q, tint, depth};
  }
  void draw() {
    // Clip first in camera space. Surfaces which pass the lens don't blow up.
    std::sort(faces.begin(), faces.begin() + count,
              [](const auto &a, const auto &b) { return a.depth > b.depth; });
    constexpr float near = .25f;
    for (size_t i = 0; i < count; ++i) {
      const auto &f = faces[i];
      std::array<Point, 8> out;
      size_t n = 0;
      for (int j = 0; j < 4; ++j) {
        auto a = f.p[j], b = f.p[(j + 1) % 4];
        bool inA = a.z >= near, inB = b.z >= near;
        if (inA)
          out[n++] = camera.screen(a);
        if (inA != inB)
          out[n++] = camera.screen(between(a, b, (near - a.z) / (b.z - a.z)));
      }
      for (size_t j = 1; j + 1 < n; ++j)
        r.tri(out[0], out[j], out[j + 1], f.tint);
    }
    count = 0;
  }
};

void terrain(Render &r, const SceneCamera &camera) {
  constexpr float near = .35f;
  constexpr int capacity = 3200;
  auto *vertices = static_cast<vita2d_texture_vertex *>(
      vita2d_pool_memalign(capacity * sizeof(vita2d_texture_vertex), 8));
  if (!vertices)
    return;
  int count = 0;
  struct Vertex {
    ScenePoint p;
    float u, v;
  };
  auto patch = [&](float x, float z, float pitch, float u, float v, float uv) {
    std::array<Vertex, 4> quad = {
        {{camera.local({x, 0, z}), u, v},
         {camera.local({x + pitch, 0, z}), u + uv, v},
         {camera.local({x + pitch, 0, z + pitch}), u + uv, v + uv},
         {camera.local({x, 0, z + pitch}), u, v + uv}}};
    std::array<vita2d_texture_vertex, 8> out;
    int n = 0;
    float minX = 960, maxX = 0, minY = 487, maxY = 57;
    auto vertex = [&](Vertex a) {
      auto q = camera.screen(a.p);
      minX = std::min(minX, q.x);
      maxX = std::max(maxX, q.x);
      minY = std::min(minY, q.y);
      maxY = std::max(maxY, q.y);
      out[n++] = {q.x, q.y, .5f, a.u, a.v};
    };
    for (int i = 0; i < 4; i++) {
      auto a = quad[i], b = quad[(i + 1) % 4];
      bool inA = a.p.z >= near, inB = b.p.z >= near;
      if (inA)
        vertex(a);
      if (inA != inB) {
        float t = (near - a.p.z) / (b.p.z - a.p.z);
        vertex({between(a.p, b.p, t), a.u + (b.u - a.u) * t,
                a.v + (b.v - a.v) * t});
      }
    }
    if (n < 3 || count + 3 * (n - 2) > capacity || minX >= 960 || maxX <= 0 ||
        minY >= 487 || maxY <= 57)
      return;
    for (int i = 1; i + 1 < n; ++i) {
      vertices[count++] = out[0];
      vertices[count++] = out[i];
      vertices[count++] = out[i + 1];
    }
  };
  constexpr float tile = 8, span = 128;
  for (int z = 0; z < 16; ++z)
    for (int x = 0; x < 16; ++x) {
      float u = 50 + x * tile, v = -64 + z * tile;
      auto p = camera.local({u + tile * .5f, 0, v + tile * .5f});
      if (p.z < -tile || std::abs(p.x) > std::max(0.f, p.z) * 1.6f + tile)
        continue;
      int div = p.z < 24 ? 3 : 1;
      float step = tile / div;
      for (int j = 0; j < div; ++j)
        for (int i = 0; i < div; ++i)
          patch(u + i * step, v + j * step, step, (x * tile + i * step) / span,
                (z * tile + j * step) / span, step / span);
    }
  if (count) {
    r.flush();
    vita2d_draw_array_textured(r.kilnGround, SCE_GXM_PRIMITIVE_TRIANGLES, vertices,
                               count, 0xffffffff);
    r.calls++;
  }
}

void addTile(Scene &scene, const FiredTile &tile, ScenePoint center,
             ScenePoint angles, float heat, bool laid) {
  if (!tile.n)
    return;
  float cell = 2.f / tile.n;
  float thick = laid ? .1f : .52f * tileThickness(tile.n) + .05f;
  float cx = cosf(angles.x), sx = sinf(angles.x), cy = cosf(angles.y),
        sy = sinf(angles.y), cz = cosf(angles.z), sz = sinf(angles.z);
  auto at = [&](float x, float z, float y = 0.f) {
    x = x * cell - 1;
    z = z * cell - 1;
    float xx = cz * x - sz * y, yy = sz * x + cz * y;
    float zz = cy * z - sy * xx;
    return center + ScenePoint{cy * xx + sy * z, cx * yy - sx * zz,
                               sx * yy + cx * zz};
  };
  Color top = heat > 0 ? RGBA8(198 + int(43 * heat), 220 - int(88 * heat),
                              203 - int(120 * heat), 255)
                        : rgb(0xb9d7c6);
  Color side = shade(top, .73f);
  auto kind = [&](int x, int z) {
    return x < 0 || z < 0 || x >= tile.n || z >= tile.n
               ? FiredTile::missing : tile.cells[z * tile.n + x];
  };
  for (int z = 0; z < tile.n; ++z)
    for (int x = 0; x < tile.n; ++x) {
      auto id = kind(x, z);
      if (id == FiredTile::missing)
        continue;
      auto a = at(x, z), b = at(x + 1, z), c = at(x + 1, z + 1),
           d = at(x, z + 1);
      float tone = id == FiredTile::defect ? .78f : .96f + .012f * (id % 6);
      scene.face(a, b, c, d, shade(top, tone));
      constexpr Cell edges[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
      ScenePoint hi[] = {a, b, c, d};
      for (int i = 0; i < 4; ++i) {
        auto n = kind(x + edges[i].x, z + edges[i].y);
        auto u = hi[i], v = hi[(i + 1) % 4];
        if (n == FiredTile::missing || n == FiredTile::defect) {
          scene.face(u, v, v + ScenePoint{0, -thick, 0},
                     u + ScenePoint{0, -thick, 0}, side);
        } else if (n != id && i < 2) {
          auto middle = (a + b + c + d) * .25f + ScenePoint{0, .002f, 0};
          scene.face(u, v, between(v, middle, .09f), between(u, middle, .09f),
                     shade(top, .81f));
        }
      }
    }
}

KilnFrame between(const KilnFrame &a, const KilnFrame &b, float t) {
  return {between(a.eye, b.eye, t), between(a.forward, b.forward, t),
          a.fov + (b.fov - a.fov) * t, between(a.tile, b.tile, t),
          between(a.rotation, b.rotation, t), t < .5f ? a.visible : b.visible};
}
template <size_t N>
KilnFrame sample(const std::array<KilnFrame, N> &frames, float frame, int last) {
  frame = std::clamp(frame, 0.f, float(last));
  int i = int(frame);
  return between(frames[i], frames[std::min(i + 1, last)], frame - i);
}
void drawFilm(Render &r, vita2d_texture *sheet, float frame, int last) {
  frame = std::clamp(frame, 0.f, float(last));
  int i = int(frame);
  r.flush();
  constexpr int w = 256, h = 116, columns = 8;
  auto draw = [&](int frame, int opacity) {
    vita2d_draw_texture_tint_part_scale(
        sheet, 0, 57, frame % columns * w, frame / columns * h, w, h,
        960.f / w, 430.f / h, rgb(0xffffff, opacity));
    r.calls++;
  };
  draw(i, 255);
  if (i < last && frame - i > .025f)
    draw(i + 1, int(255 * (frame - i)));
}
} // namespace

void KilnPlayback::prepare(const Game &game) {
  ready = false;
  laid.clear();
  pouring.clear();
  rising.clear();
  auto *file = fopen("app0:kiln-motion.dat", "rb");
  if (!file)
    return;
  static_assert(sizeof(KilnFrame) == 14 * sizeof(float));
  uint32_t sizes[3]{};
  bool ok = fread(sizes, sizeof(uint32_t), 3, file) == 3 &&
            sizes[0] == flight.size() && sizes[1] == firing.size() &&
            sizes[2] > 0 && sizes[2] <= 1352;
  size_t slot = ok ? std::min(size_t(game.binLevel - 1), size_t(sizes[2] - 1)) : 0;
  std::vector<std::array<float, 2>> points(ok ? sizes[2] : 0);
  ok = ok && fread(points.data(), sizeof(points[0]), points.size(), file) == points.size() &&
       fread(flight.data(), sizeof(KilnFrame), flight.size(), file) == flight.size() &&
       fread(firing.data(), sizeof(KilnFrame), firing.size(), file) == firing.size() &&
       fseek(file, slot * sizeof(landing), SEEK_CUR) == 0 &&
       fread(landing.data(), sizeof(KilnFrame), landing.size(), file) == landing.size();
  fclose(file);
  if (!ok)
    return;
  file = fopen("app0:kiln-pour.dat", "rb");
  if (!file)
    return;
  static_assert(sizeof(GlazeFrame) == 339 * sizeof(float));
  uint32_t glazeSizes[2]{};
  ok = fread(glazeSizes, sizeof(uint32_t), 2, file) == 2 &&
       glazeSizes[0] > 0 && glazeSizes[1] > 0 &&
       glazeSizes[0] + glazeSizes[1] <= 432;
  if (ok) {
    pouring.resize(glazeSizes[0]);
    rising.resize(glazeSizes[1]);
    ok = fread(pouring.data(), sizeof(GlazeFrame), pouring.size(), file) == pouring.size() &&
         fread(rising.data(), sizeof(GlazeFrame), rising.size(), file) == rising.size();
  }
  fclose(file);
  if (!ok)
    return;
  auto at = points[slot];
  for (size_t i = 0; i < slot; ++i) {
    auto p = points[i];
    if (std::abs(p[0] - at[0]) <= 16 && std::abs(p[1] - at[1]) <= 16)
      laid.emplace_back(ScenePoint{p[0], 0, p[1]}, game.firedTile(int(i) + 1));
  }
  ready = true;
}
float GlazeFrame::heightAt(float x, float z) const {
  x = std::clamp(x * 3 + 6, 0.f, 12.f);
  z = std::clamp(z * 3 + 6, 0.f, 12.f);
  int i = std::min(int(x), 11), j = std::min(int(z), 11);
  float u = x - i, v = z - j;
  auto row = [&](int y) {
    return height[y * 13 + i] * (1 - u) + height[y * 13 + i + 1] * u;
  };
  return row(j) * (1 - v) + row(j + 1) * v;
}
GlazeFrame KilnPlayback::glaze(float time, bool rise) const {
  const auto &frames = rise ? rising : pouring;
  float t = std::clamp(time * 24, 0.f, float(frames.size() - 1));
  size_t i = size_t(t), j = std::min(i + 1, frames.size() - 1);
  float u = t - i;
  const auto &a = frames[i], &b = frames[j];
  GlazeFrame f;
  f.pose = between(a.pose, b.pose, u);
  for (size_t n = 0; n < f.height.size(); ++n)
    f.height[n] = a.height[n] * (1 - u) + b.height[n] * u;
  float flow = a.pose.visible && b.pose.visible ? u : f.pose.visible == a.pose.visible ? 0.f : 1.f;
  for (size_t n = 0; n < f.stream.size(); ++n)
    f.stream[n] = between(a.stream[n], b.stream[n], flow);
  return f;
}

void Render::liveKiln(const KilnPlayback &playback, const FiredTile &tile,
                      float time) {
  if (!playback.ready)
    return;
  flush();
  vita2d_set_clip_rectangle(0, 57, 960, 487);
  vita2d_enable_clipping();
  const float local = time - kilnFlightTime - kilnFiringTime;
  KilnFrame frame{};
  float heat = 0;
  if (time < kilnFlightTime) {
    frame = sample(playback.flight, time * 24, 93);
    drawFilm(*this, kilnFlight, time * 24, 93);
  } else if (local < 0) {
    float t = time - kilnFlightTime;
    frame = sample(playback.firing, t * 24, 110);
    drawFilm(*this, kilnFiring, t * 24, 110);
    heat = t >= 3.43f ? 1.f : 0.f;
    if (t > .92f && t < 3.76f)
      frame.visible = false;
  } else if (local < kilnLandingTime) {
    frame = sample(playback.landing, local * 12, 18);
    heat = 1 - .34f * smooth(local / 1.5f);
  } else {
    frame = between(playback.landing[18], playback.landing[19],
                    smoother((local - kilnLandingTime) / kilnBeatTime));
    heat = .66f * (1 - smooth((local - 1.5f) / 1.7f));
  }
  auto camera = SceneCamera::look(frame.eye, frame.eye + frame.forward,
                                  215.f / tanf(frame.fov * .008726646f));
  Scene scene(*this, camera);
  if (local >= 0) {
    rect(0, 57, 960, 430, rgb(0xd0e2d9));
    terrain(*this, camera);
    // Previous tiles are flush with the ground on the surrounding slots.
    for (const auto &[p, record] : playback.laid) {
      auto view = camera.local(p);
      if (view.z < -.5f || std::abs(view.x) > view.z * 1.25f + 1.5f)
        continue;
      addTile(scene, record, p, {}, 0, true);
      scene.draw();
    }
  }
  if (frame.visible > 0) {
    addTile(scene, tile, frame.tile, frame.rotation, heat, local >= 1.5f);
    scene.draw();
  }
  flush();
  vita2d_disable_clipping();
}
} // namespace bp
