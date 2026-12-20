#include "render.hpp"
#include "bin_entry.hpp"
#include "cutmeta.hpp"
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <jpeglib.h>
#include <memory>
namespace bp {
constexpr float tau = 6.2831853f;
Color hue(int i) {
  constexpr unsigned palette[] = {0xff5a48, 0xff9a2e, 0xffcd30, 0xa2d83a,
                                  0x3fc868, 0x1dbfae, 0x36b2f2, 0x4a78ff,
                                  0x7c66f2, 0xbb68f0, 0xff5cad, 0xd9365f};
  return rgb(palette[i % 12]);
}
Color shade(Color c, float k) {
  auto f = [&](int i) {
    return unsigned(std::min(255.f, ((c >> i) & 255) * k));
  };
  return RGBA8(f(0), f(8), f(16), c >> 24);
}
bool Render::init() {
  font = vita2d_load_default_pgf();
  vertices.reserve(2048);
  return font;
}
namespace {
vita2d_texture *texture(const char *path) {
  auto *tex = vita2d_load_PNG_file(path);
  if (tex)
    vita2d_texture_set_filters(tex, SCE_GXM_TEXTURE_FILTER_LINEAR,
                               SCE_GXM_TEXTURE_FILTER_LINEAR);
  return tex;
}
struct JpegError {
  jpeg_error_mgr manager{};
  std::jmp_buf jump;
};
vita2d_texture *filmTexture(const char *path) {
  auto *file = fopen(path, "rb");
  if (!file)
    return nullptr;
  auto decoder = std::make_unique<jpeg_decompress_struct>();
  JpegError error;
  decoder->err = jpeg_std_error(&error.manager);
  decoder->err->error_exit = [](j_common_ptr c) {
    std::longjmp(reinterpret_cast<JpegError *>(c->err)->jump, 1);
  };
  vita2d_texture *volatile tex = nullptr;
  if (!setjmp(error.jump)) {
    jpeg_create_decompress(decoder.get());
    jpeg_stdio_src(decoder.get(), file);
    jpeg_read_header(decoder.get(), TRUE);
    decoder->out_color_space = JCS_RGB565;
    decoder->dither_mode = JDITHER_ORDERED;
    jpeg_start_decompress(decoder.get());
    tex = vita2d_create_empty_texture_format(
        decoder->output_width, decoder->output_height,
        SCE_GXM_TEXTURE_FORMAT_R5G6B5);
    if (tex) {
      auto *pixels = static_cast<JSAMPLE *>(vita2d_texture_get_datap(tex));
      size_t stride = vita2d_texture_get_stride(tex);
      while (decoder->output_scanline < decoder->output_height) {
        auto *row = pixels + stride * decoder->output_scanline;
        jpeg_read_scanlines(decoder.get(), &row, 1);
      }
      jpeg_finish_decompress(decoder.get());
    }
  } else if (tex) {
    vita2d_free_texture(tex);
    tex = nullptr;
  }
  jpeg_destroy_decompress(decoder.get());
  fclose(file);
  return tex;
}
} // namespace
void Render::loadMain() {
  menuBackground = texture("app0:menu.png");
  backgroundReady = menuBackground != nullptr;
  logo = texture("app0:logo.png");
  title = texture("app0:title.png");
  edition = texture("app0:edition.png");
  tools = texture("app0:tools.png");
  labels = texture("app0:labels.png");
  if (!(menuBackground && labels && title && edition && logo && tools)) {
    mainAssets = -1;
    return;
  }
  mainAssets = 1;
  stage = texture("app0:stage.png");
  mainAssets = 2;
  material = texture("app0:material.png");
  mainAssets = 3;
  faces = texture("app0:faces.png");
  steel = texture("app0:steel.png");
  mainAssets = 4;
  cuts = texture("app0:cuts.png");
  blades = texture("app0:blades.png");
  mainAssets = (stage && blades && steel && faces && cuts && material) ? 5 : -1;
}
void Render::loadExtras() {
  rescue = texture("app0:rescue.png");
  binExterior = filmTexture("app0:bin-exterior.jpg");
  binInterior = filmTexture("app0:bin-interior.jpg");
  kilnFlight = filmTexture("app0:kiln-flight.jpg");
  kilnFiring = filmTexture("app0:kiln-kiln.jpg");
  kilnGround = filmTexture("app0:kiln-ground.jpg");
  for (auto *frame : {binExterior, binInterior, kilnFlight, kilnFiring, kilnGround})
    if (frame)
      vita2d_texture_set_filters(frame, SCE_GXM_TEXTURE_FILTER_LINEAR,
                                 SCE_GXM_TEXTURE_FILTER_LINEAR);
  extraAssets = rescue && binExterior && binInterior && kilnFlight &&
                        kilnFiring && kilnGround ? 1 : -1;
}
void Render::release() {
  for (auto t : {blades, rescue, stage, steel, cuts, faces, labels, logo,
                 title, edition, tools, material, menuBackground, binExterior,
                 binInterior, kilnFlight, kilnFiring, kilnGround})
    if (t)
      vita2d_free_texture(t);
  if (font)
    vita2d_free_pgf(font);
}
void Render::flush() {
  if (vertices.empty())
    return;
  size_t size = vertices.size() * sizeof(vita2d_color_vertex);
  auto *v = static_cast<vita2d_color_vertex *>(vita2d_pool_memalign(size, 8));
  if (v) {
    std::memcpy(v, vertices.data(), size);
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, v, vertices.size());
    calls++;
  }
  vertices.clear();
}
void Render::tri(Point a, Point b, Point c, Color color) {
  if (vertices.size() >= 1800)
    flush();
  for (auto p : {a, b, c})
    vertices.push_back({p.x, p.y, .5f, color});
}
void Render::surface(Point a, Point b, Point c, Point d, Color color) {
  tri(a, b, c, color);
  tri(a, c, d, color);
}
void Render::oval(float x, float y, float a, float b, Color color) {
  static const auto circle = [] {
    std::array<Point, 33> pts{};
    for (int j = 0; j <= 32; j++)
      pts[j] = {cosf(j * tau / 32), sinf(j * tau / 32)};
    return pts;
  }();
  int n = a > 18 ? 32 : a < 3 ? 8 : 16;
  Point p{x + a, y};
  for (int i = 1; i <= n; ++i) {
    auto u = circle[i * 32 / n];
    Point q{x + a * u.x, y + b * u.y};
    tri({x, y}, p, q, color);
    p = q;
  }
}
void Render::line(Point a, Point b, float w, Color color) {
  float dx = b.x - a.x, dy = b.y - a.y,
        k = w * .5f / std::max(.01f, sqrtf(dx * dx + dy * dy));
  surface({a.x - dy * k, a.y + dx * k}, {a.x + dy * k, a.y - dx * k},
          {b.x + dy * k, b.y - dx * k}, {b.x - dy * k, b.y + dx * k}, color);
}
void Render::rect(float x, float y, float w, float h, Color color, float r) {
  if (r > 0) {
    r = std::min({w / 2, h / 2, r});
    rect(x + r, y, w - 2 * r, h, color);
    rect(x, y + r, r, h - 2 * r, color);
    rect(x + w - r, y + r, r, h - 2 * r, color);
    for (float cx : {x + r, x + w - r})
      for (float cy : {y + r, y + h - r})
        oval(cx, cy, r, r, color);
  } else
    surface({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, color);
}
void Render::text(float x, float y, const char *str, float scale, Color color) {
  flush();
  int w = vita2d_pgf_text_width(font, scale, str);
  vita2d_pgf_draw_text(font, int(x) - w / 2, int(y + scale * 7), color, scale,
                       str);
  calls++;
}
void Render::label(int index, float x, float y, float scale, int width) {
  flush();
  vita2d_draw_texture_part_scale(labels, x - width * .5f * scale, y - 19 * scale,
                                 320 * language + (320 - width) / 2,
                                 38 * index, width, 38, scale,
                                 scale);
  calls++;
}
void Render::tile(float x, float y, float s, float z, int texture, Color tint) {
  flush();
  auto *v = static_cast<vita2d_texture_vertex *>(
      vita2d_pool_memalign(4 * sizeof(vita2d_texture_vertex), 8));
  if (!v)
    return;
  for (int i = 0; i < 4; i++) {
    float u = i % 2, f = i / 2;
    auto p = project(x + s * u, y + s * f, z);
    v[i] = {p.x, p.y, .5f, (texture % 2 * 512 + .5f + 511 * u) / 1024,
            (texture / 2 * 512 + .5f + 511 * f) / 1536};
  }
  vita2d_draw_array_textured(material, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, 4,
                             tint);
  calls++;
}
void Render::backdrop(int index, int opacity) {
  flush();
  vita2d_draw_texture_tint_part(stage, 0, 57, (index % 2) * 960,
                                (index / 2) * 430, 960, 430,
                                rgb(0xffffff, opacity));
  calls++;
}
void Render::blob(Point q, float radius, float height, int alpha) {
  flush();
  // Keep the entire bilinear footprint inside the shadow tile. The atlas
  // row immediately above it contains opaque cut surfaces.
  vita2d_draw_texture_tint_part_scale(cuts, q.x - radius, q.y - height, 1921,
                                      769, 126, 126, radius / 63, height / 63,
                                      rgb(0x000000, alpha));
  calls++;
}
void Render::stain(Point q, int ci, float radius, int variant, int alpha,
                   const IntroView *view) {
  flush();
  if (view) {
    if (view->z < 0)
      return;
    // Reproject all four corners of the resting decal onto the moving tray.
    // Keeping its screen footprint here would make the stain slide at low
    // angles.
    Point corners[4];
    for (int j = 0; j < 4; ++j) {
      auto pt = plane({q.x + (j % 2 ? radius : -radius),
                       q.y + (j / 2 ? radius : -radius) * .79f});
      corners[j] = view->project((pt.x - ox) / unit, (pt.y - oy) / unit, .2f);
    }
    if (corners[0].y > 487 || corners[2].y < 57)
      return;
    auto *v = static_cast<vita2d_texture_vertex *>(
        vita2d_pool_memalign(4 * sizeof(vita2d_texture_vertex), 8));
    if (!v)
      return;
    for (int j = 0; j < 4; ++j)
      v[j] = {corners[j].x, corners[j].y, .5f,
              (1536 + 128 * (variant % 3 + j % 2)) / 2048.f,
              (768 + 128 * (j / 2)) / 1024.f};
    vita2d_draw_array_textured(
        cuts, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, 4,
        shade(rgb(0x850d19, alpha), .86f + .012f * (ci % 12)));
    calls++;
    return;
  }
  vita2d_draw_texture_tint_part_scale(
      cuts, q.x - radius, q.y - radius * .79f, 1536 + 128 * (variant % 3), 768,
      128, 128, radius / 64, radius * .79f / 64,
      shade(rgb(0x850d19, alpha), .86f + .012f * (ci % 12)));
  calls++;
}
void Render::ground(bool bin) {
  rect(0, 0, 960, 544, paper);
  backdrop(4);
  if (bin)
    rect(0, 57, 960, 430, rgb(0x302618, 160));
}
void Render::mould(const Board &b, float k, float zoom, Point center,
                   bool showTray) {
  flush();
  float scale = (.43f + .57f * k) * zoom;
  // The high camera sees the inside of the cylindrical wall.
  if (k < 1) {
    float w = 960 * (1 + 1.29f * k), h = 430 * (1 + 1.29f * k);
    vita2d_draw_texture_part_scale(rescue, 480 - w * .5f, 272 - h * .5f, 960,
                                   0, 960, 430, w / 960, h / 430);
    calls++;
  }
  if (k > .34f) {
    vita2d_draw_texture_tint_part_scale(
        rescue, center.x - 480 * scale, center.y - 215 * scale, 0, 0, 960,
        430, scale, scale, rgb(0xffffff, 255 * smooth((k - .34f) / .66f)));
    calls++;
  }
  if (!showTray)
    return;
  if (binNumber >= 1 && binNumber <= 6) {
    vita2d_draw_texture_part_scale(
        rescue, center.x - 328 * scale, center.y - 124 * scale,
        320 * (binNumber - 1), 430, 320, 320, scale, scale);
    calls++;
    return;
  }
  mouldDetails(b, scale, center);
}
void Render::mouldDetails(const Board &b, float scale, Point center,
                          const IntroView *view) {
  auto a = boardPose(b);
  auto at = [&](float x, float y, float h = 0.f) {
    auto p = a.at(x, y);
    if (view)
      return view->project((p.x - ox) / unit, (p.y - oy) / unit, h / unit);
    auto u = project(p.x, p.y, h);
    return Point{center.x + (u.x - 480) * scale,
                 center.y + (u.y - 272) * scale};
  };
  for (int i = 0; i < b.n * b.n; i++) {
    int x = i % b.n, y = i / b.n, kind = b.mask[i];
    if (kind == 1)
      continue;
    flush();
    auto *v = static_cast<vita2d_texture_vertex *>(
        vita2d_pool_memalign(4 * sizeof(vita2d_texture_vertex), 8));
    if (!v)
      return;
    for (int j = 0; j < 4; j++) {
      int u = x + j % 2, w = y + j / 2;
      auto q = at(u, w);
      v[j] = {q.x, q.y, .5f, (190 * (b.n - 4) + .5f + 189.f * u / b.n) / 1920,
              (750.5f + 189.f * w / b.n) / rescueAtlasHeight};
    }
    vita2d_draw_array_textured(rescue, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, 4,
                               0xffffffff);
    calls++;
    for (auto d : dirs) {
      int xx = x + d.x, yy = y + d.y;
      if (xx >= 0 && yy >= 0 && xx < b.n && yy < b.n &&
          b.mask[yy * b.n + xx] != 1)
        continue;
      auto edge = [&](float t) {
        return at(x + .5f + .5f * d.x - t * d.y, y + .5f + .5f * d.y + t * d.x,
                  9);
      };
      line(edge(-.6f), edge(.6f), scale * 13, rgb(0x51331e));
      line(edge(-.57f), edge(.57f), scale * 10,
           rgb((i % 3) ? 0x97633e : 0x66573c));
      auto nail = edge(-.33f);
      oval(nail.x, nail.y, scale * 1.6f, scale * 1.6f, ink);
    }
    if (kind >= 2) {
      auto center = at(x + .5f, y + .5f);
      float radius = a.scale * scale * .41f;
      oval(center.x, center.y, radius, radius * .92f, rgb(0x3f291b));
      if (kind == 3)
        oval(center.x, center.y, radius * .65f, radius * .54f, rgb(0x797064));
      else if (kind == 4)
        oval(center.x, center.y, radius * .82f, radius * .7f, rgb(0x75663b));
      for (int d : {-1, 1})
        line(at(x + .5f - d * .34f, y + .15f), at(x + .5f + d * .34f, y + .85f),
             2 * scale, paper);
    }
  }
}
void Render::binScenery(bool inside, float frame, int lastFrame) {
  auto *atlas = inside ? binInterior : binExterior;
  int i = int(frame);
  flush();
  auto draw = [&](int index, int opacity) {
    constexpr int width = 320, height = 144, columns = 6;
    vita2d_draw_texture_tint_part_scale(
        atlas, 0, 57, index % columns * width, index / columns * height,
        width, height, 960.f / width, 430.f / height, rgb(0xffffff, opacity));
    calls++;
  };
  draw(i, 255);
  if (i < lastFrame && frame - i > .025f)
    draw(i + 1, int(255 * (frame - i)));
}
void Render::binForeground(float frame) {
  constexpr int rows = 37, columns = 6, width = 320, height = 144;
  constexpr int last = sizeof bin_exterior_mask / sizeof bin_exterior_mask[0] - 1;
  frame = std::clamp(frame, 0.f, float(last));
  int i = int(frame), next = std::min(i + 1, last);
  float mix = frame - i;
  const float atlasHeight = vita2d_texture_get_height(binExterior);
  std::array<std::array<float, 2>, rows> edges{};
  for (int j = 0; j < rows; ++j) {
    const auto &a = bin_exterior_mask[i][j];
    const auto &b = bin_exterior_mask[next][j];
    float k = a[0] == a[1] ? 1.f : b[0] == b[1] ? 0.f : mix;
    for (int edge = 0; edge < 2; ++edge)
      edges[j][edge] = a[edge] + k * (b[edge] - a[edge]);
  }
  flush();
  auto draw = [&](int index, int opacity) {
    auto *v = static_cast<vita2d_texture_vertex *>(vita2d_pool_memalign(
        (rows - 1) * 6 * sizeof(vita2d_texture_vertex), 8));
    if (!v)
      return;
    int count = 0;
    for (int j = 0; j < rows - 1; ++j) {
      auto top = edges[j], bottom = edges[j + 1];
      bool pointTop = top[0] == top[1], pointBottom = bottom[0] == bottom[1];
      if (pointTop && pointBottom)
        continue;
      if (pointTop)
        top.fill(.5f * (bottom[0] + bottom[1]));
      if (pointBottom)
        bottom.fill(.5f * (top[0] + top[1]));
      vita2d_texture_vertex quad[4];
      for (int c = 0; c < 4; ++c) {
        float u = (c < 2 ? top : bottom)[c % 2], y = (j + c / 2) * 4.f;
        quad[c] = {u * 960 / width, 57 + y * 430 / height, .5f,
                   (index % columns * width + u) / (columns * width),
                   (index / columns * height + y) / atlasHeight};
      }
      for (int c : {0, 1, 2, 2, 1, 3})
        v[count++] = quad[c];
    }
    if (count) {
      vita2d_draw_array_textured(binExterior, SCE_GXM_PRIMITIVE_TRIANGLES, v,
                                 count, rgb(0xffffff, opacity));
      calls++;
    }
  };
  draw(i, 255);
  if (next != i && mix > .025f)
    draw(next, int(255 * mix));
}
void Render::mouldArrival(const Board &b, const IntroView &view) {
  if (binNumber < 1 || binNumber > 6) {
    mouldDetails(b, 1, {480, 272}, &view);
    return;
  }
  flush();
  // This layer is the actual mould for this round, with its cut-outs.
  constexpr int divisions = 8;
  auto *vertices = static_cast<vita2d_texture_vertex *>(vita2d_pool_memalign(
      divisions * divisions * 6 * sizeof(vita2d_texture_vertex), 8));
  if (!vertices)
    return;
  int count = 0;
  for (int j = 0; j < divisions; ++j)
    for (int i = 0; i < divisions; ++i) {
      vita2d_texture_vertex quad[4];
      for (int c = 0; c < 4; ++c) {
        float u = (i + c % 2) * (320.f / divisions);
        float v = (j + c / 2) * (320.f / divisions);
        auto world = bp::plane({152 + u, 148 + v}, 0, true);
        auto pt = view.project((world.x - ox) / unit, (world.y - oy) / unit, .2f);
        quad[c] = {pt.x, pt.y, .5f,
                   ((binNumber - 1) * 320 + .5f + u * (319.f / 320)) / 1920,
                   (430.5f + v * (319.f / 320)) / rescueAtlasHeight};
      }
      for (int c : {0, 1, 2, 2, 1, 3})
        vertices[count++] = quad[c];
    }
  vita2d_draw_array_textured(rescue, SCE_GXM_PRIMITIVE_TRIANGLES, vertices,
                             count, 0xffffffff);
  calls++;
}
void Render::board(const Board &b) {
  if (b.target)
    mould(b, 1);
  else
    backdrop(b.n - 4);
}
void Render::piece(const Piece &p, Pose a, Mood mood, float t, Seam seam,
                   float gap, float lift, float progress, bool backward,
                   Pass layer, const Limbs *motion) {
  Limbs rest;
  if (p.pos.valid())
    rest.arms = rest.legs = 0;
  auto &body = motion ? *motion : rest;
  auto gesture = body.gesture;
  float s = a.scale, z = .34f * s + lift;
  float decay = clamp01((binAge - 3) / 8.f);
  auto base = shade(hue(p.color), 1 - .46f * decay);
  auto shift = [&](Cell c) {
    float d = ((seam.axis == 1 ? c.x : c.y) < seam.k ? -1.f : 1.f) * gap * .5f;
    return Point{seam.axis == 1 ? d : 0, seam.axis == 2 ? d : 0};
  };
  float cp = 1, sp = 0, cr = 1, sr = 0, ch = 1, sh = 0;
  if (runner) {
    cp = cosf(runner->pitch);
    sp = sinf(runner->pitch);
    cr = cosf(runner->roll);
    sr = sinf(runner->roll);
    ch = cosf(runner->heading);
    sh = sinf(runner->heading);
  } else if (body.carried || body.roll != 0) {
    cp = cosf(body.pitch);
    sp = sinf(body.pitch);
    cr = cosf(body.roll);
    sr = sinf(body.roll);
  }
  const bool biting = tissue && tissue->scissors() && seam.axis;
  const float biteWeight = biting ? 1 - smooth(tissue->after / .24f) : 0;
  const bool faceBefore =
      biting && (seam.axis == 1 ? p.features().x : p.features().y) < seam.k;
  auto pt = [&](Cell c, float x, float y, float h) {
    auto off = shift(c);
    if (seam.axis) {
      float along = seam.axis == 1 ? (c.y + y) / p.h : (c.x + x) / p.w;
      if (backward)
        along = 1 - along;
      float spread = std::clamp((progress - along) * 5 + .2f, 0.f, 1.f);
      if (progress >= .99f)
        spread = 1;
      off.x *= spread;
      off.y *= spread;
      if (biteWeight > 0) {
        bool v = seam.axis == 1;
        float dir = (v ? c.x : c.y) < seam.k ? -1 : 1;
        float d = std::abs((v ? c.x + x : c.y + y) - seam.k);
        float length = v ? p.h : p.w;
        float edge = (progress - along) * length;
        auto bend = tissue->deform(edge, d, clamp01((h - lift) / (.34f * s)),
                                   along * length, (dir < 0) == faceBefore);
        float &axis = v ? off.x : off.y;
        float opened = smooth((edge + .01f) / .09f);
        // Give the embedded blade clearance along the already cut edge.
        float lip = d < .061f ? d * (1 - opened) : 0;
        float clearance = opened * (.035f + .022f * sinf(34 * along * length)) *
                          expf(-d / .18f);
        bend.outward += clearance;
        float rigid = std::max(0.f, gap / s - .018f) * .5f;
        axis += (dir * s * (bend.outward + rigid - lip) - axis) * biteWeight;
        h -= s * bend.lower * biteWeight;
      }
    }
    float wx = a.x + s * (c.x + x) + off.x, wy = a.y + s * (c.y + y) + off.y;
    if (tissue && seam.axis) {
      bool v = seam.axis == 1;
      float &axis = v ? wx : wy;
      float dir = (v ? c.x : c.y) < seam.k ? -1 : 1;
      float k = tissue->peel();
      float tilt = k * (v ? .52f : dir < 0 ? .55f : .1f);
      float pivot = (v ? a.x + off.x : a.y + off.y) + s * seam.k;
      float delta = axis - pivot;
      float extra = v ? .2f : dir > 0 ? .55f : 0;
      axis = pivot + delta * cosf(tilt) +
             dir * (extra * k * s + (h - lift - .17f * s) * sinf(tilt));
      h += sinf(tilt) * (.65f * s - std::abs(delta) * .48f);
    } else if (seam.axis && progress >= .99f) {
      bool vertical = seam.axis == 1;
      float &axis = vertical ? wx : wy;
      float pivot = (vertical ? a.x + off.x : a.y + off.y) + s * seam.k;
      float delta = axis - pivot;
      float angle = std::clamp(1.7f * gap / s - .12f, 0.f, .62f);
      axis = pivot + delta * cosf(angle);
      h += sinf(angle) * (.65f * s - std::abs(delta) * .48f);
    }
    if (runner ||
        ((body.carried || body.roll != 0 || body.height != 1) && h > 0)) {
      float cx = a.x + .5f * p.w * s, cz = a.y + .5f * p.h * s,
            cy = lift + .17f * s;
      float squash = runner ? runner->squash : 0;
      float width = insideCan ? 1.f : 1 - .43f * squash;
      wx = (wx - cx) * width;
      wy = (wy - cz) * width;
      h = (h - cy) * (1 + squash) * body.height;
      auto rotate = [](float &u, float &v, float c, float s) {
        float x = u;
        u = x * c - v * s;
        v = x * s + v * c;
      };
      rotate(h, wy, cp, sp);
      rotate(wx, h, cr, sr);
      rotate(wy, wx, ch, sh);
      wx += cx;
      wy += cz;
      h += cy;
    }
    if (introView)
      return introView->project(wx / unit, wy / unit, h / unit);
    return project(wx, wy, h);
  };
  float screenScale = s;
  if (introView) {
    screenScale = s / unit * introView->focal /
                  std::max(1.f, (introView->z - (a.y + .5f * s * p.h) / unit) *
                                        introView->co +
                                    (introView->y - z / unit) * introView->si);
  }
  if (!insideCan && layer == Pass::All && (!introView || !p.pos.valid()))
    for (auto c : p.cells) {
      auto sh = pt(c, .5f, .5f, 0);
      blob({sh.x + screenScale * .14f, sh.y + screenScale * .26f},
           screenScale * 1.07f, screenScale * .9f, 83);
    }
  auto legs = [&](bool front) {
    if (body.legs <= .02f || (seam.axis && !tissue))
      return;
    for (int dir : {-1, 1}) {
      Cell at{dir > 0 ? -100 : 100, front ? p.h - 1 : 0};
      for (auto c : p.cells)
        if (c.y == at.y && dir * c.x > dir * at.x)
          at = c;
      if (!has(p.cells, at))
        continue;
      float x = .5f + dir * .24f, y = front ? .84f : .16f;
      float ph = (runner ? runner->phase : t * 6 + p.id) +
                 (front ? 0 : 3.141593f) + (dir > 0 ? 3.141593f : 0);
      bool run = runner && runner->skid < 0;
      float swing = run                          ? .75f * sinf(ph)
                    : runner && runner->pant < 0 ? (front ? -.55f : .35f)
                                                 : .1f * sinf(ph);
      float up = run ? .45f * std::max(0.f, cosf(ph)) : 0;
      if (body.limp) {
        swing = 0;
        up = -.1f;
      } else if ((body.carried || body.flying) && p.face) {
        float phase = ph - (t * 6 + p.id);
        bool slow = gesture == Gesture::Clutch;
        swing = sinf(t * (slow ? 5 : 17) + phase * 1.3f) * (slow ? .4f : .7f);
        up = slow ? .3f + .15f * sinf(t * 4 + phase)
                  : .4f + .3f * sinf(t * 13 + phase);
        if (gesture == Gesture::Droop) {
          swing = 0;
          up = -.1f;
        }
      }
      float angle = swing * dir * (front ? 1 : -1);
      float dx = dir * .5f, dz = front ? .62f : -.62f, dy = -.62f + .9f * up;
      float scale = body.legs * .3f / sqrtf(dx * dx + dz * dz + dy * dy);
      auto knee = pt(at, x, y, lift + .16f * s);
      auto toe = pt(at, x + scale * (dx * cosf(angle) + dz * sinf(angle)),
                    y + scale * (dz * cosf(angle) - dx * sinf(angle)),
                    lift + (.16f + scale * dy) * s);
      float k = screenScale * body.legs;
      line(knee, toe, .11f * k, shade(base, .51f));
      oval(toe.x, toe.y, .135f * k, .115f * k, shade(base, .49f));
      oval(toe.x, toe.y - .03f * k, .12f * k, .079f * k, shade(base, .72f));
    }
  };
  legs(false);
  auto drawCells = [&](int pass) {
    for (auto c : p.cells) {
      auto beside = [&](Cell d) {
        auto q = c + d;
        auto u = shift(c), v = shift(q);
        return has(p.cells, q) && u.x == v.x && u.y == v.y;
      };
      float l = beside({-1, 0}) ? 0 : .06f, r = beside({1, 0}) ? 1 : .94f,
            b = beside({0, 1}) ? 1 : .94f, f = beside({0, -1}) ? 0 : .06f;
      // Follow the exposed perimeter only. Each corner follows the quadratic
      // fillet of cellsShape. Three rings connect the top to the extruded wall.
      bool outside[] = {f > 0, r < 1, b < 1, l > 0};
      struct Corner {
        float x, y;
      };
      std::array<Corner, 44> ring{};
      int count = 0;
      for (int j = 0; j < 4; j++) {
        bool right = j == 1 || j == 2, bottom = j >= 2;
        float cx = right ? r : l, cy = bottom ? b : f;
        bool round = outside[j] && outside[(j + 3) % 4];
        float radius = round ? .11f : 0;
        float dx = right ? -radius : radius, dy = bottom ? -radius : radius;
        int segments = screenScale < 16 ? 1 : screenScale < 30 ? 2 : 4;
        for (int step = 0; step <= (round ? segments : 0); step++) {
          float t = float(step) / segments;
          if (j % 2)
            t = 1 - t;
          ring[count++] = {cx + dx * t * t, cy + dy * (1 - t) * (1 - t)};
        }
      }
      // Sample the blade-facing edge instead of joining its endpoints with
      // one straight segment. Both the wall and the top use the same ring.
      if (biteWeight > 0) {
        bool v = seam.axis == 1;
        int n = v ? c.x : c.y;
        int dir = n < seam.k ? 1 : -1;
        if ((n == seam.k - 1 || n == seam.k) &&
            has(p.cells, c + (v ? Cell{dir, 0} : Cell{0, dir}))) {
          float border = dir > 0 ? .94f : .06f;
          for (int j = 0; j < count; ++j) {
            auto a = ring[j], b = ring[(j + 1) % count];
            if (fabsf((v ? a.x : a.y) - border) > .0001f ||
                fabsf((v ? b.x : b.y) - border) > .0001f)
              continue;
            for (int k = count - 1; k > j; --k)
              ring[k + 23] = ring[k];
            for (int k = 1; k < 24; ++k) {
              float f = k / 24.f;
              ring[j + k] = {a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f};
            }
            count += 23;
            break;
          }
        }
      }
      auto cutWall = [&](Corner a, Corner b) {
        const Seam cut = seam.axis ? seam : p.wound;
        if (!cut.axis || (!seam.axis && (!p.part || !has(p.exposed, c))))
          return false;
        const bool vertical = cut.axis == 1;
        const int row = vertical ? c.x : c.y;
        if (row != cut.k - 1 && row != cut.k)
          return false;
        const bool before = row == cut.k - 1;
        const float border = before ? .94f : .06f;
        const float qa = vertical ? a.x : a.y, qb = vertical ? b.x : b.y;
        if (fabsf(qa - border) > .0001f || fabsf(qb - border) > .0001f)
          return false;
        if (!seam.axis)
          return true;
        const int dir = before ? 1 : -1;
        if (!has(p.cells, c + (vertical ? Cell{dir, 0} : Cell{0, dir})))
          return false;
        const float along = vertical ? (c.y + (a.y + b.y) * .5f) / p.h
                                     : (c.x + (a.x + b.x) * .5f) / p.w;
        return (backward ? 1 - along : along) < progress;
      };
      if (pass == 0) {
        for (int j = 0; j < count; j++) {
          auto m = ring[j], n = ring[(j + 1) % count];
          if ((m.x == n.x && (m.x == 0 || m.x == 1)) ||
              (m.y == n.y && (m.y == 0 || m.y == 1)))
            continue;
          float dx = n.x - m.x, dy = n.y - m.y, len = hypotf(dx, dy);
          if (len < .001f)
            continue;
          float nx = dy / len, ny = -dx / len;
          auto bevel = [&](Corner p, float d, float h) {
            return pt(c, p.x + d * nx, p.y + d * ny, lift + h * s);
          };
          const bool exposedWall = cutWall(m, n);
          const Color wall = exposedWall ? rgb(0xa32a3e) : base;
          float light = .76f - .09f * nx - .13f * ny;
          // Use shared vertex normals so curved wall segments meet.
          auto cornerNormal = [&](int idx) {
            auto prev = ring[(idx + count - 1) % count],
                 next = ring[(idx + 1) % count], mid = ring[idx];
            float ux = mid.y - prev.y, uy = prev.x - mid.x, vx = next.y - mid.y,
                  vy = mid.x - next.x;
            float ul = hypotf(ux, uy), vl = hypotf(vx, vy);
            float x = ux / ul + vx / vl, y = uy / ul + vy / vl;
            if (mid.x == 0 || mid.x == 1)
              x = 0;
            if (mid.y == 0 || mid.y == 1)
              y = 0;
            float l = std::max(.01f, hypotf(x, y));
            return Point{x / l, y / l};
          };
          auto n0 = cornerNormal(j), n1 = cornerNormal((j + 1) % count);
          auto prev = bevel(m, 0, .34f), last = bevel(n, 0, .34f);
          for (int k = 1; k <= 4; k++) {
            float angle = std::min(k, 3) * .52359878f;
            float d = .05f * sinf(angle),
                  h = k == 4 ? .02f : .29f + .05f * cosf(angle);
            nx = n0.x;
            ny = n0.y;
            auto first = bevel(m, d, h);
            nx = n1.x;
            ny = n1.y;
            auto second = bevel(n, d, h);
            float gain = k == 4 ? light : light + .12f + .21f * cosf(angle);
            surface(prev, last, second, first, shade(wall, gain));
            if (k == 1 && light > .78f)
              line(prev, last, .017f * screenScale,
                   rgb(exposedWall ? 0xf3909e : 0xfffaf0, 145));
            prev = first;
            last = second;
          }
        }
        continue;
      }
      flush();
      auto *top = static_cast<vita2d_texture_vertex *>(
          vita2d_pool_memalign((count + 2) * sizeof(vita2d_texture_vertex), 8));
      if (top) {
        for (int j = 0; j < count + 2; j++) {
          auto corner = j ? ring[(j - 1) % count] : Corner{.5f, .5f};
          auto q = pt(c, corner.x, corner.y, z);
          float tx = (c.x + corner.x) / p.w, ty = (c.y + corner.y) / p.h;
          top[j] = {q.x, q.y, .5f,
                    (128 * (p.color % 12) + .5f + 127 * tx) / 2048,
                    (768.5f + 127 * ty) / 1024};
        }
        vita2d_draw_array_textured(
            cuts, SCE_GXM_PRIMITIVE_TRIANGLE_FAN, top, count + 2,
            RGBA8(int(255 - 74 * decay), int(255 - 83 * decay),
                  int(255 - 110 * decay), 255));
        calls++;
      }
      if (r == 1)
        line(pt(c, 1, .14f, z), pt(c, 1, .86f, z), .7f, rgb(0x4a2e16, 45));
      if (b == 1)
        line(pt(c, .14f, 1, z), pt(c, .86f, 1, z), .7f, rgb(0x4a2e16, 45));
      auto edge = [&](int side) {
        if (!side)
          return;
        // A cell-wide strip, with the supplied per-colour relief profile.
        const bool vertical = std::abs(side) == 1;
        const int ci = p.color % 12;
        float width = seam.axis ? std::min(.32f, gap * .46f / s) : .102f;
        bool front = !seam.axis && side == 2 && !p.pos.valid();
        int detail = seam.axis ? 1 : 2;
        flush();
        for (int row = 0; row < 8; row += detail) {
          int n = 2 * (24 / detail + 1);
          auto *strip = static_cast<vita2d_texture_vertex *>(
              vita2d_pool_memalign(n * sizeof(vita2d_texture_vertex), 8));
          if (!strip)
            return;
          int count = 0;
          for (int i = 0; i <= 24; i += detail)
            for (int j : {row, row + detail}) {
              float along = i / 24.f, across = j / 8.f;
              float depth = relief[ci][25 * j + i] / 255.f - .5f;
              float inward =
                  seam.axis ? -.01f - across * width : .01f + across * width;
              if (front)
                inward = .062f - .058f * across + .052f * depth;
              float acrossCell = side > 0 ? 1 - inward : inward;
              auto dot =
                  pt(c, vertical ? acrossCell : along,
                     vertical ? along : acrossCell,
                     z + s * (.067f * depth - (front ? .31f : .04f) * across));
              strip[count++] = {dot.x, dot.y, .5f,
                                ((ci % 4) * 512 + .5f + 511 * along) / 2048,
                                ((ci / 4) * 256 + .5f + 255 * across) / 1024};
            }
          vita2d_draw_array_textured(cuts, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP,
                                     strip, n, 0xffffffff);
          calls++;
        }
      };
      if (p.part && p.wound.axis && has(p.exposed, c)) {
        bool vertical = p.wound.axis == 1;
        int n = vertical ? c.x : c.y;
        if (n == p.wound.k - 1)
          edge(p.wound.axis);
        if (n == p.wound.k)
          edge(-p.wound.axis);
      }
      if (!tissue && seam.axis && progress > 0) {
        int n = seam.axis == 1 ? c.x : c.y;
        float along = seam.axis == 1 ? (c.y + .5f) / p.h : (c.x + .5f) / p.w;
        if ((backward ? 1 - along : along) < progress) {
          if (n == seam.k - 1 &&
              has(p.cells, c + (seam.axis == 1 ? Cell{1, 0} : Cell{0, 1})))
            edge(seam.axis);
          if (n == seam.k &&
              has(p.cells, c + (seam.axis == 1 ? Cell{-1, 0} : Cell{0, -1})))
            edge(-seam.axis);
        }
      }
    }
  };
  if (layer != Pass::Tops)
    drawCells(0);
  if (layer == Pass::Sides)
    return;
  if (!tissue || !seam.axis)
    drawCells(1);
  if (tissue && seam.axis) {
    const bool vertical = seam.axis == 1;
    auto cellAt = [&](int along, int side) {
      int across = seam.k - (side < 0);
      return vertical ? Cell{across, along} : Cell{along, across};
    };
    float length = vertical ? p.h : p.w;
    auto opening = [&](float u) {
      float d =
          (backward ? u - length * (1 - progress) : length * progress - u);
      return progress >= .999f ? 1.f : smooth(d / .18f);
    };
    auto rim = [&](int i, int dir, float u, float inset, float h) {
      Cell cell = cellAt(i, dir);
      float across = dir < 0 ? 1 - inset : inset;
      return pt(cell, vertical ? across : u - i, vertical ? u - i : across,
                lift + s * h);
    };
    // Both ends follow the deformed wall, including the near lip.
    Point anchors[std::tuple_size<decltype(tissue->links)>::value][2]{};
    for (int i = 0; i < int(length); i++) {
      if (!has(p.cells, cellAt(i, -1)) || !has(p.cells, cellAt(i, 1)))
        continue;
      int ci = p.color % 12;
      for (int dir : {-1, 1}) {
        if (opening(i + (backward ? 1 : 0)) <= 0)
          continue;
        float amount = std::min(.22f, gap / s * .4f);
        float rag = tissue->bin ? 1.f : tissue->rust ? .52f : .88f;
        float phase = i * 2.7f + dir * 6.7f + ci;
        float exposed = std::max(clamp01(amount * 9), .63f * biteWeight);
        unsigned seed = unsigned((ci + 1) * 1723 + i * 2017 + dir * 127);
        auto noise = [&]() {
          seed = seed * 1664525u + 1013904223u;
          return (seed >> 8) / 16777216.f;
        };
        // Continuous, outward-facing cross section. Raised regions cast a
        // short shadow into the cut. The lower edge meets the underside.
        float ridge[25];
        for (int j = 0; j <= 24; j++)
          ridge[j] =
              rag * (.043f * (noise() - .5f) + .022f * cosf(.57f * j + phase) +
                     .014f * sinf(j * 1.52f + phase));
        auto facePoint = [&](float u, float v, float out, float lift) {
          float op = opening(i + u);
          int ix = std::clamp(int(u * 24), 0, 23),
              iy = std::clamp(int(v * 8), 0, 7);
          float ax = clamp01(u * 24 - ix), ay = clamp01(v * 8 - iy);
          auto H = [&](int y) {
            return ((1 - ax) * relief[ci][y * 25 + ix] +
                    ax * relief[ci][y * 25 + ix + 1]) /
                       255.f -
                   .5f;
          };
          float bump = (1 - ay) * H(iy) + ay * H(iy + 1);
          float wave = (1 - ax) * ridge[ix] + ax * ridge[ix + 1];
          float belly = sinf(v * 3.141593f);
          float thick = (.086f * bump + wave + .028f * belly +
                         .012f * sinf(u * 21 + phase) * belly) *
                        exposed;
          float recess = vertical ? .14f : dir < 0 ? .035f : .18f;
          float inset = (.058f - exposed * recess * v - thick - out) * op;
          float wall = vertical ? .23f : dir < 0 ? .31f : .09f;
          return rim(i, dir, i + u, inset,
                     .34f + op * (lift + .46f * thick - wall * v * exposed));
        };
        Point mesh[9][25];
        for (int row = 0; row <= 8; row++)
          for (int j = 0; j <= 24; j++)
            mesh[row][j] = facePoint(j / 24.f, row / 8.f, 0, 0);
        // Relief spans the exposed wall. The far lip faces the camera.
        auto section = [&](int j, int row) { return mesh[row][j]; };
        for (int n = 0; n < tissue->count; ++n) {
          const auto &strand = tissue->links[n];
          if (int(strand.u) == i) {
            float u = strand.u - i + dir * .025f * sinf(strand.twist) * exposed;
            anchors[n][dir > 0] = facePoint(u, 1 - strand.y / .34f, 0, 0);
          }
        }
        // Draw the underside first so it cannot hide the near cross section.
        for (int j = 0; j < 24; ++j)
          surface(section(j, 8), section(j + 1, 8),
                  rim(i, dir, i + (j + 1) / 24.f, .035f, .022f),
                  rim(i, dir, i + j / 24.f, .035f, .022f),
                  shade(rgb(0x731329), .78f + ridge[j]));
        flush();
        for (int row = 0; row < 8; row++) {
          auto *strip = static_cast<vita2d_texture_vertex *>(
              vita2d_pool_memalign(50 * sizeof(vita2d_texture_vertex), 8));
          if (!strip)
            break;
          int n = 0;
          for (int j = 0; j <= 24; j++)
            for (int k : {row, row + 1}) {
              auto q = section(j, k);
              strip[n++] = {q.x, q.y, .5f,
                            (512 * (ci % 4) + .5f + j * 511.f / 24) / 2048,
                            (256 * (ci / 4) + .5f + k * 255.f / 8) / 1024};
            }
          vita2d_draw_array_textured(cuts, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP,
                                     strip, n, 0xffffffff);
          calls++;
        }
        // Irregular slivers of skin and connective tissue.
        for (int j = 0; j < 24; j++) {
          float u = i + (j + .5f) / 24, op = opening(u);
          float r = noise();
          float flap = (.012f + .042f * noise() +
                        (r > .8f ? .03f + .055f * noise() : 0)) *
                       rag * exposed;
          float curl = flap * (noise() - .35f) * 1.4f;
          auto a = section(j, 0), b = section(j + 1, 0);
          auto lipA =
              facePoint((j + .25f * noise()) / 24, 0, .54f * flap, curl * .65f);
          auto lipB =
              facePoint((j + .65f + .35f * noise()) / 24, 0, flap, curl);
          if (op == 0)
            continue;
          auto skin = facePoint((j + .5f) / 24, .05f, flap * .67f, curl * .48f);
          tri(section(j, 1), section(j + 1, 1), skin,
              rgb(r > .4f ? 0xcc5362 : 0xe98691));
          surface(a, b, lipB, lipA, shade(rgb(0xde6677), .75f + .25f * r));
          line(lipA, lipB, .006f * screenScale, rgb(0xf9a8b0, 195));
          line(a, b, .007f * screenScale, rgb(0x721426, 146));
          // A moving clearcoat reflection follows each raised lobe.
          auto root = section(j, 3 + j % 3);
          float radius = op * screenScale * std::min(1.f, amount * 10) *
                         (.009f + .026f * r);
          if (radius > .5f) {
            oval(root.x, root.y + radius * .37f, radius * 1.14f, radius * .92f,
                 rgb(0x490518, 175));
            oval(root.x, root.y, radius, radius * .84f,
                 j % 5 ? rgb(0xb22538, 215) : rgb(0xd26c78, 218));
            float glint = .5f + .5f * sinf(t * 5 + phase + j * 7);
            oval(root.x - radius * .24f, root.y - radius * .36f, radius * .48f,
                 radius * .22f, rgb(0xffd5da, 75 + int(glint * 175)));
          }
          if (j % 3 == 1 && radius > .5f) {
            auto tail = root;
            for (int n = 1; n <= 5; n++) {
              float u = n * .2f;
              Point q{root.x + radius * u * sinf(5 * t + j + u),
                      root.y + screenScale * (.026f + rag * r * .1f) * u * u};
              line(tail, q, radius * (.61f - .3f * u), rgb(0x9a0b22));
              tail = q;
            }
            oval(tail.x, tail.y, .4f * radius, .6f * radius, rgb(0xc60a1b));
          }
        }
        // tornRim uses tapered, three-sided fibres with three segments.
        const int strands =
            tissue->bin ? (tissue->rust ? 14 : 44) : (tissue->rust ? 8 : 30);
        for (int n = 0; n < strands; n++) {
          float u = noise() < .65f ? (noise() < .5f ? .015f + .06f * noise()
                                                    : .985f - .06f * noise())
                                   : .05f + .9f * noise();
          float start = .06f + .8f * noise();
          float len = (tissue->bin    ? .04f + .12f * noise()
                       : tissue->rust ? .018f + .035f * noise()
                                      : .035f + .09f * noise()) *
                      exposed;
          float radius = (tissue->rust ? .003f + .003f * noise()
                                       : .0045f + .005f * noise()) *
                         exposed;
          float droop = .3f + noise() * .8f, drift = (noise() - .5f) * .7f,
                kind = noise();
          if (opening(i + u) <= 0 || len < .0005f)
            continue;
          Color fiber = rgb(kind < .45f   ? 0xf1a9b0
                            : kind < .75f ? 0xaf3642
                            : kind < .9f  ? 0xea7e90
                                          : 0x781322);
          Point previous[3]{};
          for (int j = 0; j <= 3; j++) {
            float f = j / 3.f, rad = radius * (1 - .85f * f);
            float sag = -.9f * len * droop * f * f;
            float sway = f * len * (drift + .09f * sinf(t * 13 + n) * f);
            Point ring[3];
            for (int side = 0; side < 3; side++) {
              float dx = side ? -.5f : 1, dy = side == 1   ? .866f
                                               : side == 2 ? -.866f
                                                           : 0;
              ring[side] = facePoint(u + sway + rad * dx, start,
                                     len * f + .002f, sag + rad * dy);
            }
            if (j)
              for (int m = 0; m < 3; m++) {
                int next = (m + 1) % 3;
                surface(previous[m], previous[next], ring[next], ring[m],
                        shade(fiber, (m == 0   ? 1.22f
                                      : m == 1 ? .72f
                                               : 1.f) *
                                         (1 - .08f * j)));
              }
            std::copy(ring, ring + 3, previous);
          }
        }
        // Raised rib with a faceted end and recessed marrow.
        const auto &bone = boneProfile[ci];
        float visible = opening(i + bone[0]) * clamp01(amount * 7);
        if (visible > 0) {
          float protrusion =
              tissue->bin && dir == ((i + ci) % 2 ? 1 : -1) ? .11f : .028f;
          auto rib = [&](int j, float radius, float depth) {
            float a = tau * j / 12.f;
            float u = i + bone[0] + radius * bone[2] * cosf(a);
            float f = 1 - bone[1] + radius * bone[3] * sinf(a);
            return facePoint(u - i, f,
                             depth * protrusion * visible *
                                 (1 + .18f * cosf(7 * a + phase)),
                             0);
          };
          auto center = rib(0, 0, .85f);
          for (int j = 0; j < 12; j++) {
            auto a = rib(j, 1, 1), b = rib(j + 1, 1, 1), c = rib(j, .63f, 1),
                 d = rib(j + 1, .63f, 1);
            surface(rib(j, 1, 0), rib(j + 1, 1, 0), b, a,
                    shade(rgb(0xbf6470), .78f + .18f * cosf(j * .52f)));
            surface(a, b, d, c,
                    shade(rgb(0xf9a8b0), .92f + .08f * sinf(j * 7)));
            tri(c, d, center, shade(rgb(0x9d2933), .55f + .37f * cosf(j * 7)));
          }
        }
      }
    }
    for (int j = 0; j < tissue->count; j++) {
      auto &link = tissue->links[j];
      int i = int(link.u);
      if (!has(p.cells, cellAt(i, -1)) || !has(p.cells, cellAt(i, 1)))
        continue;
      float op = opening(link.u);
      if (op < .01f)
        continue;
      float span = gap / s * op;
      float breakAt =
          tissue->scissors() ? .38f + .34f * link.sag : .14f * (link.sag - .5f);
      if (link.snap < 0 && (tissue->after >= breakAt ||
                            (tissue->bin && j % 3 && span > link.limit)))
        link.snap = tissue->elapsed;
      float age = link.snap < 0 ? -1 : tissue->elapsed - link.snap;
      if (age > .3f)
        continue;
      auto a = anchors[j][0], b = anchors[j][1];
      unsigned colors[] = {0xef9aa6, 0xc55856, 0xf17e91};
      Color col = rgb(colors[link.kind]);
      float dx = b.x - a.x, dy = b.y - a.y,
            len = std::max(.01f, hypotf(dx, dy));
      for (int side = 0; side < 2; side++) {
        std::array<Point, 6> last{};
        for (int step = 0; step <= 5; step++) {
          float t = step * .1f;
          if (side)
            t = 1 - t;
          auto sec = link.at(t, span, age, side == 1);
          auto center = blend(a, b, sec.fraction);
          center.y += screenScale * sec.drop * .55f;
          std::array<Point, 6> ring{};
          constexpr float cs[] = {1, .5f, -.5f, -1, -.5f, .5f},
                          sn[] = {0, .866f, .866f, 0, -.866f, -.866f};
          for (int m = 0; m < 6; m++) {
            float r = screenScale * sec.radius * op;
            ring[m] = {center.x + cs[m] * r * dy / len,
                       center.y - cs[m] * r * dx / len +
                           sn[m] * r * link.flat * .55f};
          }
          if (step)
            for (int m = 0; m < 6; m++) {
              int next = (m + 1) % 6;
              constexpr float lighting[] = {.57f, .72f, .9f, .77f, 1.32f, 1.f};
              surface(last[m], last[next], ring[next], ring[m],
                      shade(col, lighting[m]));
            }
          last = ring;
        }
      }
    }
    // Hide the backs of the cut walls and strand roots under the opaque skin.
    drawCells(1);
  }
  legs(true);
  if (!p.face)
    return;
  auto c = p.center();
  auto f = p.part ? p.decal : p.features();
  auto ctr = pt(c, f.x - c.x, f.y - c.y, z);
  if (body.arms > .02f && !(tissue && !tissue->rust)) {
    for (int dir : {-1, 1}) {
      float ax = f.x + dir * (.5f * f.width + .02f),
            ay = f.y + .10f * f.width;
      if (p.presetDecal) {
        auto a = p.presetShoulders[dir > 0];
        if (a.x < 0)
          continue;
        ax = a.x;
        ay = a.y;
      } else if (!p.part) {
        ax = std::clamp(ax, .13f, p.w - .13f);
      }
      Cell arm{int(floorf(ax)), int(floorf(ay))};
      if (!has(p.cells, arm)) {
        if (p.part)
          continue;
        // Keep the pivot on the nearest skin, including on narrow elbows.
        float nearest = INFINITY;
        float x = ax, y = ay;
        for (auto cell : p.cells) {
          float u = std::clamp(x, cell.x + .13f, cell.x + .87f),
                v = std::clamp(y, cell.y + .13f, cell.y + .87f);
          float d = (x - u) * (x - u) + (y - v) * (y - v);
          if (d < nearest) {
            nearest = d;
            arm = cell;
            ax = u;
            ay = v;
          }
        }
      }
      float wave = runner && runner->skid < 0
                       ? -.5f * dir * sinf(runner->phase) + .1f
                       : .11f * sinf(5 * t + p.id + dir) + .1f;
      auto shoulder = pt(arm, ax - arm.x, ay - arm.y, lift + .32f * s);
      float dx = .44f * dir, dy = .16f + (seam.axis ? .1f * sinf(20 * t) : 0),
            dz = wave * .55f;
      float clock = t + p.id;
      switch (gesture) {
      case Gesture::Clutch:
        dx = dir * .3f;
        dy = -.05f + .05f * sinf(clock * 20 + dir);
        dz = .95f;
        break;
      case Gesture::Cheer:
        dx = dir * (.55f + .25f * sinf(clock * 11 + dir * 2));
        dy = 1;
        dz = -.05f;
        break;
      case Gesture::Half:
        dx = dir * .8f;
        dy = .45f + .12f * sinf(clock * 6 + dir);
        dz = .2f;
        break;
      case Gesture::Reach:
        dx = dir * .35f;
        dy = .55f;
        dz = -1 + .15f * sinf(clock * 9 + dir);
        break;
      case Gesture::Droop:
        dx = dir * .7f;
        dy = -.25f;
        dz = .7f;
        break;
      case Gesture::Rest:
        break;
      }
      float reach = body.arms;
      if (gesture != Gesture::Rest)
        reach *= .57f / sqrtf(dx * dx + dy * dy + dz * dz);
      auto hand = pt(arm, ax - arm.x + dx * reach, ay - arm.y + dz * reach,
                     lift + (.32f + dy * reach) * s);
      auto elbow = pt(arm, ax - arm.x + .56f * dx * reach,
                      ay - arm.y + (.54f * dz + .12f) * reach,
                      lift + (.32f + (.46f * dy - .06f) * reach) * s);
      float k = screenScale * body.arms;
      auto shadow = shade(base, .66f), skin = shade(base, .91f);
      line(shoulder, elbow, k * .17f, shadow);
      line(elbow, hand, k * .14f, shadow);
      oval(elbow.x, elbow.y, k * .078f, k * .078f, shadow);
      line(shoulder, elbow, k * .10f, skin);
      line(elbow, hand, k * .09f, skin);
      oval(hand.x - dir * k * .08f, hand.y - k * .056f,
           k * .06f, k * .06f, skin);
      oval(hand.x, hand.y, k * .12f, k * .10f, shadow);
      oval(hand.x - k * .011f, hand.y - k * .016f, k * .10f, k * .08f, skin);
    }
  }
  float size = screenScale * f.width * (1.f + .02f * sinf(t * 4 + p.id));
  float breath = (introView ? std::max(.28f, introView->si) : 1.f) *
                 (1 + .034f * sinf(6 * t + p.id));
  int i = 2 * int(mood) + (std::fmod(t + .63f * p.id, 3.8f) < .12f);
  flush();
  if (seam.axis || p.part || introView || body.carried) {
    // Clip the original face to each cell. The same projection and separation
    // as the skin keep both sides attached through and after a cut.
    float w = introView ? f.width : size / s,
          h = .75f * w * (introView ? 1 : breath);
    float left = f.x - w * .5f, top = f.y - h * .5f;
    float tw = vita2d_texture_get_width(faces),
          th = vita2d_texture_get_height(faces);
    auto *v = static_cast<vita2d_texture_vertex *>(vita2d_pool_memalign(
        p.cells.size() * 6 * sizeof(vita2d_texture_vertex), 8));
    if (!v)
      return;
    int vertices = 0;
    for (auto cell : p.cells) {
      float x0 = std::max(left, float(cell.x)),
            x1 = std::min(left + w, cell.x + 1.f);
      float y0 = std::max(top, float(cell.y)),
            y1 = std::min(top + h, cell.y + 1.f);
      if (x0 >= x1 || y0 >= y1)
        continue;
      vita2d_texture_vertex quad[4];
      for (int j = 0; j < 4; j++) {
        float x = j % 2 ? x1 : x0, y = j / 2 ? y1 : y0;
        auto q = pt(cell, x - cell.x, y - cell.y, z);
        quad[j] = {q.x, q.y, .5f,
                   (128 * (i % 8) + .5f + 127 * (x - left) / w) / tw,
                   (96 * (i / 8) + .5f + 95 * (y - top) / h) / th};
      }
      for (int j : {0, 1, 2, 2, 1, 3})
        v[vertices++] = quad[j];
    }
    if (vertices) {
      vita2d_draw_array_textured(faces, SCE_GXM_PRIMITIVE_TRIANGLES, v, vertices,
                                 0xffffffff);
      calls++;
    }
  } else {
    vita2d_draw_texture_part_scale(
        faces, ctr.x - size * .5f, ctr.y - size * .375f * breath, 128 * (i % 8),
        96 * (i / 8), 128, 96, size / 128, size / 128 * breath);
    calls++;
  }
  if (i % 2 == 0 &&
      (mood == face_run || mood == face_pant || mood == face_shock ||
       mood == face_eager || mood == face_startle || mood == face_hope ||
       mood == face_anxious || mood == face_beg || mood == face_scared ||
       mood == face_gloom || mood == face_hurt || mood == face_doomed ||
       mood == face_sad || mood == face_watch)) {
    bool droop = mood == face_hurt || mood == face_doomed || mood == face_sad ||
                 mood == face_gloom;
    float dx = focus.x - ctr.x, dy = focus.y - ctr.y,
          mag = std::max(95.f, std::hypot(dx, dy));
    for (int dir : {-1, 1}) {
      float x = ctr.x + size * (dir * 52.f / 256 + .048f * dx / mag);
      float y = ctr.y + size * breath *
                            ((droop ? .04f : -.039f) +
                             (droop ? .011f : .052f) * dy / mag);
      if (p.part || introView) {
        float u = f.x + (x - ctr.x) / screenScale,
              v = f.y +
                  (y - ctr.y) / (screenScale * (introView ? breath : 1.f));
        Cell cell{int(floorf(u)), int(floorf(v))};
        if (!has(p.cells, cell))
          continue;
        auto eye = pt(cell, u - cell.x, v - cell.y, z);
        x = eye.x;
        y = eye.y;
      }
      float radius = size * (droop                 ? .041f
                             : mood == face_scared ? .037f
                                                   : .058f);
      oval(x, y, radius, radius, rgb(0x271912));
      oval(x - radius * .28f, y - radius * .34f, .3f * radius, .3f * radius,
           paper);
    }
  }
  if (mood == face_bitter || mood == face_hurt || mood == face_pain) {
    for (int dir : {-1, 1}) {
      float phase = fmodf(t * 1.35f + p.id * .23f + (dir < 0 ? .42f : 0), 1);
      float x = f.x + dir * .2f * f.width,
            y = f.y + (.01f + .22f * phase) * f.width;
      Cell cell{int(floorf(x)), int(floorf(y))};
      if (!has(p.cells, cell))
        continue;
      auto q = pt(cell, x - cell.x, y - cell.y, z);
      float r = screenScale * f.width * .022f * sinf(phase * 3.141593f);
      oval(q.x, q.y, r, 1.4f * r, rgb(0x449fd6, 208));
      oval(q.x - .25f * r, q.y - .3f * r, .37f * r, .48f * r, paper);
    }
  }
  if (tissue && !tissue->rust && seam.axis) {
    bool v = seam.axis == 1;
    float angle = tissue->elapsed * 38;
    float grasp =
        smooth(tissue->elapsed / .62f) * (1 - easeOut(tissue->after / .23f));
    float mid = tissue->links[tissue->count / 2].u;
    for (int dir : {-1, 1}) {
      auto shoulder = pt(c, f.x - c.x + dir * f.width * .32f,
                         f.y - c.y + .09f * f.width, z);
      int i = int(mid), across = seam.k - (dir < 0);
      Cell at = v ? Cell{across, i} : Cell{i, across};
      float u = mid - i + dir * .08f + .015f * sinf(angle);
      float d = dir < 0 ? .9f : .1f;
      auto grip = pt(at, v ? d : u, v ? u : d, z + .12f * s);
      auto hand = blend(
          {shoulder.x + dir * .48f * screenScale,
           shoulder.y - screenScale * (.33f + .16f * sinf(angle * .5f + dir))},
          grip, grasp);
      float k = screenScale;
      for (int j = 0; j < 7; j++) {
        line(shoulder, hand, k * (.17f - .021f * j),
             shade(base, .54f + j * .094f));
        shoulder.y -= .006f * k;
        hand.y -= .006f * k;
      }
      for (int j = 0; j < 7; j++)
        oval(hand.x - .005f * k * j, hand.y - .007f * k * j,
             k * (.173f - .015f * j), k * (.15f - .014f * j),
             shade(base, .59f + .095f * j));
      for (int j = -1; j < 2; j++)
        oval(hand.x + .068f * j * k, hand.y + k * .069f, .046f * k, .052f * k,
             shade(base, .78f + .08f * j));
    }
  }
}
void Render::foreground(float lid) {
  flush();
  int frame = std::clamp(int(11 * lid + .5f), 0, 11);
  vita2d_draw_texture_part_scale(steel, 648 + binShake, 85,
                                 720 + (frame % 3) * 240, (frame / 3) * 300,
                                 237, 300, 312.f / 237, 395.f / 300);
  calls++;
}
void Render::trash(float x, float y, float lid, float t, int count,
                   float scale) {
  float shake = count && std::fmod(t, 5.f) < .45f ? 3 * sinf(t * 45) : 0;
  binShake = shake;
  x += shake;
  blob({x - 20 * scale, y + 94 * scale}, 136 * scale, 89 * scale, 85);
  int frame = std::clamp(int(11 * lid + .5f), 0, 11);
  vita2d_draw_texture_part_scale(steel, x - 166 * scale, y - 196 * scale,
                                 (frame % 3) * 240, (frame / 3) * 300, 237, 300,
                                 312.f * scale / 237, 395.f * scale / 300);
  calls++;
  if (count)
    for (int j = 0; j < (lid > .35f ? std::min(8, 2 + count)
                                    : std::min(3, 1 + (count - 1) / 2));
         j++) {
      float a = t * 3 + j * 2;
      oval(x + 54 * sinf(a), y - 60 + 15 * cosf(a * 2), 3, 2, ink);
    }
}
// The pivot and opening vectors are in world space. Project each half
// independently so the lower blade passes behind the block.
void Render::scissors(const IntroView &view, const Shears &tool, int half,
                      float wet, int color) {
  bool gripOnly = half == 2;
  if (gripOnly)
    half = 0;
  float angle = (half ? 1 : -1) * tool.angle * .5f;
  float cs = cosf(angle), sn = sinf(angle);
  auto point = [&](float x, float z, float depth = 0.f) {
    float d = (cs * x - sn * z) * tool.scale * tool.dir;
    float rise = (sn * x + cs * z) * tool.scale;
    float normal = depth * tool.scale;
    return view.project(
        tool.x + (tool.vertical ? tool.lean * rise - .789992f * normal : d),
        tool.z + (tool.vertical ? d : normal),
        tool.h + (tool.vertical ? .789992f * rise + tool.lean * normal : rise));
  };
  flush();
  Color tint = 0xffffffff;
  float depth = 0;
  auto panel = [&](float left, float right, float lo, float hi, float tx,
                   float ty, int subdivisions = 1) {
    int count = 2 * (subdivisions + 1);
    auto *v = static_cast<vita2d_texture_vertex *>(
        vita2d_pool_memalign(count * sizeof(vita2d_texture_vertex), 8));
    if (!v)
      return;
    for (int j = 0; j < count; j++) {
      float x = left + (right - left) * (j / 2) / subdivisions;
      float z = j % 2 ? hi : lo;
      auto q = point(x, z, depth);
      v[j] = {q.x, q.y, .5f, (tx + 512 * (x - left)) / 896,
              (ty + 512 * (z - lo)) / 2048};
    }
    vita2d_draw_array_textured(blades, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, count,
                               tint);
    calls++;
  };
  // Leave the atlas corner containing the pivot out of the blade patch.
  int row = (2 * tool.rust + half) * 512;
  if (half || gripOnly) {
    // The grip tube projects beyond the flat face on the near side.
    // Use the original texture on both surfaces, including the tape and break.
    for (int layer = 0; layer <= 4; layer++) {
      depth =
          (tool.vertical && tool.lean < 0 ? -1 : 1) * (.012f * layer - .024f);
      int light = 138 + layer * 29;
      tint = RGBA8(light, light, light, 255);
      panel(-.72f, 0, -.49f, .49f, 0, row + 5.12f, 3);
    }
  }
  if (gripOnly)
    return;
  // A darker projecting edge gives the shearing surface its thickness.
  depth = (tool.vertical && tool.lean < 0 ? -1 : 1) *
          (tool.rust ? .036f : .028f);
  tint = rgb(0x69717d);
  panel(0, 1.024f, -.2f, .2f, 512 * .72f, row + 153.6f, 8);
  depth = 0;
  if (tool.rust) {
    tint = 0xffffffff;
    panel(0, 1.024f, -.2f, .2f, 512 * .72f, row + 153.6f, 8);
  } else {
    for (int j = 0; j < 8; j++) {
      float x = j * .128f;
      int light = int(192 + 60 * cosf(x * 5 + angle * 3));
      tint = RGBA8(light, light, light, 255);
      panel(x, x + .128f, -.2f, .2f, 512 * (.72f + x), row + 153.6f);
    }
  }
  if (half) {
    tint = rgb(0xa6a7a5);
    panel(-.125f, .125f, -.125f, .125f, 740, tool.rust ? 512 : 0);
  }
  float unitPx =
      tool.scale * view.focal /
      std::max(.5f, (view.z - tool.z) * view.co + (view.y - tool.h) * view.si);
  if (wet > 0)
    for (int j = 2; j < 18 && j * .05f < .45f + wet; j++) {
      float x = j * .05f;
      auto q =
          point(x, (half ? 1 : -1) * (.05f + .02f * sinf(j * 3.4f)) * (1 - x));
      oval(q.x, q.y, unitPx * .032f, unitPx * .013f,
           shade(rgb(0xb40a1c, 220), .88f + .01f * color));
      if (j % 3 == 0)
        oval(q.x, q.y + unitPx * .014f, unitPx * .009f, unitPx * .009f,
             rgb(0x640315, 225));
    }
}
} // namespace bp
