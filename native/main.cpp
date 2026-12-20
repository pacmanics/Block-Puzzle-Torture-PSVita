#include "session.hpp"
#include <cstdlib>
#include <psp2/apputil.h>
#include <psp2/audioout.h>

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/system_param.h>
extern "C" {
unsigned int _newlib_heap_size_user = 48 * 1024 * 1024;
}
namespace {
bp::Mixer mixer;
std::atomic<bool> running{true};
std::atomic<int> soundState{0};
int loadMain(SceSize, void *arg) {
  (*static_cast<bp::Render **>(arg))->loadMain();
  return 0;
}
int loadExtras(SceSize, void *arg) {
  soundState = mixer.load("app0:sound.dat") ? 1 : -1;
  (*static_cast<bp::Render **>(arg))->loadExtras();
  return 0;
}
// Asset threads never draw or access the frame pool. Atomic completion
// counters publish disjoint texture sets to the render thread.
int spawn(const char *name, SceKernelThreadEntry fn, bp::Render *renderer) {
  int id =
      sceKernelCreateThread(name, fn, 0x10000110, 256 * 1024, 0, 0, nullptr);
  if (id >= 0 && sceKernelStartThread(id, sizeof(renderer), &renderer) >= 0)
    return id;
  if (id >= 0)
    sceKernelDeleteThread(id);
  fn(sizeof(renderer), &renderer);
  return -1;
}
void join(int &id) {
  if (id < 0)
    return;
  sceKernelWaitThreadEnd(id, nullptr, nullptr);
  sceKernelDeleteThread(id);
  id = -1;
}
int playAudio(SceSize, void *) {
  int port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, 512, 48000,
                                 SCE_AUDIO_OUT_MODE_MONO);
  if (port < 0)
    return port;
  int16_t block[2][512]{};
  int i = 0;
  while (running.load()) {
    mixer.mix(block[i], 512);
    if (sceAudioOutOutput(port, block[i]) < 0)
      sceKernelDelayThread(20000);
    i ^= 1;
  }
  sceAudioOutOutput(port, nullptr);
  sceAudioOutReleasePort(port);
  return 0;
}
int systemLanguage() {
  int lang = 1;
  sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &lang);
  switch (lang) {
  case SCE_SYSTEM_PARAM_LANG_JAPANESE:
    return 1;
  case SCE_SYSTEM_PARAM_LANG_KOREAN:
    return 2;
  case SCE_SYSTEM_PARAM_LANG_CHINESE_S:
    return 3;
  case SCE_SYSTEM_PARAM_LANG_CHINESE_T:
    return 4;
  case SCE_SYSTEM_PARAM_LANG_GERMAN:
    return 5;
  default:
    return 0;
  }
}
} // namespace
int main() {
  SceAppUtilInitParam init{};
  SceAppUtilBootParam boot{};
  sceAppUtilInit(&init, &boot);
  vita2d_init_advanced_with_msaa(4 * 1024 * 1024, SCE_GXM_MULTISAMPLE_NONE);
  vita2d_set_clear_color(0xff000000);
  vita2d_set_vblank_wait(1);
  bp::Render renderer;
  if (!renderer.init()) {
    renderer.release();
    vita2d_fini();
    return 1;
  }
  {
    vita::Devices input;
    auto start = sceKernelGetProcessTimeWide(), prev = start;
    std::srand(unsigned(start));
    bp::Session session(renderer, mixer, systemLanguage());
    if (!session.game.board().n)
      return 2;
    int textures = spawn("puzzle", loadMain, &renderer);
    int extras = spawn("extras", loadExtras, &renderer);
    int audio = -1;
    bool waitRelease = false;
    while (running.load()) {
      auto now = sceKernelGetProcessTimeWide();
      float dt = float(now - prev) / 1000000;
      prev = now;
      auto sample = input.poll();
      // The next frame recycles the transient mesh pool.
      vita2d_wait_rendering_done();
      vita2d_start_drawing();
      vita2d_clear_screen();
      int mainCount = renderer.mainAssets.load();
      int extraCount = renderer.extraAssets.load();
      bool needBin = session.game.frontier >= 20;
      renderer.gameReady = mainCount == 5 && (!needBin || extraCount == 1);
      renderer.progress =
          float(mainCount + (needBin ? extraCount : 0)) / (needBin ? 6.f : 5.f);
      if (mainCount < 0 || extraCount < 0 || soundState.load() < 0)
        renderer.text(480, 272, "Could not load game data", 1.f, 0xffffffff);
      else if (mainCount == 0) {
        // Keep a launch touch from activating Start when the menu appears.
        waitRelease = sample.count != 0;
        renderer.rect(0, 0, 960, 544, bp::paper);
        renderer.flush();
        if (renderer.backgroundReady.load())
          vita2d_draw_texture(renderer.menuBackground, 0, 57);
      } else {
        if (waitRelease) {
          waitRelease = sample.count != 0;
          sample = {};
        }
        session.tick(sample, dt);
        if (audio < 0 && soundState.load() == 1) {
          audio = sceKernelCreateThread("music", playAudio, 0x10000100, 65536,
                                        0, 0, nullptr);
          if (audio >= 0)
            sceKernelStartThread(audio, 0, nullptr);
        }
      }
      vita2d_end_drawing();
      session.cpu = float(sceKernelGetProcessTimeWide() - now) / 1000;
      vita2d_swap_buffers();
      if (mainCount == 5 || mainCount < 0)
        join(textures);
      if (extraCount == 1 || extraCount < 0)
        join(extras);
    }
    join(textures);
    join(extras);
    session.store.flush();
    running = false;
    if (audio >= 0) {
      sceKernelWaitThreadEnd(audio, nullptr, nullptr);
      sceKernelDeleteThread(audio);
    }
  }
  vita2d_wait_rendering_done();
  renderer.release();
  vita2d_fini();
  sceAppUtilShutdown();
  return 0;
}
