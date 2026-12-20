#pragma once
#include "moods.hpp"
#include "motion.hpp"
#include "tear.hpp"
#include <atomic>
#include <vita2d.h>
namespace bp {
using Color = unsigned;
constexpr Color rgb(unsigned c, int a = 255) {
  return RGBA8((c >> 16), (c >> 8), c, unsigned(a));
}
constexpr float rescueAtlasHeight = 1155;
constexpr Color ink = rgb(0x45291f), paper = rgb(0xfffaf0), red = rgb(0xff805e);
Color hue(int i);
Color shade(Color c, float k);
struct KilnPlayback;
struct Render {
  vita2d_texture *faces = nullptr, *labels = nullptr, *logo = nullptr,
                 *title = nullptr, *edition = nullptr;
  vita2d_texture *blades = nullptr, *stage = nullptr, *steel = nullptr,
                 *cuts = nullptr;
  vita2d_texture *rescue = nullptr;
  vita2d_texture *binExterior = nullptr, *binInterior = nullptr;
  vita2d_texture *kilnFlight = nullptr, *kilnFiring = nullptr, *kilnGround = nullptr;
  int binNumber = 0, binAge = 0;
  Point project(float x, float y, float h = 0) const {
    return bp::project(x, y, h, binNumber != 0);
  }
  void liveKiln(const KilnPlayback &, const FiredTile &, float time);
  void mould(const Board &, float, float zoom = 1, Point center = {480, 272},
             bool showTray = true);
  void backdrop(int index, int opacity = 255);
  void blob(Point q, float radius, float height, int alpha);
  struct IntroView {
    float x, y, z, si, co, focal;
    float pivotZ = 0, pivotY = 0, rollCos = 1, rollSin = 0, pitchCos = 1,
          pitchSin = 0;
    // Inverse projection for the unrolled camera during a cut return.
    Point planeAt(Point p, float h) const {
      float v = (p.y - 272) / focal;
      float depth = (y - .2f - h / unit) / (si + v * co);
      return {ox + unit * (x + (p.x - 480) * depth / focal),
              oy + unit * (z - depth * (co - si * v))};
    }
    Point project(float u, float v, float h = 0) const {
      if (rollSin != 0 || pitchSin != 0) {
        float rotated = u * rollSin + (h - pivotY) * rollCos;
        u = u * rollCos - (h - pivotY) * rollSin;
        h = pivotY + rotated * pitchCos - (v - pivotZ) * pitchSin;
        v = pivotZ + rotated * pitchSin + (v - pivotZ) * pitchCos;
      }
      float k = focal / std::max(.5f, (z - v) * co + (y - h) * si);
      return {480 + (u - x) * k, 272 + ((y - h) * co - (z - v) * si) * k};
    }
  };
  void binScenery(bool inside, float frame, int lastFrame);
  void binForeground(float frame);
  void mouldArrival(const Board &, const IntroView &);
  void mouldDetails(const Board &, float scale, Point center,
                    const IntroView *view = nullptr);
  void stain(Point q, int ci, float radius, int variant, int alpha,
             const IntroView *view);
  const IntroView *introView = nullptr;
  const Runner *runner = nullptr;
  TearMesh *tissue = nullptr;
  Point focus{};
  vita2d_texture *material = nullptr, *tools = nullptr;
  void tile(float x, float y, float s, float z, int texture,
            Color tint = 0xffffffff);
  vita2d_pgf *font = nullptr;
  int language = 0, calls = 0;
  std::vector<vita2d_color_vertex> vertices;
  vita2d_texture *menuBackground = nullptr;
  std::atomic<int> mainAssets{0}, extraAssets{0};
  std::atomic<bool> backgroundReady{false};
  bool gameReady = false;
  float progress = 0;
  bool init();
  void loadMain();
  void loadExtras();
  void release();
  void flush();
  void tri(Point a, Point b, Point c, Color color);
  void surface(Point a, Point b, Point c, Point d, Color color);
  void oval(float x, float y, float a, float b, Color color);
  void line(Point a, Point b, float width, Color color);
  void rect(float x, float y, float w, float h, Color color, float radius = 0);
  void text(float x, float y, const char *str, float scale = 1,
            Color color = ink);
  void label(int index, float x, float y, float scale = 1, int width = 320);
  void ground(bool bin);
  void board(const Board &b);
  enum class Pass { All, Sides, Tops };
  void piece(const Piece &p, Pose pose, Mood mood, float t, Seam split = {},
             float gap = 0, float lift = 0, float progress = 1,
             bool backward = false, Pass pass = Pass::All,
             const Limbs *motion = nullptr);
  bool insideCan = false;
  float binShake = 0;
  void foreground(float lid);
  void trash(float x, float y, float lid, float t, int count, float scale = 1);
  struct Shears {
    float x, z, h, scale, angle, lean, dir;
    bool vertical, rust;
  };
  void scissors(const IntroView &, const Shears &, int half, float wet,
                int color);
};
} // namespace bp
