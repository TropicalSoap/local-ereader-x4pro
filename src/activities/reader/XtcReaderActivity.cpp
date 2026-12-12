#include "XtcReaderActivity.h"

#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "ProgressFile.h"
#include "ReaderActivity.h"
#include "ReaderUtils.h"
#include "ReadingLog.h"
#include "RecentBooksStore.h"
#include "SyncPrompt.h"
#include "SyncSpotsSd.h"
#include "XtcReaderChapterSelectionActivity.h"
#include "components/ReaderChrome.h"
#include "components/UITheme.h"
#include "fontIds.h"

bool XtcReaderActivity::loadBook() {
  auto loadedXtc = makeUniqueNoThrow<Xtc>(bookPath, "/.crosspoint");
  if (!loadedXtc) {
    LOG_ERR("XTR", "Failed to allocate XTC object");
    return false;
  }
  if (!loadedXtc->load()) {
    LOG_ERR("XTR", "Failed to load XTC");
    return false;
  }
  xtc = std::move(loadedXtc);
  xtc->setupCacheDir();
  loadProgress();
  syncGoalProgress();
  return true;
}

void XtcReaderActivity::openChapterSelection() {
  if (xtc && xtc->hasChapters() && !xtc->getChapters().empty()) {
    startActivityForResult(std::make_unique<XtcReaderChapterSelectionActivity>(renderer, mappedInput, xtc, currentPage),
                           [this](const ActivityResult& result) {
                             if (!result.isCancelled) {
                               currentPage = std::get<PageResult>(result.data).page;
                               syncGoalProgress();
                               requestUpdate();
                             }
                           });
  }
}

bool XtcReaderActivity::handleFormatInput() {
  if (!xtc) {
    return false;
  }

  // Enter chapter selection activity on Confirm release or touch menu gesture
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) ||
      ReaderUtils::isTouchMenuGesture(renderer, mappedInput)) {
    openChapterSelection();
    return true;
  }
  return false;
}

void XtcReaderActivity::applyInitialOrientation() { renderer.setOrientation(GfxRenderer::Orientation::Portrait); }

void XtcReaderActivity::renderBook() {
  if (!xtc) {
    return;
  }

  // Open-page chrome (kicker / folio / chapter marks) paints in
  // renderStatusBarOverlay after the page bitmap. Body metrics stay on the
  // stored reader settings (fontPointSize, lineSpacing, screenMargin) for the
  // formats that paginate text; XTC keeps its fixed page bitmap.
  (void)SETTINGS.fontPointSize;
  (void)SETTINGS.lineSpacing;
  (void)SETTINGS.screenMargin;
  renderPage();
  if (currentPage != lastSavedPage) {
    saveProgress();
  }
}

XtcReaderActivity::StatusBarInfo XtcReaderActivity::getStatusBarInfo() const {
  const int bookPageCount = static_cast<int>(xtc->getPageCount());
  const int bookPage = static_cast<int>(currentPage) + 1;

  if (!xtc->hasChapters()) {
    return StatusBarInfo{bookPage, bookPageCount};
  }

  const auto& chapters = xtc->getChapters();
  const auto chapterIt = std::find_if(chapters.begin(), chapters.end(), [this](const xtc::ChapterInfo& chapter) {
    return currentPage >= chapter.startPage && currentPage <= chapter.endPage;
  });

  if (chapterIt == chapters.end() || chapterIt->endPage < chapterIt->startPage) {
    return StatusBarInfo{bookPage, bookPageCount};
  }

  return StatusBarInfo{static_cast<int>(currentPage - chapterIt->startPage) + 1,
                       static_cast<int>(chapterIt->endPage - chapterIt->startPage) + 1};
}

