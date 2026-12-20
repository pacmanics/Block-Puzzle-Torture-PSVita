#include "audio.hpp"
#include <algorithm>
#include <cmath>
namespace vita {
void mixVoice(Cue cue, const float *source, float *bus, std::size_t frames,
              float gain) {
  if (cue == Cue::idleBinKnock || !source || !bus || !std::isfinite(gain))
    return;
  gain = std::clamp(gain, 0.f, 1.f);
  for (std::size_t i = 0; i < frames; ++i)
    bus[i] += source[i] * gain;
}
} // namespace vita
