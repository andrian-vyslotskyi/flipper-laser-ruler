#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    RulerStarting,
    RulerWaiting,
    RulerLive,
    RulerInvalid,
    RulerDisconnected,
} RulerState;

typedef struct {
    RulerState state;
    uint16_t live_mm;
    uint16_t held_mm;
    bool holding;
} RulerMeasurement;

void ruler_record_sample(RulerMeasurement* measurement, uint16_t distance_mm, bool valid);
bool ruler_toggle_hold(RulerMeasurement* measurement);
bool ruler_display_distance(const RulerMeasurement* measurement, uint16_t* distance_mm);
void ruler_format_cm(uint16_t distance_mm, char* text, size_t size);
