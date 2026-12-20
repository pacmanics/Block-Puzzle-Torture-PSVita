#pragma once
#include <cstddef>
namespace vita {
enum class Cue { idleBinKnock, lid, landing, flies, placement, voice, other };
// Accumulate mono voices before the output limiter. Reject the idle knock
// before reading any samples, leaving voices already in the bus untouched.
void mixVoice(Cue cue, const float *source, float *bus, std::size_t frames,
              float gain);
} // namespace vita
