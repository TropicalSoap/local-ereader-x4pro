#include "BlePairActivity.h"

#ifdef FREEINK_BLE_SYNC

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "SyncSessionPolicy.h"
#include "components/AureliusHud.h"
#include "components/TouchButtonRow.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "sync/BleSyncSession.h"

using BlePairing::State;

void BlePairActivity::onEnter() {
  Activity::onEnter();
  if (mode == Mode::Pair) {
    shown = BlePairing::start();
  } else if (!BleSyncSession::radioAvailable()) {
    shown = State::NeedsRestart;
  }
  requestUpdate();
}

void BlePairActivity::onExit() {
  if (mode == Mode::Pair) BlePairing::stop();
  Activity::onExit();
}

BlePairActivity::Spec BlePairActivity::buttonSpec() const {
  Spec s;
  if (shown == State::NeedsRestart) {
    s.count = 1;
    s.acts[0] = Act::Done;
  } else if (mode == Mode::Forget) {
    if (forgetDone) {
      s.count = 1;
      s.acts[0] = Act::Done;
    } else {
      s.count = 2;
      s.acts[0] = Act::Cancel;
      s.acts[1] = Act::Forget;
    }
  } else {
    switch (shown) {
      case State::Advertising:
        s.count = 2;
        s.acts[0] = Act::Cancel;
        s.acts[1] = Act::Find;
        break;
      case State::Searching:
        s.count = 1;
        s.acts[0] = Act::Cancel;
        break;
      case State::Confirm:
        s.count = 2;
        s.acts[0] = Act::Cancel;
        s.acts[1] = Act::Confirm;
        break;
      default:  // paired, timed out, failed
        s.count = 1;
        s.acts[0] = Act::Done;
        break;
    }
  }
  return s;
}

// Same calls the physical buttons make in loop() below.
void BlePairActivity::perform(const Act act) {
  switch (act) {
    case Act::Cancel:
      if (mode == Mode::Pair && shown == State::Confirm) {
        BlePairing::answer(false);
      } else {
        finish();
      }
      break;
    case Act::Confirm:
      BlePairing::answer(true);
      break;
    case Act::Find:
      BlePairing::findPhone();
      break;
    case Act::Forget:
      forgotten = BlePairing::forgetAll();
      forgetDone = true;
      requestUpdate();
      break;
    case Act::Done:
      finish();
      break;
  }
}

void BlePairActivity::drawTouchButtons(const bool ink) {
  const Spec spec = buttonSpec();
  const char* labels[2] = {"", ""};
  for (int i = 0; i < spec.count; ++i) {
    switch (spec.acts[i]) {
      case Act::Cancel:
        labels[i] = tr(STR_CANCEL);
        break;
      case Act::Confirm:
        labels[i] = tr(STR_CONFIRM);
        break;
      case Act::Find:
        labels[i] = tr(STR_BLE_FIND_PHONE);
        break;
      case Act::Forget:
        labels[i] = tr(STR_BLE_FORGET_PHONE);
        break;
      case Act::Done:
        labels[i] = tr(STR_DONE);
        break;
    }
  }
  const int last = spec.count - 1;
  const int primary = last >= 0 && spec.acts[last] != Act::Cancel ? last : -1;
  TouchButtons::draw(renderer, mappedInput, labels, spec.count, primary, ink);
}

void BlePairActivity::loop() {
  // Touch boards: the on-screen buttons. Physical buttons below keep working.
  int tapX = 0;
  int tapY = 0;
  if (mappedInput.hasTouch() && mappedInput.wasScreenTapped(tapX, tapY)) {
    const Spec spec = buttonSpec();
    const int i = TouchButtons::hit(renderer.getScreenWidth(), renderer.getScreenHeight(), spec.count, tapX, tapY);
    if (i >= 0) {
      perform(spec.acts[i]);
      return;
    }
  }
  if (mode == Mode::Forget) {
    if (!forgetDone && shown != State::NeedsRestart && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      forgotten = BlePairing::forgetAll();
      forgetDone = true;
      requestUpdate();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) finish();
    return;
  }

  BlePairing::tick();
  const State s = BlePairing::state();
  if (s == State::Confirm) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) BlePairing::answer(true);
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) BlePairing::answer(false);
  } else if (s == State::Advertising && (mappedInput.wasReleased(MappedInputManager::Button::Right) ||
                                         mappedInput.wasReleased(MappedInputManager::Button::Left))) {
    BlePairing::findPhone();
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  if (s != shown) {
    shown = s;
    requestUpdate();
  }
}

