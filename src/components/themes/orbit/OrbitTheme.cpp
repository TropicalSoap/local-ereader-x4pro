#include "OrbitTheme.h"

#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <HalStorage.h>
#include <I18n.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "RecentBooksStore.h"
#include "components/UITheme.h"
#include "components/icons/book.h"
#include "components/icons/bookmark.h"
#include "components/icons/cover.h"
#include "components/icons/folder.h"
#include "components/icons/hotspot.h"
#include "components/icons/library.h"
#include "components/icons/recent.h"
#include "components/icons/settings2.h"
#include "components/icons/transfer.h"
#include "components/icons/wifi.h"
#include "fontIds.h"

namespace {
constexpr int hPaddingInSelection = 8;
constexpr int frameRadius = 2;
constexpr int mainMenuIconSize = 32;
constexpr int reticleArm = 16;
constexpr int coverReticleArm = 10;
int coverWidth = 0;

const uint8_t* iconForName(UIIcon icon) {
  switch (icon) {
    case UIIcon::Folder:
      return FolderIcon;
    case UIIcon::Book:
      return BookIcon;
    case UIIcon::Recent:
      return RecentIcon;
    case UIIcon::Settings:
      return Settings2Icon;
    case UIIcon::Transfer:
      return TransferIcon;
    case UIIcon::Library:
      return LibraryIcon;
    case UIIcon::Wifi:
      return WifiIcon;
    case UIIcon::Hotspot:
      return HotspotIcon;
    case UIIcon::Bookmark:
      return BookmarkIcon;
    default:
      return nullptr;
  }
}

// drawIcon always plots black ink. Selected Orbit rows are inverted, so the
// same 1-bit mask is replayed in paper color.
void drawMenuIcon(const GfxRenderer& renderer, const uint8_t* bitmap, int x, int y, int size, bool black) {
  const int rowBytes = (size + 7) / 8;
  for (int row = 0; row < size; row++) {
    for (int col = 0; col < size; col++) {
      const uint8_t byte = bitmap[row * rowBytes + (col >> 3)];
      const bool ink = ((byte >> (7 - (col & 7))) & 1) == 0;
      if (ink) {
        renderer.drawPixel(x + (size - 1 - row), y + col, black);
      }
    }
  }
}

void drawCornerReticle(const GfxRenderer& renderer, int x, int y, int w, int h, int arm, int thickness) {
  if (w <= 0 || h <= 0 || arm <= 0 || thickness <= 0) {
    return;
  }
  arm = std::min(arm, std::min(w, h) / 2);
  renderer.fillRect(x, y, arm, thickness);
  renderer.fillRect(x, y, thickness, arm);
  renderer.fillRect(x + w - arm, y, arm, thickness);
  renderer.fillRect(x + w - thickness, y, thickness, arm);
  renderer.fillRect(x, y + h - thickness, arm, thickness);
  renderer.fillRect(x, y + h - arm, thickness, arm);
  renderer.fillRect(x + w - arm, y + h - thickness, arm, thickness);
  renderer.fillRect(x + w - thickness, y + h - arm, thickness, arm);
}
}  // namespace

void OrbitTheme::fillBatteryIcon(const GfxRenderer& renderer, Rect rect, uint16_t percentage) const {
  const bool charging = gpio.isUsbConnected();

  if (charging) {
    renderer.fillRect(rect.x + 2, rect.y + 2, rect.width - 5, rect.height - 4);
    drawBatteryLightningBolt(renderer, rect.x + 4, rect.y + 2);
    return;
  }

  constexpr int cells = 5;
  const int innerX = rect.x + 2;
  const int innerY = rect.y + 2;
  const int innerW = rect.width - 5;
  const int innerH = rect.height - 4;
  if (innerW <= 0 || innerH <= 0) {
    return;
  }
  const int cellW = 1;
  const int gap = 1;
  const int used = cells * cellW + (cells - 1) * gap;
  const int startX = innerX + std::max(0, (innerW - used) / 2);
  for (int i = 0; i < cells; i++) {
    if (percentage > static_cast<uint16_t>(i * 20)) {
      renderer.fillRect(startX + i * (cellW + gap), innerY, cellW, innerH);
    }
  }
}

