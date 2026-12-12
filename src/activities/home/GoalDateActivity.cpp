#include "GoalDateActivity.h"

#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <I18n.h>
#include <ReadingCalendar.h>

#include <algorithm>
#include <cstdio>

#include "AureliusShelf.h"
#include "ReadingHeatmap.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
constexpr fui::ActionId ACTION_FIELD = 1;
constexpr fui::ActionId ACTION_DIGIT = 2;
constexpr fui::ActionId ACTION_BACKSPACE = 3;
constexpr fui::ActionId ACTION_CANCEL = 4;
constexpr fui::ActionId ACTION_OK = 5;
constexpr int kFieldW = 80;
constexpr int kFieldH = 48;
constexpr int kFieldGap = 12;
constexpr int kKeyGap = 8;
const char* kKeyLabels[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "<", "0"};
}  // namespace

GoalDateActivity::GoalDateActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const uint32_t initialYmd)
    : Activity("GoalDate", renderer, mappedInput), UiAppHost(renderer) {
  date = ReadingCalendar::civilFromYmd(initialYmd);
  uint32_t today = 0;
  if (ReadingHeatmap::localToday(today)) minYmd = today;
  date = ReadingCalendar::floorMinYmd(date, minYmd);
  ReadingCalendar::beginField(typing, activeField);
}

void GoalDateActivity::selectField(const ReadingCalendar::DateField field) {
  date = ReadingCalendar::commitBuffer(date, activeField, typing, minYmd);
  activeField = field;
  ReadingCalendar::beginField(typing, activeField);
  requestUpdate();
}

void GoalDateActivity::onDigit(const uint8_t digit) {
  if (!ReadingCalendar::pushDigit(typing, digit)) return;
  if (typing.filled < typing.capacity) {
    requestUpdate();
    return;
  }
  date = ReadingCalendar::commitBuffer(date, activeField, typing, minYmd);
  activeField = ReadingCalendar::nextField(activeField);
  ReadingCalendar::beginField(typing, activeField);
  requestUpdate();
}

void GoalDateActivity::onBackspace() {
  ReadingCalendar::popDigit(typing);
  requestUpdate();
}

void GoalDateActivity::adjust(const int delta) {
  ReadingCalendar::beginField(typing, activeField);
  ReadingCalendar::stepDateField(date.year, date.month, date.day, activeField, delta);
  date = ReadingCalendar::floorMinYmd(date, minYmd);
  requestUpdate();
}

void GoalDateActivity::confirm() {
  date = ReadingCalendar::commitBuffer(date, activeField, typing, minYmd);
  app.clearTapFlash();
  setResult(IntervalResult{ReadingCalendar::packYmd(date)});
  finish();
}

void GoalDateActivity::cancel() {
  app.clearTapFlash();
  ActivityResult result;
  result.isCancelled = true;
  setResult(std::move(result));
  finish();
}

bool GoalDateActivity::handleHomeGesture() {
  cancel();
  return true;
}

void GoalDateActivity::getFieldRects(Rect& y, Rect& m, Rect& d) const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int labelH = renderer.getLineHeight(UI_10_FONT_ID);
  const int top = AureliusShelf::pageHeadH() + metrics.verticalSpacing * 2 + labelH + 4;
  const int totalW = kFieldW * 3 + kFieldGap * 2;
  int x = (pageWidth - totalW) / 2;
  y = Rect{x, top, kFieldW, kFieldH};
  x += kFieldW + kFieldGap;
  m = Rect{x, top, kFieldW, kFieldH};
  x += kFieldW + kFieldGap;
  d = Rect{x, top, kFieldW, kFieldH};
}

Rect GoalDateActivity::keypadCell(const int index) const {
  Rect y;
  Rect m;
  Rect d;
  getFieldRects(y, m, d);
  const auto& metrics = UITheme::getInstance().getMetrics();
  constexpr int cols = 3;
  constexpr int rows = 4;
  const int padTop = y.y + kFieldH + metrics.verticalSpacing * 2;
  const int padBottom =
      renderer.getScreenHeight() - metrics.buttonHintsHeight - metrics.menuRowHeight - metrics.verticalSpacing * 2;
  const int padH = std::max(0, padBottom - padTop);
  const int cellH = std::max(24, (padH - kKeyGap * (rows - 1)) / rows);
  const int totalW = kFieldW * 3 + kFieldGap * 2;
  const int cellW = (totalW - kKeyGap * (cols - 1)) / cols;
  const int col = index % cols;
  const int row = index / cols;
  return Rect{y.x + col * (cellW + kKeyGap), padTop + row * (cellH + kKeyGap), cellW, cellH};
}

void GoalDateActivity::onEnter() {
  Activity::onEnter();
  resetUi();
  app.on(ACTION_FIELD, &GoalDateActivity::onFieldEvent, this);
  app.on(ACTION_DIGIT, &GoalDateActivity::onDigitEvent, this);
  app.on(ACTION_BACKSPACE, &GoalDateActivity::onBackspaceEvent, this);
  app.on(ACTION_CANCEL, &GoalDateActivity::onCancelEvent, this);
  app.on(ACTION_OK, &GoalDateActivity::onOkEvent, this);
  app.setScreen(&GoalDateActivity::dateScreen, this);
  requestUpdate();
}

void GoalDateActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    cancel();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    confirm();
    return;
  }

  if (routingReady() && mappedInput.hasTouch()) {
    const fui::InputSnapshot snap = touchSnapshotFrom(mappedInput);
    if (snap.touchPressed || snap.touchHeld || snap.touchReleased) {
      routedRelease = snap.touchReleased;
      if (route(snap)) {
        return;
      }
    }
  }

  const int upDelta = gpio.hasEdgeSideButtons() ? -1 : 1;
  const int downDelta = gpio.hasEdgeSideButtons() ? 1 : -1;
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Up}, [this, upDelta] { adjust(upDelta); });
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Down}, [this, downDelta] { adjust(downDelta); });

  if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    if (activeField == ReadingCalendar::DateField::Day)
      selectField(ReadingCalendar::DateField::Month);
    else if (activeField == ReadingCalendar::DateField::Month)
      selectField(ReadingCalendar::DateField::Year);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    const auto next = ReadingCalendar::nextField(activeField);
    if (next != activeField) selectField(next);
    return;
  }
}

void GoalDateActivity::onFieldEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<GoalDateActivity*>(user);
  self->selectField(static_cast<ReadingCalendar::DateField>(event.value));
}

void GoalDateActivity::onDigitEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<GoalDateActivity*>(user);
  self->onDigit(static_cast<uint8_t>(event.value));
}

void GoalDateActivity::onBackspaceEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<GoalDateActivity*>(user);
  self->onBackspace();
}

void GoalDateActivity::onCancelEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<GoalDateActivity*>(user);
  self->app.clearTapFlash();
  self->cancel();
}

void GoalDateActivity::onOkEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<GoalDateActivity*>(user);
  self->app.clearTapFlash();
  self->confirm();
}

void GoalDateActivity::dateScreen(UiScreen& screen, void* user) {
  static_cast<GoalDateActivity*>(user)->buildDateScreen(screen);
}

void GoalDateActivity::buildDateScreen(UiScreen& screen) {
  if (!mappedInput.hasTouch()) return;

  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + AureliusShelf::pageHeadH() + metrics.verticalSpacing * 4),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});

  auto toFui = [](const Rect& rect) { return fui::makeRect(rect.x, rect.y, rect.width, rect.height); };

  Rect yearRect;
  Rect monthRect;
  Rect dayRect;
  getFieldRects(yearRect, monthRect, dayRect);
  const uint16_t fieldMask = static_cast<uint16_t>(fui::InputTouch | fui::InputDrag);
  screen.frame().hit(toFui(yearRect), ACTION_FIELD, static_cast<int16_t>(ReadingCalendar::DateField::Year), fieldMask);
  screen.frame().hit(toFui(monthRect), ACTION_FIELD, static_cast<int16_t>(ReadingCalendar::DateField::Month),
                     fieldMask);
  screen.frame().hit(toFui(dayRect), ACTION_FIELD, static_cast<int16_t>(ReadingCalendar::DateField::Day), fieldMask);

  for (int i = 0; i < 11; ++i) {
    const Rect cell = keypadCell(i);
    if (i == 9) {
      screen.frame().hit(toFui(cell), ACTION_BACKSPACE, 0, fui::InputTouch);
    } else {
      const int16_t digit = i == 10 ? 0 : static_cast<int16_t>(i + 1);
      screen.frame().hit(toFui(cell), ACTION_DIGIT, digit, fui::InputTouch);
    }
  }

  addDialogCancelOk(screen, ACTION_CANCEL, ACTION_OK);
}

void GoalDateActivity::render(RenderLock&&) {
  renderer.clearScreen();
  AureliusShelf::drawPageHead(renderer, tr(STR_GOAL_BY_DATE));

  Rect yearRect;
  Rect monthRect;
  Rect dayRect;
  getFieldRects(yearRect, monthRect, dayRect);
  const char* labelsYmd[] = {tr(STR_YEAR), tr(STR_MONTH), tr(STR_DAY)};
  const ReadingCalendar::DateField fields[] = {ReadingCalendar::DateField::Year, ReadingCalendar::DateField::Month,
                                               ReadingCalendar::DateField::Day};
  const Rect* boxes[] = {&yearRect, &monthRect, &dayRect};
  const int labelH = renderer.getLineHeight(UI_10_FONT_ID);
  char buf[16];
  for (int i = 0; i < 3; ++i) {
    const Rect& box = *boxes[i];
    const int twLabel = renderer.getTextWidth(UI_10_FONT_ID, labelsYmd[i]);
    renderer.drawText(UI_10_FONT_ID, box.x + (box.width - twLabel) / 2, box.y - labelH - 4, labelsYmd[i]);
    ReadingCalendar::formatField(buf, sizeof(buf), fields[i], date, typing, activeField);
    const bool selected = activeField == fields[i];
    if (selected)
      renderer.fillRect(box.x, box.y, box.width, box.height, true);
    else
      renderer.drawRect(box.x, box.y, box.width, box.height, true);
    const int tw = renderer.getTextWidth(UI_12_FONT_ID, buf);
    renderer.drawText(UI_12_FONT_ID, box.x + (box.width - tw) / 2,
                      box.y + (box.height - renderer.getLineHeight(UI_12_FONT_ID)) / 2, buf, !selected);
  }

  if (mappedInput.hasTouch()) {
    const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
    for (int i = 0; i < 11; ++i) {
      const Rect cell = keypadCell(i);
      renderer.fillRectDither(cell.x, cell.y, cell.width, cell.height, Color::White);
      renderer.drawRect(cell.x, cell.y, cell.width, cell.height, true);
      const char* label = kKeyLabels[i];
      const int tw = renderer.getTextWidth(UI_12_FONT_ID, label, EpdFontFamily::BOLD);
      renderer.drawText(UI_12_FONT_ID, cell.x + (cell.width - tw) / 2, cell.y + (cell.height - lineHeight) / 2, label,
                        true, EpdFontFamily::BOLD);
    }
  }

  renderUi();

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_CONFIRM), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