void XtcReaderActivity::renderStatusBarOverlay(GfxRenderer& renderer) const {
  const auto sb = SETTINGS.statusBarSpec();
  const bool xtcHide = sb.xtcMode == CrossPointSettings::XTC_STATUS_BAR_MODE::XTC_STATUS_BAR_HIDE;

  CrossPointSettings::StatusBarSpec paintSb = sb;
  if (xtcHide) {
    paintSb = CrossPointSettings::StatusBarSpec{};
    paintSb.xtcMode = CrossPointSettings::XTC_STATUS_BAR_MODE::XTC_STATUS_BAR_HIDE;
  }

  const int pageCount = static_cast<int>(xtc->getPageCount());
  const int displayPage = static_cast<int>(currentPage) + 1;
  const float progress = pageCount > 0 ? (static_cast<float>(displayPage) * 100.0f) / pageCount : 0.0f;
  const auto pageInfo = getStatusBarInfo();

  PageBits page;
  page.bookProgress = progress;
  page.currentPage = pageInfo.currentPage;
  page.pageCount = pageInfo.pageCount;
  char titleBuf[64] = {};
  if (!xtcHide && sb.titleMode == CrossPointSettings::STATUS_BAR_TITLE::BOOK_TITLE && xtc) {
    const auto title = xtc->getTitle();
    snprintf(titleBuf, sizeof(titleBuf), "%s", title.c_str());
    page.centerText = titleBuf;
  }
  const auto& metrics = UITheme::getInstance().getMetrics();

  int orientedMarginTop, orientedMarginRight, orientedMarginBottom, orientedMarginLeft;
  renderer.getOrientedViewableTRBL(&orientedMarginTop, &orientedMarginRight, &orientedMarginBottom,
                                   &orientedMarginLeft);

  const bool top = !xtcHide && sb.xtcMode == CrossPointSettings::XTC_STATUS_BAR_MODE::XTC_STATUS_BAR_TOP;
  const int screenWidth = renderer.getScreenWidth();
  const int screenHeight = renderer.getScreenHeight();
  const int viewBottom = screenHeight - orientedMarginBottom;
  page.statusOnTop = top;
  const auto chrome = ReaderChrome::make(paintSb, page, halClock.isAvailable());
  const auto place = readerStatusPlace(chrome, metrics, orientedMarginTop, viewBottom);
  // The page bitmap fills the screen, so the status line clears the rows it draws on.
  if (top) {
    renderer.fillRect(0, 0, screenWidth, place.pageEdge, false);
    if (paintSb.showsProgressBar()) {
      const int barTop = viewBottom - readerBarHeight(paintSb) - kReaderFootGapPx;
      renderer.fillRect(0, barTop, screenWidth, screenHeight - barTop, false);
    }
  } else if (!xtcHide) {
    renderer.fillRect(0, place.pageEdge, screenWidth, screenHeight - place.pageEdge, false);
  }
  if (!xtcHide) GUI.drawStatusBar(renderer, chrome);

  if (!xtc) return;
  const int margin = SETTINGS.screenMargin;
  const int textX = orientedMarginLeft + margin;
  const int textRight = renderer.getScreenWidth() - orientedMarginRight - margin;
  const std::string bookTitle = xtc->getTitle();
  const std::string author = xtc->getAuthor();
  bool firstPageOfChapter = currentPage == 0;
  std::string chapterTitle = bookTitle;
  int chapterNumber = 0;
  int chapterIndex = 0;
  for (const auto& chapter : xtc->getChapters()) {
    ++chapterIndex;
    if (currentPage >= chapter.startPage && currentPage <= chapter.endPage) {
      chapterTitle = chapter.name.empty() ? bookTitle : chapter.name;
      firstPageOfChapter = currentPage == chapter.startPage;
      chapterNumber = chapterIndex;
      break;
    }
  }
  if (!top) {
    ReaderHead head;
    head.bookTitle = bookTitle.c_str();
    head.chapterTitle = chapterTitle.c_str();
    head.author = author.c_str();
    head.firstPageOfChapter = firstPageOfChapter;
    head.chapterNumber = chapterNumber;
    drawReaderHead(renderer, textX, textRight, orientedMarginTop + margin, head);
  }
  // With the status bar hidden, the page's own footer shows: converters print page numbers and progress there.
  if (!xtcHide) drawReaderFolio(renderer, chrome, textRight, displayPage);
}

