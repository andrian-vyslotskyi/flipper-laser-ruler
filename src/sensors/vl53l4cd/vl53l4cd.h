#pragma once

#include <stdbool.h>
#include <stdint.h>

enum {
    Vl53l4cdMinTimingMs = 10,
    Vl53l4cdDefaultTimingMs = 50,
    Vl53l4cdMaxTimingMs = 200,
};

typedef enum {
    Vl53l4cdPollPending,
    Vl53l4cdPollError,
    Vl53l4cdPollSample,
} Vl53l4cdPoll;

typedef struct {
    uint16_t distance_mm;
    uint16_t sigma_mm;
    uint16_t signal_kcps;
    uint8_t range_status;
    bool valid;
} Vl53l4cdSample;

// Call all driver functions from the same thread.
bool vl53l4cd_init(uint16_t timing_ms);
bool vl53l4cd_start(void);
void vl53l4cd_stop(void);

// Writes the sample only when the sensor has supplied a new result.
Vl53l4cdPoll vl53l4cd_poll(Vl53l4cdSample* sample);
