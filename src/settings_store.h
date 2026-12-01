#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int16_t offset_mm;
    uint16_t timing_ms;
} RulerSettings;

RulerSettings ruler_settings_load(void);
bool ruler_settings_save(const RulerSettings* settings);