void XtcReaderActivity::renderPage() {
  const uint16_t pageWidth = xtc->getPageWidth();
  const uint16_t pageHeight = xtc->getPageHeight();
  const uint8_t bitDepth = xtc->getBitDepth();

  size_t pageBufferSize;
  if (bitDepth == 2) {
    pageBufferSize = static_cast<size_t>(pageWidth) * ((static_cast<size_t>(pageHeight) + 7) / 8) * 2;
  } else {
    pageBufferSize = ((pageWidth + 7) / 8) * pageHeight;
  }

  uint8_t* pageBuffer = static_cast<uint8_t*>(malloc(pageBufferSize));
  if (!pageBuffer) {
    LOG_ERR("XTR", "Failed to allocate page buffer (%lu bytes)", pageBufferSize);
    renderer.clearScreen();
    renderer.drawCenteredText(UI_12_FONT_ID, 300, tr(STR_MEMORY_ERROR), true, EpdFontFamily::BOLD);
    renderer.displayBuffer();
    return;
  }

  size_t bytesRead = xtc->loadPage(currentPage, pageBuffer, pageBufferSize);
  if (bytesRead == 0) {
    LOG_ERR("XTR", "Failed to load page %lu: bufferSize=%lu bitDepth=%u error=%s", currentPage, pageBufferSize,
            bitDepth, xtc::errorToString(xtc->getLastError()));
    free(pageBuffer);
    renderer.clearScreen();
    renderer.drawCenteredText(UI_12_FONT_ID, 300, tr(STR_PAGE_LOAD_ERROR), true, EpdFontFamily::BOLD);
    renderer.displayBuffer();
    return;
  }

  renderer.clearScreen();

  const uint16_t maxSrcY = pageHeight;

  if (bitDepth == 2) {
    const size_t planeSize = static_cast<size_t>(pageWidth) * ((static_cast<size_t>(pageHeight) + 7) / 8);
    const uint8_t* plane1 = pageBuffer;
    const uint8_t* plane2 = pageBuffer + planeSize;
    const size_t colBytes = (pageHeight + 7) / 8;

    auto getPixelValue = [&](uint16_t x, uint16_t y) -> uint8_t {
      const size_t colIndex = pageWidth - 1 - x;
      const size_t byteInCol = y / 8;
      const size_t bitInByte = 7 - (y % 8);
      const size_t byteOffset = colIndex * colBytes + byteInCol;
      const uint8_t bit1 = (plane1[byteOffset] >> bitInByte) & 1;
      const uint8_t bit2 = (plane2[byteOffset] >> bitInByte) & 1;
      return (bit1 << 1) | bit2;
    };

    for (uint16_t y = 0; y < pageHeight; y++) {
      for (uint16_t x = 0; x < pageWidth; x++) {
        if (getPixelValue(x, y) >= 1) {
          renderer.drawPixel(x, y, true);
        }
      }
    }

    if (pagesUntilFullRefresh <= 1) {
      // Periodic ghost cleanup: scrub via the normal path, then run the
      // settle flavor of the grayscale base pass (DTM planes are equal after
      // the display sync, so only the gentle reinforcement cells fire).
      // Combined-base panels (Paper Mono) instead defer the base so the gray
      // planes below join it in one waveform.
      if (renderer.grayscaleCapabilities().base == HalDisplay::GrayscaleBase::Combined) {
        renderer.displayGrayscaleBase(HalDisplay::HALF_REFRESH);
      } else {
        renderer.displayBuffer(HalDisplay::HALF_REFRESH);
        renderer.preconditionGrayscale();
      }
      pagesUntilFullRefresh = SETTINGS.getRefreshFrequency();
    } else {
      renderer.displayGrayscaleBase(HalDisplay::FAST_REFRESH);
      pagesUntilFullRefresh--;
    }

    renderer.clearScreen(0x00);
    for (uint16_t y = 0; y < pageHeight; y++) {
      for (uint16_t x = 0; x < pageWidth; x++) {
        if (getPixelValue(x, y) == 1) {
          renderer.drawPixel(x, y, false);
        }
      }
    }
    renderer.copyGrayscaleLsbBuffers();

    renderer.clearScreen(0x00);
    for (uint16_t y = 0; y < pageHeight; y++) {
      for (uint16_t x = 0; x < pageWidth; x++) {
        const uint8_t pv = getPixelValue(x, y);
        if (pv == 1 || pv == 2) {
          renderer.drawPixel(x, y, false);
        }
      }
    }
    renderer.copyGrayscaleMsbBuffers();

    renderer.displayGrayBuffer();

    renderer.clearScreen();
    for (uint16_t y = 0; y < pageHeight; y++) {
      for (uint16_t x = 0; x < pageWidth; x++) {
        if (getPixelValue(x, y) >= 1) {
          renderer.drawPixel(x, y, true);
        }
      }
    }

    renderer.cleanupGrayscaleWithFrameBuffer();

    free(pageBuffer);

    LOG_DBG("XTR", "Rendered page %lu/%lu (2-bit grayscale)", currentPage + 1, xtc->getPageCount());
    return;
  } else {
    const size_t srcRowBytes = (pageWidth + 7) / 8;

    for (uint16_t srcY = 0; srcY < maxSrcY; srcY++) {
      const size_t srcRowStart = srcY * srcRowBytes;

      for (uint16_t srcX = 0; srcX < pageWidth; srcX++) {
        const size_t srcByte = srcRowStart + srcX / 8;
        const size_t srcBit = 7 - (srcX % 8);
        const bool isBlack = !((pageBuffer[srcByte] >> srcBit) & 1);

        if (isBlack) {
          renderer.drawPixel(srcX, srcY, true);
        }
      }
    }
  }

  free(pageBuffer);

  renderStatusBarOverlay(renderer);

  ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh);

  LOG_DBG("XTR", "Rendered page %lu/%lu (%u-bit)", currentPage + 1, xtc->getPageCount(), bitDepth);
}

