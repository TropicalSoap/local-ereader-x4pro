#include "ReadingLog.h"

#include <GoalVault.h>
#include <HalClock.h>
#include <Logging.h>
#include <ReadingCalendar.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <mutex>

#include "CrossPointSettings.h"
#include "GoalVaultSd.h"

ReadingDay* ReadingLog::findDay(const uint32_t ymd) {
  for (auto& day : days) {
    if (day.ymd == ymd) return &day;
  }
  return nullptr;
}

void ReadingLog::trimOldDays() {
  if (static_cast<int>(days.size()) <= ReadingCalendar::kMaxStoredDays) return;
  std::sort(days.begin(), days.end(), [](const ReadingDay& a, const ReadingDay& b) { return a.ymd < b.ymd; });
  const size_t drop = days.size() - static_cast<size_t>(ReadingCalendar::kMaxStoredDays);
  days.erase(days.begin(), days.begin() + static_cast<std::ptrdiff_t>(drop));
}

void ReadingLog::toJson(JsonDocument& doc) const {
  JsonArray arr = doc["days"].to<JsonArray>();
  for (const auto& day : days) {
    JsonObject obj = arr.add<JsonObject>();
    obj["ymd"] = day.ymd;
    obj["pages"] = day.pages;
  }
  if (!goals.empty()) {
    JsonArray garr = doc["goals"].to<JsonArray>();
    for (const auto& goal : goals) {
      JsonObject g = garr.add<JsonObject>();
      g["path"] = goal.bookPath;
      g["title"] = goal.bookTitle;
      g["due"] = goal.dueYmd;
      g["created"] = goal.createdYmd;
      g["start"] = goal.startPercent;
      g["last"] = goal.lastPercent;
      g["pagesLeft"] = goal.lastPagesLeft;
      g["hasPages"] = goal.hasPageEstimate;
      g["quotaHit"] = goal.quotaHitYmd;
      g["done"] = goal.finishedNotified;
      g["leftAtStart"] = goal.pagesLeftAtDayStart;
      g["needAtStart"] = goal.needAtDayStart;
      g["dayStart"] = goal.dayStartYmd;
      g["turnsDone"] = goal.turnsDone;
      g["dayStartPct"] = goal.dayStartPercent;
      g["keep"] = goal.keepYmd;
    }
  }
}

bool ReadingLog::fromJson(JsonVariantConst doc) {
  days.clear();
  JsonArrayConst arr = doc["days"].as<JsonArrayConst>();
  days.reserve(arr.size());
  for (JsonObjectConst obj : arr) {
    ReadingDay day;
    day.ymd = obj["ymd"] | 0u;
    day.pages = obj["pages"] | 0u;
    if (day.ymd == 0) continue;
    uint16_t y = 0;
    uint8_t m = 0, d = 0;
    ReadingCalendar::unpackYmd(day.ymd, y, m, d);
    if (!ReadingCalendar::yearIsSane(y)) continue;
    days.push_back(day);
  }
  trimOldDays();
  goals.clear();
  JsonArrayConst garr = doc["goals"].as<JsonArrayConst>();
  if (!garr.isNull()) {
    for (JsonObjectConst obj : garr) {
      ReadingGoal g;
      if (parseGoal(obj, g)) goals.push_back(g);
      if (static_cast<int>(goals.size()) >= kMaxGoals) break;
    }
  } else {
    JsonObjectConst g = doc["goal"].as<JsonObjectConst>();
    ReadingGoal one;
    if (!g.isNull() && parseGoal(g, one)) goals.push_back(one);
  }
  dirty = false;
  return true;
}

