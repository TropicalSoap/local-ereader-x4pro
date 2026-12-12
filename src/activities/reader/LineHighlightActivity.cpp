#include "LineHighlightActivity.h"

#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <I18n.h>

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>

#include "CrossPointSettings.h"
#include "components/AureliusHud.h"
#include "components/UITheme.h"

namespace {
constexpr int SLOP = 6;

bool isSelectableToken(const char* text) {
  for (const uint8_t* p = reinterpret_cast<const uint8_t*>(text); *p != 0; p++) {
    if (*p < 0x80) {
      if (std::isalnum(*p)) return true;
    } else if (*p == 0xE2 && (p[1] == 0x80 || p[1] == 0x81)) {
      if (p[2] == 0) break;
      p += 2;
    } else {
      return true;
    }
  }
  return false;
}
}  // namespace

void LineHighlightActivity::extractWords() {
  words.clear();
  words.reserve(128);

  std::string pageText;
  pageText.reserve(2048);
  uint8_t styleMask = 0;

  uint16_t row = 0;
  for (const auto& element : page->elements) {
    if (element->getTag() != TAG_PageLine) continue;
    const auto* line = static_cast<const PageLine*>(element.get());
    const auto& block = line->getBlock();
    if (!block || !block->valid()) continue;

    bool rowHasWords = false;
    const int ascender = renderer.getFontAscenderSize(fontId);
    const int rubyShift = block->getRubyShift(ascender);
    for (uint16_t i = 0; i < block->wordCount(); i++) {
      const char* text = block->wordText(i);
      if (!isSelectableToken(text)) continue;

      WordBox box;
      box.x = static_cast<int16_t>(line->xPos + block->wordXpos(i) + marginLeft);
      box.y = static_cast<int16_t>(line->yPos + marginTop + rubyShift);
      box.style = block->wordStyle(i);
      box.width = 0;
      box.row = row;
      box.text = text;
      words.push_back(box);
      rowHasWords = true;
      pageText.append(text);
      pageText.push_back(' ');
      styleMask |= static_cast<uint8_t>(1u << (static_cast<uint8_t>(box.style) & 0x03));
    }
    if (rowHasWords) row++;
  }

  if (styleMask == 0) styleMask = 0x01;
  renderer.ensureSdCardFontReady(fontId, pageText.c_str(), styleMask);
  for (auto& word : words) {
    word.width = static_cast<int16_t>(renderer.getTextAdvanceX(fontId, word.text, word.style));
  }
}

int LineHighlightActivity::wordAt(const int x, const int y) const {
  for (int i = 0; i < static_cast<int>(words.size()); i++) {
    const WordBox& word = words[i];
    if (x >= word.x - SLOP && x < word.x + word.width + SLOP && y >= word.y - SLOP && y < word.y + lineHeight + SLOP) {
      return i;
    }
  }
  return -1;
}

int LineHighlightActivity::nearestWord(const int x, const int y) const {
  if (words.empty()) return -1;
  const int exact = wordAt(x, y);
  if (exact >= 0) return exact;

  int bestRow = words.front().row;
  int bestDy = std::abs(y - (words.front().y + lineHeight / 2));
  uint16_t seenRow = words.front().row;
  for (const auto& word : words) {
    if (word.row == seenRow) continue;
    seenRow = word.row;
    const int dy = std::abs(y - (word.y + lineHeight / 2));
    if (dy < bestDy) {
      bestDy = dy;
      bestRow = word.row;
    }
  }

  int best = -1;
  int bestDx = 0;
  for (int i = 0; i < static_cast<int>(words.size()); i++) {
    if (words[i].row != bestRow) continue;
    const int cx = words[i].x + words[i].width / 2;
    const int dx = std::abs(x - cx);
    if (best < 0 || dx < bestDx) {
      best = i;
      bestDx = dx;
    }
  }
  return best;
}

void LineHighlightActivity::setEndFromTouch(const int x, const int y) {
  const int hit = nearestWord(x, y);
  if (hit < 0) return;
  if (hit != end) {
    end = hit;
    requestUpdate();
  }
}

void LineHighlightActivity::saveAndClose() {
  if (words.empty() || anchor < 0 || end < 0) {
    cancel();
    return;
  }
  std::string quote;
  quote.reserve(512);
  for (int i = lo(); i <= hi(); i++) {
    if (!quote.empty()) quote.push_back(' ');
    quote += words[i].text;
  }
  if (quote.empty()) {
    cancel();
    return;
  }
  ActivityResult result;
  result.data = HighlightQuoteResult{std::move(quote)};
  setResult(std::move(result));
  finish();
}

