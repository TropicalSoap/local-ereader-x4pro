#include "EpubReaderHighlightsActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>

#include "../../util/HighlightFile.h"
#include "MappedInputManager.h"
#include "components/AureliusHud.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
constexpr int ENTER_DELETE_MODE_MS = 700;
}  // namespace

EpubReaderHighlightsActivity::EpubReaderHighlightsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                           const std::shared_ptr<Epub>& epub,
                                                           const std::string& epubPath)
    : UiListActivity("EpubReaderHighlights", renderer, mappedInput, /*wantsTouchLongPress=*/true),
      epub(epub),
      epubPath(epubPath) {}

void EpubReaderHighlightsActivity::onEnter() {
  UiListActivity::onEnter();
  if (!epub) return;
  if (!HighlightFile::load(epubPath, highlights)) {
    highlights.shrink_to_fit();
  }
  LOG_DBG("HL", "Loaded %d highlights for book: %s", static_cast<int>(highlights.size()), epubPath.c_str());
  rebuildHighlightRowItems();
}

void EpubReaderHighlightsActivity::rebuildHighlightRowItems() {
  highlightSubtitles.clear();
  highlightRowItems.clear();
  if (!epub) return;
  highlightSubtitles.reserve(highlights.size());
  highlightRowItems.reserve(highlights.size());
  for (const auto& highlight : highlights) {
    const auto tocIndex = epub->getTocIndexForSpineIndex(highlight.computedSpineIndex);
    const auto tocTitle = (tocIndex >= 0) ? epub->getTocItem(tocIndex).title : tr(STR_UNNAMED);
    std::string subtitle = std::to_string((int)(std::clamp(highlight.percentage, 0.0f, 1.0f) * 100.0f + 0.5f)) + "% - ";
    if (highlight.computedChapterPageCount > 0) {
      subtitle += std::to_string(highlight.computedChapterProgress + 1) + "/" +
                  std::to_string(highlight.computedChapterPageCount) + " - ";
    }
    subtitle += tocTitle;
    highlightSubtitles.push_back(std::move(subtitle));

    fui::ListItem item;
    item.label = highlight.quote.c_str();
    item.subtitle = highlightSubtitles.back().c_str();
    item.icon = listIconFor(UIIcon::Bookmark, 32);
    item.actionValue = static_cast<int16_t>(highlightRowItems.size());
    highlightRowItems.push_back(item);
  }
}

void EpubReaderHighlightsActivity::openSelectedHighlight() {
  if (nav.selected < 0 || nav.selected >= static_cast<int>(highlights.size())) return;
  const auto& highlight = highlights[static_cast<size_t>(nav.selected)];
  ProgressChangeResult result{};
  result.xpath = highlight.xpath;
  result.percentage = highlight.percentage;
  result.hasSavedProgress = true;
  result.hasVisibleTextOffset = highlight.hasVisibleTextOffset;
  result.visibleTextOffset = highlight.visibleTextOffset;
  result.spineIndex = highlight.computedSpineIndex;
  if (highlight.computedChapterPageCount > 0 &&
      highlight.computedChapterProgress < highlight.computedChapterPageCount &&
      highlight.computedSpineIndex < epub->getSpineItemsCount()) {
    result.page = highlight.computedChapterProgress;
    result.totalPages = highlight.computedChapterPageCount;
  }
  setResult(std::move(result));
  finish();
}

