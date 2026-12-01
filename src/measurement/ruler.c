#include "ruler.h"

#include <stdio.h>

enum { RulerDeadbandMm = 2 };

static uint16_t ruler_median(const RulerMeasurement* measurement) {
    uint16_t sorted[RulerSampleWindow];
    for(size_t i = 0; i < measurement->sample_count; i++) {
        const uint16_t sample = measurement->samples[i];
        size_t position = i;
        while(position > 0 && sorted[position - 1] > sample) {
            sorted[position] = sorted[position - 1];
            position--;
        }
        sorted[position] = sample;
    }

    const size_t middle = measurement->sample_count / 2;
    const size_t lower = (measurement->sample_count - 1) / 2;
    return (uint16_t)(((uint32_t)sorted[lower] + sorted[middle] + 1) / 2);
}

void ruler_record_sample(RulerMeasurement* measurement, uint16_t distance_mm, bool valid) {
    if(!valid) {
        measurement->state = RulerInvalid;
        return;
    }

    const bool starting = measurement->state != RulerLive;
    if(starting) {
        measurement->sample_count = 0;
        measurement->next_sample = 0;
    }

    measurement->samples[measurement->next_sample] = distance_mm;
    measurement->next_sample = (measurement->next_sample + 1) % RulerSampleWindow;
    if(measurement->sample_count < RulerSampleWindow) measurement->sample_count++;

    ruler_record_estimate(measurement, ruler_median(measurement));
}

void ruler_record_estimate(RulerMeasurement* measurement, uint16_t distance_mm) {
    const int delta = (int)distance_mm - (int)measurement->live_mm;
    // Keep the displayed millimeters steady through small fluctuations.
    if(measurement->state != RulerLive || delta < -RulerDeadbandMm || delta > RulerDeadbandMm) {
        measurement->live_mm = distance_mm;
    }
    measurement->state = RulerLive;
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
