#include "NetworkModeSelectionActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include "MappedInputManager.h"
#include "components/AureliusHud.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"

namespace fui = freeink::ui;

namespace {
constexpr StrId menuItems[NetworkModeSelectionActivity::MENU_ITEM_COUNT] = {
    StrId::STR_JOIN_NETWORK,
    StrId::STR_CALIBRE_WIRELESS,
    StrId::STR_CREATE_HOTSPOT,
#if FREEINK_CAP_USB_MSC
    StrId::STR_USB_DRIVE,
#endif
};
constexpr StrId menuDescs[NetworkModeSelectionActivity::MENU_ITEM_COUNT] = {
    StrId::STR_JOIN_DESC,
    StrId::STR_CALIBRE_DESC,
    StrId::STR_HOTSPOT_DESC,
#if FREEINK_CAP_USB_MSC
    StrId::STR_USB_DRIVE_DESC,
#endif
};
constexpr UIIcon menuIcons[NetworkModeSelectionActivity::MENU_ITEM_COUNT] = {
    UIIcon::Wifi,
    UIIcon::Library,
    UIIcon::Hotspot,
#if FREEINK_CAP_USB_MSC
    UIIcon::Usb,
#endif
};
}  // namespace

NetworkModeSelectionActivity::NetworkModeSelectionActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("NetworkModeSelection", renderer, mappedInput) {
  // Entirely static, so built once here rather than every buildScreen() call.
  for (int i = 0; i < MENU_ITEM_COUNT; i++) {
    fui::ListItem item;
    item.label = I18N.get(menuItems[i]);
    item.subtitle = I18N.get(menuDescs[i]);
    item.icon = listIconFor(menuIcons[i], 32);  // subtitle rows carry the larger icon
    item.actionValue = static_cast<int16_t>(i);
    rowItems_[i] = item;
  }
}

int NetworkModeSelectionActivity::listCount() const { return MENU_ITEM_COUNT; }

const char* NetworkModeSelectionActivity::headerTitle() const { return tr(STR_FILE_TRANSFER); }

void NetworkModeSelectionActivity::activateIndex(const int index) {
  // Selection leaves this screen; a lingering flash would gray an unrelated
  // element on the next render.
  app.clearTapFlash();
  nav.selected = index;

  onModeSelected(static_cast<NetworkMode>(index));
}

void NetworkModeSelectionActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  // Content below the HUD header + telemetry (or GUI.drawHeader), above hints.
  const int top = AureliusHud::active() ? AureliusHud::listTop() : (metrics.topPadding + metrics.headerHeight);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(top), 0, static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  // Aurelius paints its rows from listTop() exactly; the spacer would push the touch rows below them.
  if (!AureliusHud::active()) screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  // rowItems_ was built once in the constructor and is reused here on every
  // repaint.
  fui::ListProps props;
  props.items = rowItems_;
  props.count = static_cast<uint16_t>(MENU_ITEM_COUNT);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.subtitleText = screen.theme().smallText;
  props.subtitleText.maxLines = 2;
  alignToHudRows(props);
  syncListViewport(screen, props);
  screen.list(props);
}

void NetworkModeSelectionActivity::onModeSelected(NetworkMode mode) {
  setResult(NetworkModeResult{mode});
  finish();
}

void NetworkModeSelectionActivity::onCancel() {
  ActivityResult result;
  result.isCancelled = true;
  setResult(std::move(result));
  finish();
}

void NetworkModeSelectionActivity::paintHudList() {
  if (!AureliusHud::active()) return;
  AureliusHud::drawSection(renderer, AureliusHud::chromeTop(true) + 6, "LINKS");
  const int y = AureliusHud::listTop();
  const int sel = activeNav().selected.load();
  const int top = activeNav().top;
  const int vis = std::max(1, activeNav().visibleRows);
  AureliusHud::Icon icons[] = {AureliusHud::Icon::Wifi, AureliusHud::Icon::Book, AureliusHud::Icon::Transfer,
                               AureliusHud::Icon::Sd};
  AureliusHud::MenuRow rows[MENU_ITEM_COUNT];
  int n = 0;
  for (int i = top; i < MENU_ITEM_COUNT && n < vis; ++i) {
    rows[n].icon = (i < 4) ? icons[i] : AureliusHud::Icon::Transfer;
    rows[n].title = rowItems_[i].label;
    rows[n].status = nullptr;
    rows[n].subtitle = rowItems_[i].subtitle;
    rows[n].number = i + 1;
    rows[n].selected = (i == sel);
    ++n;
  }
  AureliusHud::paintSpicyRows(renderer, y, rows, n);
}
