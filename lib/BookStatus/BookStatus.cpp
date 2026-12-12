#include "BookStatus.h"

#include <algorithm>

namespace BookStatus {

bool matches(const Filter filter, const Status status) {
  switch (filter) {
    case Filter::Reading:
      return status == Status::Reading;
    case Filter::Unread:
      return status == Status::Unread;
    case Filter::Finished:
      return status == Status::Finished;
    case Filter::All:
    default:
      return true;
  }
}

Sort nextSort(const Sort sort) {
  // Each kind opens in its natural direction (newest first, A-Z), then flips.
  const bool natural = sort.kind == 0 ? sort.descending : !sort.descending;
  if (natural) return Sort{sort.kind, !sort.descending};
  const uint8_t kind = static_cast<uint8_t>((sort.kind + 1) % 3);
  return Sort{kind, kind == 0};
}

const char* sortLabel(const Sort sort) {
  switch (sort.kind) {
    case 1:
      return sort.descending ? "SORT TITLE Z-A" : "SORT TITLE A-Z";
    case 2:
      return sort.descending ? "SORT AUTHOR Z-A" : "SORT AUTHOR A-Z";
    default:
      return sort.descending ? "SORT NEWEST" : "SORT OLDEST";
  }
}

std::vector<uint16_t> filterOrder(const std::vector<std::string>& pathsInOrder, const Store& store,
                                  const Filter filter) {
  std::vector<uint16_t> out;
  for (size_t i = 0; i < pathsInOrder.size() && i < 0xFFFF; ++i) {
    if (matches(filter, store.statusOf(pathsInOrder[i]))) out.push_back(static_cast<uint16_t>(i));
  }
  return out;
}
namespace {

constexpr char kMagic[4] = {'B', 'K', 'S', 'T'};
constexpr size_t kHeader = 4 + 1 + 2;
constexpr size_t kEntry = 6;
constexpr size_t kCrc = 4;

uint32_t crc32(const uint8_t* data, size_t n) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; ++i) {
    crc ^= data[i];
    for (int b = 0; b < 8; ++b) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

void putU32(std::string& s, uint32_t v) {
  for (int i = 0; i < 4; ++i) s.push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
}

uint32_t getU32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

uint8_t clampPercent(int percent) { return static_cast<uint8_t>(std::clamp(percent, 0, 100)); }

}  // namespace

Status classify(const bool opened, const int percent, const bool finished) {
  if (finished || percent >= kFinishedPercent) return Status::Finished;
  if (!opened || percent <= 0) return Status::Unread;
  return Status::Reading;
}

uint32_t pathHash(std::string_view path) {
  uint32_t h = 2166136261u;
  for (const char c : path) {
    h ^= static_cast<uint8_t>(c);
    h *= 16777619u;
  }
  return h;
}

bool Store::parse(std::string_view bytes) {
  entries_.clear();
  const auto* p = reinterpret_cast<const uint8_t*>(bytes.data());
  if (bytes.size() < kHeader + kCrc || !std::equal(kMagic, kMagic + 4, bytes.data()) || p[4] != kVersion) {
    return false;
  }
  const size_t count = static_cast<size_t>(p[5]) | (static_cast<size_t>(p[6]) << 8);
  if (count > kMaxBooks || bytes.size() != kHeader + count * kEntry + kCrc) return false;
  if (getU32(p + bytes.size() - kCrc) != crc32(p, bytes.size() - kCrc)) return false;
  entries_.reserve(count);
  uint32_t prev = 0;
  for (size_t i = 0; i < count; ++i) {
    const uint8_t* e = p + kHeader + i * kEntry;
    Entry entry;
    entry.hash = getU32(e);
    entry.percent = std::min<uint8_t>(e[4], 100);
    entry.flags = e[5] & 1u;
    if (i > 0 && entry.hash <= prev) {  // must be strictly sorted: anything else is damage
      entries_.clear();
      return false;
    }
    prev = entry.hash;
    entries_.push_back(entry);
  }
  return true;
}

std::string Store::serialize() const {
  std::string out(kMagic, 4);
  out.push_back(static_cast<char>(kVersion));
  const size_t count = std::min(entries_.size(), kMaxBooks);
  out.push_back(static_cast<char>(count & 0xFF));
  out.push_back(static_cast<char>((count >> 8) & 0xFF));
  for (size_t i = 0; i < count; ++i) {
    putU32(out, entries_[i].hash);
    out.push_back(static_cast<char>(entries_[i].percent));
    out.push_back(static_cast<char>(entries_[i].flags));
  }
  putU32(out, crc32(reinterpret_cast<const uint8_t*>(out.data()), out.size()));
  return out;
}

const Entry* Store::find(std::string_view path) const {
  const uint32_t h = pathHash(path);
  auto it =
      std::lower_bound(entries_.begin(), entries_.end(), h, [](const Entry& e, uint32_t v) { return e.hash < v; });
  return it != entries_.end() && it->hash == h ? &*it : nullptr;
}

Entry* Store::findMutable(uint32_t h) {
  auto it =
      std::lower_bound(entries_.begin(), entries_.end(), h, [](const Entry& e, uint32_t v) { return e.hash < v; });
  return it != entries_.end() && it->hash == h ? &*it : nullptr;
}

Status Store::statusOf(std::string_view path) const {
  const Entry* e = find(path);
  return e ? classify(true, e->percent, e->finished()) : Status::Unread;
}

bool Store::noteClose(std::string_view path, const int percent, const bool finished) {
  const uint32_t h = pathHash(path);
  const uint8_t pct = clampPercent(percent);
  const uint8_t flag = (finished || pct >= kFinishedPercent) ? 1u : 0u;
  if (Entry* e = findMutable(h)) {
    const uint8_t flags = static_cast<uint8_t>(e->flags | flag);
    if (e->percent == pct && e->flags == flags) return false;
    e->percent = pct;
    e->flags = flags;
    return true;
  }
  if (entries_.size() >= kMaxBooks) return false;
  Entry e;
  e.hash = h;
  e.percent = pct;
  e.flags = flag;
  entries_.insert(
      std::upper_bound(entries_.begin(), entries_.end(), h, [](uint32_t v, const Entry& x) { return v < x.hash; }), e);
  return true;
}

bool Store::noteMove(std::string_view from, std::string_view to) {
  const Entry* src = find(from);
  if (src == nullptr || from == to) return false;
  const Entry moved = *src;
  noteRemove(from);
  noteRemove(to);
  noteClose(to, moved.percent, moved.finished());
  return true;
}

bool Store::noteRemove(std::string_view path) {
  const uint32_t h = pathHash(path);
  auto it =
      std::lower_bound(entries_.begin(), entries_.end(), h, [](const Entry& e, uint32_t v) { return e.hash < v; });
  if (it == entries_.end() || it->hash != h) return false;
  entries_.erase(it);
  return true;
}

bool load(GoalVault::Fs& fs, Store& store) {
  store.clear();
  GoalVault::recover(fs, kPath);
  std::string bytes;
  if (!fs.exists(kPath) || !fs.read(kPath, bytes, kHeader + kMaxBooks * kEntry + kCrc)) return false;
  return store.parse(bytes);
}

bool save(GoalVault::Fs& fs, const Store& store) { return GoalVault::saveAtomic(fs, kPath, store.serialize()); }

}  // namespace BookStatus
