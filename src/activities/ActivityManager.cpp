#include "ActivityManager.h"

#include <BoardConfig.h>
#include <FontCacheManager.h>
#include <FsHelpers.h>
#include <HalDisplay.h>
#include <HalPowerManager.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "OpdsServerStore.h"
#include "boot_sleep/BootActivity.h"
#include "boot_sleep/SleepActivity.h"
#include "browser/OpdsBookBrowserActivity.h"
#include "components/AureliusHud.h"
#include "home/CrashActivity.h"
#include "home/FileBrowserActivity.h"
#include "home/HabitsActivity.h"
#include "home/HomeActivity.h"
#include "home/RecentBooksActivity.h"
#include "library/LibraryListActivity.h"
#include "network/CrossPointWebServerActivity.h"
#include "network/UsbDriveActivity.h"
#include "reader/ReaderActivity.h"
#include "settings/OpdsServerListActivity.h"
#include "settings/SettingsActivity.h"
#include "util/BmpViewerActivity.h"
#include "util/BootGuard.h"
#include "util/FrontlightPanelActivity.h"
#include "util/FullScreenMessageActivity.h"
#include "util/LibraryShelf.h"
#include "util/TaskWatchdog.h"
#include "util/WatchdogFeedBudget.h"

static portMUX_TYPE activityManagerSpinlock = portMUX_INITIALIZER_UNLOCKED;

// Feed the loop-task watchdog while a wait is still plausible (a long panel
// refresh). Past WatchdogFeedBudget's cap (about 30 s) stop feeding and log once,
// so a real deadlock reboots the reader instead of freezing it.
static void feedWatchdogWithinBudget(WatchdogFeedBudget& budget, const char* what) {
  if (budget.mayFeedAfterSlice(500)) {
    resetTaskWatchdogIfSubscribed();
  } else if (budget.justExceeded()) {
    LOG_ERR("ACT", "%s blocked for over 30 s; no longer feeding the watchdog", what);
  }
}

void ActivityManager::begin() {
#if defined(configNUM_CORES) && configNUM_CORES > 1
  constexpr BaseType_t renderTaskCore = 1;
#else
  constexpr BaseType_t renderTaskCore = 0;
#endif
  xTaskCreatePinnedToCore(&renderTaskTrampoline, "ActivityManagerRender",
                          8192,               // Stack size
                          this,               // Parameters
                          1,                  // Priority
                          &renderTaskHandle,  // Task handle
                          renderTaskCore  // Keep long renders/cover decodes off CPU 0's idle watchdog when available
  );
  assert(renderTaskHandle != nullptr && "Failed to create render task");
}

void ActivityManager::renderTaskTrampoline(void* param) {
  auto* self = static_cast<ActivityManager*>(param);
  self->renderTaskLoop();
}

void ActivityManager::renderTaskLoop() {
  while (true) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    const uint32_t startedGen = renderRequestGen.load(std::memory_order_acquire);
    // Acquire the lock before reading currentActivity to avoid a TOCTOU race
    // where the main task deletes the activity between the null-check and render().
    RenderLock lock;
    if (currentActivity && activityRenderArmed.load(std::memory_order_acquire)) {
      HalPowerManager::Lock powerLock;  // Ensure we don't go into low-power mode while rendering
      // Night mode is a global output polarity applied to every activity.
      // The sleep screen forces normal polarity itself (SleepActivity).
      // Aurelius draws Night Mode itself so a dark HUD can sit on a light page.
      display.setInverted(!AureliusHud::active() && SETTINGS.screenInverted != 0);
      currentActivity->render(std::move(lock));
    }
    // Notify any task blocked in requestUpdateAndWait() that the render is done.
    TaskHandle_t waiter = nullptr;
    taskENTER_CRITICAL(&activityManagerSpinlock);
    renderCompletedGen.store(startedGen, std::memory_order_release);
    waiter = waitingTaskHandle;
    waitingTaskHandle = nullptr;
    taskEXIT_CRITICAL(&activityManagerSpinlock);
    if (waiter) {
      xTaskNotify(waiter, 1, eIncrement);
    }
  }
}

