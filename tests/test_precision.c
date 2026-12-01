#include "src/measurement/precision.h"

#include <assert.h>
#include <stdio.h>

static void test_quality_thresholds(void) {
    assert(!ruler_precision_usable((RulerPrecisionSample){100, 0, 2048}));
    assert(!ruler_precision_usable((RulerPrecisionSample){100, 16, 2048}));
    assert(!ruler_precision_usable((RulerPrecisionSample){100, 15, 1023}));
    assert(ruler_precision_usable((RulerPrecisionSample){100, 15, 1024}));
}

static void test_weighted_mean(void) {
    const RulerPrecisionSample different_quality[] = {
        {100, 3, 2048},
        {120, 6, 2048},
    };
    assert(ruler_precision_weighted_mean(different_quality, 2) == 104);

    const RulerPrecisionSample at_noise_floor[] = {
        {100, 1, 2048},
        {101, 3, 2048},
    };
    assert(ruler_precision_weighted_mean(at_noise_floor, 2) == 101);

    const RulerPrecisionSample high_distance[] = {{UINT16_MAX, 15, 1024}};
    assert(ruler_precision_weighted_mean(high_distance, 1) == UINT16_MAX);
}

static void test_stationary_burst(void) {
    RulerPrecisionSample samples[RulerBurstSamples];
    for(size_t i = 0; i < RulerBurstSamples; i++) {
        samples[i] = (RulerPrecisionSample){99 + i % 3, 4, 2048};
    }
    samples[3].distance_mm = 600;
    samples[10].distance_mm = 40;
    uint16_t distance_mm;
    uint16_t spread_mm;
    assert(ruler_precision_burst(samples, &distance_mm, &spread_mm));
    assert(distance_mm == 100);
    assert(spread_mm == 2);
}

static void test_unsteady_bursts(void) {
    RulerPrecisionSample samples[RulerBurstSamples];
    for(size_t i = 0; i < RulerBurstSamples; i++) {
        samples[i] = (RulerPrecisionSample){i % 2 == 0 ? 100 : 130, 4, 2048};
    }
    uint16_t distance_mm = 42;
    uint16_t spread_mm = 43;
    assert(!ruler_precision_burst(samples, &distance_mm, &spread_mm));
    assert(distance_mm == 42 && spread_mm == 43);

    for(size_t i = 0; i < RulerBurstSamples; i++) {
        samples[i].distance_mm = 100 + i / 2;
    }
    assert(!ruler_precision_burst(samples, &distance_mm, &spread_mm));
    assert(distance_mm == 42 && spread_mm == 43);
}

int main(void) {
    test_quality_thresholds();
    test_weighted_mean();
    test_stationary_burst();
    test_unsteady_bursts();
    puts("Precision tests passed");
    return 0;
}
