#include "platform.hpp"

#include <psp2/ctrl.h>
#include <psp2/touch.h>
namespace vita {
Devices::Devices() {
  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);

  SceTouchPanelInfo panel{};
  if (sceTouchGetPanelInfo(SCE_TOUCH_PORT_FRONT, &panel) >= 0 &&
      panel.maxAaX > panel.minAaX && panel.maxAaY > panel.minAaY) {
    x = {panel.minAaX, panel.maxAaX};
    y = {panel.minAaY, panel.maxAaY};
    touch = sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT,
                                     SCE_TOUCH_SAMPLING_STATE_START) >= 0;
  }
}
Devices::~Devices() {
  if (touch)
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT,
                             SCE_TOUCH_SAMPLING_STATE_STOP);
}
Sample Devices::poll() {
  Sample s;
  SceCtrlData pad{};
  if (sceCtrlPeekBufferPositive(0, &pad, 1) > 0) {
    s.start = pad.buttons & SCE_CTRL_START;
    s.select = pad.buttons & SCE_CTRL_SELECT;
    shortcuts.edges(s);
    auto down = [&](unsigned mask) { return bool(pad.buttons & mask); };
    s.pad.direction = direction(down(SCE_CTRL_RIGHT) - down(SCE_CTRL_LEFT),
                                down(SCE_CTRL_DOWN) - down(SCE_CTRL_UP),
                                int(pad.lx) - 128, int(pad.ly) - 128);
    s.pad.buttons = (down(SCE_CTRL_CROSS) ? Confirm : 0) |
                    (down(SCE_CTRL_CIRCLE) ? Back : 0) |
                    (down(SCE_CTRL_SQUARE) ? Cut : 0) |
                    (down(SCE_CTRL_TRIANGLE) ? Hint : 0) |
                    (down(SCE_CTRL_LTRIGGER | SCE_CTRL_L1) ? Undo : 0);
  }
  if (touch) {
    SceTouchData data{};
    if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &data, 1) > 0) {
      for (unsigned i = 0; i < data.reportNum && i < SCE_TOUCH_MAX_REPORT;
           i++) {
        auto &r = data.report[i];
        s.fingers[s.count++] = {r.id, {x.map(r.x, 960), y.map(r.y, 544)}};
      }
    } else
      s.touchLost = true;
  }
  return s;
}
} // namespace vita
