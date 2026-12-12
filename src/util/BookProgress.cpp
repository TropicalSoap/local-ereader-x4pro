#include "BookProgress.h"

#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Txt.h>
#include <Xtc.h>

#include <algorithm>

#include "activities/reader/ProgressFile.h"

namespace {
uint32_t readLe32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

// Pages left in a paged book whose current page is 0-based.
void setPagedPosition(BookPosition& out, const uint32_t page, const uint32_t pages) {
  out.page = static_cast<int>(std::min(page, pages - 1) + 1);
  out.pages = static_cast<int>(pages);
  out.pagesLeft = page + 1 < pages ? pages - page - 1 : 0;
  out.hasPagesLeft = true;
}
}  // namespace

bool loadBookPosition(const std::string& path, BookPosition& out) {
  out = BookPosition{};
  uint8_t data[10]{};
  if (FsHelpers::hasEpubExtension(path)) {
    // Metadata objects exceed the stack budget; only the featured book is loaded, once per entry.
    auto epub = makeUniqueNoThrow<Epub>(path, "/.crosspoint");
    if (!epub) {
      LOG_ERR("HOME", "OOM: progress metadata");
      return false;
    }
    if (!epub->load(false, true)) return false;
    // Home only reads: the reader promotes a recovered temp when the book opens.
    const int size = ProgressFile::read("HOME", epub->getCachePath(), data, sizeof(data), false);
    if (size != 4 && size != 6 && size != 10) return false;
    const int spine = data[0] | (data[1] << 8);
    const int page = data[2] | (data[3] << 8);
    const int total = size >= 6 ? data[4] | (data[5] << 8) : 0;
    const int spineCount = epub->getSpineItemsCount();
    const size_t bookSize = epub->getBookSize();
    if (spineCount <= 0 || bookSize == 0 || spine > spineCount) return false;
    if (spine == spineCount) {
      out.percent = 100;
      out.hasPagesLeft = true;
      return true;
    }
    const bool pageKnown = total > 0 && page != UINT16_MAX;
    const float fraction = pageKnown ? std::clamp(float(page) / total, 0.0f, 1.0f) : 0;
    const float progress = std::clamp(epub->calculateProgress(spine, fraction), 0.0f, 1.0f);
    out.percent = static_cast<int>(progress * 100 + 0.5f);
    if (!pageKnown) return true;
    out.page = std::min(page, total - 1) + 1;
    out.pages = total;
    out.inChapter = true;
    // The reader's own estimate (EpubReaderActivity::syncGoalFromReader): this
    // chapter's pages over its share of the book's bytes. Counted from the end
    // of the page on screen, as the reader's percent is.
    const size_t before = spine >= 1 ? epub->getCumulativeSpineItemSize(spine - 1) : 0;
    const size_t chapterBytes = epub->getCumulativeSpineItemSize(spine) - before;
    const float share = static_cast<float>(chapterBytes) / static_cast<float>(bookSize);
    if (share > 0.0001f) {
      const float read = epub->calculateProgress(spine, float(out.page) / total);
      const float left = std::clamp(1.0f - read, 0.0f, 1.0f);
      out.pagesLeft = static_cast<uint32_t>(left * (static_cast<float>(total) / share) + 0.5f);
      out.hasPagesLeft = true;
    }
    return true;
  }
  if (FsHelpers::hasXtcExtension(path)) {
    auto xtc = makeUniqueNoThrow<Xtc>(path, "/.crosspoint");
    if (!xtc) {
      LOG_ERR("HOME", "OOM: XTC progress metadata");
      return false;
    }
    if (!xtc->load()) return false;
    if (ProgressFile::read("HOME", xtc->getCachePath(), data, 4, false) != 4) return false;
    const uint32_t page = readLe32(data);
    const uint32_t pages = xtc->getPageCount();
    if (pages == 0) return false;
    out.percent = page >= pages ? 100 : xtc->calculateProgress(page);
    setPagedPosition(out, page, pages);
    return true;
  }
  if (FsHelpers::hasTxtExtension(path) || FsHelpers::hasMarkdownExtension(path)) {
    Txt txt(path, "/.crosspoint");
    if (ProgressFile::read("HOME", txt.getCachePath(), data, 4, false) != 4) return false;
    const uint32_t page = data[0] | (data[1] << 8);
    HalFile index;
    // TXT index v3: magic, version, file size, four layout fields, alignment, page count.
    uint8_t header[30];
    if (!Storage.openFileForRead("HOME", txt.getCachePath() + "/index.bin", index) ||
        index.read(header, sizeof(header)) != sizeof(header))
      return false;
    if (readLe32(header) != 0x54585449 || header[4] != 3) return false;
    const uint32_t pages = readLe32(header + 26);
    if (pages == 0 || pages > (index.size() - sizeof(header)) / 4) return false;
    HalFile source;
    if (!Storage.openFileForRead("HOME", path, source) || source.size() != readLe32(header + 5)) return false;
    out.percent = std::min<int>(100, static_cast<int>((page + 1) * 100ULL / pages));
    setPagedPosition(out, page, pages);
    return true;
  }
  return false;
}

int loadBookProgress(const std::string& path) {
  BookPosition position;
  return loadBookPosition(path, position) ? position.percent : -1;
}
