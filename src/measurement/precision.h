#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    RulerPrecisionWindow = 7,
    RulerBurstSamples = 20,
};

typedef struct {
    uint16_t distance_mm;
    uint16_t sigma_mm;
    uint16_t signal_kcps;
} RulerPrecisionSample;

bool ruler_precision_usable(RulerPrecisionSample sample);

// Expects between 1 and RulerPrecisionWindow usable samples.
uint16_t ruler_precision_weighted_mean(const RulerPrecisionSample* samples, size_t count);

// Expects usable samples in chronological order. Leaves outputs unchanged on failure.
bool ruler_precision_burst(
    const RulerPrecisionSample samples[RulerBurstSamples],
    uint16_t* distance_mm,
    uint16_t* spread_mm);