void ActivityManager::loop() {
  if (mappedInput.consumeSuppressedRelease()) return;

  static bool rootShelved = false;
  static bool sidecarsSwept = false;
  static bool sawHomeLoop = false;
  if (currentActivity && currentActivity->isHomeActivity()) {
    if (!rootShelved) {
      rootShelved = true;
      libraryShelfRootBooks();
    } else if (!sidecarsSwept) {
      if (sawHomeLoop && !requestedUpdate.load() && !RenderLock::peek()) {
        sidecarsSwept = true;
        librarySweepSidecars();
      } else {
        sawHomeLoop = true;
      }
    }
  }

  if (currentActivity && currentActivity->requiresExclusiveStorageLoop()) {
    currentActivity->loop();
    // An exclusive-storage activity must restart rather than navigate away:
    // processing a pending action here could re-enable filesystem users while
    // the USB host still owns the raw SD card.
    if (requestedUpdate.exchange(false) && renderTaskHandle) {
      xTaskNotify(renderTaskHandle, 1, eIncrement);
    }
    return;
  }

  if (currentActivity) {
    if (!currentActivity->isHomeActivity() && mappedInput.wasHomeGesture()) {
      if (currentActivity->handleHomeGesture()) {
        return;
      }
      goHome();
      return;
    }

    // Tap-first control-center entry: a tap on the status-bar band of the
    // top-level tab screens opens it, mirroring the top-edge swipe (which some
    // panels' etched glass makes unreliable). The reader keeps its clean page
    // (no status bar there to tap). Touch boards only, like the swipe itself.
    bool statusBarTap = false;
    if (mappedInput.hasTouch() &&
        (currentActivity->name == "Home" || currentActivity->name == "FileBrowser" ||
         currentActivity->name == "Settings" || currentActivity->name == "NetworkModeSelection")) {
      int tx = 0;
      int ty = 0;
      statusBarTap = mappedInput.wasScreenTapped(tx, ty) && ty < 44;
      // The shelf's left status mark opens History. Only the clock side of
      // that band is the frontlight shortcut.
      if (statusBarTap && currentActivity->name == "Home" && tx < 200) statusBarTap = false;
    }
    if (currentActivity->name != "FrontlightPanel" && (statusBarTap || mappedInput.wasLightPanelGesture())) {
      auto panel = makeUniqueNoThrow<FrontlightPanelActivity>(renderer, mappedInput);
      if (!panel) {
        LOG_ERR("ACT", "OOM: FrontlightPanelActivity");
        return;
      }
      pushActivity(std::move(panel));
      return;
    }

    // Note: do not hold a lock here, the loop() method must be responsible for acquire one if needed
    currentActivity->loop();
  }

  while (pendingAction != PendingAction::None) {
    if (pendingAction == PendingAction::Pop) {
      RenderLock lock;

      if (!currentActivity) {
        // Should never happen in practice
        LOG_ERR("ACT", "Pop set but currentActivity is null; ignoring pop request");
        pendingAction = PendingAction::None;
        continue;
      }

      ActivityResult pendingResult = std::move(currentActivity->result);

      // Destroy the current activity
      exitActivity(lock);
      pendingAction = PendingAction::None;

      if (stackActivities.empty()) {
        LOG_DBG("ACT", "No more activities on stack, going home");
        lock.unlock();  // goHome may acquire its own lock
        goHome();
        continue;  // Will launch goHome immediately

      } else {
        currentActivity = std::move(stackActivities.back());
        stackActivities.pop_back();
        LOG_DBG("ACT", "Popped from activity stack, new size = %zu", stackActivities.size());
        // Handle result if necessary
        if (currentActivity->resultHandler) {
          LOG_DBG("ACT", "Handling result for popped activity");

          // Move it here to avoid the case where handler calling another startActivityForResult()
          auto handler = std::move(currentActivity->resultHandler);
          currentActivity->resultHandler = nullptr;
          lock.unlock();  // Handler may acquire its own lock
          handler(pendingResult);
        }

        // Request an update to ensure the popped activity gets re-rendered
        if (pendingAction == PendingAction::None) {
          requestUpdate();
        }

        // Handler may request another pending action, we will handle it in the next loop iteration
        continue;
      }

    } else if (pendingActivity) {
      // Current activity has requested a new activity to be launched
      RenderLock lock;

      if (pendingAction == PendingAction::Replace) {
        // Destroy the current activity
        exitActivity(lock);
        // Reader teardown (onExit + EPUB destructor, optional /Read move)
        // can run for seconds on SD. Pet before the next onEnter/loadBook.
        resetTaskWatchdogIfSubscribed();
        // Clear the stack
        while (!stackActivities.empty()) {
          stackActivities.back()->onExit();
          stackActivities.pop_back();
        }
      } else if (pendingAction == PendingAction::Push) {
        // Move current activity to stack
        stackActivities.push_back(std::move(currentActivity));
        LOG_DBG("ACT", "Pushed to activity stack, new size = %zu", stackActivities.size());
      }
      pendingAction = PendingAction::None;
      requestedUpdate.store(false, std::memory_order_release);
      activityRenderArmed.store(false, std::memory_order_release);
      currentActivity = std::move(pendingActivity);

      lock.unlock();  // onEnter may acquire its own lock
      // Recents → open (confirmed crash path) and Next book both Replace
      // in this same loop() turn: old onExit/destructor then loadBook.
      // The loop-task WDT is not petted until loop() returns.
      resetTaskWatchdogIfSubscribed();
      currentActivity->onEnter();
      activityRenderArmed.store(true, std::memory_order_release);

      // onEnter may request another pending action, we will handle it in the next loop iteration
      continue;
    } else {
      LOG_ERR("ACT", "Pending action %d with null pendingActivity; clearing", static_cast<int>(pendingAction));
      pendingAction = PendingAction::None;
    }
  }

  if (requestedUpdate.exchange(false)) {
    // Using direct notification to signal the render task to update
    // Increment counter so multiple rapid calls won't be lost
    if (renderTaskHandle) {
      activityRenderArmed.store(true, std::memory_order_release);
      renderRequestGen.fetch_add(1, std::memory_order_acq_rel);
      xTaskNotify(renderTaskHandle, 1, eIncrement);
    }
  }
}

