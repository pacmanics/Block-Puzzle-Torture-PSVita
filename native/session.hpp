#pragma once
#include "cinematic.hpp"
#include "fluid.hpp"
#include "guide.hpp"
#include "pile.hpp"
#include "platform.hpp"
#include "render.hpp"
#include "sound.hpp"
namespace bp {
enum class Screen {
  Title,
  Intro,
  DiveIn,
  Play,
  Pause,
  Config,
  ConfirmReset,
  Replay,
  Clear,
  LiftBoard,
  Fire
};
struct Session {
  Game game;
  Render &r;
  Mixer &mix;
  vita::AutoSave store;
  vita::Pointer pointer;
  vita::PadRepeat padRepeat;
  vita::Pad pad;
  bool padMode = false, drawingMenu = false;
  int focusPiece = -1;
  Cell grid;
  Seam padSeam;
  Screen menuScreen = Screen::Intro;
  int menuIndex = 0;
  std::vector<Point> menuPoints, nextMenuPoints;

  Screen screen = Screen::Title, previous = Screen::Title;
  std::vector<Pose> poses;
  std::vector<Reaction> reactions;
  int language = 0, page = 0, held = -1, target = -1, hint = -1, notice = -1;
  struct Throw {
    Pose from;
    float height, age;
    int order;
  };
  std::vector<Throw> throws;
  void toss(const Piece &, Pose, float lift);
  float lidSpeed = 0;
  BinPile contents;
  std::vector<Refuse> discarded;
  bool pileDirty = true;
  void binContents();
  int rotten() const;
  bool tool = false, drawing = false, drag = false, tear = false,
       saveError = false;
  float time = 0, animation = 0, duration = 0, noticeLeft = 0, lid = 0,
        lidHold = 0, elapsed = 0;
  float cutRate = 1.f, cutTail = 0;
  Point anchor{}, origin{}, cursor{}, start{}, end{};
  Seam seam{};
  RescueCut rescueCut;
  TearMesh tissue;
  Fluid fluid;
  std::vector<Fluid::Pulse> pulses;
  float dripSound = 0;
  void bleed(int, Pose, float, bool, float);
  void blood(const Render::IntroView *, bool);
  float returning = -1, shockUntil = 0;
  std::vector<Pose> departure;
  std::vector<float> heights;
  int splitIndex = -1, previousCount = 0;
  Render::IntroView departureView{};
  void returnPieces(float);
  void updateReactions(float dt);
  void liftHeld();
  void drawHeld(float dt, const Render::IntroView *view = nullptr);
  Mood injuredMood(int index, bool rolled = false) const;
  Mood witnessMood(const Piece &, Mood neutral) const;
  bool overBin() const;
  int binFace = 0;

  vita::Event event = vita::Event::idle;
  float celebration = 0, ambience = 0, transition = 0;
  bool open = false;
  int selected = -1;
  int particles = 0;
  bool reverse = false;
  float saveWarning = 0;
  int frames = 0, fps = 0;
  float cpu = 0;
  Session(Render &renderer, Mixer &audio, int lang);
  void tick(vita::Sample sample, float dt);
  void play(float dt);
  void placeSelected(const Pose &board, float boundary);
  void intro(float dt);
  void descend(float);
  bool binTap = false;
  void enterBin();
  Point project(float x, float y, float h = 0) const {
    return bp::project(x, y, h, game.bin);
  }
  Point plane(Point p, float h = 0) const { return bp::plane(p, h, game.bin); }
  void header();
  void beginLevel(bool fromTower = false);
  bool rising = false;
  std::vector<Runner> runners;
  std::vector<int> drawOrder;
  void floorView(const Render::IntroView &, bool);
  void trayView(const Render::IntroView &);
  void drawTower(const Render::IntroView &);
  void slab(const Render::IntroView &, float, float, float, float, Color);
  void stackBoard(const Render::IntroView &, const Board &, float, float);
  void lift(float);
  struct Stain {
    Point at;
    float radius;
    int color, level;
  };
  std::vector<Stain> stains;
  void drawStains(const Render::IntroView *view = nullptr);
  void stain(Point at, int color, float size);
  Guide advice;
  Screen resumeScreen = Screen::Play;
  float approach = 0;
  void highlight(Pose, const Piece &, bool);

  Render::IntroView cutView(Pose &, float = 0, float = 0, float = 0, float = 0);
  void effect(float dt);
  void cinema(float dt);
  void drawGlaze(const GlazeFrame &, bool rising, float time);
  KilnPlayback kilnPlayback;
  void placed(bool wasFull);
  void menu();
  void drawMenu();
  void controllerHelp(bool cutting = false);
  bool playPad();
  void moveCutLine(const Piece &);
  void startCut(const Piece &);
  void reset();
  void notify(int id);
  void hintAction();
  void cancel();
  void save();
  void settings();
  void confirmReset();
  void marker(Pose a, const Piece &p, Color c, bool outline = false);
  bool button(float x, float y, float width, int label, bool primary = false,
              const char *custom = nullptr, float h = 48, bool enabled = true);
};
} // namespace bp
