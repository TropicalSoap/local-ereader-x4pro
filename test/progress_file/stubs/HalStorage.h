#pragma once
// In-memory card for ProgressFile tests, with the faults a power cut can leave.

#include <fcntl.h>  // O_RDONLY, O_RDWR, O_CREAT, O_TRUNC, as the host build uses

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fake {
inline std::map<std::string, std::shared_ptr<std::vector<uint8_t>>> files;
// Next write() stores only this many bytes (-1: no fault).
inline int shortWriteBytes = -1;
// Next rename() fails after the caller has already removed the destination.
inline bool failRename = false;
// Next open() fails (a card that refuses the file).
inline bool failOpen = false;
// Next sync() fails: the bytes sat in the write buffer and never reached the
// card, so the slot keeps what it held before.
inline bool failSync = false;
// remove/rename/create calls: a save that changes no directory entry keeps this at 0.
inline int metaOps = 0;
inline void reset() {
  files.clear();
  shortWriteBytes = -1;
  failRename = false;
  failOpen = false;
  failSync = false;
  metaOps = 0;
}
inline void put(const std::string& path, std::vector<uint8_t> bytes) {
  files[path] = std::make_shared<std::vector<uint8_t>>(std::move(bytes));
}
inline bool has(const std::string& path) { return files.count(path) != 0; }
}  // namespace fake

class HalFile {
 public:
  std::shared_ptr<std::vector<uint8_t>> node;
  size_t pos = 0;
  // Bytes written since the last sync(), undone if that sync() fails.
  std::shared_ptr<std::vector<uint8_t>> before;
  size_t write(const uint8_t* buf, size_t count) {
    if (!node) return 0;
    if (!before) before = std::make_shared<std::vector<uint8_t>>(*node);
    size_t n = count;
    if (fake::shortWriteBytes >= 0) {
      n = std::min(count, static_cast<size_t>(fake::shortWriteBytes));
      fake::shortWriteBytes = -1;
    }
    // Positional, like SdFat: overwrite in place, grow only past the end.
    if (node->size() < pos + n) node->resize(pos + n);
    std::memcpy(node->data() + pos, buf, n);
    pos += n;
    return n;
  }
  bool seekSet(size_t p) {
    if (!node || p > node->size()) return false;
    pos = p;
    return true;
  }
  explicit operator bool() const { return node != nullptr; }
  int read(void* buf, size_t count) {
    if (!node) return -1;
    const size_t n = std::min(count, node->size() - pos);
    std::memcpy(buf, node->data() + pos, n);
    pos += n;
    return static_cast<int>(n);
  }
  void flush() {}
  bool sync() {
    if (!node) return false;
    if (fake::failSync) {
      fake::failSync = false;
      if (before) *node = *before;
      before.reset();
      return false;
    }
    before.reset();
    return true;
  }
};

class HalStorage {
 public:
  bool openFileForRead(const char*, const std::string& path, HalFile& f) {
    const auto it = fake::files.find(path);
    if (it == fake::files.end()) return false;
    f.node = it->second;
    f.pos = 0;
    return true;
  }
  bool openFileForWrite(const char*, const std::string& path, HalFile& f) {
    fake::put(path, {});
    f.node = fake::files[path];
    f.pos = 0;
    return true;
  }
  HalFile open(const char* path, int oflag) {
    HalFile f;
    if (fake::failOpen) {
      fake::failOpen = false;
      return f;
    }
    auto it = fake::files.find(path);
    if (it == fake::files.end()) {
      if (!(oflag & O_CREAT)) return f;
      ++fake::metaOps;
      fake::put(path, {});
      it = fake::files.find(path);
    } else if (oflag & O_TRUNC) {
      ++fake::metaOps;
      it->second->clear();
    }
    f.node = it->second;
    return f;
  }
  bool remove(const char* path) {
    ++fake::metaOps;
    return fake::files.erase(path) != 0;
  }
  bool rename(const char* from, const char* to) {
    ++fake::metaOps;
    if (fake::failRename) {
      fake::failRename = false;
      return false;
    }
    const auto it = fake::files.find(from);
    if (it == fake::files.end() || fake::files.count(to)) return false;  // SdFat: no overwrite
    fake::files[to] = it->second;
    fake::files.erase(it);
    return true;
  }
};

inline HalStorage Storage;
