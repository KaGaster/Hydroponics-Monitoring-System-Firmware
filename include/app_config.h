// Application timing, queue and task budgets.
// Source: Firmware Architecture §6 (tasks), §7 (schedule), §8 (staleness),
// §9 (queues), §11 (power). These are DESIGN BUDGETS, not measurements:
// replace with measured values as each stage is validated.
//
// Pure C (no Arduino headers).
#pragma once
#include <stdint.h>

// ---- Schedule (§7) -----------------------------------------------------------
#define CFG_FRAME_PERIOD_MS ((uint32_t)1000)         // ordinary sensors
#define CFG_BME280_PERIOD_MS ((uint32_t)250)         // fast climate check
#define CFG_BME280_BUDGET_MS ((uint32_t)12)          // conversion + read
#define CFG_DS18B20_CONVERSION_MAX_MS ((uint32_t)750)  // 12-bit
#define CFG_DS18B20_BUDGET_MS ((uint32_t)20)
#define CFG_HCSR04_TIMEOUT_MS ((uint32_t)30)
#define CFG_ANALOG_GROUP_BUDGET_MS ((uint32_t)5)
#define CFG_SNAPSHOT_BUDGET_MS ((uint32_t)10)
#define CFG_FRAME_RESERVATION_MS ((uint32_t)150)
#define CFG_SERVICE_STEP_TARGET_MS ((uint32_t)5)

// ---- Staleness (§8) ------------------------------------------------------------
#define CFG_STALE_BME280_MS ((uint32_t)1000)
#define CFG_STALE_ORDINARY_MS ((uint32_t)3000)

// ---- Queues (§9) ---------------------------------------------------------------
#define CFG_ALARM_DETAIL_QUEUE_LEN ((uint32_t)16)
#define CFG_ALARM_JOURNAL_LEN ((uint32_t)64)
#define CFG_COMMAND_QUEUE_LEN ((uint32_t)8)
#define CFG_TELEMETRY_BACKLOG_LEN ((uint32_t)60)
#define CFG_LOG_QUEUE_LEN ((uint32_t)32)

// ---- Power transitions (§11) ---------------------------------------------------
#define CFG_POWER_LOSS_DEBOUNCE_MS ((uint32_t)50)
#define CFG_POWER_RETURN_STABLE_MS ((uint32_t)500)
#define CFG_TRANSITION_ACK_MS ((uint32_t)200)
#define CFG_NETWORK_SHUTDOWN_ACK_MS ((uint32_t)2000)

// ---- Network (§15) -------------------------------------------------------------
#define CFG_MQTT_BACKOFF_INITIAL_MS ((uint32_t)1000)
#define CFG_MQTT_BACKOFF_MAX_MS ((uint32_t)60000)
#define CFG_MQTT_PUBLISH_PERIOD_MS ((uint32_t)10000)  // one message per usable metric
#define CFG_MQTT_RECONNECT_MS ((uint32_t)5000)        // esp-mqtt retry after a broker failure
#define CFG_MQTT_NETWORK_TIMEOUT_MS ((uint32_t)1500)  // under TASK_STALL_MS_WIFI_MQTT
#define CFG_BLE_STATE_PERIOD_MS ((uint32_t)2000)
#define CFG_BLE_TELEMETRY_PERIOD_MS ((uint32_t)3000)

// ---- Safety / supervision (§10, §16) -------------------------------------------
// Periods of the Safety health check and the Supervisor pass: set in TASK_TABLE (wake_ms).
#define CFG_SAFETY_HEALTH_CHECK_MS ((uint32_t)TASK_WAKE_MS_SAFETY)
#define CFG_SUPERVISOR_PERIOD_MS ((uint32_t)TASK_WAKE_MS_SUPERVISOR)
#define CFG_TASK_WATCHDOG_MS ((uint32_t)5000)

// ==== RTOS SCHEDULE (§6) =========================================================
// THE single place to change how tasks are scheduled. Every application task
// is one row of TASK_TABLE; each task's source reads its row and has no core,
// priority, stack size, wake period or stall deadline of its own.
//
//   id          TASK_ID_<id>, TASK_STACK_<id>, TASK_WAKE_MS_<id>, TASK_STALL_MS_<id>
//   name        FreeRTOS task name (logs, get_diagnostics, the app's Hardware page)
//   core        0 = with the radios (Wi-Fi driver, lwIP, NimBLE host)
//               1 = sensing and safety (keep network work off this core, D14)
//   priority    higher number wins; ties round-robin. SDK tasks below sit far
//               above these (Wi-Fi 23, lwIP 18): an application task never
//               blocks the radios.
//   stack       bytes (ESP-IDF StackType_t is a byte). The Supervisor warns when
//               the free minimum drops below SUPERVISOR_STACK_WARN_BYTES; check
//               get_diagnostics after any change and keep >= 25 % headroom.
//   wake_ms     longest sleep between two loop passes when nothing wakes the
//               task earlier (a notification, a queue item or an ISR does).
//               0 = no fixed wake: driven by the acquisition schedule above
//               (CFG_*_PERIOD_MS), by its queue, or by its own timing.
//   stall_ms    Supervisor deadline: no progress stamp for longer = "stalled"
//               (logged, health DEGRADED). 0 = not watched. Must stay well
//               above wake_ms and below the task watchdog (CFG_TASK_WATCHDOG_MS).
//
// To add a task: add a row (the TaskId enum, constants and cfgTaskSpec() follow),
// create it with cfgTaskSpec(TASK_ID_<id>) and a TASK_STACK_<id> static stack,
// and call progressMark(TASK_ID_<id>) once per loop pass if stall_ms > 0.
// The row order is the TaskId order (diagnostics list them in this order).
//
// Core 1 for Safety since 28 Oct 2026 (D14 fallback): the Wi-Fi driver's
// start-up starved Safety on core 0 for 40-110 ms; on core 1 the worst case
// is 145 us. Frozen-header change made on the project owner's decision.
//
//  X(id,                    name,            core, prio, stack,    wake_ms, stall_ms)
#define TASK_TABLE(X)                                                               \
  X(SAFETY,                "Safety",        1,    6,    3 * 1024, 100,     1000)    \
  X(POWER_COORDINATOR,     "PowerCoord",    0,    5,    4 * 1024, 100,     1000)    \
  X(ACQUISITION_NORMAL,    "AcqNormal",     1,    4,    4 * 1024, 0,       2000)    \
  X(ACQUISITION_LOW_POWER, "AcqLowPower",   0,    4,    4 * 1024, 0,       0)       \
  X(WIFI_MQTT,             "WifiMqtt",      0,    2,    6 * 1024, 50,      2000)    \
  X(BLE_TRANSPORT,         "BleTransport",  0,    2,    6 * 1024, 50,      2000)    \
  X(CONFIGURATION,         "Configuration", 0,    2,    4 * 1024, 500,     3000)    \
  X(SUPERVISOR,            "Supervisor",    0,    1,    3 * 1024, 1000,    0)       \
  X(SERIAL_LOGGER,         "SerialLogger",  1,    1,    2 * 1024, 0,       2000)    \
  X(STATUS_LED,            "StatusLed",     0,    1,    2 * 1024, 0,       0)