void ActivityManager::exitActivity(const RenderLock& lock) {
  // Note: lock must be held by the caller
  if (currentActivity) {
    currentActivity->onExit();
    currentActivity.reset();
  }
}

void ActivityManager::replaceActivity(std::unique_ptr<Activity>&& newActivity) {
  if (!newActivity) {
    LOG_ERR("ACT", "Ignoring replaceActivity with null activity");
    return;
  }
  mappedInput.resetHomeButtonInput();
  // Note: no lock here, this is usually called by loop() and we may run into deadlock
  if (currentActivity) {
    // Defer launch if we're currently in an activity, to avoid deleting the current activity
    // leading to the "delete this" problem
    pendingActivity = std::move(newActivity);
    pendingAction = PendingAction::Replace;
  } else {
    // No current activity, safe to launch immediately
    activityRenderArmed.store(false, std::memory_order_release);
    currentActivity = std::move(newActivity);
    currentActivity->onEnter();
    activityRenderArmed.store(true, std::memory_order_release);
  }
}

void ActivityManager::goToFileTransfer() {
  auto activity = makeUniqueNoThrow<CrossPointWebServerActivity>(renderer, mappedInput);
  if (!activity) {
    LOG_ERR("ACT", "OOM: CrossPointWebServerActivity");
    return;
  }
  replaceActivity(std::move(activity));
}

void ActivityManager::goToUsbDrive() {
#if FREEINK_CAP_USB_MSC
  auto activity = makeUniqueNoThrow<UsbDriveActivity>(renderer, mappedInput);
  if (!activity) {
    LOG_ERR("ACT", "OOM: USB Drive activity");
    return;
  }
  replaceActivity(std::move(activity));
#else
  LOG_ERR("ACT", "USB Drive requested in a build without USB Drive capability");
#endif
}