void OrbitTheme::drawSubHeader(const GfxRenderer& renderer, Rect rect, const char* label,
                               const char* rightLabel) const {
  const int contentWidth = std::max(0, rect.width - OrbitMetrics::values.contentSidePadding * 2);

  int labelWidth = contentWidth;
  if (rightLabel) {
    auto truncatedRightLabel = renderer.truncatedText(SMALL_FONT_ID, rightLabel, contentWidth, EpdFontFamily::REGULAR);
    const int rightLabelWidth = renderer.getTextWidth(SMALL_FONT_ID, truncatedRightLabel.c_str());
    renderer.drawText(SMALL_FONT_ID, rect.x + rect.width - OrbitMetrics::values.contentSidePadding - rightLabelWidth,
                      rect.y + 7, truncatedRightLabel.c_str());
    labelWidth = std::max(0, contentWidth - rightLabelWidth - hPaddingInSelection);
  }

  if (labelWidth > 0) {
    auto truncatedLabel = renderer.truncatedText(UI_10_FONT_ID, label, labelWidth, EpdFontFamily::REGULAR);
    renderer.drawText(UI_10_FONT_ID, rect.x + OrbitMetrics::values.contentSidePadding, rect.y + 6,
                      truncatedLabel.c_str(), true, EpdFontFamily::REGULAR);
  }

  const int ruleY = rect.y + rect.height - 2;
  renderer.drawLine(rect.x, ruleY, rect.x + rect.width - 1, ruleY, 2, true);
}

void OrbitTheme::drawButtonMenu(GfxRenderer& renderer, Rect rect, int buttonCount, int selectedIndex,
                                const std::function<std::string(int index)>& buttonLabel,
                                const std::function<UIIcon(int index)>& rowIcon) const {
  for (int i = 0; i < buttonCount; ++i) {
    const int tileWidth = rect.width - OrbitMetrics::values.contentSidePadding * 2;
    const Rect tileRect{rect.x + OrbitMetrics::values.contentSidePadding,
                        rect.y + i * (OrbitMetrics::values.menuRowHeight + OrbitMetrics::values.menuSpacing), tileWidth,
                        OrbitMetrics::values.menuRowHeight};

    const bool selected = selectedIndex == i;
    if (selected) {
      renderer.fillRoundedRect(tileRect.x, tileRect.y, tileRect.width, tileRect.height, frameRadius, Color::Black);
      renderer.fillRect(tileRect.x + 2, tileRect.y + 8, 2, tileRect.height - 16, false);
    } else {
      renderer.drawRoundedRect(tileRect.x, tileRect.y, tileRect.width, tileRect.height, 1, frameRadius, true);
    }

    std::string labelStr = buttonLabel(i);
    const char* label = labelStr.c_str();
    int textX = tileRect.x + 16;
    const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
    const int textY = tileRect.y + (OrbitMetrics::values.menuRowHeight - lineHeight) / 2;

    if (rowIcon != nullptr) {
      UIIcon icon = rowIcon(i);
      const uint8_t* iconBitmap = iconForName(icon);
      if (iconBitmap != nullptr) {
        drawMenuIcon(renderer, iconBitmap, textX, textY, mainMenuIconSize, !selected);
        textX += mainMenuIconSize + hPaddingInSelection + 2;
      }
    }

    renderer.drawText(UI_12_FONT_ID, textX, textY, label, !selected);
  }
}

