#pragma once

#ifdef FREEINK_BLE_SYNC

#include "activities/Activity.h"
#include "sync/BlePairing.h"

// Settings > Bluetooth Sync: 'Pair phone' (60 s pair mode with the
// numeric-compare code) and 'Forget phone'. Redraws only on a state change.
class BlePairActivity final : public Activity {
 public:
  enum class Mode : uint8_t { Pair, Forget };
  BlePairActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, Mode mode)
      : Activity("BlePair", renderer, mappedInput), mode(mode) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  bool preventAutoSleep() override { return mode == Mode::Pair; }
  void render(RenderLock&&) override;

 private:
  Mode mode;
  BlePairing::State shown = BlePairing::State::Idle;
  int forgotten = 0;
  bool forgetDone = false;
  bool firstFrame = true;  // first paint of this screen clears ghosting; later ones are fast

  // The on-screen buttons of the screen being shown (touch boards). Drawing and taps
  // both read this and TouchButtons::slot(), so what is drawn is what is tappable.
  enum class Act : uint8_t { Cancel, Confirm, Find, Forget, Done };
  struct Spec {
    int count = 0;
    Act acts[2] = {Act::Done, Act::Done};
  };
  Spec buttonSpec() const;
  void perform(Act act);
  void drawTouchButtons(bool ink);
  void renderAurelius();
  void renderClassic();
};

#endif