void ActivityManager::goToSettings() {
  auto activity = makeUniqueNoThrow<SettingsActivity>(renderer, mappedInput);
  if (!activity) {
    LOG_ERR("ACT", "OOM: SettingsActivity");
    return;
  }
  replaceActivity(std::move(activity));
}

void ActivityManager::goToFileBrowser(std::string path) {
  auto activity = makeUniqueNoThrow<FileBrowserActivity>(renderer, mappedInput, std::move(path));
  if (!activity) {
    LOG_ERR("ACT", "OOM: FileBrowserActivity");
    return;
  }
  replaceActivity(std::move(activity));
}

void ActivityManager::goToRecentBooks() {
  auto activity = makeUniqueNoThrow<RecentBooksActivity>(renderer, mappedInput);
  if (!activity) {
    LOG_ERR("ACT", "OOM: RecentBooksActivity");
    return;
  }
  replaceActivity(std::move(activity));
}

void ActivityManager::goToLibrary() {
  auto activity = makeUniqueNoThrow<LibraryListActivity>(renderer, mappedInput);
  if (!activity) {
    LOG_ERR("ACT", "OOM: library activity");
    return;
  }
  replaceActivity(std::move(activity));
}

void ActivityManager::goToHabits() {
  auto activity = makeUniqueNoThrow<HabitsActivity>(renderer, mappedInput);
  if (!activity) {
    LOG_ERR("ACT", "OOM: HabitsActivity");
    return;
  }
  replaceActivity(std::move(activity));
}

void ActivityManager::goToBrowser() {
  const auto& servers = OPDS_STORE.getServers();
  // Skip the server picker when there's only one server configured
  std::unique_ptr<Activity> activity;
  if (servers.size() == 1) {
    activity = makeUniqueNoThrow<OpdsBookBrowserActivity>(renderer, mappedInput, servers[0]);
  } else {
    activity = makeUniqueNoThrow<OpdsServerListActivity>(renderer, mappedInput, true);
  }
  if (!activity) {
    LOG_ERR("ACT", "OOM: OPDS activity");
    return;
  }
  replaceActivity(std::move(activity));
}

void ActivityManager::goToReader(std::string path, const bool allowFastInitialRefresh, const bool countUnsettledOpen) {
  if (path.empty()) {
    goToFileBrowser("/");
    return;
  }

  if (FsHelpers::hasBmpExtension(path) || FsHelpers::hasPngExtension(path)) {
    auto activity = makeUniqueNoThrow<BmpViewerActivity>(renderer, mappedInput, std::move(path));
    if (!activity) {
      LOG_ERR("ACT", "OOM: bitmap viewer activity");
      return;
    }
    replaceActivity(std::move(activity));
    return;
  }

  // Recents calls this from activateIndex while still inside loop().
  // noteOpening persists APP_STATE to SD before replace even starts.
  BootGuard::noteOpening(path, countUnsettledOpen);
  HomeActivity::forgetPlace();
  resetTaskWatchdogIfSubscribed();
  auto activity = ReaderActivity::create(renderer, mappedInput, std::move(path), allowFastInitialRefresh);
  if (activity) {
    replaceActivity(std::move(activity));
  }
}

bool ActivityManager::goToSleep(bool fromTimeout) {
  auto activity = makeUniqueNoThrow<SleepActivity>(renderer, mappedInput, fromTimeout);
  if (!activity) {
    LOG_ERR("ACT", "OOM: sleep activity");
    return false;
  }
  replaceActivity(std::move(activity));
  loop();  // Important: sleep screen must be rendered immediately, the caller will go to sleep right after this returns
  return true;
}

void ActivityManager::goToBoot() {
  auto activity = makeUniqueNoThrow<BootActivity>(renderer, mappedInput);
  if (!activity) {
    LOG_ERR("ACT", "OOM: BootActivity");
    return;
  }
  replaceActivity(std::move(activity));
}

