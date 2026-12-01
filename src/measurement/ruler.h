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

enum { RulerSampleWindow = 7 };

typedef struct {
    RulerState state;
    uint16_t live_mm;
    uint16_t held_mm;
    uint16_t samples[RulerSampleWindow];
    uint8_t sample_count;
    uint8_t next_sample;
    bool holding;
} RulerMeasurement;

void ruler_record_sample(RulerMeasurement* measurement, uint16_t distance_mm, bool valid);
void ruler_record_estimate(RulerMeasurement* measurement, uint16_t distance_mm);
bool ruler_toggle_hold(RulerMeasurement* measurement);
bool ruler_display_distance(const RulerMeasurement* measurement, uint16_t* distance_mm);
void ruler_format_cm(uint16_t distance_mm, char* text, size_t size);
