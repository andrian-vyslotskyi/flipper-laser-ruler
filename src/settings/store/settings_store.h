#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    RulerModeMedian = 0,
    RulerModeWeighted = 1,
    RulerModeBurst = 2,
    RulerModeCount,
} RulerMeasurementMode;

typedef struct {
    int16_t offset_mm;
    uint16_t timing_ms;
    RulerMeasurementMode mode;
} RulerSettings;

RulerSettings ruler_settings_load(void);
bool ruler_settings_save(const RulerSettings* settings);
