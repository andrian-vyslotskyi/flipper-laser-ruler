#include "src/measurement/calibration.h"

#include <assert.h>
#include <stddef.h>
#include <stdio.h>

static void test_offset_with_jitter_and_outliers(void) {
    const uint16_t samples[RulerCalibrationSamples] = {
        108, 108, 104, 112, 108, 109, 107, 108, 108, 900,
        108, 107, 109, 108, 108, 106, 110, 108, 108, 12,
    };
    int16_t offset_mm = 0;
    assert(ruler_calibration_offset(samples, &offset_mm));
    assert(offset_mm == -8);
    assert(ruler_calibration_apply(108, offset_mm) == 100);
}

static void test_positive_offset(void) {
    uint16_t samples[RulerCalibrationSamples];
    for(size_t i = 0; i < RulerCalibrationSamples; i++) {
        samples[i] = 92;
    }

    int16_t offset_mm = 0;
    assert(ruler_calibration_offset(samples, &offset_mm));
    assert(offset_mm == 8);
    assert(ruler_calibration_apply(92, offset_mm) == 100);
}

static void test_unsteady_and_out_of_bounds(void) {
    uint16_t samples[RulerCalibrationSamples];
    for(size_t i = 0; i < RulerCalibrationSamples; i++) {
        samples[i] = i % 2 == 0 ? 100 : 130;
    }
    int16_t offset_mm = 42;
    assert(!ruler_calibration_offset(samples, &offset_mm));
    assert(offset_mm == 42);

    for(size_t i = 0; i < RulerCalibrationSamples; i++) {
        samples[i] = 201;
    }
    assert(!ruler_calibration_offset(samples, &offset_mm));
    assert(offset_mm == 42);
}

static void test_corrected_distance_bounds(void) {
    assert(ruler_calibration_apply(100, 0) == 100);
    assert(ruler_calibration_apply(5, -8) == 0);
    assert(ruler_calibration_apply(UINT16_MAX - 5, 8) == UINT16_MAX);
}

int main(void) {
    test_offset_with_jitter_and_outliers();
    test_positive_offset();
    test_unsteady_and_out_of_bounds();
    test_corrected_distance_bounds();
    puts("Calibration tests passed");
    return 0;
}
