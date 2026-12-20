#include "save.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
using namespace vita;
namespace fs = std::filesystem;
int main() {
  char path[] = "/tmp/vita-save-XXXXXX";
  assert(mkdtemp(path));
  auto original = fs::current_path();
  fs::current_path(path);
  SaveStore s;
  Snapshot out{99}, first{1, 0, 3}, second{2, 5, 0, 9};
  assert(s.restore(out) == LoadResult::missing && out == Snapshot{99});
  assert(!s.checkpoint({}));
  assert(s.checkpoint(first));
  const char *a = "BlockPuzzle/save/state-a.bin",
             *b = "BlockPuzzle/save/state-b.bin";
  assert(s.checkpoint(first) && !fs::exists(a));
  assert(s.checkpoint(second));
  assert(SaveStore{}.restore(out) == LoadResult::loaded && out == second);
  fs::resize_file(a, 21);
  assert(s.restore(out) == LoadResult::loaded && out == first);
  assert(s.checkpoint(second));
  std::fstream(a, std::ios::in | std::ios::out | std::ios::binary)
      .seekp(20)
      .put('x');
  assert(s.restore(out) == LoadResult::loaded && out == first);
  assert(s.checkpoint(second));
  std::fstream(a, std::ios::in | std::ios::out | std::ios::binary)
      .seekp(4)
      .put(2);
  assert(s.restore(out) == LoadResult::incompatible && !s.checkpoint(first));
  fs::resize_file(a, 0);
  fs::resize_file(b, 0);
  assert(s.restore(out) == LoadResult::damaged && !s.checkpoint(second));
  fs::remove(a);
  fs::remove(b);
  for (int i = 1; i <= 200; ++i) {
    Snapshot next(i, static_cast<uint8_t>(i));
    assert(s.checkpoint(next) &&
           SaveStore{}.restore(out) == LoadResult::loaded && out == next);
  }
  // Both slots contain longer records. The replacement must end at its CRC.
  assert(s.checkpoint(first));
  assert(fs::file_size(b) == 24 + first.size());
  assert(s.restore(out) == LoadResult::loaded && out == first);
  {
    AutoSave game;
    assert(game.startupResult() == LoadResult::loaded && game.current() == out);
    assert(game.changed(first) && game.changed(first));
    fs::rename("BlockPuzzle", "backup");
    std::ofstream("BlockPuzzle").put(0);
    assert(!game.changed(second));
    fs::remove("BlockPuzzle");
    fs::rename("backup", "BlockPuzzle");
    assert(game.flush());
  }
  assert(AutoSave{}.current() == second);
  {
    AutoSave game;
    fs::rename("BlockPuzzle", "backup");
    std::ofstream("BlockPuzzle").put(0);
    assert(!game.changed(first) && !game.clear() && game.current() == first);
    fs::remove("BlockPuzzle");
    fs::rename("backup", "BlockPuzzle");
    assert(game.clear() && game.flush() && game.current().empty());
    assert(!fs::exists(a) && !fs::exists(b));
    assert(AutoSave{}.startupResult() == LoadResult::missing);
    assert(game.changed(first) && AutoSave{}.current() == first);
  }
  std::fstream(b, std::ios::in | std::ios::out | std::ios::binary)
      .seekp(4)
      .put(2);
  std::ofstream(a).put('x');
  AutoSave unreadable;
  assert(unreadable.startupResult() == LoadResult::incompatible);
  assert(unreadable.clear() && unreadable.changed(second));
  assert(AutoSave{}.current() == second);
  fs::current_path(original);
  fs::remove_all(path);
}