namespace {

// Where the pairing flow is: 1 = start on the phone, 2 = compare the code, 3 = done.
// -1 for screens that are not part of the three steps (timeout, failure, forget).
int stepOf(BlePairing::State s) {
  switch (s) {
    case State::Advertising:
    case State::Searching:
      return 1;
    case State::Confirm:
      return 2;
    case State::Paired:
      return 3;
    default:
      return -1;
  }
}

void centered(GfxRenderer& renderer, int font, int y, const char* s, bool ink, bool bold = false) {
  char fit[96];
  const int w = renderer.getScreenWidth();
  AureliusHud::fitText(renderer, font, s, fit, sizeof(fit), w - 32);
  const int x = (w - renderer.getTextWidth(font, fit)) / 2;
  renderer.drawText(font, x, y, fit, ink);
  if (bold) renderer.drawText(font, x + 1, y, fit, ink);  // one-pixel double strike: bold at any HUD size
}

}  // namespace

void BlePairActivity::render(RenderLock&&) {
  if (AureliusHud::active()) {
    renderAurelius();
  } else {
    renderClassic();
  }
}

void BlePairActivity::renderAurelius() {
  const auto p = AureliusHud::palette();
  const int w = renderer.getScreenWidth();
  const int fSmall = AureliusHud::font10();
  const int fBig = AureliusHud::font16();
  const int lineH = renderer.getLineHeight(fSmall) + 8;
  const int bigH = renderer.getLineHeight(fBig);

  renderer.clearScreen(AureliusHud::clearByte());

  // Header and the "// BLUETOOTH SYNC - STEP n OF 3" readout strip.
  char label[32];
  AureliusHud::headerLabel(mode == Mode::Pair ? tr(STR_BLE_PAIR_PHONE) : tr(STR_BLE_FORGET_PHONE), label,
                           sizeof(label));
  AureliusHud::drawHeaderTitle(renderer, label);
  const int step = (mode == Mode::Pair) ? stepOf(shown) : -1;
  char tele[64];
  if (step > 0) {
    std::snprintf(tele, sizeof(tele), "// BLUETOOTH SYNC - STEP %d OF 3", step);
  } else {
    std::snprintf(tele, sizeof(tele), "// BLUETOOTH SYNC");
  }
  AureliusHud::drawTelemetry(renderer, AureliusHud::headerHeight() + AureliusHud::tickHeight(), tele);

  const int top = AureliusHud::chromeTop(true);
  const int bottom = mappedInput.hasTouch() ? TouchButtons::rowTop(renderer.getScreenHeight()) - 16
                                            : renderer.getScreenHeight() - 80;  // above the buttons / hints
  int y = top + 36;
  if (step > 0) {
    AureliusHud::drawSquarePips(renderer, w / 2, y, 3, step - 1, p.ink);
  }
  y = top + 90;

  const char* back = tr(STR_BACK);
  const char* select = "";
  const char* right = "";

  // A bracketed headline with up to three lines of detail under it.
  auto card = [&](const char* head, const char* l1, const char* l2) {
    const int lines = (l1 ? 1 : 0) + (l2 ? 1 : 0);
    const int h = bigH + 40 + lines * lineH + (lines ? 12 : 0);
    const int cardTop = std::min(y + 20, std::max(top + 60, (top + bottom) / 2 - h / 2));
    AureliusHud::drawBracketFrame(renderer, 24, cardTop, w - 48, h, p.ink, 18);
    int ty = cardTop + 20;
    centered(renderer, fBig, ty, head, p.ink, true);
    ty += bigH + 12;
    if (l1) {
      centered(renderer, fSmall, ty, l1, p.ink);
      ty += lineH;
    }
    if (l2) centered(renderer, fSmall, ty, l2, p.ink);
  };

  if (shown == State::NeedsRestart) {
    card(tr(STR_BLE_NEEDS_RESTART_1), tr(STR_BLE_NEEDS_RESTART_2), nullptr);
  } else if (mode == Mode::Forget) {
    if (!forgetDone) {
      card(tr(STR_BLE_FORGET_ASK), tr(STR_BLE_FORGET_NOTE), nullptr);
      back = tr(STR_CANCEL);
      select = tr(STR_CONFIRM);
    } else {
      card(forgotten >= 0 ? tr(STR_BLE_FORGOTTEN) : tr(STR_BLE_PAIR_FAILED), nullptr, nullptr);
    }
  } else {
    switch (shown) {
      case State::Advertising:
        card(tr(STR_BLE_PAIR_WAITING), tr(STR_BLE_PAIR_HINT_1), tr(STR_BLE_PAIR_HINT_2));
        back = tr(STR_CANCEL);
        right = tr(STR_BLE_FIND_PHONE);
        break;
      case State::Searching:
        card(tr(STR_BLE_SEARCHING), nullptr, nullptr);
        back = "";
        break;
      case State::Confirm: {
        char digits[8];
        SyncSessionPolicy::formatCode(BlePairing::code(), digits);
        centered(renderer, fSmall, y, tr(STR_BLE_CODE_MATCH), p.ink);
        // The passkey card: a bold double frame, six spaced digits split 3 + 3 by a rule.
        const int cx = 24;
        const int cw = w - 48;
        const int cy = y + lineH + 16;
        const int ch = bigH + 64;
        renderer.drawRect(cx, cy, cw, ch, 3, p.ink);
        AureliusHud::drawBracketFrame(renderer, cx - 8, cy - 8, cw + 16, ch + 16, p.ink, 22);
        const int pitch = (cw - 56) / 6;
        const int startX = cx + 28;
        const int dy = cy + (ch - bigH) / 2;
        for (int i = 0; i < 6; ++i) {
          const char one[2] = {digits[i], '\0'};
          const int dx = startX + i * pitch + (pitch - renderer.getTextWidth(fBig, one)) / 2;
          renderer.drawText(fBig, dx, dy, one, p.ink);
          renderer.drawText(fBig, dx + 1, dy, one, p.ink);
        }
        renderer.drawLine(cx + cw / 2, cy + 14, cx + cw / 2, cy + ch - 15, p.ink);
        centered(renderer, fSmall, cy + ch + 28, tr(STR_BLE_CODE_HINT), p.ink);
        back = tr(STR_CANCEL);
        select = tr(STR_CONFIRM);
        break;
      }
      case State::Paired:
        card(tr(STR_BLE_PAIRED), nullptr, nullptr);
        break;
      case State::TimedOut:
        card(tr(STR_BLE_PAIR_TIMEOUT), nullptr, nullptr);
        break;
      default:
        card(tr(STR_BLE_PAIR_FAILED), nullptr, nullptr);
        break;
    }
  }

  drawTouchButtons(p.ink);
  const auto labels = mappedInput.mapLabels(back, select, "", right);
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer(firstFrame ? AureliusHud::firstFrameRefresh() : AureliusHud::moveRefresh());
  firstFrame = false;
}