bool ReadingLog::parseGoal(JsonObjectConst obj, ReadingGoal& out) {
  const char* path = obj["path"] | "";
  if (!path[0]) return false;
  uint32_t due = obj["due"] | 0u;
  if (!ReadingCalendar::ymdIsSane(due)) return false;
  out.bookPath = path;
  out.bookTitle = obj["title"] | "";
  out.dueYmd = due;
  out.createdYmd = obj["created"] | 0u;
  out.startPercent = obj["start"] | 0.0f;
  out.lastPercent = obj["last"] | 0.0f;
  out.lastPagesLeft = obj["pagesLeft"] | 0u;
  out.hasPageEstimate = obj["hasPages"] | false;
  out.quotaHitYmd = obj["quotaHit"] | 0u;
  out.finishedNotified = obj["done"] | false;
  out.pagesLeftAtDayStart = obj["leftAtStart"] | 0u;
  out.needAtDayStart = obj["needAtStart"] | 0u;
  out.dayStartYmd = obj["dayStart"] | 0u;
  out.turnsDone = obj["turnsDone"] | 0u;
  out.dayStartPercent = obj["dayStartPct"] | out.lastPercent;
  out.keepYmd = obj["keep"] | 0u;
  return true;
}

ReadingGoal* ReadingLog::findGoal(const char* path) {
  if (!path || !path[0]) return nullptr;
  for (auto& g : goals) {
    if (g.bookPath == path) return &g;
  }
  return nullptr;
}

const ReadingGoal* ReadingLog::findGoal(const char* path) const {
  if (!path || !path[0]) return nullptr;
  for (const auto& g : goals) {
    if (g.bookPath == path) return &g;
  }
  return nullptr;
}

void ReadingLog::notePageTurn(const uint32_t ymd) {
  uint16_t y = 0;
  uint8_t m = 0, d = 0;
  ReadingCalendar::unpackYmd(ymd, y, m, d);
  if (!ReadingCalendar::yearIsSane(y)) return;
  {
    std::lock_guard<std::mutex> lock(storeMutex);
    if (ReadingDay* existing = findDay(ymd)) {
      existing->pages++;
    } else {
      days.push_back(ReadingDay{ymd, 1});
      trimOldDays();
    }
    dirty = true;
  }
  maybeFlush();
}

void ReadingLog::notePageTurnNow() {
  uint16_t y = 0;
  uint8_t m = 0, d = 0;
  if (!halClock.getDate(y, m, d, SETTINGS.clockUtcOffsetQ)) return;
  notePageTurn(ReadingCalendar::packYmd(y, m, d));
}

void ReadingLog::snapIfNewDay(ReadingGoal& goal, const uint32_t todayYmd, const uint32_t freezePagesLeft) {
  const auto snap =
      ReadingCalendar::snapGoalDay({goal.pagesLeftAtDayStart, goal.needAtDayStart, goal.dayStartYmd, goal.turnsDone},
                                   freezePagesLeft, todayYmd, daysLeftLocked(goal.bookPath.c_str(), todayYmd));
  const bool newDay = snap.dayStartYmd != goal.dayStartYmd;
  goal.pagesLeftAtDayStart = snap.pagesLeftAtDayStart;
  goal.needAtDayStart = snap.needAtDayStart;
  goal.dayStartYmd = snap.dayStartYmd;
  goal.turnsDone = snap.turnsDone;
  if (newDay) {
    // Today's chunk starts where the reader stood this morning.
    goal.dayStartPercent = goal.lastPercent;
    queueChunkLocked(goal, todayYmd, false, false);
  }
}

void ReadingLog::queueChunkLocked(const ReadingGoal& goal, const uint32_t todayYmd, const bool done, const bool keep) {
  if (goal.needAtDayStart == 0 || goal.dayStartYmd != todayYmd) return;
  // Newer news about the same chunk replaces the queued line (done and keep only ever turn on).
  for (auto& p : pendingChunks) {
    if (p.bookPath == goal.bookPath && p.ymd == todayYmd) {
      p.done = p.done || done;
      p.keep = p.keep || keep;
      return;
    }
  }
  if (pendingChunks.size() >= static_cast<size_t>(kMaxGoals) * 2) return;
  PendingChunk c;
  c.bookPath = goal.bookPath;
  c.ymd = todayYmd;
  c.startPercent = goal.dayStartPercent;
  c.pages = goal.needAtDayStart;
  c.pagesLeftAtStart = goal.pagesLeftAtDayStart;
  c.remDays = daysLeftLocked(goal.bookPath.c_str(), todayYmd);
  c.done = done;
  c.keep = keep;
  pendingChunks.push_back(std::move(c));
  dirty = true;
}