void XtcReaderActivity::syncGoalProgress() {
  if (xtc && xtc->getPageCount() > 0) {
    const uint32_t total = xtc->getPageCount();
    const int shown = static_cast<int>(currentPage) + 1;
    int pct = static_cast<int>(static_cast<float>(shown) * 100.0f / static_cast<float>(total) + 0.5f);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    RECENT_BOOKS.setProgress(bookPath, pct);
  }
  if (!xtc || !READING_LOG.hasGoal(bookPath.c_str())) return;
  const uint32_t total = xtc->getPageCount();
  const float progress = total > 0 ? static_cast<float>(currentPage) / static_cast<float>(total) : 0.0f;
  const uint32_t left = currentPage < total ? total - currentPage : 0;
  READING_LOG.syncProgress(bookPath.c_str(), getBookTitle().c_str(), progress, left, total > 0);
  uint32_t today = 0;
  if (READING_LOG.currentYmd(today)) READING_LOG.takeNotice(bookPath.c_str(), today);
}

bool XtcReaderActivity::pageTurn(bool isForward) {
  if (!xtc) return false;
  if (isForward) {
    if (currentPage < xtc->getPageCount()) {
      currentPage++;
      READING_LOG.noteBookPageTurn(bookPath.c_str(), ReadingCalendar::TurnDir::Forward);
      syncGoalProgress();
      return true;
    }
  } else {
    if (currentPage > 0) {
      currentPage--;
      READING_LOG.noteBookPageTurn(bookPath.c_str(), ReadingCalendar::TurnDir::Back);
      syncGoalProgress();
      return true;
    }
  }
  return false;
}

