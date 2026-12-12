#pragma once
#include <Epub.h>

#include <memory>
#include <string>
#include <vector>

#include "../../HighlightEntry.h"
#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

class EpubReaderHighlightsActivity final : public UiListActivity {
  std::shared_ptr<Epub> epub;
  std::string epubPath;
  std::vector<HighlightEntry> highlights;
  std::vector<std::string> highlightSubtitles;
  std::vector<freeink::ui::ListItem> highlightRowItems;
  void rebuildHighlightRowItems();
  bool confirmingDelete = false;
  OptionPopup confirmPopup;

 public:
  explicit EpubReaderHighlightsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                        const std::shared_ptr<Epub>& epub, const std::string& epubPath);
  void onEnter() override;
  void render(RenderLock&&) override;

 private:
  int listCount() const override { return static_cast<int>(highlights.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  bool handleCustomInput() override;
  bool handleButtons() override;

  void openSelectedHighlight();
  void showDeleteConfirmation();
  void deleteSelectedHighlight();
};