void BlePairActivity::renderClassic() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto pageWidth = renderer.getScreenWidth();
  const int mid = renderer.getScreenHeight() / 2;
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight},
                 mode == Mode::Pair ? tr(STR_BLE_PAIR_PHONE) : tr(STR_BLE_FORGET_PHONE));

  const char* back = tr(STR_BACK);
  const char* select = "";
  const char* right = "";
  if (shown == State::NeedsRestart) {
    renderer.drawCenteredText(UI_10_FONT_ID, mid - 20, tr(STR_BLE_NEEDS_RESTART_1), true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, mid + 10, tr(STR_BLE_NEEDS_RESTART_2));
  } else if (mode == Mode::Forget) {
    if (!forgetDone) {
      renderer.drawCenteredText(UI_10_FONT_ID, mid - 20, tr(STR_BLE_FORGET_ASK), true, EpdFontFamily::BOLD);
      renderer.drawCenteredText(UI_10_FONT_ID, mid + 10, tr(STR_BLE_FORGET_NOTE));
      back = tr(STR_CANCEL);
      select = tr(STR_CONFIRM);
    } else {
      renderer.drawCenteredText(UI_10_FONT_ID, mid, forgotten >= 0 ? tr(STR_BLE_FORGOTTEN) : tr(STR_BLE_PAIR_FAILED),
                                true, EpdFontFamily::BOLD);
    }
  } else {
    switch (shown) {
      case State::Advertising:
        renderer.drawCenteredText(UI_10_FONT_ID, mid - 40, tr(STR_BLE_PAIR_WAITING), true, EpdFontFamily::BOLD);
        renderer.drawCenteredText(UI_10_FONT_ID, mid - 10, tr(STR_BLE_PAIR_HINT_1));
        renderer.drawCenteredText(UI_10_FONT_ID, mid + 15, tr(STR_BLE_PAIR_HINT_2));
        back = tr(STR_CANCEL);
        right = tr(STR_BLE_FIND_PHONE);
        break;
      case State::Searching:
        renderer.drawCenteredText(UI_10_FONT_ID, mid, tr(STR_BLE_SEARCHING), true, EpdFontFamily::BOLD);
        back = "";
        break;
      case State::Confirm: {
        char digits[8];
        SyncSessionPolicy::formatCode(BlePairing::code(), digits);
        renderer.drawCenteredText(UI_10_FONT_ID, mid - 50, tr(STR_BLE_CODE_MATCH));
        renderer.drawCenteredText(UI_12_FONT_ID, mid - 10, digits, true, EpdFontFamily::BOLD);
        renderer.drawCenteredText(UI_10_FONT_ID, mid + 30, tr(STR_BLE_CODE_HINT));
        back = tr(STR_CANCEL);
        select = tr(STR_CONFIRM);
        break;
      }
      case State::Paired:
        renderer.drawCenteredText(UI_10_FONT_ID, mid, tr(STR_BLE_PAIRED), true, EpdFontFamily::BOLD);
        break;
      case State::TimedOut:
        renderer.drawCenteredText(UI_10_FONT_ID, mid, tr(STR_BLE_PAIR_TIMEOUT), true, EpdFontFamily::BOLD);
        break;
      default:
        renderer.drawCenteredText(UI_10_FONT_ID, mid, tr(STR_BLE_PAIR_FAILED), true, EpdFontFamily::BOLD);
        break;
    }
  }
  drawTouchButtons(true);
  const auto labels = mappedInput.mapLabels(back, select, "", right);
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}

#endif
