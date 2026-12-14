// Status LED "task heartbeat" (D7, green, GPIO9, active-high).
//
// One flash per task that finished at least one work cycle since the last
// round, then a pause. Healthy production firmware shows 7 flashes per round:
// Safety, PowerCoord, Acquisition (whichever worker holds the lease), WifiMqtt,
// BleTransport, Configuration, Supervisor. A missing flash = a stalled task.
// No flashes at all = nothing is finishing cycles.
//
// Why per round and not per cycle: the tasks together finish ~70 cycles per
// second, which a human eye cannot separate (see services/status_led.c).
//
// The service only READS progressLastMs() (the stamps every task already
// writes with progressMark()), so no task needed to change and a slow LED can
// never delay Safety or acquisition.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// Pin lives here, not in board_profile.h (FROZEN, team-lead approval needed).
// ESP32-S3-WROOM-1 pad 17 = IO9; free on the N16R8 (octal PSRAM uses 33-37).
#define STATUS_LED_PIN ((int8_t)9)

bool statusLedInit(void);  // pin LOW (off) + start the low-priority task
void* statusLedTaskHandle(void);  // for the Supervisor's stack check; NULL before init
