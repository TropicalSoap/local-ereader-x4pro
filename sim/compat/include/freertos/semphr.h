#pragma once

#include "FreeRTOS.h"
#include "task.h"

struct AureliusSimMutex;
typedef AureliusSimMutex* SemaphoreHandle_t;

SemaphoreHandle_t xSemaphoreCreateMutex();
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex();
BaseType_t xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t ticks);
BaseType_t xSemaphoreGive(SemaphoreHandle_t mutex);
BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t mutex, TickType_t ticks);
BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t mutex);
TaskHandle_t xSemaphoreGetMutexHolder(SemaphoreHandle_t mutex);
void vSemaphoreDelete(SemaphoreHandle_t mutex);

// RenderLock::peek treats a mutex as a length-1 queue. pdTRUE means the mutex
// is free (an item can be peeked).
BaseType_t xQueuePeek(SemaphoreHandle_t mutex, void* buffer, TickType_t ticks);