// Row notes:
//   PowerCoord      wakes every 10 ms (POWER_TICK_MS) only while a transition is pending.
//   AcqNormal       runs the frame schedule above (CFG_BME280_PERIOD_MS, CFG_FRAME_PERIOD_MS).
//   AcqLowPower     same; one stall_ms covers both workers: the Supervisor watches
//                   whichever holds the acquisition lease against AcqNormal's deadline.
//   Supervisor      runs exactly every wake_ms (vTaskDelayUntil); nobody watches the watcher
//                   except the task watchdog.
//   SerialLogger    blocks on its queue; stalled only if records are waiting.
//   StatusLed       flash timing lives in services/status_led.c; not on the task watchdog.

// SDK tasks this firmware configures (not in TASK_TABLE: the SDK creates them).
// esp-mqtt client (publish only, WifiMqtt starts it). This Arduino build cannot
// pin it to a core, so it is kept at the WifiMqtt priority: on core 1 it can
// never preempt Safety (6) or AcqNormal (4).
#define CFG_MQTT_TASK_PRIORITY ((uint8_t)2)
#define CFG_MQTT_TASK_STACK_BYTES ((uint32_t)6 * 1024)
// Fixed by the SDK build (sdkconfig), listed for the full picture:
//   Wi-Fi driver core 0 prio 23 | lwIP tcpip core 0 prio 18 | NimBLE host core 0
//   Arduino loopTask core 1 prio 1 (loop() only sleeps).

// ---- Generated from TASK_TABLE (do not edit) -------------------------------------
typedef uint8_t TaskId;
#define TASK_X_ID(id, name, core, prio, stack, wake, stall) TASK_ID_##id,
enum { TASK_TABLE(TASK_X_ID) TASK_ID_COUNT };
#define TASK_X_STACK(id, name, core, prio, stack, wake, stall) TASK_STACK_##id = (stack),
enum { TASK_TABLE(TASK_X_STACK) };
#define TASK_X_WAKE(id, name, core, prio, stack, wake, stall) TASK_WAKE_MS_##id = (wake),
enum { TASK_TABLE(TASK_X_WAKE) };
#define TASK_X_STALL(id, name, core, prio, stack, wake, stall) TASK_STALL_MS_##id = (stall),
enum { TASK_TABLE(TASK_X_STALL) };

// Build-time checks of every row: a bad edit fails the build, not the bench.
#ifdef __cplusplus
#define CFG_STATIC_ASSERT static_assert
#else
#define CFG_STATIC_ASSERT _Static_assert
#endif
#define TASK_X_CHECK(id, name, core, prio, stack, wake, stall)                                              \
  CFG_STATIC_ASSERT((core) == 0 || (core) == 1, #id ": core must be 0 or 1");                               \
  CFG_STATIC_ASSERT((prio) >= 1 && (prio) <= 10, #id ": keep priorities 1-10, far below the radio tasks");  \
  CFG_STATIC_ASSERT((stack) >= 2048 && (stack) % 4 == 0, #id ": stack below 2 KiB or not a multiple of 4"); \
  CFG_STATIC_ASSERT((stall) == 0 || ((stall) >= 2 * (wake) && (stall) < CFG_TASK_WATCHDOG_MS),             \
                    #id ": stall_ms must be >= 2 x wake_ms and below the task watchdog");
TASK_TABLE(TASK_X_CHECK)

typedef struct TaskSpec {
  const char* name;
  uint8_t core;
  uint8_t priority;
  uint32_t stackBytes;
  uint32_t wakeMs;   // 0 = no fixed wake
  uint32_t stallMs;  // 0 = not watched by the Supervisor
} TaskSpec;

static inline const TaskSpec* cfgTaskSpec(TaskId id) {
#define TASK_X_SPEC(id, name, core, prio, stack, wake, stall) {name, core, prio, stack, wake, stall},
  static const TaskSpec kTaskSpecs[TASK_ID_COUNT] = {TASK_TABLE(TASK_X_SPEC)};
#undef TASK_X_SPEC
  return &kTaskSpecs[id < TASK_ID_COUNT ? id : 0];
}

// ---- CPU frequency (§13) - 80 MHz low power is only a candidate --------------------
#define CFG_CPU_MHZ_NORMAL ((uint32_t)160)