void ReadingLog::noteBookPageTurn(const char* bookPath, const ReadingCalendar::TurnDir dir) {
  uint32_t today = 0;
  if (!currentYmd(today)) return;
  uint16_t y = 0;
  uint8_t m = 0, d = 0;
  ReadingCalendar::unpackYmd(today, y, m, d);
  if (!ReadingCalendar::yearIsSane(y)) return;

  bool flushNow = false;
  {
    std::lock_guard<std::mutex> lock(storeMutex);
    if (ReadingDay* existing = findDay(today)) {
      existing->pages++;
    } else {
      days.push_back(ReadingDay{today, 1});
      trimOldDays();
    }
    dirty = true;
    ReadingGoal* g = findGoal(bookPath);
    if (g) {
      if (g->hasPageEstimate) {
        const bool newDay = g->dayStartYmd != today;
        snapIfNewDay(*g, today, g->lastPagesLeft);
        flushNow = newDay;
      }
      g->turnsDone = ReadingCalendar::applyTurn(g->turnsDone, dir);
    }
  }
  if (flushNow)
    flush();
  else
    maybeFlush();
}

void ReadingLog::maybeFlush() {
  {
    std::lock_guard<std::mutex> lock(storeMutex);
    if (!dirty) return;
    const unsigned long now = millis();
    if (lastFlushMs != 0 && (now - lastFlushMs) < 60000UL) return;
  }
  flush();
}

void ReadingLog::flush() {
  {
    std::lock_guard<std::mutex> lock(storeMutex);
    if (!dirty) return;
    // Claim the flush before the SD write. A page turn during the write sets
    // dirty again and is saved on the next flush, instead of being cleared
    // by this one after its snapshot was taken.
    dirty = false;
  }
  if (!saveToFile()) {
    std::lock_guard<std::mutex> lock(storeMutex);
    dirty = true;
    return;
  }
  std::vector<std::pair<uint32_t, uint32_t>> snapshot;
  std::vector<PendingChunk> chunks;
  {
    std::lock_guard<std::mutex> lock(storeMutex);
    lastFlushMs = millis();
    snapshot.reserve(days.size());
    for (const auto& day : days) snapshot.emplace_back(day.ymd, day.pages);
    chunks.swap(pendingChunks);
  }
  // The shared vault copies (days.jsonl, chunks.jsonl) follow the log; the log stays the source of truth.
  GoalVaultSd::mirrorDays(snapshot);
  if (!chunks.empty() && !GoalVaultSd::saveChunks(chunks)) {
    // Keep them for the next save rather than losing a chunk.
    std::lock_guard<std::mutex> lock(storeMutex);
    for (auto& c : chunks) {
      if (pendingChunks.size() < static_cast<size_t>(kMaxGoals) * 2) pendingChunks.push_back(std::move(c));
    }
    dirty = true;
  }
}

void ReadingLog::keepReading(const char* path) {
  uint32_t today = 0;
  if (!currentYmd(today)) return;
  {
    std::lock_guard<std::mutex> lock(storeMutex);
    ReadingGoal* g = findGoal(path);
    if (!g || g->keepYmd == today) return;
    g->keepYmd = today;
    dirty = true;
    queueChunkLocked(*g, today, true, true);
  }
  maybeFlush();
}

uint32_t ReadingLog::pagesOn(const uint32_t ymd) const {
  std::lock_guard<std::mutex> lock(storeMutex);
  for (const auto& day : days) {
    if (day.ymd == ymd) return day.pages;
  }
  return 0;
}

