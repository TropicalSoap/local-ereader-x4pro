#include "BookCacheUtils.h"

#include <Epub.h>
#include <FsHelpers.h>
#include <Logging.h>
#include <Memory.h>
#include <Txt.h>
#include <Xtc.h>

#include "activities/reader/ProgressFile.h"

bool isBookCacheDirectoryName(const char* name) {
  if (!name) {
    return false;
  }

  constexpr char EPUB_PREFIX[] = "epub_";
  constexpr char TXT_PREFIX[] = "txt_";
  constexpr char XTC_PREFIX[] = "xtc_";

  return strncmp(name, EPUB_PREFIX, std::size(EPUB_PREFIX) - 1) == 0 ||
         strncmp(name, TXT_PREFIX, std::size(TXT_PREFIX) - 1) == 0 ||
         strncmp(name, XTC_PREFIX, std::size(XTC_PREFIX) - 1) == 0;
}

void clearBookCache(const std::string& path) {
  if (FsHelpers::hasEpubExtension(path)) {
    if (auto epub = makeUniqueNoThrow<Epub>(path, "/.crosspoint")) {
      epub->clearCache();
    } else {
      LOG_ERR("BookCache", "OOM: Epub cache clear");
      return;
    }
  } else if (FsHelpers::hasXtcExtension(path)) {
    if (auto xtc = makeUniqueNoThrow<Xtc>(path, "/.crosspoint")) {
      xtc->clearCache();
    } else {
      LOG_ERR("BookCache", "OOM: Xtc cache clear");
      return;
    }
  } else if (FsHelpers::hasTxtExtension(path) || FsHelpers::hasMarkdownExtension(path)) {
    Txt(path, "/.crosspoint").clearCache();
  } else {
    return;
  }
  ProgressFile::forgetCache();
  LOG_DBG("BookCache", "Done checking metadata cache for: %s", path.c_str());
}