void ActivityManager::goToFullScreenMessage(std::string message, EpdFontFamily::Style style) {
  auto activity = makeUniqueNoThrow<FullScreenMessageActivity>(renderer, mappedInput, std::move(message), style);
  if (!activity) {
    LOG_ERR("ACT", "OOM: FullScreenMessageActivity");
    return;
  }
  replaceActivity(std::move(activity));
}

void ActivityManager::goHome(HomeMenuItem initialMenuItem, bool cleanInitialRefresh) {
  if (initialMenuItem == HomeMenuItem::NONE && currentActivity) {
    const auto& activityName = currentActivity->name;
    if (activityName == "FileBrowser") {
      initialMenuItem = HomeMenuItem::FILE_BROWSER;
    } else if (activityName == "RecentBooks") {
      initialMenuItem = HomeMenuItem::RECENTS;
    } else if (activityName == "Habits") {
      initialMenuItem = HomeMenuItem::HABITS;
    } else if (activityName == "Library") {
      initialMenuItem = HomeMenuItem::LIBRARY;
    } else if (activityName == "OpdsBookBrowser") {
      initialMenuItem = HomeMenuItem::OPDS_BROWSER;
    } else if (activityName == "CrossPointWebServer") {
      initialMenuItem = HomeMenuItem::FILE_TRANSFER;
    } else if (activityName == "Settings") {
      initialMenuItem = HomeMenuItem::SETTINGS_MENU;
    }
  }
  auto activity = makeUniqueNoThrow<HomeActivity>(renderer, mappedInput, initialMenuItem, cleanInitialRefresh);
  if (!activity) {
    LOG_ERR("ACT", "OOM: HomeActivity");
    return;
  }
  replaceActivity(std::move(activity));
}
void ActivityManager::goToCrashReport() {
  auto crash = makeUniqueNoThrow<CrashActivity>(renderer, mappedInput);
  if (!crash) {
    LOG_ERR("ACT", "OOM: CrashActivity");
    goHome();
    return;
  }
  replaceActivity(std::move(crash));
}

void ActivityManager::pushActivity(std::unique_ptr<Activity>&& activity) {
  if (!activity) {
    LOG_ERR("ACT", "Ignoring pushActivity with null activity");
    return;
  }
  mappedInput.resetHomeButtonInput();
  if (pendingActivity) {
    // Should never happen in practice
    LOG_ERR("ACT", "pendingActivity while pushActivity is not expected");
    pendingActivity.reset();
  }
  pendingActivity = std::move(activity);
  pendingAction = PendingAction::Push;
}

void ActivityManager::popActivity() {
  mappedInput.resetHomeButtonInput();
  if (pendingActivity) {
    // Should never happen in practice
    LOG_ERR("ACT", "pendingActivity while popActivity is not expected");
    pendingActivity.reset();
  }
  pendingAction = PendingAction::Pop;
}

bool ActivityManager::preventAutoSleep() const { return currentActivity && currentActivity->preventAutoSleep(); }

bool ActivityManager::requiresExclusiveStorageLoop() const {
  return currentActivity && currentActivity->requiresExclusiveStorageLoop();
}

bool ActivityManager::isReaderActivity() const {
  return std::any_of(stackActivities.begin(), stackActivities.end(),
                     [](const auto& activity) { return activity->isReaderActivity(); }) ||
         (currentActivity && currentActivity->isReaderActivity());
}

#ifdef AURELIUS_HOST_SIM
const char* ActivityManager::currentActivityName() const {
  return currentActivity ? currentActivity->name.c_str() : "";
}
#endif

bool ActivityManager::handleForcedRefresh() { return currentActivity && currentActivity->handleForcedRefresh(); }

bool ActivityManager::skipLoopDelay() const { return currentActivity && currentActivity->skipLoopDelay(); }

ScreenshotInfo ActivityManager::getScreenshotInfo() const {
  if (currentActivity) {
    return currentActivity->getScreenshotInfo();
  }
  return {};
}

