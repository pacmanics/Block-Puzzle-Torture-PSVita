#include "save.hpp"
#include <cerrno>
#include <cstdio>
#include <sys/stat.h>
#ifdef __vita__
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#else
#include <unistd.h>
#endif
namespace vita {
namespace {
#ifdef __vita__
constexpr auto root = "ux0:data/BlockPuzzle";
constexpr auto folder = "ux0:data/BlockPuzzle/save";
constexpr const char *files[] = {"ux0:data/BlockPuzzle/save/state-a.bin",
                                 "ux0:data/BlockPuzzle/save/state-b.bin"};
#else
constexpr auto root = "BlockPuzzle";
constexpr auto folder = "BlockPuzzle/save";
constexpr const char *files[] = {"BlockPuzzle/save/state-a.bin",
                                 "BlockPuzzle/save/state-b.bin"};
#endif
constexpr unsigned limit = 8 * 1024 * 1024;
struct Record {
  LoadResult result = LoadResult::damaged;
  uint64_t generation = 0;
  Snapshot payload;
};
void put(Snapshot &data, uint64_t value, int bytes) {
  while (bytes--) {
    data.push_back(static_cast<uint8_t>(value));
    value >>= 8;
  }
}
uint64_t get(const Snapshot &data, unsigned offset, int bytes) {
  uint64_t value = 0;
  while (bytes--)
    value = (value << 8) | data[offset + bytes];
  return value;
}
// Detect accidental damage across both metadata and payload.
uint32_t checksum(const Snapshot &data) {
  uint32_t v = 2166136261u;
  for (auto b : data)
    v = (v ^ b) * 16777619u;
  return v;
}
Record readSlot(int i) {
  Record r;
#ifdef __vita__
  const int fd = sceIoOpen(files[i], SCE_O_RDONLY, 0);
  if (fd < 0) {
    r.result = static_cast<unsigned>(fd) == 0x80010002u ? LoadResult::missing
                                                        : LoadResult::ioError;
    return r;
  }
  Snapshot raw(20);
  bool ok = sceIoRead(fd, raw.data(), 20) == 20;
  const auto size = get(raw, 16, 4);
  if (ok && get(raw, 0, 4) == 0x56535042 && get(raw, 4, 4) != 1) {
    sceIoClose(fd);
    r.result = LoadResult::incompatible;
    return r;
  }
  if (ok && get(raw, 0, 4) == 0x56535042 && size && size <= limit &&
      get(raw, 8, 8)) {
    raw.resize(24 + size);
    uint8_t extra;
    ok = sceIoRead(fd, raw.data() + 20, size + 4) ==
             static_cast<int>(size + 4) &&
         sceIoRead(fd, &extra, 1) == 0;
  } else
    ok = false;
  if (sceIoClose(fd) < 0) {
    r.result = LoadResult::ioError;
    return r;
  }
#else
  FILE *f = fopen(files[i], "rb");
  if (!f) {
    r.result = errno == ENOENT ? LoadResult::missing : LoadResult::ioError;
    return r;
  }
  Snapshot raw(20);
  bool ok = fread(raw.data(), 1, 20, f) == 20;
  if (ok && get(raw, 0, 4) == 0x56535042 && get(raw, 4, 4) != 1) {
    r.result = LoadResult::incompatible;
    fclose(f);
    return r;
  }
  const auto size = get(raw, 16, 4);
  if (ok && get(raw, 0, 4) == 0x56535042 && size && size <= limit &&
      get(raw, 8, 8)) {
    raw.resize(24 + size);
    ok = fread(raw.data() + 20, 1, size + 4, f) == size + 4 && fgetc(f) == EOF;
  } else
    ok = false;
  bool error = ferror(f);
  if (fclose(f) || error) {
    r.result = LoadResult::ioError;
    return r;
  }
#endif
  if (!ok)
    return r;
  auto expected = get(raw, 20 + size, 4);
  raw.resize(20 + size);
  if (checksum(raw) != expected)
    return r;
  r.generation = get(raw, 8, 8);
  r.payload.assign(raw.begin() + 20, raw.end());
  r.result = LoadResult::loaded;
  return r;
}
bool makeDir(const char *p) {
#ifdef __vita__
  SceIoStat st{};
  if (sceIoGetstat(p, &st) >= 0)
    return SCE_S_ISDIR(st.st_mode);
  return sceIoMkdir(p, 0777) >= 0;
#else
  return mkdir(p, 0777) == 0 || errno == EEXIST;
#endif
}
bool removeSlot(int i) {
#ifdef __vita__
  int result = sceIoRemove(files[i]);
  return result >= 0 || static_cast<unsigned>(result) == 0x80010002u;
#else
  return std::remove(files[i]) == 0 || errno == ENOENT;
#endif
}
struct Slots {
  Record a = readSlot(0), b = readSlot(1);
  int latest() const { return b.generation > a.generation ? 1 : 0; }
  const Record &current() const { return latest() ? b : a; }
  LoadResult status() const {
    for (auto e : {LoadResult::ioError, LoadResult::incompatible,
                   LoadResult::loaded, LoadResult::damaged})
      if (a.result == e || b.result == e)
        return e;
    return LoadResult::missing;
  }
};
} // namespace
LoadResult SaveStore::restore(Snapshot &out) const {
  Slots slots;
  auto result = slots.status();
  if (result == LoadResult::loaded)
    out = slots.current().payload;
  return result;
}
bool SaveStore::clear() const {
  Slots slots;
  if (slots.status() == LoadResult::ioError)
    return false;
  // Keep the latest playable snapshot until all older copies are gone.
  int latest = slots.latest();
  if (!removeSlot(1 - latest) || !removeSlot(latest))
    return false;
#ifdef __vita__
  sceIoSync("ux0:", 0);
#endif
  return true;
}
bool SaveStore::checkpoint(const Snapshot &snapshot) const {
  if (snapshot.empty() || snapshot.size() > limit)
    return false;
#ifdef __vita__
  if (!makeDir("ux0:data"))
    return false;
#endif
  if (!makeDir(root) || !makeDir(folder))
    return false;
  Slots slots;
  if (slots.status() != LoadResult::missing &&
      slots.status() != LoadResult::loaded)
    return false;
  const auto &last = slots.current();
  if (last.payload == snapshot)
    return true;
  if (last.generation == UINT64_MAX)
    return false;
  Snapshot bytes;
  bytes.reserve(snapshot.size() + 24);
  put(bytes, 0x56535042, 4);
  put(bytes, 1, 4);
  put(bytes, last.generation + 1, 8);
  put(bytes, snapshot.size(), 4);
  bytes.insert(bytes.end(), snapshot.begin(), snapshot.end());
  put(bytes, checksum(bytes), 4);
  // Only replace the older generation. A torn write leaves the latest intact.
  int target = 1 - slots.latest();
  // Some Vita I/O implementations leave stale trailing bytes on a shorter
  // overwrite. Recreate only the inactive slot, keeping the valid one intact.
  if (!removeSlot(target))
    return false;
#ifdef __vita__
  int fd =
      sceIoOpen(files[target], SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
  if (fd < 0)
    return false;
  bool ok = sceIoWrite(fd, bytes.data(), bytes.size()) == int(bytes.size());
  if (sceIoClose(fd) < 0)
    ok = false;
  if (ok)
    sceIoSync("ux0:", 0);
#else
  FILE *f = fopen(files[target], "wb");
  if (!f)
    return false;
  bool ok = fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size() &&
            fflush(f) == 0;
  if (ok)
    ok = fsync(fileno(f)) == 0;
  if (fclose(f))
    ok = false;

#endif
  return ok && readSlot(target).payload == snapshot;
}
} // namespace vita
