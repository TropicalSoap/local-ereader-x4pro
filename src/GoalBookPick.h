#pragma once

#include <cstring>

namespace GoalBookPick {

constexpr int kMaxRecents = 10;
constexpr int kMaxStoredGoals = 10;
constexpr int kMaxCandidates = kMaxRecents + kMaxStoredGoals;

struct PathTitle {
  const char* path;
  const char* title;
};

struct Candidate {
  const char* path;
  const char* title;
  bool hasGoal;
};

inline bool samePath(const char* a, const char* b) { return a && b && std::strcmp(a, b) == 0; }

inline bool already(const Candidate* out, const int n, const char* path) {
  for (int i = 0; i < n; ++i)
    if (samePath(out[i].path, path)) return true;
  return false;
}

inline bool inGoals(const PathTitle* goals, const int nGoals, const char* path) {
  for (int i = 0; i < nGoals; ++i)
    if (samePath(goals[i].path, path)) return true;
  return false;
}

inline int collect(Candidate* out, const int cap, const PathTitle* recents, const int nRecents, const PathTitle* goals,
                   const int nGoals) {
  if (!out || cap <= 0) return 0;
  int n = 0;
  for (int i = 0; i < nRecents && n < cap; ++i) {
    const char* path = recents[i].path;
    if (!path || !path[0] || already(out, n, path)) continue;
    out[n++] = Candidate{path, recents[i].title ? recents[i].title : "", inGoals(goals, nGoals, path)};
  }
  for (int i = 0; i < nGoals && n < cap; ++i) {
    const char* path = goals[i].path;
    if (!path || !path[0] || already(out, n, path)) continue;
    out[n++] = Candidate{path, goals[i].title ? goals[i].title : "", true};
  }
  return n;
}

}  // namespace GoalBookPick
