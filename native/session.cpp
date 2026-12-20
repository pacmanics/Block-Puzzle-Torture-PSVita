#include "bin_entry.hpp"
#include "session.hpp"
#include "pad_labels.hpp"
#include "cutmeta.hpp"
#include "cinematic.hpp"
#include <cstdio>
#include <cstdlib>

namespace bp {
using vita::Event;
using S = Screen;
Session::Session(Render &renderer, Mixer &audio, int lang)
    : r(renderer), mix(audio), language(lang) {
  if (!game.restore(store.current())) {
    saveError = store.startupResult() != vita::LoadResult::missing;
    game.start(1, false);
  }
  if (game.frontier <= 10000 && game.tower.layers.empty())
    game.tower.migrate(game.frontier);
  if (saveError)
    saveWarning = 4;
  reset();
}
void Session::save() {
  saveError = !store.changed(game.checkpoint());
  if (saveError)
    saveWarning = 4;
}
void Session::cancel() {
  binTap = false;
  held = target = selected = -1;
  drag = drawing = tool = false;
  seam = padSeam = {};
}
void Session::reset() {
  resumeScreen = S::Play;
  cancel();
  focusPiece = -1;
  hint = notice = -1;
  returning = -1;
  shockUntil = 0;
  approach = animation = noticeLeft = 0;
  poses = layout(game.board());
  pulses.resize(poses.size());
  reactions.assign(poses.size(), {});
  for (size_t i = 0; i < reactions.size(); ++i) {
    auto &piece = game.board().pieces[i];
    if (piece.pos.valid()) {
      reactions[i].limbs = {0, 0};
      if (piece.part && piece.face)
        reactions[i].wince = fluid.noise(4, 8);
    }
  }
  throws.clear();
  pileDirty = true;
  lidSpeed = 0;
  lid = lidHold = celebration = transition = 0;
  open = false;
}
void Session::notify(int id) {
  notice = id;
  noticeLeft = 2.2f;
}
bool Session::button(float x, float y, float w, int id, bool primary,
                     const char *custom, float h, bool enabled) {
  bool hit = !padMode && std::abs(cursor.x - x) < w / 2 &&
             std::abs(cursor.y - y) < h / 2;
  bool focused = false;
  if (drawingMenu) {
    focused = padMode && menuIndex == int(nextMenuPoints.size());
    nextMenuPoints.push_back({x, y});
  }
  if (focused) {
    r.rect(x - w / 2 - 4, y - h / 2 - 4, w + 8, h + 8,
           rgb(0xa56527), 15);
    r.rect(x - w / 2 - 2, y - h / 2 - 2, w + 4, h + 4,
           rgb(0xffedb5), 13);
  }
  bool destructive = id == int(SettingsLabel::DeleteButton) ||
                     id == int(SettingsLabel::DeleteConfirm);
  r.rect(x - w / 2 - 1, y - h / 2 - 1, w + 2, h + 2,
         destructive ? rgb(0x9d2629) : rgb(0xf1d1af), 12);
  r.rect(x - w / 2, y - h / 2 + 2, w, h,
         destructive ? rgb(0x801d20) : primary ? rgb(0xca5038) : rgb(0xeccb9f),
         12);
  r.rect(x - w / 2, y - h / 2, w, h,
         destructive ? rgb(0xb72d2f) : primary ? red : paper, 12);
  if (id >= 100) {
    r.flush();
    vita2d_draw_texture_part_scale(r.tools, x - (id == 104 ? 54 : 14), y - 14,
                                   (id - 100) * 64, 0, 64, 64, 28.f / 64,
                                   28.f / 64);
    r.calls++;
  } else if (custom)
    r.text(x, y, custom, 1.05f);
  else
    r.label(id, x, y, w < 145 ? .62f : .86f);
  if (enabled && ((hit && event == Event::press) ||
                  (focused && menuScreen == screen && (pad.buttons & vita::Confirm)))) {
    pad.buttons &= ~vita::Confirm;
    event = Event::idle;
    mix.send(Tap);
    return true;
  }
  return false;
}
void Session::settings() {
  constexpr float fpsY = 320, backY = 465;
  auto &v = game.prefs;
  r.rect(109, 16, 742, 508, paper, 28);
  r.label(24, 480, 51, 1.1f);
  int *values[] = {&v.volume, &v.music, &v.effects};
  int labels[] = {9, 25, 26};
  for (int i = 0; i < 3; i++) {
    float y = 140 + 90 * i;
    r.label(labels[i], 233, y, .8f);
    char num[16];
    snprintf(num, sizeof num, "%d", *values[i]);
    r.text(420, y, num);
    if (button(350, y, 50, -1, false, "-"))
      *values[i] = std::max(0, *values[i] - 10);
    if (button(490, y, 50, -1, false, "+"))
      *values[i] = std::min(100, *values[i] + 10);
  }
  const char *names[] = {"Auto",  "English", "JP",     "KR",
                         "ZH-CN", "ZH-TW",   "Deutsch"};
  if (button(679, 140, 252, -1, false, names[v.lang]))
    v.lang = (v.lang + 1) % 7;
  if (button(679, 230, 252, v.classic ? 16 : 17))
    v.classic = !v.classic;
  if (button(679, fpsY, 252, -1, false, v.overlay ? "FPS  ON" : "FPS  OFF"))
    v.overlay = !v.overlay;
  if (button(679, (fpsY + backY) * .5f, 252, int(SettingsLabel::DeleteButton))) {
    saveWarning = 0;
    screen = S::ConfirmReset;
    return;
  }
  r.label(14, 678, 97, .58f);
  if (saveError && saveWarning > 0)
    r.label(int(SettingsLabel::SaveError), 480, 507, .84f);
  if (button(480, backY, 260, 7, true) || event == Event::cancel) {
    screen = previous;
    save();
  }
}
void Session::confirmReset() {
  r.rect(221, 130, 518, 284, rgb(0x563222, 55), 24);
  r.rect(221, 126, 518, 284, paper, 24);
  r.label(int(SettingsLabel::DeleteSave), 480, 182, 1.18f);
  r.label(int(SettingsLabel::DeletePrompt), 480, 238, 1.28f);
  if (button(352, 333, 216, int(PadLabel::Cancel)) || event == Event::cancel) {
    screen = S::Config;
    return;
  }
  if (button(608, 333, 216, int(SettingsLabel::DeleteConfirm))) {
    Game fresh;
    if (!fresh.start(1, false) || !store.clear()) {
      saveWarning = 5;
      return;
    }
    game = std::move(fresh);
    stains.clear();
    fluid = {};
    pulses.clear();
    discarded.clear();
    contents = {};
    mix.stopEntranceSounds();
    time = ambience = dripSound = 0;
    saveError = false;
    saveWarning = 0;
    reset();
    previous = screen = S::Title;
    return;
  }
  if (saveWarning > 0)
    r.label(int(SettingsLabel::DeleteError), 480, 377, .97f);
}
void Session::menu() {
  if (menuScreen != screen) {
    menuScreen = screen;
    menuPoints.clear();
    menuIndex = 0;
  }
  if (padMode) {
    if (menuIndex >= int(menuPoints.size()))
      menuIndex = 0;
    if (pad.direction != vita::Direction::none && !menuPoints.empty()) {
      float best = INFINITY;
      int next = menuIndex;
      for (int i = 0; i < int(menuPoints.size()); ++i) {
        float score = vita::focusScore(menuPoints[menuIndex], menuPoints[i],
                                       pad.direction);
        if (score < best) {
          best = score;
          next = i;
        }
      }
      menuIndex = next;
    }
    if (pad.buttons & vita::Back)
      event = Event::cancel;
  }
  nextMenuPoints.clear();
  drawingMenu = true;
  drawMenu();
  drawingMenu = false;
  menuPoints.swap(nextMenuPoints);
}
void Session::drawMenu() {
  if (screen == S::Config) {
    settings();
    return;
  }
  if (screen == S::ConfirmReset) {
    confirmReset();
    return;
  }
  if (screen == S::Title) {
    r.rect(272, 27, 416, 496, rgb(0x563222, 45), 32);
    r.rect(270, 18, 420, 500, rgb(0xffd5a5), 32);
    r.rect(272, 20, 416, 496, paper, 32);
    r.flush();
    vita2d_draw_texture_scale(r.logo, 408, 32, .6f, .6f);
    vita2d_draw_texture_scale(r.title, 288, 142, .6f, .6f);
    float s = .58f + .013f * sinf(time * 3.2f);
    vita2d_draw_texture_scale(r.edition, 480 - 320 * s, 211 - 45 * s, s, s);
    r.label(game.bin ? 12 : 33, 456, 251, .75f);
    char level[20];
    snprintf(level, sizeof level, "%d", game.number());
    r.text(523, 251, level, 1.08f);
    if (button(480, 307, 328, 0, true)) {
      beginLevel();
    }
    if (button(480, 372, 328, 24)) {
      previous = S::Title;
      screen = S::Config;
    }
    if (button(480, 437, 328, 4)) {
      previous = S::Title;
      screen = S::Replay;
      page = (game.number() - 1) / 20;
    }
    r.text(480, 489, "Hyeomgyu   /   aaffffffffff123-lang", .68f);
    return;
  }
  if (screen == S::Replay) {
    r.rect(185, 32, 590, 480, paper, 26);
    r.label(4, 480, 75);
    int limit = game.bin ? game.binFrontier : game.frontier;
    for (int i = 0; i < 20; i++) {
      int level = page * 20 + i + 1;
      if (level > limit)
        break;
      char str[20];
      snprintf(str, sizeof str, "%d", level);
      if (button(268 + 106 * (i % 5), 141 + 74 * (i / 5), 91, -1,
                 level == game.number(), str, 58)) {
        if (game.start(level, game.bin)) {
          beginLevel();
        }
        return;
      }
    }
    if (button(268, 448, 91, -1, false, "<") && page)
      page--;
    if (button(692, 448, 91, -1, false, ">") && page < (limit - 1) / 20)
      page++;
    if (button(480, 448, 220, 7) || event == Event::cancel)
      screen = previous;
    return;
  }
  if (screen == S::Clear) {
    r.rect(243, 122, 474, 294, paper, 26);
    r.label(5, 480, 190, 1.25f);
    if (button(480, 268, 345, 6, true)) {
      if (game.bin) {
        if (game.next()) {
          beginLevel();
        }
      } else {
        screen = S::LiftBoard;
        transition = 0;
        mix.send(Lift);
      }
    }
    if (button(480, 340, 345, 32)) {
      if (game.next()) {
        reset();
        screen = S::Title;
      }
    }
    return;
  }
  r.rect(273, 18, 414, 503, paper, 26);
  r.label(1, 480, 57, 1.1f);
  if (button(480, 112, 324, 2, true) || event == Event::cancel) {
    screen = resumeScreen;
    return;
  }
  if (button(480, 179, 324, 3)) {
    game.start(game.number(), game.bin);
    beginLevel();
  }
  if (button(480, 246, 324, 4)) {
    screen = S::Replay;
    previous = S::Pause;
    page = (game.number() - 1) / 20;
  }
  if (button(480, 313, 324, 24)) {
    previous = S::Pause;
    screen = S::Config;
  }
  if ((game.bin || game.level >= 20) &&
      button(480, 380, 324, game.bin ? 13 : 12)) {
    if (!game.bin) {
      enterBin();
      return;
    }
    game.bin = false;
    fluid.count = fluid.spots = 0;
    reset();
    screen = S::Play;
    save();
  }
  if (button(480, 447, 324, 32)) {
    screen = S::Title;
    reset();
  }
}
void Session::hintAction() {
  if (hint >= 0) {
    hint = -1;
    return;
  }
  advice = recommend(game.board(), padMode ? focusPiece : selected);
  hint = advice.index;
  if (hint < 0)
    notify(3);
}
void Session::highlight(Pose a, const Piece &p, bool goal) {
  float pulse = .5f + .5f * sinf(time * 6);
  bool remove = p.pos.valid();
  for (auto c : p.cells) {
    auto at = [&](float x, float y, float height) {
      auto q = a.at(c.x + x, c.y + y);
      return project(q.x, q.y, height * a.scale);
    };
    auto fill = [&](float h, Color color) {
      r.surface(at(0, 0, h), at(1, 0, h), at(1, 1, h), at(0, 1, h), color);
    };
    if (goal) {
      fill(0, rgb(0xf69122, 46 + 20 * pulse));
      fill(.34f, rgb(0xffb34d, 26 + 10 * pulse));
    } else
      fill(.34f, rgb(remove ? 0xff5a28 : 0xffc21a, 8 + 13 * pulse));
    for (auto d : dirs) {
      if (has(p.cells, c + d))
        continue;
      auto edge = [&](float f) {
        return at(.5f + .5f * d.x - (f - .5f) * d.y,
                  .5f + .5f * d.y + (f - .5f) * d.x, goal ? .014f : .35f);
      };
      if (goal) {
        r.line(edge(0), edge(1), a.scale * .09f, rgb(0xfff6cf, 224));
        for (float f = fmodf(time * .9f, .3f) - .3f; f < 1; f += .3f)
          if (f + .19f > 0)
            r.line(edge(std::max(0.f, f)), edge(std::min(1.f, f + .19f)),
                   a.scale * .088f, rgb(0xf08018, 190 + 65 * pulse));
      } else {
        r.line(edge(0), edge(1), a.scale * (.26f + .08f * pulse),
               rgb(remove ? 0xff7040 : 0xffbc31, 87 + 35 * pulse));
        r.line(edge(0), edge(1), a.scale * .11f,
               rgb(remove ? 0xff926b : 0xffdf83, 240));
      }
    }
  }
  if (goal)
    return;
  auto q = a.at(p.w * .5f, 0);
  Point tip = project(q.x, q.y, a.scale * .34f);
  tip.y = std::max(106.f, tip.y - 5 - 16 * std::abs(sinf(time * 4.2f)));
  float size =
      unit *
      std::clamp(.5f + std::max(p.w, p.h) * a.scale / unit * .18f, .5f, .9f);
  for (int j = 0; j < 3; j++) {
    float w = size * (1 - .15f * j);
    Color color = j == 0   ? rgb(0x653312)
                  : j == 1 ? paper
                           : rgb(remove ? 0xff6130 : 0xffbe24);
    float y = tip.y - size * .5f, sign = remove ? -1 : 1;
    r.line({tip.x, y - sign * w * .39f}, {tip.x, y}, .39f * w, color);
    r.tri({tip.x - w * .46f, y - sign * w * .07f},
          {tip.x + w * .46f, y - sign * w * .07f}, {tip.x, y + sign * w * .5f},
          color);
  }
  if (advice.cut.axis) {
    bool v = advice.cut.axis == 1;
    auto point = [&](float u) {
      auto q = a.at(v ? advice.cut.k : u * p.w, v ? u * p.h : advice.cut.k);
      return project(q.x, q.y, a.scale * .36f);
    };
    for (int j = 0; j < 10; j++)
      r.line(point(j * .1f), point(j * .1f + .06f), 4,
             rgb(0xff3820, 168 + 86 * pulse));
    r.line({650, 535}, {747, 535}, 3 + 3 * pulse, rgb(0xff9a22));
  }
}
void Session::marker(Pose a, const Piece &p, Color c, bool outline) {
  for (auto cell : p.cells) {
    auto pt = [&](int x, int y) {
      auto q = a.at(cell.x + x, cell.y + y);
      return project(q.x, q.y, .34f * a.scale);
    };
    Point corners[] = {pt(0, 0), pt(1, 0), pt(1, 1), pt(0, 1)};
    if (!outline)
      r.surface(corners[0], corners[1], corners[2], corners[3],
                (c & 0xffffff) | 0x30000000);
    constexpr Cell neighbor[] = {{0,-1},{1,0},{0,1},{-1,0}};
    for (int i = 0; i < 4; ++i) {
      if (outline && has(p.cells, cell + neighbor[i]))
        continue;
      auto u = corners[i], v = corners[(i + 1) % 4];
      if (outline)
        r.line(u, v, 5, rgb(0x714318));
      r.line(u, v, outline ? 2.5f : 2.f, c);
    }
  }
}
void Session::effect(float dt) {
  auto &b = game.board();
  auto &p = b.pieces[target];
  Pose pose{};
  const float old = animation;
  animation += dt * cutRate;
  float k = std::min(1.f, animation / duration);
  float peel = std::clamp((animation - duration) / .52f, 0.f, 1.f);
  bool vertical = seam.axis == 1;
  int runs[7]{}, count = 0;
  for (int j = 0; j < (vertical ? p.h : p.w); j++) {
    Cell c = vertical ? Cell{seam.k, j} : Cell{j, seam.k};
    if (has(p.cells, c) &&
        has(p.cells, c - (vertical ? Cell{1, 0} : Cell{0, 1})))
      runs[count++] = j;
  }
  if (!count) {
    reset();
    return;
  }
  auto faceRect = p.features();
  float wound = (runs[0] + runs[count - 1] + 1) * .5f;
  float focusX = .6f * (vertical ? seam.k : wound) + .4f * faceRect.x;
  float focusY = .6f * (vertical ? wound : seam.k) + .4f * faceRect.y;
  float span = runs[count - 1] + 1 - runs[0];
  Snips snips(span);
  bool clean = !tear && !game.bin;
  auto bladeFrame = game.bin && !tear
                        ? rescueCut.rusty(animation, span, vertical)
                        : snips.at(animation, vertical);
  float zoomIn = 1 - expf(-animation * 2.6f);
  float sc = std::min(1.f, 3.7f / std::max(p.w, p.h));
  float separation = hypotf((vertical ? seam.k : wound) - faceRect.x,
                            (vertical ? wound : seam.k) - faceRect.y) *
                     sc;
  auto view = cutView(
      pose, focusX, focusY,
      std::max({1.85f, span * sc + .9f, separation * 1.35f + .95f}), zoomIn);
  auto crossed = [&](float at) { return old < at && animation >= at; };
  if (crossed(duration)) {
    mix.send(Rip);
    mix.send(game.bin ? BinCry : Cry);
  }
  float pulled = 0, front = 0;
  float impact = 0;
  if (clean) {
    for (int i = 0; i < snips.bites; i++) {
      float start = .5f + Snips::interval * i;
      for (float at : {.39f, .70f, .92f}) {
        if (crossed(start + at)) {
          mix.send(at < .9f ? Crunch : Scissor);
          if (at > .9f && i + 1 < snips.bites)
            mix.send(i % 2 ? YelpAlt : Yelp);
        }
        float age = animation - start - at;
        if (age >= 0)
          impact = std::max(impact, expf(-age * 10));
      }
      if (i + 1 < snips.bites && crossed(start + 1.22f))
        mix.send(Moan);
    }
  } else if (tear && !game.bin) {
    if (crossed(.42f) || crossed(2.2375f))
      mix.send(Crunch);
    bool secondPull = crossed(2.65f);
    if (crossed(.9f) || secondPull) {
      mix.send(Crunch);
      mix.send(secondPull ? YelpAlt : Yelp);
    }
    if (crossed(1.25f) || crossed(2.95f))
      mix.send(Moan);
    if (crossed(1.9f) || crossed(3.6f))
      mix.send(Tear);
  } else if (!tear) {
    for (int i = 0; i < rescueCut.count; i++) {
      auto &bite = rescueCut.bites[i];
      if (i && crossed(bite.start))
        mix.send(Rusty);
      if (crossed(bite.start + .53f))
        mix.send(Crunch);
      for (int j = 0; j < bite.chews; j++)
        if (crossed(bite.start + .79f + .205f * j))
          mix.send(Fiber);
      if (bite.slip && crossed(bite.chewEnd))
        mix.send(Rusty);
      if (crossed(bite.snap)) {
        mix.send(Scissor);
        mix.send(BinYelp);
      }
      if (crossed(bite.snap + .29f))
        mix.send(bite.slip ? Sob : Moan);
      if (animation > bite.snap)
        impact = expf(-9 * (animation - bite.snap));
    }
  } else {
    for (int i = 0; i < rescueCut.count; i++) {
      auto &pull = rescueCut.pulls[i];
      if (animation < pull.start)
        break;
      float u = smooth((animation - pull.start) / pull.len);
      front += (pull.front - front) * u;
      pulled += (pull.gap - pulled) * u;
      if (crossed(pull.start)) {
        constexpr Sound sounds[] = {
            Groan,   Crunch, Moan, Sob,   BinYelp, Moan, Whimper, Groan, Sob,
            BinYelp, Moan,   Tear, Groan, BinYelp, Sob,  Groan,   Fiber};
        mix.send(sounds[i]);
      }
    }
  }
  float force = clean ? .24f + impact : std::clamp(k * 1.6f, 0.f, 1.f);
  float gap =
      pose.scale *
      (clean ? .018f + .026f * impact +
                   .44f * easeOut((animation - duration) / .35f)
       : tear && !game.bin
           ? .07f * smooth((animation - .9f) / .5f) +
                 .17f * smooth((animation - 3.6f) / .85f) +
                 .24f * easeOut((animation - duration) / .25f)
           : (tear ? .25f * pulled : .08f * k + .04f * impact) + .35f * peel);
  if (clean) {
    float tau = fmodf(std::max(0.f, animation - .5f), Snips::interval);
    float pressure = tau >= .39f && tau < .59f   ? .038f
                     : tau >= .70f && tau < .85f ? .061f
                                                 : 0;
    tissue.pinch += (pressure - tissue.pinch) * (1 - expf(-18 * dt));
    tissue.wedge = tau >= .28f ? .026f : .0091f;
  }
  tissue.elapsed = animation;
  tissue.after = animation - duration;
  if (tear && !game.bin) {
    gap = pose.scale * tissue.gap();
    force = (animation < .9f    ? .5f + animation
             : animation < 3.6f ? 1.15f
                                : 1.6f) *
            (1 - smooth(tissue.after / .4f));
  }
  pose.x += sinf(animation * 51) * 1.3f * force;
  float lift = unit * 1.1f - .06f * pose.scale * impact;
  Mood face = k >= 1     ? face_agony
              : k < .25f ? face_strain
              : k < .8f  ? face_agony
                         : face_rolled;
  if (clean && k < 1) {
    float tau = fmodf(animation - .5f, Snips::interval);
    face = animation < .89f ? face_scared
           : tau < .92f     ? face_strain
           : tau < 1.47f    ? face_agony
                            : face_pain;
  }
  if (tear && !game.bin)
    face = animation < .9f     ? face_strain
           : animation < 1.25f ? face_agony
           : animation < 1.9f  ? face_pain
           : animation < 2.65f ? face_strain
           : animation < 2.95f ? face_agony
           : animation < 3.6f  ? face_pain
           : animation < 4.45f ? face_strain
           : animation < 5.5f  ? face_agony
                               : face_pain;
  if (game.bin)
    face = binFace == 0   ? (k < .35f  ? face_clench0
                             : k < .6f ? face_clench1
                                       : face_clench2)
           : binFace == 1 ? face_sob
                          : face_rollback;
  bool v = seam.axis == 1;
  bool backward = reverse && (tear || !v);
  float progress = tear ? front : bladeFrame.front;
  if (tear && !game.bin) {
    // Two resisted pulls and a final release.
    auto ramp = [&](float at, float len) {
      float a = std::clamp((animation - at) / len, 0.f, 1.f);
      return a * a * (3 - 2 * a);
    };
    progress =
        .38f * ramp(.88f, .04f) + .10f * ramp(.9f, 1) + .52f * ramp(1.9f, .75f);
  }
  auto along = [&](float amount) {
    float u = std::clamp(amount, 0.f, .99999f) * count;
    int index = int(u);
    float fraction = u - index;
    return backward ? runs[count - index - 1] + 1 - fraction
                    : runs[index] + fraction;
  };
  float normalized = along(progress) / (v ? p.h : p.w);
  float spread = progress >= .999f || k >= 1
                     ? 1.f
                     : (backward ? 1 - normalized : normalized);
  float after = animation - duration;
  float aftermath = duration + (game.bin ? .4f : 0);
  if (p.face && crossed(aftermath + 1.05f))
    mix.send(Sob);
  if (p.face && crossed(aftermath + 1.5f))
    mix.send(Groan);
  if (animation >= aftermath + 1.05f)
    face = game.bin ? face_rollback : face_rolled;
  bool showTool = !tear && after < .8f;
  Render::Shears shears{};
  if (showTool) {
    float dir = backward ? -1.f : 1.f;
    float retreat = 1.4f * std::pow(clamp01((after - .24f) / .5f), 2.f);
    float d =
        runs[0] + (backward ? span : 0) + dir * (bladeFrame.pivot - retreat);
    auto q = pose.at(v ? float(seam.k) : d, v ? d : float(seam.k));
    float lean = v ? (faceRect.x < seam.k ? .613117f : -.613117f) : 0.f;
    float angle = after > 0 ? .03f + .57f * smooth((after - .3f) / .3f)
                            : bladeFrame.angle;
    shears = {q.x / unit - sc * .16f * lean / .789992f,
              q.y / unit,
              lift / unit +
                  sc * (.18f + 1.05f * easeOut(after / .32f) + .35f * retreat),
              1.45f * sc * std::clamp(animation / .25f, .01f, 1.f) *
                  (1 - .5f * clamp01((after - .3f) / .5f)),
              angle,
              lean,
              dir,
              v,
              game.bin};
    r.scissors(view, shears, 0, progress, p.color);
  }
  // Delay recoil until the blades have cleared the last attached fibres.
  if (clean && after > 0 && !game.prefs.classic)
    gap = pose.scale * (.018f + .38f * easeOut(after / .38f) +
                        .23f * easeOut((after - .38f) / .22f));
  const float separationGap = gap;
  if (!game.prefs.classic)
    r.tissue = &tissue;
  // Pulse from the current bite and individual vessels, then let each
  // droplet keep its velocity as the camera and cut move independently.
  if (progress > .001f) {
    auto source = [&](float f, int dir) {
      float u = along(f), offset = dir * gap * .44f / pose.scale;
      auto q = pose.at(v ? seam.k + offset : u, v ? u : seam.k + offset);
      return Point{q.x / unit, q.y / unit};
    };
    float h = (lift + .24f * pose.scale) / unit;
    int hits = 0;
    if (clean) {
      for (int i = 0; i < snips.bites; i++) {
        float start = .5f + i * Snips::interval;
        if (crossed(start + .39f) || crossed(start + .70f))
          hits += 3;
        if (crossed(start + .92f))
          hits += 8;
      }
    } else if (tear && !game.bin) {
      if (crossed(.9f) || crossed(2.65f))
        hits = 9;
    } else if (!tear) {
      for (int i = 0; i < rescueCut.count; i++)
        if (crossed(rescueCut.bites[i].snap))
          hits += 7;
    } else
      for (int i = 0; i < rescueCut.count; i++)
        if (crossed(rescueCut.pulls[i].start))
          hits += 5;
    if (crossed(duration))
      hits += 16;
    if (hits) {
      auto q = source(progress, 0);
      fluid.burst(q.x, q.y, h, hits, .96f);
    }
    float rate = after > 0 ? 22.f : tear ? 12.f : 8.f;
    for (int j = int(old * rate); j < int(animation * rate); j++) {
      int dir = j % 2 ? 1 : -1;
      float u = progress * fluid.noise(.05f, .98f);
      auto q = source(u, dir);
      float pulse = (j % 5 == 0 ? 1.4f : .34f) * dir;
      fluid.add(q.x, q.y, h, v ? -pulse : fluid.noise(-.3f, .3f),
                v ? fluid.noise(-.3f, .3f) : -pulse, fluid.noise(-.35f, .48f),
                fluid.noise(.045f, .095f));
    }
  }
  blood(&view, false);
  r.introView = &view;
  r.piece(p, pose, face, time, seam, gap, lift, progress <= 0 ? 0 : spread,
          backward);
  r.tissue = nullptr;
  r.introView = nullptr;
  auto surfacePoint = [&](Point q) {
    return view.project(q.x / unit, q.y / unit,
                        (lift + .34f * pose.scale) / unit);
  };
  blood(&view, true);
  auto mouth = pose.at(faceRect.x, faceRect.y + faceRect.width * .21f);
  auto m = surfacePoint(mouth);
  if (game.bin && binFace == 0) {
    for (float hit : {.35f, .60f}) {
      float age = animation - hit * duration;
      if (age < 0 || age > .7f)
        continue;
      for (int j = 0; j < (hit > .5f ? 7 : 4); j++) {
        float x = m.x + age * 130 * sinf(j * 9 + 2),
              y = m.y - age * (85 + 14 * j) + 330 * age * age;
        r.tri({x - 3, y}, {x, y - 4}, {x + 4, y + 2}, paper);
        if (hit > .5f)
          r.oval(x + 3, y + 6, 2, 3, rgb(0xc41628));
      }
    }
  }
  if (showTool) {
    r.scissors(view, shears, 2, progress, p.color);
    r.scissors(view, shears, 1, progress, p.color);
  }
  header();
  r.label(40, 224, 514, 1.2f);
  if (after >= cutTail) {
    auto f = p.features();
    int index = target;
    auto oldCount = poses.size();
    if (!b.cut(index, seam)) {
      reset();
      return;
    }
    departureView = view;
    departure = poses;
    for (auto &a : departure) {
      a.x -= ox;
      a.y -= oy;
    }
    departure.resize(b.pieces.size());
    heights.assign(b.pieces.size(), .2f * unit);
    for (int i = 0; b.valid(i); i++) {
      auto &part = b.pieces[i];
      if (i != index && size_t(i) < oldCount)
        continue;
      float x = f.x - part.decal.x, y = f.y - part.decal.y;
      float side = part.wound.k <= 0 ? 1.f : -1.f;
      float sep = side * .5f * separationGap;
      if (!game.prefs.classic && !v && side > 0)
        sep += .55f * pose.scale;
      departure[i] = {pose.x + x * pose.scale + (v ? sep : 0),
                      pose.y + y * pose.scale + (v ? 0 : sep), pose.scale};
      heights[i] = lift;
    }
    auto earlier = std::move(reactions);
    reset();
    splitIndex = index;
    previousCount = int(oldCount);
    for (int i = 0; b.valid(i); ++i) {
      if (i == splitIndex || i >= previousCount)
        reactions[i].binStyle = game.bin ? binFace : -1;
      else if (size_t(i) < earlier.size())
        reactions[i] = earlier[i];
    }
    pulses[index] = {};
    returning = 0;
    shockUntil = time + 2.65f;
  }
}
void Session::bleed(int index, Pose pose, float lift, bool moving, float dt) {
  auto &p = game.board().pieces[index];
  if (!p.part || p.exposed.empty() || p.trash || dt <= 0 ||
      size_t(index) >= pulses.size())
    return;
  auto &clock = pulses[index];
  clock.age += dt;
  float scale = pose.scale / unit;
  float size = std::max(.7f, scale * 1.3f);
  bool vertical = p.wound.axis == 1;
  Point speed{};
  if (moving && clock.dragging) {
    speed.x = std::clamp((pose.x - clock.previous.x) / (unit * dt), -9.f, 9.f);
    speed.y = std::clamp((pose.y - clock.previous.y) / (unit * dt), -9.f, 9.f);
  }
  clock.previous = {pose.x, pose.y};
  clock.dragging = moving;
  const bool rack = !moving && !p.pos.valid() && index != held;
  auto emit = [&](float force) {
    auto cell = p.exposed[fluid.rng % p.exposed.size()];
    float along =
        rack || force > 0 ? vessel[p.color][0] : fluid.noise(.08f, .92f);
    auto q = pose.at(vertical ? p.wound.k : cell.x + along,
                     vertical ? cell.y + along : p.wound.k);
    float dir = (vertical ? cell.x : cell.y) < p.wound.k ? 1 : -1;
    float radial = force * fluid.noise(1.1f, 2.6f) * size * dir;
    float height = lift / unit + scale * (force > 0 ? .23f : .08f);
    fluid.add(
        q.x / unit, q.y / unit, height,
        speed.x * .27f + (vertical ? radial : 0) + fluid.noise(-.15f, .15f),
        speed.y * .27f + (vertical ? 0 : radial) + fluid.noise(-.15f, .15f),
        force > 0 ? force * fluid.noise(.35f, 1.3f) : -.2f,
        (rack ? .058f : fluid.noise(.07f, .11f)) * size);
  };
  if (clock.rackDrop(rack, dt))
    emit(0);
  if (rack) {
    clock.echo = -1;
    return;
  }
  clock.drip += dt * (.35f + 8 * expf(-clock.age / 10) * (moving ? 1.6f : 1));
  while (clock.drip >= 1) {
    clock.drip -= 1;
    emit(0);
  }
  float press =
      p.face ? std::max(.1f, expf(-clock.age / 7)) : expf(-clock.age / 2.6f);
  if (press < .04f)
    return;
  clock.beat -= dt;
  if (clock.beat <= 0) {
    clock.beat += 60 / (p.face ? 72 + 78 * expf(-clock.age / 6) : 96);
    for (int j = 0; j < (press > .45f ? 3 : 1); j++)
      emit(press);
    clock.echo = .15f;
  } else if (clock.echo > 0 && (clock.echo -= dt) <= 0)
    emit(.5f * press);
}

void Session::blood(const Render::IntroView *view, bool airborne) {
  auto projectWorld = [&](float x, float z, float h) {
    if (view)
      return view->project(x, z, h);
    return project(ox + x * unit, oy + z * unit, (h - .2f) * unit);
  };
  if (!airborne) {
    r.flush();
    for (int i = 0; i < fluid.spots; i++) {
      auto &p = fluid.pools[i];
      auto center = projectWorld(p.x, p.z, p.h);
      if (center.x < -70 || center.x > 1030 || center.y < 45 || center.y > 501)
        continue;
      float radius = 1.92f * p.r * (.38f + .62f * easeOut(p.age / .15f));
      float co = cosf(p.rotation), si = sinf(p.rotation);
      auto *v = static_cast<vita2d_texture_vertex *>(
          vita2d_pool_memalign(4 * sizeof(vita2d_texture_vertex), 8));
      if (!v)
        break;
      for (int j = 0; j < 4; j++) {
        float x = (j % 2 ? 1 : -1) * radius,
              z = (j / 2 ? 1 : -1) * radius * (p.variant >= 5 ? .69f : .91f);
        auto q =
            projectWorld(p.x + x * co - z * si, p.z + x * si + z * co, p.h);
        v[j] = {q.x, q.y, .5f, (128 * p.variant + .5f + 127 * (j % 2)) / 2048,
                (896.5f + 127 * (j / 2)) / 1024};
      }
      float dry = smooth(p.age / 12);
      vita2d_draw_array_textured(
          r.cuts, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, 4,
          RGBA8(int(182 - 78 * dry), 10, 24, int(227 - 92 * dry)));
      r.calls++;
    }
    return;
  }
  for (int j = 0; j < fluid.count; j++) {
    auto &d = fluid.drops[j];
    auto q = projectWorld(d.x, d.z, d.h);
    if (q.x < 0 || q.x > 960 || q.y < 62 || q.y > 482)
      continue;
    auto edge = projectWorld(d.x + d.r, d.z, d.h);
    float rad =
        std::max(.7f, (edge.x - q.x) * (1 + .07f * sinf(d.age * 38 + j)));
    float k = std::min(.018f, d.age);
    auto tail = projectWorld(d.x - k * d.vx, d.z - k * d.vz, d.h - k * d.vh);
    r.line(tail, q, rad * 1.1f, rgb(0x940518, 210));
    r.oval(q.x, q.y, rad, rad * 1.12f, rgb(0x720513));
    r.oval(q.x - rad * .08f, q.y - rad * .17f, rad * .86f, rad * .89f,
           rgb(0xe41526));
    if (rad > 1.3f)
      r.oval(q.x - rad * .29f, q.y - rad * .52f, rad * .29f, rad * .21f,
             rgb(0xffddd2, 220));
    particles++;
  }
}

void Session::drawStains(const Render::IntroView *view) {
  if (!game.bin) {
    int i = 0;
    for (auto &m : stains)
      r.stain(m.at, m.color, m.radius, i++,
              int(153 * (.62f + .38f * expf(-std::max(0, game.level - m.level) /
                                            8.f))),
              view);
  }
}
void Session::stain(Point at, int color, float size) {
  if (game.bin)
    return;
  for (auto &m : stains)
    if (m.color == color &&
        std::hypot(m.at.x - at.x, m.at.y - at.y) < (size + m.radius) * .85f) {
      m.radius =
          std::min(25.f, std::sqrt(m.radius * m.radius + size * size * .35f));
      m.level = game.level;
      return;
    }
  if (stains.size() >= 72)
    stains.erase(stains.begin());
  stains.push_back({at, size, color, game.level});
}
void Session::header() {
  r.rect(0, 0, 960, 57, paper);
  r.rect(0, 487, 960, 57, paper);
  r.rect(0, 56, 960, 1, rgb(0xeed6ba));
  r.rect(0, 487, 960, 1, rgb(0xeed6ba));
  r.flush();
  vita2d_draw_texture_scale(r.logo, 21, 15, .135f, .135f);
  vita2d_draw_texture_scale(r.title, 57, 14, .32f, .32f);
  r.rect(413, 10, 134, 37, rgb(0xffcd94), 18);
  r.rect(415, 11, 130, 33, rgb(0xffffff), 16);
  r.label(game.bin ? 12 : 33, 459, 28, .65f);
  char num[18];
  snprintf(num, sizeof num, "%d", game.number());
  r.text(511, 28, num, .8f);
}
namespace {
struct Camera {
  float x, y, z, ty, tz, fov;
};
constexpr Camera normal{4.592273f, 15.04458f, 9.880397f,
                        .383522f,  .359395f,  24},
    startView{0, 7.2f, 5.88f, 0, -24, 34};
Camera towerCam(float h) {
  return {0, h - .3f + 3.048f, -9.532f, h - .3f, -18, 34};
}
Render::IntroView camera(Camera from, Camera to, float t) {
  auto lerp = [&](float a, float b) { return a + (b - a) * t; };
  float y = lerp(from.y, to.y), z = lerp(from.z, to.z);
  float el = atan2f(y - lerp(from.ty, to.ty), z - lerp(from.tz, to.tz));
  return {lerp(from.x, to.x),
          y,
          z,
          sinf(el),
          cosf(el),
          215 / tanf(lerp(from.fov, to.fov) * .008726646f)};
}
} // namespace
Render::IntroView Session::cutView(Pose &pose, float focusX, float focusY,
                                   float span, float zoom) {
  auto &b = game.board();
  auto &p = b.pieces[target];
  float t = smooth(approach / .38f),
        sc = std::min(1.f, 3.7f / std::max(p.w, p.h));
  float d =
      std::clamp((std::max(p.w, p.h) * sc + 1.7f) * 2.5405f, 6.64f, 14.334f);
  float close = std::clamp(span * 2.47f, 3.846f, 13.985f);
  d += (close - d) * zoom;
  float tx = (focusX - p.w * .5f) * sc * zoom,
        tz = .7f + (focusY - p.h * .5f) * sc * zoom;
  float ty = 1.1f + .17f * sc;
  Camera base =
      game.bin ? Camera{2.9f, 17.196f, 6.14558f, .265f, -.694976f, 24} : normal;
  float si = game.bin ? .9271839f : .838671f,
        co = game.bin ? .3746066f : .544639f;
  auto view = camera(base, {tx, ty + d * si, tz + d * co, ty, tz, 24}, t);
  if (game.bin) {
    float scale =
        view.focal / ((view.z * view.co + (view.y - .2f) * view.si) * 55.3f);
    auto center = view.project(0, 0, .2f);
    r.mould(b, 1, scale, {center.x + 162 * scale, center.y - 36 * scale});
  } else
    floorView(view, true);
  drawStains(&view);
  r.introView = &view;
  for (int i = 0; b.valid(i); i++) {
    const auto &piece = b.pieces[i];
    if (i == target || piece.trash)
      continue;
    auto a = poses[i];
    a.x -= ox;
    a.y -= oy;
    // Include limbs and shadows when checking the projected bounds.
    float s = a.scale / unit;
    float lift = piece.pos.valid() ? .2f : 0;
    unsigned outside = 15;
    for (float x : {-.65f, piece.w + .65f})
      for (float z : {-.65f, piece.h + .65f})
        for (float h : {0.f, lift + .9f * s}) {
          auto q = view.project(a.x / unit + s * x, a.y / unit + s * z, h);
          outside &= (q.x < 0 ? 1u : q.x > 960 ? 2u : 0u) |
                     (q.y < 0 ? 4u : q.y > 544 ? 8u : 0u);
        }
    if (outside)
      continue;
    r.piece(piece, a, face_scared, time, {}, 0, lift * unit);
  }
  r.introView = nullptr;
  auto home = poses[target];
  float s = home.scale + (sc * unit - home.scale) * t;
  pose = {(home.x - ox) * (1 - t) - p.w * s * .5f * t,
          (home.y - oy) * (1 - t) + (.7f * unit - p.h * s * .5f) * t, s};
  return view;
}
// finishCut sends fragments home on a higher arc than the rearranging rack.
void Session::returnPieces(float dt) {
  float previousTime = returning;
  returning += dt;
  float u = smoother(returning / RackFlight::cameraTime);
  Camera dest =
      game.bin ? Camera{2.9f, 17.196f, 6.14558f, .265f, -.694976f, 24} : normal;
  auto view = camera(dest, dest, 1);
  auto approach = [&](float a, float b) { return a + (b - a) * u; };
  view.x = approach(departureView.x, view.x);
  view.z = approach(departureView.z, view.z);
  view.y = approach(departureView.y, view.y);
  auto &b = game.board();
  if (game.bin) {
    float size =
        view.focal / ((view.z * view.co + (view.y - .2f) * view.si) * 55.3f);
    auto c = view.project(0, 0, .2f);
    r.mould(b, 1, size, {c.x + 162 * size, c.y - 36 * size});
  } else {
    floorView(view, true);
    if (u > .985f)
      r.backdrop(b.n - 4, int(255 * smooth((u - .985f) / .015f)));
    drawStains(&view);
    auto loc = plane({814, 281}, unit);
    auto q = view.project((loc.x - ox) / unit, (loc.y - oy) / unit, 1.2f);
    if (q.x < 1150)
      r.trash(q.x, q.y, 0, time, rotten());
  }
  blood(&view, false);
  auto flight = [&](int i) {
    return RackFlight{i == splitIndex || i >= previousCount, returning};
  };
  // Once a piece lands, a fresh touch can pick it up during the camera return.
  if (event == Event::cancel)
    cancel();
  if (held < 0 && event == Event::press) {
    for (int i = int(b.pieces.size()) - 1; i >= 0; --i) {
      auto a = poses[i];
      if (!a.scale || b.pieces[i].trash ||
          (!b.pieces[i].pos.valid() && !flight(i).landed()))
        continue;
      auto hit = a.local(view.planeAt(cursor, .34f * a.scale));
      if (!has(b.pieces[i].cells, {int(floorf(hit.x)), int(floorf(hit.y))}))
        continue;
      held = i;
      selected = -1;
      drag = false;
      anchor = hit;
      origin = cursor;
      break;
    }
  }
  for (int i = 0; b.valid(i); ++i) {
    auto f = flight(i);
    if (f.fragment && b.pieces[i].face && f.landed() &&
        previousTime < f.duration())
      reactions[i].pain = f.painLeft() + dt;
  }
  updateReactions(dt);
  r.introView = &view;
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; b.valid(i); i++) {
      auto &p = b.pieces[i];
      auto f = flight(i);
      if (p.trash || held == i || f.fragment != bool(pass))
        continue;
      float t = f.travel();
      auto a = departure[i], d = poses[i];
      a.x += (d.x - ox - a.x) * t;
      a.y += (d.y - oy - a.y) * t;
      a.scale += (d.scale - a.scale) * t;
      float h = heights[i] + (.2f * unit - heights[i]) * t;
      if (!p.pos.valid())
        h += unit * f.arc();
      bleed(i, a, h, false, dt);
      auto limbs = reactions[i].limbs;
      if (!p.pos.valid() && !f.landed()) {
        limbs = {};
        limbs.flying = true;
      }
      Mood mood = p.part          ? injuredMood(i, f.fragment && !f.landed())
                  : p.pos.valid() ? face_proud
                  : game.bin      ? face_gloom
                                  : face_eager;
      r.piece(p, a, witnessMood(p, mood), time, {}, 0, h, 1, false,
              Render::Pass::All, &limbs);
    }
  if (held >= 0)
    drawHeld(dt, &view);
  r.introView = nullptr;
  blood(&view, true);
  header();
  if (returning >= RackFlight::cameraTime)
    returning = -1;
}
void Session::beginLevel(bool fromTower) {
  mix.stopEntranceSounds();
  reset();
  pulses.assign(poses.size(), {});
  if (!game.bin)
    for (int i = 0; i < fluid.spots; i++) {
      auto &m = fluid.pools[i];
      if (m.h >= .2f)
        stain(project(ox + unit * m.x, oy + unit * m.z, (m.h - .2f) * unit), 0,
              m.r * unit);
    }
  fluid.count = fluid.spots = 0;
  screen = game.bin ? S::Play : S::Intro;
  rising = fromTower;
  runners.clear();
  if (game.bin)
    return;
  runners.resize(poses.size());
  drawOrder.resize(poses.size());
  for (int i = 0; game.board().valid(i); i++)
    drawOrder[i] = i;
  for (int i = 0; game.board().valid(i); i++)
    runners[i].init(game.board().pieces[i], poses[i], rising ? .5f : 0.f);
}
void Session::floorView(const Render::IntroView &view, bool tray) {
  auto point = [&](float x, float z) { return view.project(x, z); };
  float eyeZ = view.z;
  r.rect(0, 0, 960, 544, rgb(0xe3f3ee));
  // Project rows of the original repeating floor texture through the moving
  // camera.
  for (int iz = -11; iz < 2; iz++) {
    float z = iz * 8.f;
    float depth = std::min(8.f, eyeZ - z);
    if (depth <= 0 || point(0, z).y > 487)
      continue;
    float slope = 215 / view.focal;
    float cutoff = eyeZ - view.y * (view.co - slope * view.si) /
                              (view.si + slope * view.co);
    depth = std::min(depth, cutoff - z);
    if (depth <= 0)
      continue;
    int span = std::min(12, 2 + int((eyeZ - z) / 10));
    int slices = eyeZ - z < 21 ? 20 : 4;
    int columns = eyeZ - z < 21 ? 4 : 1;
    // Batch the visible strips in a row before applying its fog.
    int first = -span, last = span;
    while (first <= last && point(8.f * (first + 1), z).x < 0)
      first++;
    while (last >= first && point(8.f * last, z).x > 960)
      last--;
    if (first > last)
      continue;
    r.flush();
    int count = 6 * columns * slices * (last - first + 1);
    auto *v = static_cast<vita2d_texture_vertex *>(
        vita2d_pool_memalign(count * sizeof(vita2d_texture_vertex), 8));
    if (!v)
      continue;
    int n = 0;
    for (int row = 0; row < slices; row++)
      for (int ix = first; ix <= last; ix++)
        for (int col = 0; col < columns; col++) {
          vita2d_texture_vertex quad[4];
          for (int j = 0; j < 4; j++) {
            float f = depth * (row + j / 2) / slices;
            float u = float(col + j % 2) / columns;
            auto q = point(8.f * (ix + u), z + f);
            quad[j] = {q.x, q.y, .5f, (.5f + 511 * u) / 1024,
                       (.5f + 511 * f / 8) / 1536};
          }
          for (int j : {0, 1, 2, 2, 1, 3})
            v[n++] = quad[j];
        }
    vita2d_draw_array_textured(r.material, SCE_GXM_PRIMITIVE_TRIANGLES, v, n,
                               0xffffffff);
    r.calls++;
    auto y = point(0, z).y;
    r.rect(0, y, 960, point(0, z + depth).y - y + 1,
           rgb(0xe3f3ee, int(std::clamp(-z * 3.f, 0.f, 245.f))));
  }
  if (screen == S::Intro && view.y > 14.94f) {
    // Blend only the empty floor. The tray keeps moving continuously above it.
    r.backdrop(4, int(255 * smooth((view.y - 14.94f) / (normal.y - 14.94f))));
  }
  if (tray)
    trayView(view);
}
void Session::trayView(const Render::IntroView &view) {
  if (view.z < 0 || view.project(0, -3.03f).y > 515 ||
      view.project(2.6f, 0).x < -40)
    return;
  int index = game.board().n - 4;
  r.flush();
  // Project the original tray-shadow plane separately. The close crop of the
  // lit tray below does not include the soft edges outside the wooden rails.
  constexpr int bands = 24;
  auto *shadow = static_cast<vita2d_texture_vertex *>(
      vita2d_pool_memalign((bands + 1) * 2 * sizeof(vita2d_texture_vertex), 8));
  if (shadow) {
    for (int i = 0; i <= bands; ++i) {
      float t = float(i) / bands;
      for (int j = 0; j < 2; ++j) {
        auto q = view.project(.12f + (j - .5f) * 6.36f,
                              .25f + (t - .5f) * 6.56f, .004f);
        shadow[2 * i + j] = {q.x, q.y, .5f, (1921.f + 126 * j) / 2048,
                             (769.f + 126 * t) / 1024};
      }
    }
    vita2d_draw_array_textured(r.cuts, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, shadow,
                               2 * (bands + 1), rgb(0x5a3618, 107));
    r.calls++;
  }
  // During arrival sample the lit tray through the same game camera
  // used by the static pass. Its edges meet exactly at the handoff.
  const bool arrival = screen == S::Intro;
  constexpr int rows = 24, cols = 6;
  auto *v = static_cast<vita2d_texture_vertex *>(
      vita2d_pool_memalign(rows * cols * 6 * sizeof(vita2d_texture_vertex), 8));
  if (!v)
    return;
  int n = 0;
  auto ref = camera(normal, normal, 1);
  for (int i = 0; i < rows; i++)
    for (int k = 0; k < cols; k++) {
      vita2d_texture_vertex quad[4];
      for (int j = 0; j < 4; j++) {
        float x = (float(k + j % 2) / cols - .5f) * 4.85f,
              z = (float(i + j / 2) / rows - .5f) * 4.85f;
        auto q = view.project(x, z, .2f);
        auto tex = ref.project(x, z, .2f);
        float u = arrival ? 960 * (index % 2) + tex.x
                          : index * 480 + 240 + 479 * x / 5.2f;
        float w =
            arrival ? 430 * (index / 2) + tex.y - 57 : 1530 + 479 * z / 5.2f;
        quad[j] = {q.x, q.y, .5f, u / 1920, w / 1770};
      }
      for (int j : {0, 1, 2, 2, 1, 3})
        v[n++] = quad[j];
    }
  vita2d_draw_array_textured(r.stage, SCE_GXM_PRIMITIVE_TRIANGLES, v, n,
                             0xffffffff);
  r.calls++;
  // Cross-fade only the final subpixel of camera travel to account for the
  // colour conversion and filtering of the baked floor and its shadow.
  if (arrival && view.y > normal.y - .012f)
    r.backdrop(index, int(255 * smooth(1 - (normal.y - view.y) / .012f)));
}
void Session::slab(const Render::IntroView &v, float z, float y, float width,
                   float height, Color color) {
  float h = width * .5f;
  auto a = v.project(-h, z - h, y + height),
       b = v.project(h, z - h, y + height), c = v.project(h, z + h, y + height),
       d = v.project(-h, z + h, y + height);
  if (a.y > 550 || v.project(0, z + h, y).y < 0)
    return;
  if (v.x > h)
    r.surface(b, c, v.project(h, z + h, y), v.project(h, z - h, y),
              shade(color, .74f));
  r.surface(d, c, v.project(h, z + h, y), v.project(-h, z + h, y),
            shade(color, .67f));
  if (v.y > y + height)
    r.surface(a, b, c, d, color);
}
void Session::stackBoard(const Render::IntroView &v, const Board &b, float z,
                         float y) {
  slab(v, z, y, 4.16f, .1f, rgb(0xd38c44));
  float cs = 4.f / b.n;
  r.introView = &v;
  Limbs towerArms{1, 0};
  for (auto pass : {Render::Pass::Sides, Render::Pass::Tops})
    for (auto &p : b.pieces)
      if (p.pos.valid()) {
        towerArms.gesture = p.part ? Gesture::Half : Gesture::Cheer;
        r.piece(p,
                {(-2 + p.pos.x * cs) * unit, (z - 2 + p.pos.y * cs) * unit,
                 cs * unit},
                p.part ? face_bitter : face_proud, time, {}, 0,
                (y + .10f - .02f * cs) * unit, 1, false, pass, &towerArms);
      }
  r.introView = nullptr;
}
void Session::drawTower(const Render::IntroView &v) {
  auto &tower = game.tower;
  slab(v, -18, 0, 5.3f, .18f, rgb(0x995525));
  slab(v, -18, .18f, 4.8f, .16f, rgb(0xe69747));
  float y = .34f;
  for (auto &layer : tower.layers) {
    if (v.project(0, -16, y).y < 0)
      break;
    if (&layer == &tower.layers.back()) {
      stackBoard(v, tower.top, -18, y);
      break;
    }
    float next = y + layer.height();
    if (v.project(0, -20, next).y < 544) {
      slab(v, -18, y, 4.16f, .1f, rgb(0xd38c44));
      for (int side = 0; side < (v.x > 2 ? 2 : 1); side++) {
        for (int i = 0; i < layer.n; i++) {
          auto at = [&](int j, float h) {
            float u = -2 + j * 4.f / layer.n;
            return side ? v.project(2, -18 + u, h) : v.project(u, -16, h);
          };
          int k = (side ? 3 : 1) * layer.n + i;
          auto c = shade(hue(layer.edge[k] % 16), side ? .68f : .78f);
          r.surface(at(i, y + .1f), at(i + 1, y + .1f), at(i + 1, next),
                    at(i, next), c);
          if (i && layer.edge[k] != layer.edge[k - 1])
            r.line(at(i, y + .1f), at(i, next), 1, rgb(0x492c21, 118));
        }
      }
    }
    y = next;
  }
}
void Session::lift(float dt) {
  auto &b = game.board();
  float top = game.tower.height, cs = 4.f / b.n;
  float dur = std::clamp(1.5f + (top - .34f) * .03f, 1.5f, 2.8f);
  float old = transition, t = transition += dt;
  if (old < .5f && t >= .5f)
    mix.send(Whoosh);
  float land = t - .5f - dur, k = smoother((t - .5f) / dur), a = 1 - k;
  float h = .1f + .02f * cs + .8f * easeOut(t / .5f);
  float y = a * a * h + 2 * k * a * (std::max(h, top + .3f) + 3.4f) +
            k * k * (top + .3f);
  if (land > 0)
    y = top + .3f * (1 - clamp01(land / .14f) * clamp01(land / .14f));
  auto v = camera(normal, towerCam(top + .104f + 1.28f / b.n),
                  smoother(t / (dur + .55f)));
  floorView(v, true);
  drawStains(&v);
  drawTower(v);
  auto plate = v;
  float sway = sinf(3.14159265f * clamp01((t - .5f) / dur));
  plate.pivotZ = -18 * k;
  plate.pivotY = y;
  plate.rollCos = cosf(.07f * sway);
  plate.rollSin = sinf(.07f * sway);
  plate.pitchCos = cosf(-.05f * sway);
  plate.pitchSin = sinf(-.05f * sway);
  stackBoard(plate, b, -18 * k, y);
  if (land >= .14f && land - dt < .14f)
    mix.send(Drop);
  if (land > .14f && land < .75f)
    for (int j = 0; j < 24; j++) {
      float u = (land - .14f) / .61f;
      auto q = v.project((j % 2 ? 1 : -1) * (2 + u * cosf(7 * j)),
                         -18 + (j % 4 < 2 ? 2 : -2) + u * sinf(j * 7),
                         top + .32f * sinf(u * 3.14f));
      r.oval(q.x, q.y, 2 + u * 5, 2 + u * 4, rgb(0xffedce, int(166 * (1 - u))));
      particles++;
    }
  header();
  if (land >= 1 && game.next())
    beginLevel(true);
}
void Session::intro(float dt) {
  float t = transition += dt;
  if (event == Event::press) {
    mix.stopEntranceSounds();
    screen = S::Play;
    transition = 0;
    event = Event::idle;
    pad.buttons &= ~vita::Confirm;
    play(0);
    return;
  }
  float a = smoother((t - (rising ? 1.75f : .75f)) / 3.55f);
  auto view = rising && t < 1.5f ? camera(towerCam(game.tower.height),
                                          startView, smoother(t / 1.5f))
                                 : camera(startView, normal, a);
  if (a < 1)
    floorView(view, true);
  if (a >= 1)
    r.backdrop(game.board().n - 4);
  drawStains(a < 1 ? &view : nullptr);
  bool done = a >= 1;
  for (auto &run : runners) {
    float prev = run.phase, skid = run.skid;
    run.update(t, dt);
    float fall = t - run.start - run.trip;
    if (fall >= 0 && fall < dt)
      mix.send(Trip);
    if (fall >= .42f && fall < .42f + dt)
      mix.send(Bonk);
    if (skid < 0 && run.skid >= 0)
      mix.send(Skid);
    if (run.skid < 0 && (fall < 0 || fall >= .72f) &&
        int(run.phase / 3.141593f) != int(prev / 3.141593f))
      mix.send(Step);
    if (run.pant < .9f)
      done = false;
    float decay = expf(-dt * 2.5f);
    run.offset = {run.offset.x * decay, run.offset.y * decay};
  }
  for (size_t i = 0; i < runners.size(); i++)
    for (size_t j = 0; j < i; j++) {
      auto &u = runners[i], &v = runners[j];
      if (u.skid >= 0 || v.skid >= 0 || t < u.start || t < v.start)
        continue;
      Point d{u.pos.x + u.offset.x - v.pos.x - v.offset.x,
              u.pos.y + u.offset.y - v.pos.y - v.offset.y};
      float len = hypotf(d.x, d.y), reach = .92f * (u.radius + v.radius);
      if (len < .001f || len >= reach)
        continue;
      float push = std::min(.5f * (reach - len), dt * 3.f) / len;
      u.offset.x += push * d.x;
      v.offset.x -= push * d.x;
      u.offset.y += push * d.y * .4f;
      v.offset.y -= push * d.y * .4f;
    }
  auto depth = [&](int i) {
    auto &run = runners[i];
    return run.pos.y + run.offset.y * (1 - easeOut(run.skid / .5f));
  };
  std::sort(drawOrder.begin(), drawOrder.end(),
            [&](int i, int j) { return depth(i) < depth(j); });
  auto draw = [&](bool far) {
    for (int i : drawOrder) {
      auto &p = game.board().pieces[i];
      auto &run = runners[i];
      float scale = poses[i].scale / unit, weight = 1 - easeOut(run.skid / .5f);
      float x = run.pos.x + run.offset.x * weight,
            z = run.pos.y + run.offset.y * weight;
      if ((z < -18) != far || z >= view.z)
        continue;
      auto q = view.project(x, z);
      if (q.y > 630 || q.x < -140 || q.x > 1100)
        continue;
      float fall = t - run.start - run.trip;
      Mood m = run.pant >= 0              ? face_pant
               : run.skid >= 0            ? face_startle
               : fall >= 0 && fall < .72f ? face_fall
                                          : face_run;
      r.introView = &view;
      r.runner = &run;
      r.piece(p,
              {(x - p.w * scale * .5f) * unit, (z - p.h * scale * .5f) * unit,
               scale * unit},
              m, time, {}, 0,
              (.2f * a + scale * std::max(run.hop, run.clearance(p))) * unit);
      r.runner = nullptr;
      r.introView = nullptr;
      if (t > run.start && run.pant < 0)
        for (int j = 0; j < 6; j++) {
          float u = fmodf(t * 3 + j * .167f, 1);
          auto dot =
              view.project(x + .46f * cosf(j * 7) * u, z - u * .85f, .2f * u);
          float rad = (1 - u) * view.focal * .065f / std::max(3.f, view.z - z);
          r.oval(dot.x, dot.y, rad, rad, rgb(0xfff3d9, 133));
          particles++;
        }
    }
  };
  draw(true);
  drawTower(view);
  draw(false);
  auto loc = plane({814, 281}, unit);
  auto anchor = view.project((loc.x - ox) / unit, (loc.y - oy) / unit, 1.2f);
  if (anchor.x < 1200 && anchor.y < 750) {
    auto edge =
        view.project((loc.x - ox) / unit + 1, (loc.y - oy) / unit, 1.2f);
    r.trash(anchor.x, anchor.y, 0, time, rotten(),
            (edge.x - anchor.x) / (project(loc.x + unit, loc.y, unit).x - 814));
  }
  header();
  if (done) {
    screen = S::Play;
    transition = 0;
  }
}
void Session::enterBin() {
  fluid.count = fluid.spots = 0;
  cancel();
  hint = -1;
  binTap = false;
  screen = S::DiveIn;
  transition = 0;
  mix.send(Whoosh);
}
namespace {
constexpr float binDiveTime = 2.48f;
constexpr float binApproachTime = 1.6f;
constexpr float binFrameRate = 30.f;
template <size_t N>
Render::IntroView binView(Render &r, const float (&poses)[N][6], float time,
                          bool inside) {
  float frame = std::clamp(time * binFrameRate, 0.f, float(N - 1));
  size_t i = size_t(frame), next = std::min(N - 1, i + 1);
  float k = frame - i;
  auto sample = [&](int component) {
    return poses[i][component] + k * (poses[next][component] - poses[i][component]);
  };
  r.binScenery(inside, frame, int(N - 1));
  return {sample(0), sample(1), sample(2), sample(3), sample(4), sample(5)};
}
} // namespace

