#pragma once
#include <cstdint>
#include <vector>
namespace vita {
using Snapshot = std::vector<std::uint8_t>;
enum class LoadResult { loaded, missing, damaged, incompatible, ioError };
struct SaveStore {
  // Single writer. Use one complete serialized snapshot per committed change.
  LoadResult restore(Snapshot &out) const;
  bool checkpoint(const Snapshot &snapshot) const;
  bool clear() const;
};
class AutoSave {
  SaveStore store;
  Snapshot state;
  LoadResult startup;
  bool pending = false;

public:
  AutoSave() : startup(store.restore(state)) {}
  LoadResult startupResult() const { return startup; }
  const Snapshot &current() const { return state; }
  bool clear() {
    if (!store.clear())
      return false;
    state.clear();
    pending = false;
    startup = LoadResult::missing;
    return true;
  }
  bool flush() {
    if (pending)
      pending = !store.checkpoint(state);
    return !pending;
  }
  bool changed(const Snapshot &next) {
    if ((startup != LoadResult::missing && startup != LoadResult::loaded) ||
        next.empty() || next.size() > 8 * 1024 * 1024)
      return false;
    if (next != state) {
      state = next;
      pending = true;
    }
    return flush();
  }
};
} // namespace vita
