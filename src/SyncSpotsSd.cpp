#include "SyncSpotsSd.h"

#include <ChapterXPathResolver.h>
#include <CrossPointPosition.h>
#include <Epub.h>
#include <HalStorage.h>
#include <Logging.h>
#include <ProgressMapper.h>
#include <SyncPrompt.h>
#include <SyncVault.h>

#include <cstdio>
#include <ctime>

#include "GoalVaultSd.h"

namespace SyncSpotsSd {
namespace {

std::string gPath;
std::shared_ptr<Epub> gEpub;  // EPUB only; released at flush
CrossPointPosition gPos{};
int gPageCount = 0;  // TXT/XTC only
double gPct = 0;
bool gDirty = false;

double clamp01(const double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

void clear() {
  gDirty = false;
  gEpub.reset();
}

}  // namespace

void noteEpub(const std::shared_ptr<Epub>& epub, const int spine, const int page, const int pages,
              const uint32_t offset, const bool hasOffset, const double pct) {
  if (!epub || epub->getPath().empty()) return;
  gPath = epub->getPath();
  gEpub = epub;
  gPos = CrossPointPosition{};
  gPos.spineIndex = spine < 0 ? 0 : spine;
  gPos.pageNumber = page < 0 ? 0 : page;
  gPos.totalPages = pages;
  gPos.visibleTextOffset = offset;
  gPos.hasVisibleTextOffset = hasOffset;
  gPageCount = 0;
  gPct = clamp01(pct);
  gDirty = true;
}

void notePlain(const std::string& bookPath, const int page, const int pageCount, const double pct) {
  if (bookPath.empty()) return;
  gPath = bookPath;
  gEpub.reset();
  gPos = CrossPointPosition{};
  gPos.pageNumber = page < 0 ? 0 : page;
  gPageCount = pageCount > gPos.pageNumber ? pageCount : gPos.pageNumber + 1;
  gPct = clamp01(pct);
  gDirty = true;
}

bool flush() {
  if (!gDirty) return true;
  if (!Storage.ensureDirectoryExists(GoalVault::kDir)) {
    clear();
    return false;
  }
  SyncVault::Spot s;
  s.id = GoalVaultSd::docIdFor(gPath);
  s.by = GoalVaultSd::deviceId();
  if (!SyncVault::isDocId(s.id) || s.by.empty()) {
    LOG_ERR("SYNC", "no doc or device id; spot not saved");
    clear();
    return false;
  }
  s.spine = gPos.spineIndex;
  s.page = gPos.pageNumber;
  s.pageCount = gPageCount;
  if (gEpub) {
    s.progress = ProgressMapper::toSavedProgress(gEpub, gPos).xpath;
    if (s.progress.size() > SyncVault::kMaxLocX) s.progress = SyncVault::trimXPointer(s.progress);
  }
  if (gPageCount == 0 && (s.progress.empty() || s.progress.size() > 256)) {
    char fallback[48];
    snprintf(fallback, sizeof(fallback), "/body/DocFragment[%d]/body/p[1]", s.spine + 1);
    s.progress = fallback;
  }
  s.pct = gPct;
  const time_t now = time(nullptr);
  s.upd = now > 1609459200 ? static_cast<uint32_t>(now) : 0;
  const bool ok = SyncVault::saveOwnSpot(GoalVaultSd::fs(), s);
  if (!ok) LOG_ERR("SYNC", "spots.jsonl save failed");
  clear();
  return ok;
}

bool loadLatestOwn(SyncVault::Spot& out, std::string& device) {
  device = GoalVaultSd::deviceId();
  if (device.empty()) return false;
  SyncVault::SpotTable table;
  if (!SyncVault::loadSpots(GoalVaultSd::fs(), table)) return false;
  const SyncVault::Spot* s = table.latestBy(device);
  if (s == nullptr) return false;
  out = *s;
  return true;
}

namespace {
uint32_t gRemoteGen = 0;
}

SyncVault::Merge applyRemote(const SyncVault::Spot& spot) {
  const auto m = SyncVault::applyRemoteSpot(GoalVaultSd::fs(), spot);
  if (m == SyncVault::Merge::TakeRemote) ++gRemoteGen;
  return m;
}

uint32_t remoteGen() { return gRemoteGen; }

bool phoneAheadFor(const std::string& bookPath, double localPct, SyncVault::Spot& out) {
  const std::string device = GoalVaultSd::deviceId();
  const std::string docId = GoalVaultSd::docIdFor(bookPath);
  if (device.empty() || docId.empty()) return false;
  SyncVault::SpotTable table;
  if (!SyncVault::loadSpots(GoalVaultSd::fs(), table)) return false;
  return SyncPrompt::phoneAhead(table, docId, device, localPct, out);
}

std::optional<EpubLanding> resolveEpubLanding(const std::shared_ptr<Epub>& epub, const SyncVault::Spot& spot,
                                              GfxRenderer& renderer) {
  if (!epub || spot.progress.empty()) return std::nullopt;
  const int spine = spot.spine;
  if (spine < 0 || spine >= epub->getSpineItemsCount()) return std::nullopt;
  EpubLanding out;
  out.spine = spine;
  out.hint = spot.page;
  if (const int m = SyncVault::shortFormParagraph(spot.progress); m > 0) {
    // Short form /body/DocFragment[N]/body/p[M]: M counts every <p> in the chapter.
    if (m > UINT16_MAX) return std::nullopt;
    const auto span = ChapterXPathResolver::paragraphSpanForOrdinal(epub, spine, static_cast<uint16_t>(m));
    if (!span) return std::nullopt;  // chapter has fewer paragraphs: book percent instead
    out.paraStart = span->start;
    out.nextParaStart = span->nextStart;
    return out;
  }
  // A full KOReader path (<= 96 B): the mapper resolves its exact ancestry.
  const auto pos = ProgressMapper::toCrossPoint(epub, {spot.progress, static_cast<float>(spot.pct)}, renderer);
  if (!pos.hasVisibleTextOffset || pos.spineIndex != spine) return std::nullopt;
  out.paraStart = pos.visibleTextOffset;
  return out;
}

}  // namespace SyncSpotsSd
