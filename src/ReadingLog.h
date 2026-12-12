#pragma once

#include <PersistableStore.h>
#include <ReadingCalendar.h>

#include <cstdint>
#include <string>
#include <vector>

struct ReadingDay {
  uint32_t ymd = 0;
  uint32_t pages = 0;
};

struct ReadingGoal {
  std::string bookPath;
  std::string bookTitle;
  uint32_t dueYmd = 0;
  uint32_t createdYmd = 0;
  float startPercent = 0.0f;
  float lastPercent = 0.0f;
  uint32_t lastPagesLeft = 0;
  bool hasPageEstimate = false;
  uint32_t quotaHitYmd = 0;
  bool finishedNotified = false;
  uint32_t pagesLeftAtDayStart = 0;
  uint32_t needAtDayStart = 0;
  uint32_t dayStartYmd = 0;
  uint32_t turnsDone = 0;
  float dayStartPercent = 0.0f;  // progress when today's chunk began (chunks.jsonl startPct)
  uint32_t keepYmd = 0;          // day "Keep reading" was picked for this goal
};

// One chunks.jsonl update waiting for the next reading-log save.
struct PendingChunk {
  std::string bookPath;
  uint32_t ymd = 0;
  float startPercent = 0.0f;
  uint32_t pages = 0;
  uint32_t pagesLeftAtStart = 0;
  int remDays = 1;
  bool done = false;
  bool keep = false;
};

enum class ReadingGoalNotice { None, Quota, Finished };

class ReadingLog : public PersistableStore<ReadingLog> {
  std::vector<ReadingDay> days;
  std::vector<ReadingGoal> goals;
  std::vector<PendingChunk> pendingChunks;
  bool dirty = false;
  unsigned long lastFlushMs = 0;

  ReadingLog() = default;
  friend class PersistableStore<ReadingLog>;

  ReadingDay* findDay(uint32_t ymd);
  ReadingGoal* findGoal(const char* path);
  const ReadingGoal* findGoal(const char* path) const;
  int daysLeftLocked(const char* path, uint32_t todayYmd) const;
  void trimOldDays();
  void snapIfNewDay(ReadingGoal& goal, uint32_t todayYmd, uint32_t freezePagesLeft);
  void queueChunkLocked(const ReadingGoal& goal, uint32_t todayYmd, bool done, bool keep);
  static bool parseGoal(JsonObjectConst obj, ReadingGoal& out);

 public:
  static constexpr int kMaxGoals = 10;
  static const char* getFilePath() { return "/.crosspoint/reading_log.json"; }
  void toJson(JsonDocument& doc) const;
  bool fromJson(JsonVariantConst doc);

  void notePageTurn(uint32_t ymd);
  void notePageTurnNow();
  void noteBookPageTurn(const char* bookPath, ReadingCalendar::TurnDir dir);
  void maybeFlush();
  void flush();

  uint32_t pagesOn(uint32_t ymd) const;
  // Pages a day at the reader's own pace over the last two weeks; see ReadingCalendar::ReadingPace.
  ReadingCalendar::ReadingPace recentPace(uint32_t todayYmd) const;
  const std::vector<ReadingDay>& getDays() const { return days; }
  void dumpToday();
  bool currentYmd(uint32_t& ymd) const;

  const std::vector<ReadingGoal>& getGoals() const { return goals; }
  const ReadingGoal* goalFor(const char* path) const { return findGoal(path); }
  bool hasGoal() const { return !goals.empty(); }
  bool hasGoal(const char* path) const { return findGoal(path) != nullptr; }
  void setGoal(const char* path, const char* title, uint32_t dueYmd, uint32_t createdYmd, float startPercent);
  void setDue(const char* path, uint32_t dueYmd);
  void remapPath(const char* oldPath, const char* newPath);
  void clearGoal(const char* path);
  void syncProgress(const char* path, const char* title, float progress01, uint32_t pagesLeft, bool hasPageEstimate);
  ReadingCalendar::DailyPace paceOf(const ReadingGoal& goal, uint32_t todayYmd) const;
  ReadingCalendar::DailyPace paceFor(const char* path, uint32_t todayYmd) const;
  int daysLeft(const char* path, uint32_t todayYmd) const;
  ReadingGoalNotice takeNotice(const char* path, uint32_t todayYmd);
  // "Keep reading" on today's chunk prompt: recorded on the chunk, no new prompt today.
  void keepReading(const char* path);
};

#define READING_LOG ReadingLog::getInstance()
