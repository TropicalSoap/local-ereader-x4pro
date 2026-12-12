#pragma once

#include <ReadingCalendar.h>

#include "activities/Activity.h"
#include "components/UiAppHost.h"
#include "util/ButtonNavigator.h"

struct Rect;

class GoalDateActivity final : public Activity, private UiAppHost {
 public:
  GoalDateActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, uint32_t initialYmd);
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool handleHomeGesture() override;

 private:
  ReadingCalendar::CivilDate date;
  ReadingCalendar::DateField activeField = ReadingCalendar::DateField::Day;
  ReadingCalendar::DigitBuffer typing;
  uint32_t minYmd = 0;
  bool routedRelease = false;
  ButtonNavigator buttonNavigator;

  void selectField(ReadingCalendar::DateField field);
  void onDigit(uint8_t digit);
  void onBackspace();
  void adjust(int delta);
  void confirm();
  void cancel();

  void getFieldRects(Rect& y, Rect& m, Rect& d) const;
  Rect keypadCell(int index) const;
  void buildDateScreen(UiScreen& screen);
  static void dateScreen(UiScreen& screen, void* user);
  static void onFieldEvent(const freeink::ui::ActionEvent&, void* user);
  static void onDigitEvent(const freeink::ui::ActionEvent&, void* user);
  static void onBackspaceEvent(const freeink::ui::ActionEvent&, void* user);
  static void onCancelEvent(const freeink::ui::ActionEvent&, void* user);
  static void onOkEvent(const freeink::ui::ActionEvent&, void* user);
};