void Session::descend(float dt) {
  float old = transition, t = transition += dt;
  if (old < .25f && t >= .25f)
    mix.send(Motor);
  if (old < binApproachTime && t >= binApproachTime)
    mix.send(Dive);
  r.flush();
  vita2d_set_clip_rectangle(0, 57, 960, 487);
  vita2d_enable_clipping();
  if (t < binDiveTime) {
    auto view = binView(r, bin_exterior, t, false);
    trayView(view);
    drawStains(&view);
    r.introView = &view;
    if (t < 2.36f)
      for (int i = 0; game.board().valid(i); ++i) {
        const auto &p = game.board().pieces[i];
        if (p.trash)
          continue;
        auto a = poses[i];
        a.x -= ox;
        a.y -= oy;
        auto center = view.project((a.x + .5f * p.w * a.scale) / unit,
                                   (a.y + .5f * p.h * a.scale) / unit);
        if (center.x < -105 || center.x > 1065 ||
            center.y < -75 || center.y > 595)
          continue;
        r.piece(p, a, face_watch, time, {}, 0, p.pos.valid() ? .2f * unit : 0,
                1, false, Render::Pass::All, &reactions[i].limbs);
      }
    r.introView = nullptr;
    if (t > .55f && t < 2.36f)
      r.binForeground(t * binFrameRate);
    r.rect(0, 57, 960, 430,
           rgb(0x8d979d, int(255 * smooth((t - 2.1f) / .3f))));
  } else {
    if (!game.bin) {
      if (!game.boards[1].n) {
        if (!game.start(game.binFrontier, true)) {
          r.flush();
          vita2d_disable_clipping();
          screen = S::Play;
          return;
        }
      } else {
        game.bin = true;
      }
      reset();
      transition = t;
      r.binNumber = game.binLevel;
      save();
      mix.send(Land);
    }
    float age = t - binDiveTime;
    auto view = binView(r, bin_interior, age, true);
    // Finish on the full-resolution play background before releasing input.
    if (age > 1.74f) {
      r.flush();
      vita2d_draw_texture_tint_part_scale(
          r.rescue, 0, 57, 0, 0, 960, 430, 1, 1,
          rgb(0xffffff, int(255 * smooth((age - 1.74f) / .36f))));
      r.calls++;
    }
    r.mouldArrival(game.board(), view);
    float walk = std::max(0.f, age - 1.04f);
    float left = std::max(0.f, 3.55f - 1.35f * walk);
    if (left > .28f && walk > 0 &&
        int(walk * 8 / 3.141593f) != int((walk - dt) * 8 / 3.141593f))
      mix.send(Step);
    r.introView = &view;
    for (int i = 0; game.board().valid(i); ++i) {
      const auto &p = game.board().pieces[i];
      if (p.trash)
        continue;
      auto a = poses[i];
      float travel = p.pos.valid() ? 0 : left;
      a.x += travel * unit - ox;
      a.y -= oy;
      auto center = view.project((a.x + .5f * p.w * a.scale) / unit,
                                 (a.y + .5f * p.h * a.scale) / unit);
      if (center.x < -65 || center.x > 1025)
        continue;
      Runner move;
      move.phase = walk * 8;
      float walking = smooth(walk / .18f) * smooth(travel / .4f);
      move.heading = -.18f * walking;
      move.roll = .028f * walking * sinf(move.phase);
      move.skid = walking > 0 ? -1 : 1;
      r.runner = &move;
      Mood mood = p.part ? face_hurt : face_gloom;
      r.piece(p, a, mood, time, {}, 0,
              p.pos.valid() ? .2f * unit : 0.f, 1, false, Render::Pass::All,
              &reactions[i].limbs);
      r.runner = nullptr;
    }
    r.introView = nullptr;
    r.rect(0, 57, 960, 430, rgb(0x8d979d, int(255 * (1 - smooth(age / .5f)))));
    if (left <= 0) {
      mix.stopEntranceSounds();
      screen = S::Play;
      transition = 0;
    }
  }
  r.flush();
  vita2d_disable_clipping();
  header();
}
bool Session::overBin() const {
  return !game.bin && cursor.x > 715 && cursor.x < 928 && cursor.y > 200 &&
         cursor.y < 451;
}
Mood Session::injuredMood(int index, bool rolled) const {
  const auto &reaction = reactions[index];
  const auto &piece = game.board().pieces[index];
  if (!game.bin) {
    if (rolled)
      return face_rolled;
    if (reaction.pain > 0)
      return face_pain;
    return piece.pos.valid() ? face_bitter : face_hurt;
  }
  if (rolled || (reaction.pain > 0 && reaction.binStyle == 2 &&
                 sinf(time * .7f + piece.id) > .2f))
    return fmodf(time * 7.3f + piece.id * 3, 4) < .55f ? face_rollback2
                                                       : face_rollback;
  if (reaction.pain > 0)
    return reaction.binStyle == 0 ? face_clench2 : face_sob;
  return face_sniff;
}
Mood Session::witnessMood(const Piece &p, Mood neutral) const {
  float left = shockUntil - time;
  if (p.part || left <= 0)
    return neutral;
  return left > 1.65f ? face_shock
                      : (p.id % 3 == 0 ? face_startle : face_scared);
}
void Session::updateReactions(float dt) {
  auto &b = game.board();
  reactions.resize(b.pieces.size());
  for (int i = 0; b.valid(i); ++i) {
    const auto &p = b.pieces[i];
    auto &reaction = reactions[i];
    if (reaction.advance(dt, i != held && p.part && p.face && p.pos.valid())) {
      reaction.wince = fluid.noise(4, 8);
      mix.send(Sob, .5f);
    }
    if (!padMode && i == held && !drag && distance(cursor, origin) >= 7)
      liftHeld();
    reaction.limbs.animate(dt, p.pos.valid(), celebration > 0,
                           i == held && drag, p.part, !game.bin && b.full(),
                           game.bin);
    if (!p.pos.valid() && p.part && p.face && !(i == held && drag))
      reaction.limbs.rack(time + p.id, held >= 0 && drag, game.bin);
  }
}
void Session::liftHeld() {
  auto &b = game.board();
  auto &p = b.pieces[held];
  drag = true;
  bool injured = p.part && p.face && (game.bin || !b.full());
  reactions[held].lift(injured, plane(origin, .34f * poses[held].scale));
  mix.send(Lift);
  if (injured)
    mix.send(Sob, .7f);
  else if (!game.bin && b.full() && p.face)
    mix.send(Whimper);
}
void Session::drawHeld(float dt, const Render::IntroView *view) {
  auto &b = game.board();
  auto board = boardPose(b);
  float boundary = game.bin ? 466 : 383;
  if (held >= 0) {
    auto &p = b.pieces[held];
    float home = poses[held].scale;
    if (p.pos.valid())
      for (int i = 0; b.valid(i); i++)
        if (!b.pieces[i].pos.valid() && !b.pieces[i].trash) {
          home = poses[i].scale;
          break;
        }
    bool onGrid = padMode && !view;
    float scale = onGrid ? board.scale
                        : drag ? carriedScale(b, cursor, home) : poses[held].scale;
    float lift = drag ? unit * (onGrid || cursor.x < boundary ? .55f : .5f) : 0;
    float surface = .34f * scale + lift;
    Point world =
        view ? view->planeAt(cursor, surface) : plane(cursor, surface);
    Pose a{world.x - anchor.x * scale, world.y - anchor.y * scale, scale};
    Cell snap{int(std::round((a.x - board.x) / board.scale)),
              int(std::round((a.y - board.y) / board.scale))};
    if (onGrid) {
      snap = grid;
      auto at = board.at(snap.x, snap.y);
      a = {at.x, at.y, board.scale};
      world = a.at(anchor.x, anchor.y);
    }
    bool fit = b.fits(held, snap);
    if (p.part)
      bleed(held, {a.x - ox, a.y - oy, a.scale}, lift + .2f * unit, drag, dt);
    if ((fit || onGrid) && !view)
      marker({board.x + snap.x * board.scale, board.y + snap.y * board.scale,
              board.scale},
             p, rgb(fit ? 0x318643 : 0xd04332));
    auto &reaction = reactions[held];
    if (drag)
      reaction.follow(world, dt);
    Mood mood;
    if (!game.bin && b.full())
      mood = !onGrid && overBin() ? face_beg : face_scared;
    else if (p.part)
      mood = injuredMood(held);
    else if (game.bin)
      mood = face_gloom;
    else
      mood = drag ? face_cheer : p.pos.valid() ? face_proud : face_eager;
    Pose draw = a;
    if (view) {
      draw.x -= ox;
      draw.y -= oy;
    }
    r.piece(p, draw, mood, time, {}, 0, lift + (view ? .2f * unit : 0), 1,
            false, Render::Pass::All, &reaction.limbs);
    if (event == Event::release) {
      bool wasFull = b.full();
      if (!drag) {
        selected = held;
        held = -1;
        return;
      }
      if (!onGrid && overBin() && b.discard(held)) {
        toss(b.pieces[held], a, lift);
      } else if ((onGrid || cursor.x < boundary) && fit) {
        if (b.put(held, snap)) {
          if (onGrid)
            focusPiece = -1;
          mix.send(Place);
          if (p.part && p.face)
            reaction.place(fluid.noise(3, 6));
          for (auto c : p.exposed) {
            auto pt = board.at(snap.x + c.x + .5f, snap.y + c.y + .5f);
            if (p.wound.axis == 1)
              pt.x = board.x + (snap.x + p.wound.k) * board.scale;
            else
              pt.y = board.y + (snap.y + p.wound.k) * board.scale;
            auto at = project(pt.x, pt.y);
            stain(at, p.color, 10);
            for (int j = 0; j < 7; j++)
              stain({at.x + 19 * cosf(j * 7), at.y + 13 * sinf(j * 7)}, p.color,
                    3 + (j % 3));
          }
        }
      } else if (cursor.x >= boundary && p.pos.valid()) {
        b.put(held, {});
        mix.send(Tap);
      } else if (drag) {
        notify(overBin() ? 23 : 21);
        mix.send(Wrong);
      }
      held = -1;
      drag = false;
      placed(wasFull);
    }
  }
}
void Session::startCut(const Piece &p) {
  animation = .0001f;
  tear = std::rand() < RAND_MAX / 2;
  binFace = std::rand() % 3;
  int lo = 7, hi = 0;
  for (auto c : p.cells) {
    bool vertical = seam.axis == 1;
    if ((vertical ? c.x : c.y) != seam.k ||
        !has(p.cells, c - (vertical ? Cell{1, 0} : Cell{0, 1})))
      continue;
    int i = vertical ? c.y : c.x;
    lo = std::min(i, lo);
    hi = std::max(i + 1, hi);
  }
  tissue.init(lo, hi, game.bin, !tear,
              game.number() * 167u + target * 13u + seam.k);

  const float mainDuration = tear ? 4.45f : Snips(hi - lo).duration();
  const float mainTail = tear ? 1.8f : 2.f;
  duration = game.bin ? rescueCut.init(hi - lo, tear) : mainDuration;
  cutTail = game.bin ? 2.4f : mainTail;
  // Match the total close-up time while keeping each version's cue timings.
  cutRate = 1.1f * (duration + cutTail) / (mainDuration + mainTail);
  if (tear)
    mix.send(Tear);
  mix.send(tear ? Groan : game.bin ? Rusty : Open);
}
void Session::controllerHelp(bool cutting) {
  enum class Icon { Cross, Circle, Square, Triangle, Directions, Shoulder };
  constexpr float y = 514, width = 136;
  float x = 26;
  auto chip = [&](Icon icon, PadLabel label) {
    Color edge = rgb(0xecd2ac), fill = rgb(0xfff8e9),
          cap = rgb(0xfaead0), glyph = rgb(0x69472d);
    r.rect(x, y - 12, width, 26, edge, 9);
    r.rect(x + 1, y - 13, width - 2, 25, fill, 8);
    float k = x + 17;
    r.rect(k - 10, y - 10, 20, 20, cap, 5);
    switch (icon) {
      case Icon::Cross:
        r.line({k - 3.5f, y - 3.5f}, {k + 3.5f, y + 3.5f}, 1.8f, glyph);
        r.line({k + 3.5f, y - 3.5f}, {k - 3.5f, y + 3.5f}, 1.8f, glyph);
        break;
      case Icon::Circle:
        r.oval(k, y, 4.7f, 4.7f, glyph);
        r.oval(k, y, 3.1f, 3.1f, cap);
        break;
      case Icon::Square:
        r.rect(k - 4.4f, y - 4.4f, 8.8f, 8.8f, glyph, 1);
        r.rect(k - 2.8f, y - 2.8f, 5.6f, 5.6f, cap);
        break;
      case Icon::Triangle:
        r.line({k, y - 4.6f}, {k + 4.6f, y + 3.8f}, 1.5f, glyph);
        r.line({k + 4.6f, y + 3.8f}, {k - 4.6f, y + 3.8f}, 1.5f, glyph);
        r.line({k - 4.6f, y + 3.8f}, {k, y - 4.6f}, 1.5f, glyph);
        break;
      case Icon::Directions:
        r.rect(k - 6, y - 2.1f, 12, 4.2f, glyph, 1);
        r.rect(k - 2.1f, y - 6, 4.2f, 12, glyph, 1);
        break;
      case Icon::Shoulder:
        r.line({k - 2.5f, y - 4.5f}, {k - 2.5f, y + 4}, 1.8f, glyph);
        r.line({k - 2.5f, y + 4}, {k + 3.5f, y + 4}, 1.8f, glyph);
        break;
    }
    r.label(int(label), x + 81, y - .5f, .94f, 108);
    x += width + 8;
  };
  auto &b = game.board();
  if (cutting) {
    chip(Icon::Directions, PadLabel::CutLine);
    chip(Icon::Cross, PadLabel::Cut);
    chip(Icon::Circle, PadLabel::Back);
  } else if (held >= 0) {
    chip(Icon::Directions, PadLabel::Move);
    chip(Icon::Cross, PadLabel::Place);
    chip(Icon::Circle, PadLabel::Cancel);
    if (b.pieces[held].pos.valid())
      chip(Icon::Square, PadLabel::ToRack);
  } else if (!game.bin && b.full()) {
    chip(Icon::Cross, PadLabel::Discard);
  } else {
    chip(Icon::Cross, PadLabel::PickUp);
    if (b.cuts > 0 && !b.full())
      chip(Icon::Square, PadLabel::Cut);
    chip(Icon::Triangle, PadLabel::Hint);
    if (!b.undo.empty())
      chip(Icon::Shoulder, PadLabel::Undo);
  }
}
void Session::moveCutLine(const Piece &p) {
  auto step = vita::directionVector(pad.direction);
  int axis = step.x ? 1 : step.y ? 2 : padSeam.axis;
  auto find = [&](int a, int preferred, int direction) {
    int span = a == 1 ? p.w : p.h;
    Seam best;
    int distance = INT32_MAX;
    for (int k = 1; k < span; ++k) {
      if ((direction > 0 && k <= preferred) || (direction < 0 && k >= preferred))
        continue;
      auto candidate = a == 1 ? p.stroke(k, 0, k, p.h)
                              : p.stroke(0, k, p.w, k);
      if (candidate.axis && std::abs(k - preferred) < distance) {
        best = candidate;
        distance = std::abs(k - preferred);
      }
    }
    return best;
  };
  if (!axis) {
    if (hint == target && advice.cut.axis)
      padSeam = advice.cut;
    else {
      padSeam = find(1, p.w / 2, 0);
      if (!padSeam.axis)
        padSeam = find(2, p.h / 2, 0);
    }
    return;
  }
  if (pad.direction == vita::Direction::none)
    return;
  bool same = axis == padSeam.axis;
  int preferred = same ? padSeam.k : (axis == 1 ? p.w : p.h) / 2;
  auto next = find(axis, preferred, same ? int(step.x + step.y) : 0);
  if (next.axis)
    padSeam = next;
}
bool Session::playPad() {
  using namespace vita;
  if (!padMode)
    return false;
  auto &b = game.board();
  auto keys = pad.buttons;
  if (keys & Back) {
    if (held >= 0 || target >= 0 || tool)
      cancel();
    else {
      resumeScreen = Screen::Play;
      screen = Screen::Pause;
      return true;
    }
    return false;
  }
  if (target >= 0) {
    auto &piece = b.pieces[target];
    moveCutLine(piece);
    if ((keys & Confirm) && approach >= .38f && padSeam.axis) {
      seam = padSeam;
      reverse = false;
      startCut(piece);
      return true;
    }
    return false;
  }
  if (held >= 0) {
    const auto &piece = b.pieces[held];
    auto step = directionVector(pad.direction);
    grid.x = std::clamp(grid.x + int(step.x), 0, std::max(0, b.n - piece.w));
    grid.y = std::clamp(grid.y + int(step.y), 0, std::max(0, b.n - piece.h));
    if (keys & Confirm) {
      if (b.fits(held, grid))
        event = Event::release;
      else {
        notify(21);
        mix.send(Wrong);
      }
    } else if ((keys & Cut) && piece.pos.valid() && b.put(held, {})) {
      held = -1;
      drag = false;
      mix.send(Undo);
      poses = layout(b);
    }
    return false;
  }
  auto available = [&](int i) {
    return b.valid(i) && !b.pieces[i].trash && poses[i].scale > 0;
  };
  auto center = [&](int i) {
    const auto &p = b.pieces[i];
    auto a = poses[i];
    auto pt = a.at(p.w * .5f, p.h * .5f);
    return project(pt.x, pt.y, a.scale * .34f);
  };
  if (!available(focusPiece)) {
    focusPiece = -1;
    for (int i = 0; b.valid(i); ++i)
      if (available(i) && (focusPiece < 0 || !b.pieces[i].pos.valid())) {
        focusPiece = i;
        if (!b.pieces[i].pos.valid())
          break;
      }
  } else if (pad.direction != Direction::none) {
    Point from = center(focusPiece);
    float best = INFINITY;
    for (int i = 0; b.valid(i); ++i)
      if (available(i)) {
        float score = focusScore(from, center(i), pad.direction);
        if (score < best) {
          best = score;
          focusPiece = i;
        }
      }
  }
  if (keys & Hint)
    hintAction();
  if (keys & vita::Undo) {
    hint = -1;
    mix.send(b.back() ? bp::Undo : Wrong);
    poses = layout(b);
    return false;
  }
  if (!available(focusPiece))
    return false;
  auto &piece = b.pieces[focusPiece];
  if (keys & Cut) {
    if (b.cuts > 0 && !b.full() && piece.cuttable && !piece.pos.valid()) {
      target = focusPiece;
      tool = true;
      approach = 0;
      padSeam = {};
      noticeLeft = 0;
      mix.send(Whimper);
    } else
      mix.send(Wrong);
    return false;
  }
  if (!(keys & Confirm))
    return false;
  if (!game.bin && b.full() && b.discard(focusPiece)) {
    toss(piece, poses[focusPiece], 0);
    focusPiece = -1;
    placed(true);
    return false;
  }
  held = focusPiece;
  origin = center(held);
  anchor = {piece.w * .5f, piece.h * .5f};
  grid = piece.pos.valid() ? piece.pos
                           : Cell{std::max(0, b.n - piece.w), 0};
  selected = -1;
  hint = -1;
  liftHeld();
  return false;
}
void Session::placeSelected(const Pose &board, float boundary) {
  auto &b = game.board();
  auto &piece = b.pieces[selected];
  auto local = board.local(plane(cursor, .34f * board.scale));
  bool wasFull = b.full();
  if (overBin() && b.discard(selected)) {
    toss(b.pieces[selected], poses[selected], 0);
    selected = -1;
    placed(wasFull);
    return;
  }
  if (cursor.x < boundary) {
    int score = INT32_MAX;
    Cell best;
    Cell cell{int(floorf(local.x)), int(floorf(local.y))};
    for (auto c : piece.cells) {
      Cell at = cell - c;
      if (!b.fits(selected, at))
        continue;
      int cost =
          std::abs(c.x * 2 + 1 - piece.w) + std::abs(c.y * 2 + 1 - piece.h);
      if (at == (hint == selected ? advice.goal : piece.goal))
        cost = -1;
      if (cost < score) {
        score = cost;
        best = at;
      }
    }
    if (best.valid() && b.put(selected, best)) {
      mix.send(Place);
      if (piece.part && piece.face)
        reactions[selected].place(fluid.noise(3, 6));
      selected = -1;
      placed(wasFull);
      return;
    }
    notify(21);
    mix.send(Wrong);
  } else if (piece.pos.valid()) {
    b.put(selected, {});
    mix.send(Undo);
    poses = layout(b);
  }
  selected = -1;
}
void Session::play(float dt) {
  float boundary = game.bin ? 466 : 383;
  auto &b = game.board();
  auto board = boardPose(b);

  // The cut camera draws its own board and floor. Only the ordinary view,
  // or a frame that exits the preview, needs the game-camera backdrop.
  bool leavingPreview = event == Event::cancel ||
                        (pad.buttons & (vita::Back | vita::Confirm));
  if (game.bin || (returning < 0 && animation <= 0 &&
                   (target < 0 || leavingPreview)))
    r.board(b);
  dripSound -= dt;
  if (fluid.tick(dt, game.bin) && dripSound <= 0 && fluid.noise(0, 1) < .35f) {
    mix.send(Drip);
    dripSound = .15f;
  }
  if (returning < 0 && animation <= 0 && target < 0)
    drawStains();
  if (returning >= 0) {
    returnPieces(dt);
    return;
  }
  if (animation > 0) {
    effect(dt);
    return;
  }
  if (target < 0)
    blood(nullptr, false);
  if (event == Event::cancel) {
    binTap = false;
    if (held < 0 && !tool && selected < 0) {
      screen = S::Pause;
      return;
    }
    cancel();
    event = Event::idle;
  }
  if (playPad())
    return;
  header();
  if (target < 0) {
    // Keep the toolbar visible while a piece is held, but ignore presses.
    auto toolButton = [&](float x, float y, float width, int label,
                          bool active = false, float height = 40) {
      return button(x, y, width, label, active, nullptr, height, held < 0);
    };
    if (game.bin && toolButton(618, 27, 91, 13)) {
      game.bin = false;
      fluid.count = fluid.spots = 0;
      reset();
      save();
      return;
    }
    if (toolButton(908, 27, 44, 103)) {
      cancel();
      screen = S::Pause;
      return;
    }
    if (toolButton(800, 27, 44, 101)) {
      game.start(game.number(), game.bin);
      beginLevel();
      return;
    }
    if (toolButton(814, 514, 78, 10, hint >= 0))
      hintAction();
    if (toolButton(854, 27, 44, 102, !game.prefs.volume)) {
      game.prefs.volume = game.prefs.volume ? 0 : 80;
      save();
    }
    if (toolButton(746, 27, 44, 100)) {
      hint = -1;
      if (!b.back())
        mix.send(Wrong);
      else
        mix.send(Undo);
      selected = -1;
      poses = layout(b);
    }
    bool cutting = b.cuts > 0 && !b.full();
    if (cutting && toolButton(699, 514, 126, 104, tool, 42)) {
      tool = !tool;
      selected = -1;
      if (tool && b.valid(hint) && advice.cut.axis) {
        target = hint;
        approach = 0;
        event = Event::idle;
        mix.send(Whimper);
      } else if (tool)
        notify(20);
    }
    if (cutting) {
      char v[8];
      snprintf(v, sizeof v, "%d", b.cuts);
      r.label(36, 703, 514, .61f);
      r.text(743, 514, v, .8f);
    }
  }
  if (target >= 0) {
    auto &p = b.pieces[target];
    approach += dt;
    Pose pose;
    auto view = cutView(pose);
    float fly = smooth(approach / .38f),
          lift = unit * (1.1f * fly + .7f * sinf(fly * 3.141593f));
    r.introView = &view;
    r.piece(p, pose, face_scared, time, {}, 0, lift);
    r.introView = nullptr;
    float top = (lift + .34f * pose.scale) / unit;
    auto surfacePoint = [&](Point q) {
      return view.project(q.x / unit, q.y / unit, top);
    };
    float vy = (cursor.y - 272) / view.focal;
    float depth = (view.y - top) / (view.si + vy * view.co);
    auto pos =
        pose.local({unit * (view.x + depth * (cursor.x - 480) / view.focal),
                    unit * (view.z - depth * (view.co - view.si * vy))});
    header();
    if (padMode)
      controllerHelp(true);
    else
      r.label(40, 224, 514, 1.2f);
    if (!drawing && button(870, 34, 144, 7)) {
      cancel();
      return;
    }
    if (event == Event::press && fly >= 1) {
      drawing = true;
      start = pos;
      origin = cursor;
    }
    if (drawing) {
      end = pos;
      seam = p.stroke(start.x, start.y, end.x, end.y);
      r.line(origin, cursor, 5, seam.axis ? rgb(0xffe569) : paper);
    }
    Seam guide = drawing ? seam : padMode ? padSeam
                                : hint == target ? advice.cut : Seam{};
    if (guide.axis) {
      bool v = guide.axis == 1;
      for (int j = 0; j < 20; j++) {
        auto at = [&](float f) {
          auto q = pose.at(v ? guide.k : p.w * f, v ? p.h * f : guide.k);
          return surfacePoint(q);
        };
        r.line(at(j * .05f), at(j * .05f + .03f), 4,
               padMode ? rgb(0xffe569) : ink);
      }
    }
    if (drawing && event == Event::release) {
      drawing = false;
      if (seam.axis) {
        reverse = seam.axis == 1 ? end.y < start.y : end.x < start.x;
        startCut(p);
      } else {
        mix.send(Wrong);
        notify(19);
      }
    }
    if (noticeLeft > 0) {
      r.rect(170, 8, 620, 48, paper, 15);
      r.label(notice, 480, 32, .95f);
    }
    return;
  }
  if (event == Event::press && held < 0) {
    int i = pick(b, poses, cursor);
    if (selected >= 0 && i < 0) {
      placeSelected(board, boundary);
    } else if (i >= 0) {
      auto &p = b.pieces[i];
      if (i != hint)
        hint = -1;
      if (tool) {
        if (p.cuttable && !p.pos.valid()) {
          approach = 0;
          target = i;
          noticeLeft = 0;
          mix.send(Whimper);
        } else
          mix.send(Wrong);
      } else {
        held = i;
        selected = -1;
        origin = cursor;
        anchor = poses[i].local(plane(cursor, .34f * poses[i].scale));
        drag = false;
      }
    } else if (!game.bin && game.level >= 20 && !b.full() && overBin() && !tool) {
      binTap = true;
      origin = cursor;
    }
  }
  if (binTap) {
    if (distance(cursor, origin) >= 10 || !overBin())
      binTap = false;
    else if (event == Event::release) {
      enterBin();
      return;
    }
  }
  updateReactions(dt);
  char score[24];
  int available = b.n * b.n, occupied = 0;
  for (int j = 0; j < b.n * b.n; j++)
    available -= bool(b.mask[j]);
  for (auto &p : b.pieces)
    if (p.pos.valid())
      occupied += p.cells.size();
  snprintf(score, sizeof score, "%d / %d", game.bin ? b.used() : occupied,
           game.bin ? b.target : available);
  r.text(909, 514, score, .85f);
  if (game.bin && !padMode && hint < 0 && noticeLeft <= 0)
    r.label(22, 225, 515, .68f);
  // Neighbouring top faces occlude the walls below them, regardless of
  // which block was picked first. Draw board shadows before either pass.
  for (int i = 0; b.valid(i); i++) {
    auto &p = b.pieces[i];
    if (!p.pos.valid() || i == held)
      continue;
    for (auto cell : p.cells) {
      auto q = poses[i].at(cell.x + .5f, cell.y + .5f);
      r.blob(project(q.x + board.scale * .08f, q.y + board.scale * .1f),
             .88f * board.scale, .74f * board.scale, 62);
    }
  }
  for (int i = 0; b.valid(i); i++)
    if (i != held && b.pieces[i].pos.valid())
      r.piece(b.pieces[i], poses[i], face_proud, time, {}, 0, 0, 1, false,
              Render::Pass::Sides, &reactions[i].limbs);
  for (int i = 0; b.valid(i); i++) {
    auto &p = b.pieces[i];
    if (p.trash || held == i)
      continue;
    Mood mood = p.pos.valid() ? (game.bin ? (p.part ? face_hurt : face_gloom)
                                          : (p.part ? face_bitter : face_proud))
                : b.full()    ? face_doomed
                : p.part      ? face_hurt
                : game.bin    ? face_gloom
                : tool        ? face_anxious
                              : face_eager;
    if (celebration > 0)
      mood = p.pos.valid()
                 ? (p.part ? (game.bin ? face_hurt : face_bitter) : face_cheer)
             : celebration > 1.2f ? face_hope
                                  : face_shock;
    else if (p.part && p.face && (p.pos.valid() || !b.full()))
      mood = injuredMood(i);
    else if (i == selected && !p.part)
      mood = face_hope;
    else if (held >= 0 && !p.pos.valid() && !p.part && !b.full())
      mood = face_watch;
    if (p.part)
      bleed(i, {poses[i].x - ox, poses[i].y - oy, poses[i].scale}, .2f * unit,
            false, dt);
    r.piece(p, poses[i], witnessMood(p, mood), time, {}, 0, 0, 1, false,
            p.pos.valid() ? Render::Pass::Tops : Render::Pass::All,
            &reactions[i].limbs);
    if (i == selected)
      marker(poses[i], p, rgb(0xffcb32));
    if (celebration > 0 && p.pos.valid()) {
      auto a = poses[i];
      auto q = project(a.x + a.scale * .5f, a.y + a.scale * .5f);
      for (int j = 0; j < 4; j++) {
        float theta = j * 1.57f + p.id;
        float t = 1.45f - celebration;
        float x = q.x + cosf(theta) * t * 64,
              y = q.y + sinf(theta) * t * 60 - 122 * t + 88 * t * t;
        r.line({x - 4, y}, {x + 4, y}, 2, rgb(0xfff095));
        r.line({x, y - 4}, {x, y + 4}, 2, paper);
        particles++;
      }
    }
  }
  if (!game.bin) {
    // The lip is in front of the bottom row but behind any held piece.
    r.flush();
    int index = b.n - 4;
    vita2d_draw_texture_part(r.stage, 0, 355, 960 * (index % 2),
                             430 * (index / 2) + 298, 365, 31);
    r.calls++;
  }
  if (b.valid(hint)) {
    auto &p = b.pieces[hint];
    if (held != hint)
      highlight(poses[hint], p, false);
    if (advice.goal.valid())
      highlight({board.x + advice.goal.x * board.scale,
                 board.y + advice.goal.y * board.scale, board.scale},
                p, true);
  }
  if (!game.bin) {
    lidHold -= dt;
    bool opened = (held >= 0 && overBin() && b.full()) || lidHold > 0;
    if (open != opened) {
      open = opened;
      mix.send(opened ? Motor : Lid);
    }
    if (rotten() && (ambience -= dt) <= 0) {
      ambience = 4.8f;
      mix.send(Buzz);
    }

    float w = opened ? 11.f : 9.f, damping = opened ? .9f : .55f;
    for (float left = dt; left > 0; left -= 1.f / 120) {
      float step = std::min(left, 1.f / 120);
      lidSpeed +=
          (w * w * (float(opened) - lid) - 2 * damping * w * lidSpeed) * step;
      lid += lidSpeed * step;
    }
    r.trash(814, 281, lid, time, rotten());
    for (auto &flight : throws) {
      flight.age += dt;
      if (lid < .8f)
        flight.age = std::min(.24f, flight.age);
      if (flight.age >= .58f)
        mix.send(Drop);
    }
    throws.erase(std::remove_if(throws.begin(), throws.end(),
                                [](const Throw &q) { return q.age >= .58f; }),
                 throws.end());
    if (lid > .03f || !throws.empty())
      binContents();
  }
  if (padMode && held < 0 && b.valid(focusPiece) &&
      !b.pieces[focusPiece].trash && poses[focusPiece].scale > 0) {
    marker(poses[focusPiece], b.pieces[focusPiece], rgb(0xffe35b), true);
  }
  if (held >= 0)
    drawHeld(dt);
  blood(nullptr, true);
  if (b.valid(hint))
    r.label(advice.cut.axis       ? 37
            : advice.goal.valid() ? 38
            : b.full()            ? 41
                                  : 39,
            224, 514, 1.24f);
  else if (noticeLeft > 0 && held < 0) {
    r.label(notice, 223, 515, .91f);
  } else if (!padMode && !game.bin && b.full()) {
    r.label(18, 223, 515, .91f);
  } else if (padMode) {
    controllerHelp();
  } else if (!game.bin)
    r.label(35, 218, 515, 1.15f);
}
int Session::rotten() const {
  return std::count_if(game.tower.pile.begin(), game.tower.pile.end(),
                       [](auto &item) { return item.age >= 5; });
}
void Session::toss(const Piece &p, Pose from, float lift) {
  pileDirty = true;
  from.x += p.w * .5f * from.scale - ox;
  from.y += p.h * .5f * from.scale - oy;
  throws.push_back({from, lift + .2f * unit, 0, p.discardOrder});
  lidHold = .75f;
  mix.send(Whoosh);
}
void Session::binContents() {
  if (pileDirty) {
    discarded = game.tower.pile;
    game.tower.collect(game.board(), discarded);
    contents.rebuild(discarded, game.tower.merged, 2.82f);
    pileDirty = false;
  }
  if (contents.layers.empty())
    return;
  // Same world pose as the steel atlas baked by stage.py. The foreground
  // shell hides blocks below the near rim as they fall to the pile.
  constexpr float binScale = .961162f * unit;
  auto view = camera(normal, normal, 1);
  view.x -= r.binShake / view.focal * 15.f;
  r.introView = &view;
  r.insideCan = true;
  // Keep the approach in front of the shell until the piece clears the lip.
  for (int pass = 0; pass < 2; ++pass) {
    if (pass)
      r.foreground(lid);
    for (auto &layer : contents.layers) {
      const auto &p = *layer.piece;
      int age = layer.age;
      const Throw *flight = nullptr;
      if (!age)
        for (auto &q : throws)
          if (q.order == p.discardOrder)
            flight = &q;
      bool above = flight && flight->age < .24f;
      float approach = flight ? smooth(flight->age / .24f) : 1;
      float x = 9.55854f * unit + layer.x * binScale;
      float z = 2.17239f * unit + layer.z * binScale;
      float y = layer.y * binScale;
      float scale = binScale * layer.scale;
      if (flight) {
        float fall = clamp01((flight->age - .24f) / .34f);
        const auto &from = flight->from;
        float high = binScale * 3.12f + .75f * from.scale + .45f * unit;
        x = from.x + (x - from.x) * approach;
        z = from.y + (z - from.y) * approach;
        y = above ? flight->height + (high - flight->height) * approach +
                        .35f * unit * sinf(3.14159265f * flight->age / .24f)
                  : high + (y - high) * fall * fall;
        scale = from.scale + (scale - from.scale) * smooth(fall);
      }
      // The rear rim and lid belong behind a piece still above the opening.
      // Switch to the masked interior only once the top clears the rim.
      bool inFront = above || y + .34f * scale > 3.12f * binScale;
      if (inFront != bool(pass))
        continue;
      float bob = age <= 3 ? (4 - age) * .008f : 0;
      Runner item;
      item.heading = std::remainder(layer.yaw, 6.2831853f) * approach;
      item.pitch = (layer.pitch + bob * cosf(time * 6 + layer.yaw)) * approach;
      item.roll = (layer.roll + bob * sinf(time * 5 + layer.yaw)) * approach;
      item.skid = item.pant = 1;
      item.squash = layer.compression;
      r.runner = &item;
      r.binAge = age;
      Mood mood = age < 2    ? face_beg
                  : age == 2 ? face_weak
                  : age == 3 ? face_faint
                  : age >= 7 ? face_clouded
                             : face_dead;
      r.piece(p, {x - p.w * .5f * scale, z - p.h * .5f * scale, scale},
              flight ? face_beg : mood, time, {}, 0, y);
      r.runner = nullptr;
    }
  }
  r.binAge = 0;
  r.insideCan = false;
  r.introView = nullptr;
}
void Session::placed(bool wasFull) {
  auto &b = game.board();
  poses = layout(b);
  hint = -1;
  if (b.full() && !wasFull) {
    if (!game.bin)
      focusPiece = -1;
    celebration = 1.45f;
    mix.send(Win);
  }
  if (!b.full())
    celebration = 0;
  if (b.complete()) {
    transition = 0;
    screen = game.bin ? S::Fire : S::Clear;
    mix.send(game.bin ? Chime : Fanfare);
    if (game.bin) {
      game.recordTile();
      kilnPlayback.prepare(game);
    }
    save();
  } else if (game.bin && b.full())
    notify(3);
}
void Session::drawGlaze(const GlazeFrame &frame, bool rising, float time) {
  const auto &b = game.board();
  const auto &pose = frame.pose;
  Render::IntroView view{pose.eye.x, pose.eye.y, pose.eye.z,
                         -pose.forward.y, -pose.forward.z,
                         215 / tanf(pose.fov * .008726646f)};
  auto tray = view;
  auto center = view.project(0, 0, .2f);
  float scale = view.focal /
      std::max(40.f, (view.z * view.co + (view.y - .2f) * view.si) * 55.3f);
  // The original wall remains visible past the sides of the floor crop.
  r.flush();
  vita2d_draw_texture_part_scale(r.rescue, 0, 57, 1720, 0, 200, 430,
                                 4.8f, 1.f);
  r.calls++;
  r.mould(b, 1, scale, {center.x + 162 * scale, center.y - 36 * scale}, false);
  if (rising) {
    tray.y -= pose.tile.y;
    tray.rollCos = cosf(pose.rotation.z);
    tray.rollSin = sinf(pose.rotation.z);
    tray.pitchCos = cosf(pose.rotation.x);
    tray.pitchSin = sinf(pose.rotation.x);
  }
  r.mouldArrival(b, tray);
  auto at = [&](float x, float z, float y) {
    return tray.project(x, z, y);
  };
  auto rock = [&](float x, float z) {
    int i = std::clamp(int((x + 2) * b.n / 4), 0, b.n - 1);
    int j = std::clamp(int((z + 2) * b.n / 4), 0, b.n - 1);
    return b.mask[j * b.n + i] == 1;
  };
  for (int i = 0; b.valid(i); ++i) {
    const auto &p = b.pieces[i];
    if (p.trash || (p.pos.valid() && (rising || time > 4.65f)))
      continue;
    auto a = poses[i];
    a.x -= ox;
    a.y -= oy;
    if (rising)
      a.x += 1.7f * unit * smooth((time - 1.12f) / 1.3f);
    auto q = view.project((a.x + .5f * p.w * a.scale) / unit,
                          (a.y + .5f * p.h * a.scale) / unit);
    if (q.x < -120 || q.x > 1080 || q.y < -100 || q.y > 580)
      continue;
    r.introView = p.pos.valid() ? &tray : &view;
    r.piece(p, a, p.pos.valid() ? face_beam : face_doomed, this->time, {}, 0,
            p.pos.valid() ? .2f * unit : 0);
  }
  r.introView = nullptr;
  constexpr int detail = 3;
  float cell = 4.f / b.n;
  float step = cell / detail;
  for (int z = 0; z < b.n * detail; ++z)
    for (int x = 0; x < b.n * detail; ++x) {
      auto mask = b.mask[z / detail * b.n + x / detail];
      if (mask == 1)
        continue;
      float u = -2 + x * step, v = -2 + z * step;
      float h = frame.heightAt(u + .5f * step, v + .5f * step);
      if (h < 0)
        continue;
      float alpha = smooth(h / .25f);
      auto corner = [&](float x, float z) {
        return at(x, z, std::max(.23f, frame.heightAt(x, z)));
      };
      auto a = corner(u, v), d = corner(u, v + step);
      auto e = corner(u + step, v), f = corner(u + step, v + step);
      float ripple = std::clamp((frame.heightAt(u, v) -
                                 frame.heightAt(u + step, v + step)) * .2f,
                                -.032f, .032f);
      auto tint = shade(rgb(0xd0cec1, int(255 * alpha)),
                        (mask >= 2 ? .93f : 1.f) + ripple);
      r.surface(a, e, f, d, tint);
      if (rising && (v + step >= 1.999f || rock(u + .5f * step, v + 1.3f * step)))
        r.surface(d, f, at(u + step, v + step, .16f),
                  at(u, v + step, .16f), shade(tint, .69f));
      if (rising && (u + step >= 1.999f || rock(u + 1.3f * step, v + .5f * step)))
        r.surface(e, f, at(u + step, v + step, .16f),
                  at(u + step, v, .16f), shade(tint, .77f));
    }
  if (pose.visible) {
    auto stream = [&](int row, int side) {
      auto p = frame.stream[4 * row + side];
      return view.project(p.x, p.z, p.y);
    };
    constexpr unsigned enamel[] = {0xd4d3c9, 0xf0f0e9, 0xc2c0b7, 0xa8a79d};
    for (int j = 0; j < 12; ++j)
      for (int i = 0; i < 4; ++i) {
        int n = (i + 1) % 4;
        r.surface(stream(j, i), stream(j, n), stream(j + 1, n),
                  stream(j + 1, i), rgb(enamel[i], 250));
      }
  }
}