void LineHighlightActivity::cancel() {
  ActivityResult result;
  result.isCancelled = true;
  setResult(std::move(result));
  finish();
}

void LineHighlightActivity::onEnter() {
  Activity::onEnter();
  fontId = SETTINGS.getReaderFontId();
  lineHeight = renderer.getLineHeight(fontId);
  if (!page) {
    cancel();
    return;
  }
  extractWords();
  const int hit = wordAt(startX, startY);
  if (hit < 0 || words.empty()) {
    cancel();
    return;
  }
  anchor = hit;
  end = hit;
  dragging = true;
  requestUpdate();
}

void LineHighlightActivity::loop() {
  if (words.empty()) return;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    cancel();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    saveAndClose();
    return;
  }

  int tx = 0;
  int ty = 0;
  if (dragging) {
    if (mappedInput.isScreenTouchHeld(tx, ty)) {
      setEndFromTouch(tx, ty);
      return;
    }
    if (mappedInput.wasScreenTouchReleased()) {
      dragging = false;
      saveAndClose();
      return;
    }
  }

  if (mappedInput.wasScreenTouchDown(tx, ty) || mappedInput.isScreenTouchHeld(tx, ty)) {
    setEndFromTouch(tx, ty);
  }

  const bool moveLeft = mappedInput.wasPressed(MappedInputManager::Button::ScreenLeft);
  const bool moveRight = mappedInput.wasPressed(MappedInputManager::Button::ScreenRight);
  if (moveLeft && end > 0) {
    end--;
    requestUpdate();
  } else if (moveRight && end + 1 < static_cast<int>(words.size())) {
    end++;
    requestUpdate();
  }
}

void LineHighlightActivity::fillRowSpan(const int from, const int to) const {
  int left = words[from].x;
  int right = words[from].x + words[from].width;
  for (int i = from; i <= to; i++) {
    if (words[i].x < left) left = words[i].x;
    const int r = words[i].x + words[i].width;
    if (r > right) right = r;
  }
  int hx = left - 2;
  int hy = words[from].y - 2;
  int hw = right - left + 4;
  int hh = lineHeight + 4;
  if (hx < 0) {
    hw += hx;
    hx = 0;
  }
  if (hy < 0) {
    hh += hy;
    hy = 0;
  }
  if (hw > 0 && hh > 0) renderer.fillRect(hx, hy, hw, hh, true);
}

void LineHighlightActivity::drawSelection() const {
  if (words.empty()) return;
  const int a = lo();
  const int b = hi();
  int runStart = a;
  for (int i = a; i <= b; i++) {
    if (i == b || words[i + 1].row != words[i].row) {
      fillRowSpan(runStart, i);
      runStart = i + 1;
    }
  }
  for (int i = a; i <= b; i++) {
    renderer.drawText(fontId, words[i].x, words[i].y, words[i].text, false, words[i].style);
  }
}

void LineHighlightActivity::drawHints() const {
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_CONFIRM), "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void LineHighlightActivity::render(RenderLock&&) {
  renderer.clearScreen();
  auto* fcm = renderer.getFontCacheManager();
  auto scope = fcm->createPrewarmScope();
  page->render(renderer, fontId, marginLeft, marginTop);
  scope.endScanAndPrewarm();
  page->render(renderer, fontId, marginLeft, marginTop);

  uint8_t styleMask = 0;
  for (int i = lo(); i <= hi() && i < static_cast<int>(words.size()); i++) {
    styleMask |= static_cast<uint8_t>(1u << (static_cast<uint8_t>(words[i].style) & 0x03));
  }
  if (styleMask == 0) styleMask = 0x01;
  if (!words.empty()) {
    std::string sel;
    for (int i = lo(); i <= hi(); i++) {
      sel.append(words[i].text);
      sel.push_back(' ');
    }
    renderer.getFontCacheManager()->prewarmCache(fontId, sel.c_str(), styleMask);
  }
  drawSelection();
  drawHints();
  if (AureliusHud::active() && SETTINGS.screenInverted != 0) {
    renderer.invertScreen();
  }
  renderer.displayBuffer(painted ? HalDisplay::FAST_REFRESH : HalDisplay::HALF_REFRESH);
  painted = true;
}