bool XtcReaderActivity::skipPages(int amount) {
  if (!xtc) return false;
  int newPage = static_cast<int>(currentPage) + amount;
  if (newPage < 0) newPage = 0;
  if (newPage > static_cast<int>(xtc->getPageCount())) newPage = static_cast<int>(xtc->getPageCount());
  if (newPage != static_cast<int>(currentPage)) {
    currentPage = static_cast<uint32_t>(newPage);
    return true;
  }
  return false;
}

bool XtcReaderActivity::isAtEndOfBook() const { return xtc && currentPage >= xtc->getPageCount(); }

void XtcReaderActivity::onReturnFromEndOfBook() {
  if (xtc && xtc->getPageCount() > 0) {
    currentPage = xtc->getPageCount() - 1;
  } else {
    currentPage = 0;
  }
}

void XtcReaderActivity::saveProgress() {
  if (!xtc) return;
  uint8_t data[4];
  data[0] = currentPage & 0xFF;
  data[1] = (currentPage >> 8) & 0xFF;
  data[2] = (currentPage >> 16) & 0xFF;
  data[3] = (currentPage >> 24) & 0xFF;
  if (!ProgressFile::writeAtomic(xtc->getCachePath(), data, sizeof(data))) {
    LOG_ERR("XTC", "Failed to save progress: page %lu", currentPage);
  } else {
    lastSavedPage = currentPage;
  }
  // Shared sync vault: RAM only here; spots.jsonl is written when the book closes.
  const int pages = static_cast<int>(xtc->getPageCount());
  SyncSpotsSd::notePlain(xtc->getPath(), static_cast<int>(currentPage), pages,
                         pages > 1 ? static_cast<double>(currentPage) / (pages - 1) : 0.0);
}

void XtcReaderActivity::loadProgress() {
  if (!xtc) return;
  uint8_t data[4];
  if (ProgressFile::read("XTC", xtc->getCachePath(), data, sizeof(data)) == 4) {
    currentPage = data[0] | (data[1] << 8) | (data[2] << 16) | (data[3] << 24);
    if (currentPage >= xtc->getPageCount() && xtc->getPageCount() > 0) {
      currentPage = xtc->getPageCount() - 1;
    }
    lastSavedPage = currentPage;
    LOG_DBG("XTC", "Loaded progress: page %lu/%lu", currentPage + 1, xtc->getPageCount());
  }
}

ScreenshotInfo XtcReaderActivity::getScreenshotInfo() const {
  ScreenshotInfo info;
  info.readerType = ScreenshotInfo::ReaderType::Xtc;
  if (xtc) {
    const std::string t = xtc->getTitle();
    snprintf(info.title, sizeof(info.title), "%s", t.c_str());
    const uint32_t pageCount = xtc->getPageCount();
    info.totalPages = pageCount;
    uint32_t clampedPage = (pageCount > 0 && currentPage >= pageCount) ? pageCount - 1 : currentPage;
    info.progressPercent = pageCount > 0 ? xtc->calculateProgress(clampedPage) : 0;
    info.currentPage = static_cast<int>(clampedPage) + 1;
  } else {
    info.currentPage = currentPage + 1;
  }
  return info;
}

bool XtcReaderActivity::syncSpotNow(double& pct) const {
  if (!(xtc && xtc->getPageCount() > 0)) return false;
  const int pages = static_cast<int>(xtc->getPageCount());
  pct = pages > 1 ? static_cast<double>(currentPage) / (pages - 1) : 0.0;
  return true;
}

void XtcReaderActivity::syncJumpTo(const SyncVault::Spot& spot) {
  if (!(xtc && xtc->getPageCount() > 0)) return;
  currentPage = SyncPrompt::plainPage(spot, static_cast<int>(xtc->getPageCount()));
  saveProgress();
  syncGoalProgress();
  requestUpdate();
}
