#pragma once

#include <stdint.h>

#ifndef pdTRUE
#define pdTRUE 1
#endif
#ifndef pdFALSE
#define pdFALSE 0
#endif
#ifndef pdPASS
#define pdPASS pdTRUE
#endif
#ifndef pdFAIL
#define pdFAIL pdFALSE
#endif

typedef int BaseType_t;
typedef unsigned int UBaseType_t;
typedef uint32_t TickType_t;

#ifndef portMAX_DELAY
#define portMAX_DELAY 0xFFFFFFFFu
#endif
#ifndef configTICK_RATE_HZ
#define configTICK_RATE_HZ 1000
#endif
#ifndef portTICK_PERIOD_MS
#define portTICK_PERIOD_MS 1
#endif
#ifndef pdMS_TO_TICKS
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#endif
#ifndef configNUM_CORES
#define configNUM_CORES 1
#endif

struct portMUX_TYPE {
  volatile uint32_t locked;
};
#define portMUX_INITIALIZER_UNLOCKED {0}

void taskENTER_CRITICAL(portMUX_TYPE* mux);
void taskEXIT_CRITICAL(portMUX_TYPE* mux);

#ifndef portYIELD
#define portYIELD() \
  do {              \
  } while (0)
#endif
#ifndef portYIELD_FROM_ISR
#define portYIELD_FROM_ISR() \
  do {                       \
  } while (0)
#endif