ReadingCalendar::ReadingPace ReadingLog::recentPace(const uint32_t todayYmd) const {
  ReadingCalendar::ReadingPace pace;
  std::lock_guard<std::mutex> lock(storeMutex);
  for (const auto& day : days) ReadingCalendar::addPaceDay(pace, day.ymd, day.pages, todayYmd);
  return pace;
}

bool ReadingLog::currentYmd(uint32_t& ymd) const {
  uint16_t y = 0;
  uint8_t m = 0, d = 0;
  if (!halClock.getDate(y, m, d, SETTINGS.clockUtcOffsetQ)) return false;
  ymd = ReadingCalendar::packYmd(y, m, d);
  return true;
}

void ReadingLog::dumpToday() {
  uint16_t y = 0;
  uint8_t m = 0, d = 0;
  if (!halClock.getDate(y, m, d, SETTINGS.clockUtcOffsetQ)) {
    LOG_INF("READ", "reading log skipped (no date)");
    return;
  }
  const uint32_t ymd = ReadingCalendar::packYmd(y, m, d);
  LOG_INF("READ", "today %lu pages (ymd=%lu)", static_cast<unsigned long>(pagesOn(ymd)),
          static_cast<unsigned long>(ymd));
}

void ReadingLog::setGoal(const char* path, const char* title, const uint32_t dueYmd, const uint32_t createdYmd,
                         const float startPercent) {
  if (!path || !path[0]) return;
  if (!ReadingCalendar::ymdIsSane(dueYmd)) return;
  {
    std::lock_guard<std::mutex> lock(storeMutex);
    ReadingGoal* existing = findGoal(path);
    if (!existing) {
      if (static_cast<int>(goals.size()) >= kMaxGoals) goals.erase(goals.begin());
      goals.push_back(ReadingGoal{});
      existing = &goals.back();
      existing->bookPath = path;
    }
    if (title && title[0]) existing->bookTitle = title;
    existing->dueYmd = dueYmd;
    existing->createdYmd = createdYmd;
    existing->startPercent = startPercent;
    existing->lastPercent = startPercent;
    existing->finishedNotified = false;
    existing->quotaHitYmd = 0;
    existing->pagesLeftAtDayStart = 0;
    existing->needAtDayStart = 0;
    existing->dayStartYmd = 0;
    existing->turnsDone = 0;
    dirty = true;
  }
  flush();
}

void ReadingLog::remapPath(const char* oldPath, const char* newPath) {
  if (!oldPath || !oldPath[0] || !newPath || !newPath[0]) return;
  if (std::strcmp(oldPath, newPath) == 0) return;
  bool drop = false;
  {
    std::lock_guard<std::mutex> lock(storeMutex);
    ReadingGoal* g = findGoal(oldPath);
    if (!g) return;
    if (findGoal(newPath)) {
      drop = true;
    } else {
      g->bookPath = newPath;
      dirty = true;
    }
  }
  if (drop) {
    clearGoal(oldPath);
    return;
  }
  flush();
}

void ReadingLog::setDue(const char* path, const uint32_t dueYmd) {
  if (!ReadingCalendar::ymdIsSane(dueYmd)) return;
  {
    std::lock_guard<std::mutex> lock(storeMutex);
    ReadingGoal* existing = findGoal(path);
    if (!existing) return;
    existing->dueYmd = dueYmd;
    existing->quotaHitYmd = 0;
    existing->finishedNotified = false;
    existing->pagesLeftAtDayStart = 0;
    existing->needAtDayStart = 0;
    existing->dayStartYmd = 0;
    existing->turnsDone = 0;
    dirty = true;
  }
  flush();
}