void Session::cinema(float dt) {
  if (!kilnPlayback.ready) {
    if (game.next())
      beginLevel();
    return;
  }
  float old = transition, t = transition += dt;
  const float rise = kilnPlayback.pourTime(), fly = rise + kilnPlayback.riseTime(),
              kiln = fly + kilnFlightTime, lay = kiln + kilnFiringTime,
              beat = lay + kilnLandingTime, back = beat + kilnBeatTime;
  auto cue = [&](float at, Sound sound) {
    if (old < at && t >= at)
      mix.send(sound);
  };
  cue(.87f, Splat);
  cue(.87f, Pour);
  cue(rise, Rise);
  cue(fly, Whoosh);
  cue(kiln + .89f, Kiln);
  cue(kiln + 1.25f, Chorus);
  cue(kiln + 1.25f, Boil);
  cue(kiln + 3.43f, Ready);
  cue(kiln + 3.82f, Sizzle);
  cue(lay + 1.5f, Tile);
  cue(lay + 1.5f, Sizzle);
  for (float h : {.7f, 1.6f, 2.5f})
    cue(beat + h, Heart);
  if (t < fly) {
    bool rising = t >= rise;
    float phase = rising ? t - rise : t;
    r.flush();
    vita2d_set_clip_rectangle(0, 57, 960, 487);
    vita2d_enable_clipping();
    drawGlaze(kilnPlayback.glaze(phase, rising), rising, phase);
    r.flush();
    vita2d_disable_clipping();
  } else {
    r.liveKiln(kilnPlayback, game.firedTile(game.binLevel), t - fly);
  }
  if (t >= fly - .5f && t < fly + .6f)
    r.rect(0, 57, 960, 430,
           rgb(0xffffff, int(255 * clamp01(t < fly ? (t - fly + .5f) / .5f
                                                   : 1 - (t - fly) / .6f))));
  if (t >= back)
    r.rect(0, 57, 960, 430,
           rgb(0x8d979d, int(255 * clamp01((t - back) / .4f))));
  header();
  if (t >= fly && t < lay &&
      (button(875, 514, 138, 34) || (padMode && (pad.buttons & vita::Confirm))))
    transition = lay + 1.5f;
  if (t >= back + .45f && game.next()) {
    fluid.count = fluid.spots = 0;
    reset();
    screen = S::DiveIn;
    transition = binDiveTime;
    r.binNumber = game.binLevel;
  }
}
void Session::tick(vita::Sample sample, float dt) {
  r.calls = 0;
  elapsed += dt;
  frames++;
  if (elapsed >= 1) {
    fps = int(frames / elapsed + .5f);
    elapsed = 0;
    frames = 0;
  }
  auto &v = game.prefs;
  r.language = v.lang ? v.lang - 1 : language;
  mix.master = v.volume;
  mix.fx = v.effects;
  mix.bgm = v.music;
  if (dt > .5f) {
    sample.interrupted = true;
    dt = 0;
    if (screen == S::Play || screen == S::Intro) {
      resumeScreen = screen;
      screen = S::Pause;
    }
    held = -1;
    drawing = false;
  }
  particles = 0;
  bool playing = screen == S::Intro || screen == S::Play;
  bool shortcut =
      (sample.start || sample.select) && (playing || screen == S::Pause);
  if (shortcut) {
    sample.interrupted = true;
    binTap = false;
    held = -1;
    drag = drawing = false;
    if (sample.select) {
      game.start(game.number(), game.bin);
      beginLevel();
    } else if (playing) {
      resumeScreen = screen;
      screen = S::Pause;
    } else
      screen = resumeScreen;
  }
  event = pointer.step(sample);
  if (shortcut)
    event = Event::idle;
  if (event == Event::press && padMode) {
    padMode = false;
    focusPiece = -1;
    held = selected = -1;
    drag = drawing = false;
    padSeam = {};
  }
  pad = padRepeat.step(sample.pad, dt,
                       !sample.count && !sample.interrupted &&
                           event == Event::idle);
  if (pad.direction != vita::Direction::none || pad.buttons) {
    if (!padMode) {
      padMode = true;
      held = selected = -1;
      drag = drawing = binTap = false;
      if (target < 0)
        tool = false;
    }
    if (screen == S::Intro && (pad.buttons & vita::Confirm))
      event = Event::press;
  }
  cursor = pointer.pos;
  r.focus = cursor;
  mix.paused = screen == S::Pause;
  if (screen == S::Intro || screen == S::DiveIn || screen == S::Play ||
      screen == S::Clear || screen == S::Title || screen == S::LiftBoard ||
      screen == S::Fire)
    time += dt;
  if (screen == S::Play) {
    celebration -= dt;
    resumeScreen = S::Play;
  }

  noticeLeft -= dt;
  saveWarning -= dt;
  r.binNumber = game.bin ? game.binLevel : 0;
  bool front =
      screen == S::Title ||
      ((screen == S::Config || screen == S::ConfirmReset || screen == S::Replay) &&
       previous == S::Title);
  if (front || !r.gameReady) {
    r.rect(0, 0, 960, 544, paper);
    r.flush();
    vita2d_draw_texture(r.menuBackground, 0, 57);
    if (front)
      menu();
    else {
      r.rect(325, 267, 310, 10, rgb(0xffe6c6), 5);
      r.rect(325, 267, 310 * r.progress, 10, red, 5);
    }
    r.flush();
    return;
  }
  if (screen == S::DiveIn || screen == S::Fire)
    r.rect(0, 0, 960, 544, paper);
  else if (screen != S::Intro && screen != S::LiftBoard)
    r.ground(game.bin);
  if (screen == S::Intro)
    intro(dt);
  else if (screen == S::DiveIn)
    descend(dt);
  else if (screen == S::LiftBoard)
    lift(dt);
  else if (screen == S::Fire)
    cinema(dt);
  else if (screen == S::Clear && !game.bin) {
    // Animate the completed board, but route taps exclusively to the dialog.
    auto dialogEvent = event;
    auto dialogPad = pad;
    pad = {};
    event = Event::idle;
    celebration -= dt;
    play(dt);
    pad = dialogPad;
    if (transition >= .9f) {
      event = dialogEvent;
      r.rect(0, 0, 960, 544, rgb(0xffe5bc, 85));
      menu();
    } else {
      transition += dt;
    }
  } else if (screen == S::Play)
    play(dt);
  else {
    r.board(game.board());
    for (int i = 0; game.board().valid(i); i++)
      if (poses[i].scale) {
        const auto &p = game.board().pieces[i];
        Mood mood = p.part
                        ? (p.pos.valid() && !game.bin ? face_bitter : face_hurt)
                    : game.bin      ? face_gloom
                    : p.pos.valid() ? face_proud
                                    : face_eager;
        r.piece(p, poses[i], mood, time);
      }
    r.rect(0, 0, 960, 544, rgb(0xffe5bc, 85));
    menu();
  }
  if (saveError && saveWarning > 0 && screen != S::Config &&
      screen != S::ConfirmReset) {
    r.rect(279, 383, 402, 38, rgb(0xffebce), 12);
    r.label(int(SettingsLabel::SaveError), 480, 402, .93f);
  }
  if (v.overlay) {
    char msg[150];
    snprintf(
        msg, sizeof msg,
        "%d FPS   %.1f ms   CPU %.1f ms   %d draws   %u pieces   %d particles",
        fps, dt * 1000, cpu, r.calls, unsigned(poses.size()), particles);
    r.rect(0, 516, 960, 28, rgb(0x000000, 205));
    r.text(480, 530, msg, .85f, paper);
  }
  r.flush();
}
} // namespace bp
