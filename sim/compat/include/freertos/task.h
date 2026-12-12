#pragma once

#include "FreeRTOS.h"

struct AureliusSimTask;
typedef AureliusSimTask* TaskHandle_t;

#ifndef tskNO_AFFINITY
#define tskNO_AFFINITY (-1)
#endif

enum eNotifyAction { eNoAction = 0, eSetBits, eIncrement, eSetValueWithOverwrite, eSetValueWithoutOverwrite };

BaseType_t xTaskCreatePinnedToCore(void (*task)(void*), const char* name, uint32_t stack, void* arg,
                                   UBaseType_t priority, TaskHandle_t* outHandle, BaseType_t core);
void vTaskDelete(TaskHandle_t task);
void vTaskDelay(TickType_t ticks);
TaskHandle_t xTaskGetCurrentTaskHandle();
BaseType_t xTaskNotify(TaskHandle_t task, uint32_t value, eNotifyAction action);
uint32_t ulTaskNotifyTake(BaseType_t clearOnExit, TickType_t ticksToWait);

void aureliusSimRegisterMainTask();
