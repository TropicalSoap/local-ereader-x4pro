#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct AureliusSimTask {
  pthread_t thread{};
  std::string name;
  std::mutex mu;
  std::condition_variable cv;
  uint32_t notifies = 0;
  void (*fn)(void*) = nullptr;
  void* arg = nullptr;
};

struct AureliusSimMutex {
  pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
  TaskHandle_t holder = nullptr;
  int depth = 0;
  bool recursive = false;
};

namespace {
thread_local AureliusSimTask* currentTask = nullptr;
std::mutex registryMu;
std::vector<AureliusSimTask*> tasks;

void* taskTrampoline(void* param) {
  auto* task = static_cast<AureliusSimTask*>(param);
  currentTask = task;
  task->fn(task->arg);
  return nullptr;
}

AureliusSimTask* self() { return currentTask; }
}  // namespace

void aureliusSimRegisterMainTask() {
  auto* task = new AureliusSimTask();
  task->thread = pthread_self();
  task->name = "loop";
  currentTask = task;
  std::lock_guard<std::mutex> lock(registryMu);
  tasks.push_back(task);
}

BaseType_t xTaskCreatePinnedToCore(void (*taskFn)(void*), const char* name, uint32_t, void* arg, UBaseType_t,
                                   TaskHandle_t* outHandle, BaseType_t) {
  auto* task = new AureliusSimTask();
  task->name = name ? name : "task";
  task->fn = taskFn;
  task->arg = arg;
  if (pthread_create(&task->thread, nullptr, taskTrampoline, task) != 0) {
    delete task;
    return pdFAIL;
  }
  std::lock_guard<std::mutex> lock(registryMu);
  tasks.push_back(task);
  if (outHandle) *outHandle = task;
  return pdPASS;
}

void vTaskDelete(TaskHandle_t task) {
  if (!task || task == currentTask) {
    pthread_exit(nullptr);
  }
}

void vTaskDelay(TickType_t ticks) {
  if (ticks == 0) {
    std::this_thread::yield();
    return;
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(ticks));
}

TaskHandle_t xTaskGetCurrentTaskHandle() { return self(); }

BaseType_t xTaskNotify(TaskHandle_t task, uint32_t, eNotifyAction) {
  if (!task) return pdFAIL;
  {
    std::lock_guard<std::mutex> lock(task->mu);
    task->notifies++;
  }
  task->cv.notify_one();
  return pdPASS;
}

uint32_t ulTaskNotifyTake(BaseType_t clearOnExit, TickType_t ticksToWait) {
  AureliusSimTask* task = self();
  if (!task) return 0;
  std::unique_lock<std::mutex> lock(task->mu);
  if (ticksToWait == portMAX_DELAY) {
    task->cv.wait(lock, [&] { return task->notifies > 0; });
  } else if (!task->cv.wait_for(lock, std::chrono::milliseconds(ticksToWait), [&] { return task->notifies > 0; })) {
    return 0;
  }
  const uint32_t taken = task->notifies;
  if (clearOnExit == pdTRUE) task->notifies = 0;
  return taken;
}

namespace {
SemaphoreHandle_t makeMutex(bool recursive) {
  auto* mutex = new AureliusSimMutex();
  mutex->recursive = recursive;
  pthread_mutexattr_t attr;
  pthread_mutexattr_init(&attr);
  pthread_mutexattr_settype(&attr, recursive ? PTHREAD_MUTEX_RECURSIVE : PTHREAD_MUTEX_NORMAL);
  pthread_mutex_init(&mutex->mu, &attr);
  pthread_mutexattr_destroy(&attr);
  return mutex;
}

BaseType_t takeMutex(SemaphoreHandle_t mutex, bool recursive) {
  if (!mutex) return pdFAIL;
  if (pthread_mutex_lock(&mutex->mu) != 0) return pdFAIL;
  if (mutex->holder == nullptr) mutex->holder = self();
  mutex->depth += recursive ? 1 : 1;
  (void)recursive;
  return pdTRUE;
}

BaseType_t giveMutex(SemaphoreHandle_t mutex) {
  if (!mutex) return pdFAIL;
  if (mutex->depth > 0) mutex->depth--;
  if (mutex->depth == 0) mutex->holder = nullptr;
  pthread_mutex_unlock(&mutex->mu);
  return pdTRUE;
}
}  // namespace

SemaphoreHandle_t xSemaphoreCreateMutex() { return makeMutex(false); }
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex() { return makeMutex(true); }
BaseType_t xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t) { return takeMutex(mutex, false); }
BaseType_t xSemaphoreGive(SemaphoreHandle_t mutex) { return giveMutex(mutex); }
BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t mutex, TickType_t) { return takeMutex(mutex, true); }
BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t mutex) { return giveMutex(mutex); }
TaskHandle_t xSemaphoreGetMutexHolder(SemaphoreHandle_t mutex) { return mutex ? mutex->holder : nullptr; }
void vSemaphoreDelete(SemaphoreHandle_t mutex) { delete mutex; }

BaseType_t xQueuePeek(SemaphoreHandle_t mutex, void*, TickType_t) {
  if (!mutex) return pdFALSE;
  return mutex->holder == nullptr ? pdTRUE : pdFALSE;
}

void taskENTER_CRITICAL(portMUX_TYPE* mux) {
  if (!mux) return;
  while (__sync_lock_test_and_set(&mux->locked, 1)) {
    std::this_thread::yield();
  }
}

void taskEXIT_CRITICAL(portMUX_TYPE* mux) {
  if (!mux) return;
  __sync_lock_release(&mux->locked);
}
