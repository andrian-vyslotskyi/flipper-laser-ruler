#include "ruler.h"

#include <stdio.h>

void ruler_record_sample(RulerMeasurement* measurement, uint16_t distance_mm, bool valid) {
    measurement->state = valid ? RulerLive : RulerInvalid;
    measurement->live_mm = distance_mm;
}

bool ruler_toggle_hold(RulerMeasurement* measurement) {
    if(measurement->holding) {
        measurement->holding = false;
        return true;
    }

    if(measurement->state != RulerLive) return false;

    measurement->held_mm = measurement->live_mm;
    measurement->holding = true;
    return true;
}

bool ruler_display_distance(const RulerMeasurement* measurement, uint16_t* distance_mm) {
    if(measurement->holding) {
        *distance_mm = measurement->held_mm;
        return true;
    }

    if(measurement->state != RulerLive) return false;

    *distance_mm = measurement->live_mm;
    return true;
}

void ruler_format_cm(uint16_t distance_mm, char* text, size_t size) {
    snprintf(text, size, "%u.%u cm", (unsigned)(distance_mm / 10), (unsigned)(distance_mm % 10));
}