void ActivityManager::requestUpdate(bool immediate) {
  if (immediate) {
    if (renderTaskHandle) {
      activityRenderArmed.store(true, std::memory_order_release);
      renderRequestGen.fetch_add(1, std::memory_order_acq_rel);
      xTaskNotify(renderTaskHandle, 1, eIncrement);
    }
  } else {
    // Deferring the update until current loop is finished
    // This is to avoid multiple updates being requested in the same loop
    requestedUpdate = true;
  }
}
void ActivityManager::requestUpdateAndWait() {
  if (!renderTaskHandle) {
    return;
  }

  // Atomic section to perform checks
  uint32_t targetGen = 0;
  TaskHandle_t currTaskHandler = nullptr;
  taskENTER_CRITICAL(&activityManagerSpinlock);
  currTaskHandler = xTaskGetCurrentTaskHandle();
  auto mutexHolder = xSemaphoreGetMutexHolder(renderingMutex);
  bool isRenderTask = (currTaskHandler == renderTaskHandle);
  bool alreadyWaiting = (waitingTaskHandle != nullptr);
  bool holdingRenderLock = (mutexHolder == currTaskHandler);
  if (!alreadyWaiting && !isRenderTask && !holdingRenderLock) {
    waitingTaskHandle = currTaskHandler;
    targetGen = renderRequestGen.fetch_add(1, std::memory_order_acq_rel) + 1;
  }
  taskEXIT_CRITICAL(&activityManagerSpinlock);

  // Render task cannot call requestUpdateAndWait() or it will cause a deadlock
  assert(!isRenderTask && "Render task cannot call requestUpdateAndWait()");

  // There should never be the case where 2 tasks are waiting for a render at the same time
  assert(!alreadyWaiting && "Already waiting for a render to complete");

  // Cannot call while holding RenderLock or it will cause a deadlock
  assert(!holdingRenderLock && "Cannot call requestUpdateAndWait() while holding RenderLock");

  activityRenderArmed.store(true, std::memory_order_release);
  xTaskNotify(renderTaskHandle, 1, eIncrement);
  // portMAX_DELAY does not feed the loop-task watchdog. A panel refresh the
  // render task is waiting on can outlast that watchdog. Wait until our own
  // generation completes, not an earlier frame that was already in flight.
  for (;;) {
    WatchdogFeedBudget feedBudget;
    while (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(500)) == 0) {
      feedWatchdogWithinBudget(feedBudget, "render wait");
    }
    bool done = false;
    taskENTER_CRITICAL(&activityManagerSpinlock);
    done = static_cast<int32_t>(renderCompletedGen.load(std::memory_order_acquire) - targetGen) >= 0;
    if (!done) {
      waitingTaskHandle = currTaskHandler;
    }
    taskEXIT_CRITICAL(&activityManagerSpinlock);
    if (done) {
      break;
    }
  }
}

// RenderLock

RenderLock::RenderLock() {
  WatchdogFeedBudget feedBudget;
  while (xSemaphoreTake(activityManager.renderingMutex, pdMS_TO_TICKS(500)) != pdTRUE) {
    feedWatchdogWithinBudget(feedBudget, "RenderLock");
  }
  isLocked = true;
}

RenderLock::RenderLock([[maybe_unused]] Activity&) {
  WatchdogFeedBudget feedBudget;
  while (xSemaphoreTake(activityManager.renderingMutex, pdMS_TO_TICKS(500)) != pdTRUE) {
    feedWatchdogWithinBudget(feedBudget, "RenderLock");
  }
  isLocked = true;
}

RenderLock::~RenderLock() {
  if (isLocked) {
    xSemaphoreGive(activityManager.renderingMutex);
    isLocked = false;
  }
}

void RenderLock::unlock() {
  if (isLocked) {
    xSemaphoreGive(activityManager.renderingMutex);
    isLocked = false;
  }
}

/**
 *
 * Checks if renderingMutex is busy.
 *
 * @return true if renderingMutex is busy, otherwise false.
 *
 */
bool RenderLock::peek() { return xQueuePeek(activityManager.renderingMutex, NULL, 0) != pdTRUE; };
