#include "CrashActivity.h"

#include <GfxRenderer.h>
#include <HalSystem.h>
#include <I18n.h>
#include <Logging.h>

#include "components/AureliusHud.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/BootGuard.h"

namespace {
bool visible = false;
bool continueRequested = false;
}  // namespace

bool crashScreenVisible() { return visible; }

bool requestCrashContinue() {
  if (!visible) return false;
  continueRequested = true;
  return true;
}

void CrashActivity::onEnter() {
  visible = true;
  Activity::onEnter();

  panicMessage = HalSystem::getPanicInfo(false);
  if (panicMessage.empty()) {
    panicMessage = tr(STR_CRASH_NO_REASON);
  }
  LOG_INF("SYS", "crash screen: %s", panicMessage.c_str());

  requestUpdateAndWait();
}

void CrashActivity::onExit() {
  visible = false;
  continueRequested = false;
  Activity::onExit();
}

void CrashActivity::loop() {
  if (continueRequested) {
    continueRequested = false;
    LOG_INF("SYS", "crash continue");
    finish();
    return;
  }
  int x = 0;
  int y = 0;
  if (mappedInput.wasPressed(MappedInputManager::Button::Back) || mappedInput.wasScreenTapped(x, y)) {
    finish();
  }
}

void CrashActivity::render(RenderLock&&) {
  renderer.clearScreen();

  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto pageWidth = renderer.getScreenWidth();
  const auto contentWidth = pageWidth - 2 * metrics.contentSidePadding;
  const auto x = metrics.contentSidePadding;
  const auto lineHeight = renderer.getLineHeight(UI_10_FONT_ID);

  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_CRASH_TITLE));

  int y = AureliusHud::contentTop(metrics.topPadding + metrics.headerHeight) + metrics.verticalSpacing;

  auto descLines = renderer.wrappedText(UI_10_FONT_ID, tr(STR_CRASH_DESCRIPTION), contentWidth, 10);
  for (const auto& line : descLines) {
    renderer.drawText(UI_10_FONT_ID, x, y, line.c_str());
    y += lineHeight;
  }
  if (BootGuard::strikes() >= BootGuard::LIMIT) {
    y += metrics.verticalSpacing;
    auto skipLines = renderer.wrappedText(UI_10_FONT_ID, tr(STR_BOOT_GUARD_SKIPPED), contentWidth, 6);
    for (const auto& line : skipLines) {
      renderer.drawText(UI_10_FONT_ID, x, y, line.c_str());
      y += lineHeight;
    }
  }

  y += metrics.verticalSpacing * 2;
  renderer.drawText(UI_10_FONT_ID, x, y, tr(STR_CRASH_REASON));
  y += lineHeight + metrics.verticalSpacing;

  auto panicLines = renderer.wrappedText(UI_10_FONT_ID, panicMessage.c_str(), contentWidth, 5);
  for (const auto& line : panicLines) {
    renderer.drawText(UI_10_FONT_ID, x, y, line.c_str());
    y += lineHeight;
  }

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer();
}