void EpubReaderHighlightsActivity::activateIndex(const int index) {
  if (confirmPopup.isActive()) return;
  if (index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  openSelectedHighlight();
}

void EpubReaderHighlightsActivity::onRowLongPress(const int index) {
  if (confirmPopup.isActive()) return;
  if (index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  showDeleteConfirmation();
}

bool EpubReaderHighlightsActivity::handleCustomInput() {
  if (confirmPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  if (confirmingDelete) {
    confirmingDelete = false;
    requestUpdate();
    return true;
  }
  return false;
}

bool EpubReaderHighlightsActivity::handleButtons() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    ActivityResult result;
    result.isCancelled = true;
    setResult(std::move(result));
    finish();
    return true;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (mappedInput.getHeldTime() > ENTER_DELETE_MODE_MS) {
      showDeleteConfirmation();
    } else {
      openSelectedHighlight();
    }
    return true;
  }

  return false;
}

void EpubReaderHighlightsActivity::showDeleteConfirmation() {
  if (highlights.empty() || confirmPopup.isActive()) return;
  confirmingDelete = true;
  const char* options[] = {tr(STR_CANCEL), tr(STR_DELETE)};
  confirmPopup.show(tr(STR_CONFIRM_DELETE_HIGHLIGHT), options, 2, 0, [this](int idx) {
    confirmingDelete = false;
    if (idx == 1) deleteSelectedHighlight();
    requestUpdate();
  });
  requestUpdate();
}

void EpubReaderHighlightsActivity::deleteSelectedHighlight() {
  if (nav.selected < 0 || nav.selected >= static_cast<int>(highlights.size())) return;
  const int index = nav.selected;
  HighlightEntry removed = std::move(highlights[static_cast<size_t>(index)]);
  highlights.erase(highlights.begin() + index);
  rebuildHighlightRowItems();
  const char* title = epub ? epub->getTitle().c_str() : "";
  if (!HighlightFile::save(epubPath, highlights, title)) {
    LOG_ERR("HL", "Failed to save highlights after delete");
    highlights.insert(highlights.begin() + index, std::move(removed));
    rebuildHighlightRowItems();
    return;
  }

  if (nav.selected >= static_cast<int>(highlights.size()) && nav.selected > 0) {
    nav.selected--;
  }

  if (highlights.empty()) {
    ActivityResult result;
    result.isCancelled = true;
    setResult(std::move(result));
    finish();
    return;
  }

  nav.follow(listCount());
  requestUpdate(true);
}

void EpubReaderHighlightsActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(AureliusHud::contentTop(safe.y + metrics.topPadding + metrics.headerHeight)),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  if (highlights.empty()) {
    screen.centeredText(tr(STR_NO_HIGHLIGHTS), screen.theme().bodyText);
    return;
  }

  if (!mappedInput.hasTouch()) {
    const int helpLineHeight = renderer.getLineHeight(SMALL_FONT_ID);
    const fui::Rect band = screen.takeBottom(static_cast<int16_t>(helpLineHeight + metrics.verticalSpacing));
    GUI.drawHelpText(renderer, Rect{band.x, band.y + metrics.verticalSpacing, band.width, helpLineHeight},
                     tr(STR_HOLD_OPEN_TO_DELETE));
  }

  fui::ListProps props;
  props.items = highlightRowItems.data();
  props.count = static_cast<uint16_t>(highlightRowItems.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  syncListViewport(screen, props, /*hasSubtitle=*/true);
  screen.list(props);
}

void EpubReaderHighlightsActivity::render(RenderLock&&) {
  renderer.clearScreen();

  const auto pageWidth = renderer.getScreenWidth();
  const auto orientation = renderer.getOrientation();
  const bool isLandscapeCw = orientation == GfxRenderer::Orientation::LandscapeClockwise;
  const bool isLandscapeCcw = orientation == GfxRenderer::Orientation::LandscapeCounterClockwise;
  const bool isPortraitInverted = orientation == GfxRenderer::Orientation::PortraitInverted;
  const int hintGutterWidth = (isLandscapeCw || isLandscapeCcw) ? 40 : 0;
  const int contentX = isLandscapeCw ? hintGutterWidth : 0;
  const int contentWidth = pageWidth - hintGutterWidth;
  const int contentY = isPortraitInverted ? 50 : 0;

  const int titleX =
      contentX + (contentWidth - renderer.getTextWidth(UI_12_FONT_ID, tr(STR_HIGHLIGHTS), EpdFontFamily::BOLD)) / 2;
  renderer.drawText(UI_12_FONT_ID, titleX, 15 + contentY, tr(STR_HIGHLIGHTS), true, EpdFontFamily::BOLD);

  renderUi();

  if (confirmPopup.processRender(renderer, mappedInput)) return;

  const auto confirmLabel = highlights.size() > 0 ? tr(STR_SELECT) : "";
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), confirmLabel, tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer();
}
