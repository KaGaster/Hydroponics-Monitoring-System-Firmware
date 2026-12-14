#include "services/status_led.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "app_config.h"
#include "diagnostics/logger.h"
#include "diagnostics/progress.h"

// Timing of one round. A flash must be long enough to see (>= ~30 ms) and the
// dark gap between two flashes long enough to separate them (>= ~100 ms).
#define LED_ON_MS 40u
#define LED_OFF_MS 110u    // flash period 150 ms -> 6.7 flashes/s at most
#define LED_ROUND_GAP_MS 500u  // dark pause that marks "end of round"

// Tasks that are shown. The serial logger is left out on purpose: it only
// finishes a cycle when something is printed, so it would make the count
// jump between 7 and 8. Both acquisition workers are listed: only the one
// holding the lease stamps progress, so exactly one of them flashes.
#define LED_BIT(id) ((uint16_t)(1u << (id)))
static const uint16_t kShownTasks = LED_BIT(TASK_ID_SAFETY) | LED_BIT(TASK_ID_POWER_COORDINATOR) |
                                    LED_BIT(TASK_ID_ACQUISITION_NORMAL) | LED_BIT(TASK_ID_ACQUISITION_LOW_POWER) |
                                    LED_BIT(TASK_ID_WIFI_MQTT) | LED_BIT(TASK_ID_BLE_TRANSPORT) |
                                    LED_BIT(TASK_ID_CONFIGURATION) | LED_BIT(TASK_ID_SUPERVISOR);

static StaticTask_t s_tcb;
static StackType_t s_stack[TASK_STACK_STATUS_LED];
static TaskHandle_t s_task = NULL;
static MonoMs s_seen[TASK_ID_COUNT];   // stamp of each task at the previous look

// How many shown tasks stamped progress since the previous call.
static uint8_t countFinishedTasks(void) {
  uint8_t n = 0;
  for (TaskId id = 0; id < TASK_ID_COUNT; ++id) {
    const MonoMs stamp = progressLastMs(id);
    if (stamp == s_seen[id]) continue;  // no cycle finished since the last look
    s_seen[id] = stamp;
    if (kShownTasks & LED_BIT(id)) ++n;
  }
  return n;
}

static void delayMs(uint32_t ms) {
  const TickType_t ticks = pdMS_TO_TICKS(ms);
  vTaskDelay(ticks > 0 ? ticks : 1);
}

static void ledTask(void* arg) {
  (void)arg;
  for (;;) {
    const uint8_t flashes = countFinishedTasks();
    for (uint8_t i = 0; i < flashes; ++i) {
      digitalWrite(STATUS_LED_PIN, HIGH);
      delayMs(LED_ON_MS);
      digitalWrite(STATUS_LED_PIN, LOW);
      delayMs(LED_OFF_MS);
    }
    delayMs(LED_ROUND_GAP_MS);
  }
}

void* statusLedTaskHandle(void) { return s_task; }

bool statusLedInit(void) {
  if (s_task != NULL) return true;
  digitalWrite(STATUS_LED_PIN, LOW);  // level first, then output: no glitch on
  pinMode(STATUS_LED_PIN, OUTPUT);
  digitalWrite(STATUS_LED_PIN, LOW);
  // Not supervised and not on the task watchdog (stall_ms 0 in TASK_TABLE).
  const TaskSpec* spec = cfgTaskSpec(TASK_ID_STATUS_LED);
  s_task = xTaskCreateStaticPinnedToCore(ledTask, spec->name, sizeof(s_stack), NULL, spec->priority, s_stack, &s_tcb,
                                         spec->core);
  if (s_task == NULL) return false;
  logPrintf(LOG_LEVEL_INFO, "led: status LED on GPIO%d, one flash per working task per round", (int)STATUS_LED_PIN);
  return true;
}