void ReadingLog::clearGoal(const char* path) {
  if (!path) return;
  {
    std::lock_guard<std::mutex> lock(storeMutex);
    for (auto it = goals.begin(); it != goals.end(); ++it) {
      if (it->bookPath == path) {
        goals.erase(it);
        dirty = true;
        break;
      }
    }
  }
  flush();
}

void ReadingLog::syncProgress(const char* path, const char* title, const float progress01, const uint32_t pagesLeft,
                              const bool hasPageEstimate) {
  bool flushNow = false;
  bool maybe = false;
  {
    std::lock_guard<std::mutex> lock(storeMutex);
    ReadingGoal* g = findGoal(path);
    if (!g) return;
    float p = progress01;
    if (p < 0.0f) p = 0.0f;
    if (p > 1.0f) p = 1.0f;
    const bool titleChanged = title && title[0] && g->bookTitle != title;
    const bool same =
        !titleChanged && g->lastPercent == p && g->lastPagesLeft == pagesLeft && g->hasPageEstimate == hasPageEstimate;

    uint32_t today = 0;
    const bool dated = currentYmd(today);
    const bool needsSnap = dated && hasPageEstimate && g->dayStartYmd != today;
    if (same && !needsSnap) return;

    if (needsSnap) snapIfNewDay(*g, today, g->hasPageEstimate ? g->lastPagesLeft : pagesLeft);
    if (title && title[0]) g->bookTitle = title;
    g->lastPercent = p;
    g->lastPagesLeft = pagesLeft;
    g->hasPageEstimate = hasPageEstimate;
    dirty = true;
    if (needsSnap)
      flushNow = true;
    else
      maybe = true;
  }
  if (flushNow)
    flush();
  else if (maybe)
    maybeFlush();
}

int ReadingLog::daysLeftLocked(const char* path, const uint32_t todayYmd) const {
  const ReadingGoal* g = findGoal(path);
  if (!g) return 1;
  const int d = ReadingCalendar::daysBetween(todayYmd, g->dueYmd);
  return d < 1 ? 1 : d;
}

int ReadingLog::daysLeft(const char* path, const uint32_t todayYmd) const {
  std::lock_guard<std::mutex> lock(storeMutex);
  return daysLeftLocked(path, todayYmd);
}

ReadingCalendar::DailyPace ReadingLog::paceOf(const ReadingGoal& goal, const uint32_t todayYmd) const {
  int days = ReadingCalendar::daysBetween(todayYmd, goal.dueYmd);
  if (days < 1) days = 1;
  return ReadingCalendar::dailyPace(goal.hasPageEstimate, goal.lastPagesLeft, goal.needAtDayStart, goal.turnsDone,
                                    goal.dayStartYmd, todayYmd, days);
}

ReadingCalendar::DailyPace ReadingLog::paceFor(const char* path, const uint32_t todayYmd) const {
  std::lock_guard<std::mutex> lock(storeMutex);
  const ReadingGoal* g = findGoal(path);
  if (!g) return {};
  return paceOf(*g, todayYmd);
}

ReadingGoalNotice ReadingLog::takeNotice(const char* path, const uint32_t todayYmd) {
  ReadingGoalNotice notice = ReadingGoalNotice::None;
  {
    std::lock_guard<std::mutex> lock(storeMutex);
    ReadingGoal* g = findGoal(path);
    if (!g) return ReadingGoalNotice::None;
    if (g->lastPercent >= 0.995f && !g->finishedNotified) {
      g->finishedNotified = true;
      dirty = true;
      notice = ReadingGoalNotice::Finished;
    } else {
      const auto pace = paceOf(*g, todayYmd);
      if (GoalVault::chunkPromptDue(pace.need, pace.remaining, g->quotaHitYmd, todayYmd)) {
        g->quotaHitYmd = todayYmd;
        dirty = true;
        queueChunkLocked(*g, todayYmd, true, false);
        notice = ReadingGoalNotice::Quota;
      }
    }
  }
  if (notice != ReadingGoalNotice::None) flush();
  return notice;
}
