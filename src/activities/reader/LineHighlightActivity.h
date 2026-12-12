#pragma once

#include <EpdFontFamily.h>
#include <Epub/Page.h>
#include <I18n.h>

#include <memory>
#include <vector>

#include "activities/Activity.h"

// Long-press then drag in reading order. Wrapped sentences can span rows.
// Paging swipes stay untouched because this only opens after a stationary hold.
class LineHighlightActivity final : public Activity {
 public:
  LineHighlightActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::unique_ptr<Page> page,
                        int marginLeft, int marginTop, int startX, int startY)
      : Activity("LineHighlight", renderer, mappedInput),
        page(std::move(page)),
        marginLeft(marginLeft),
        marginTop(marginTop),
        startX(startX),
        startY(startY) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  struct WordBox {
    int16_t x;
    int16_t y;
    int16_t width;
    uint16_t row;
    const char* text;
    EpdFontFamily::Style style;
  };

  void extractWords();
  int wordAt(int x, int y) const;
  int nearestWord(int x, int y) const;
  void setEndFromTouch(int x, int y);
  void fillRowSpan(int from, int to) const;
  void saveAndClose();
  void cancel();
  int lo() const { return anchor <= end ? anchor : end; }
  int hi() const { return anchor >= end ? anchor : end; }
  void drawSelection() const;
  void drawHints() const;

  std::unique_ptr<Page> page;
  const int marginLeft;
  const int marginTop;
  const int startX;
  const int startY;
  int fontId = 0;
  int lineHeight = 0;
  std::vector<WordBox> words;
  int anchor = 0;
  int end = 0;
  bool dragging = true;
  bool painted = false;
};