void OrbitTheme::drawRecentBookCover(GfxRenderer& renderer, Rect rect, const std::vector<RecentBook>& recentBooks,
                                     const int selectorIndex, bool& coverRendered, bool& coverBufferStored,
                                     bool& bufferRestored, std::function<bool()> storeCoverBuffer) const {
  (void)bufferRestored;
  const int tileWidth = rect.width - 2 * OrbitMetrics::values.contentSidePadding;
  const int tileHeight = rect.height;
  const int tileY = rect.y;
  const bool hasContinueReading = !recentBooks.empty();
  if (coverWidth == 0) {
    coverWidth = static_cast<int>(OrbitMetrics::values.homeCoverHeight * 0.6);
  }

  if (hasContinueReading) {
    RecentBook book = recentBooks[0];
    if (!coverRendered) {
      std::string coverPath = book.coverBmpPath;
      bool hasCover = true;
      const int tileX = OrbitMetrics::values.contentSidePadding;
      if (coverPath.empty()) {
        hasCover = false;
      } else {
        const std::string coverBmpPath = UITheme::getCoverThumbPath(coverPath, OrbitMetrics::values.homeCoverHeight);

        HalFile file;
        if (Storage.openFileForRead("HOME", coverBmpPath, file)) {
          Bitmap bitmap(file);
          if (bitmap.parseHeaders() == BmpReaderError::Ok) {
            coverWidth = bitmap.getWidth();
            renderer.drawBitmap(bitmap, tileX + hPaddingInSelection, tileY + hPaddingInSelection, coverWidth,
                                OrbitMetrics::values.homeCoverHeight);
          } else {
            hasCover = false;
          }
          file.close();
        }
      }

      const int coverX = tileX + hPaddingInSelection;
      const int coverY = tileY + hPaddingInSelection;
      renderer.drawRect(coverX, coverY, coverWidth, OrbitMetrics::values.homeCoverHeight, true);
      drawCornerReticle(renderer, coverX, coverY, coverWidth, OrbitMetrics::values.homeCoverHeight, coverReticleArm, 2);

      if (!hasCover) {
        renderer.fillRect(coverX, coverY + (OrbitMetrics::values.homeCoverHeight / 3), coverWidth,
                          2 * OrbitMetrics::values.homeCoverHeight / 3, true);
        renderer.drawIcon(CoverIcon, coverX + 24, coverY + 24, 32);
      }

      coverBufferStored = storeCoverBuffer();
      coverRendered = coverBufferStored;
    }

    const bool bookSelected = (selectorIndex == 0);
    const int tileX = OrbitMetrics::values.contentSidePadding;
    const int textWidth = tileWidth - 2 * hPaddingInSelection - OrbitMetrics::values.verticalSpacing - coverWidth;

    if (bookSelected) {
      drawCornerReticle(renderer, tileX, tileY, tileWidth, tileHeight, reticleArm, 2);
    }

    auto titleLines = renderer.wrappedText(UI_12_FONT_ID, book.title.c_str(), textWidth, 3, EpdFontFamily::BOLD);

    auto author = renderer.truncatedText(UI_10_FONT_ID, book.author.c_str(), textWidth);
    const int titleLineHeight = renderer.getLineHeight(UI_12_FONT_ID);
    const int titleBlockHeight = titleLineHeight * static_cast<int>(titleLines.size());
    const int authorHeight = book.author.empty() ? 0 : (renderer.getLineHeight(UI_10_FONT_ID) * 3 / 2);
    const int totalBlockHeight = titleBlockHeight + authorHeight;
    int titleY = tileY + tileHeight / 2 - totalBlockHeight / 2;
    const int textX = tileX + hPaddingInSelection + coverWidth + OrbitMetrics::values.verticalSpacing;
    for (const auto& line : titleLines) {
      renderer.drawText(UI_12_FONT_ID, textX, titleY, line.c_str(), true, EpdFontFamily::BOLD);
      titleY += titleLineHeight;
    }
    if (!book.author.empty()) {
      titleY += renderer.getLineHeight(UI_10_FONT_ID) / 2;
      renderer.drawText(UI_10_FONT_ID, textX, titleY, author.c_str(), true);
    }
  } else {
    drawEmptyRecents(renderer, rect);
  }
}
