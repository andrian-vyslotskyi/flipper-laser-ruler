#include "calibration.h"

#include <stddef.h>

enum {
    TrimCount = 2,
    MaxSampleSpreadMm = 12,
};

bool ruler_calibration_offset(const uint16_t samples[RulerCalibrationSamples], int16_t* offset_mm) {
    uint16_t sorted[RulerCalibrationSamples];
    for(size_t i = 0; i < RulerCalibrationSamples; i++) {
        size_t position = i;
        while(position > 0 && sorted[position - 1] > samples[i]) {
            sorted[position] = sorted[position - 1];
            position--;
        }
        sorted[position] = samples[i];
    }

    // Drop occasional bad returns. The remaining samples must come from a steady target.
    const size_t end = RulerCalibrationSamples - TrimCount;
    if(sorted[end - 1] - sorted[TrimCount] > MaxSampleSpreadMm) return false;

    uint32_t sum = 0;
    for(size_t i = TrimCount; i < end; i++) {
        sum += sorted[i];
    }
    const uint32_t count = end - TrimCount;
    const int32_t measured_mm = (sum + count / 2) / count;
    const int32_t correction_mm = RulerCalibrationTargetMm - measured_mm;
    if(correction_mm < -RulerCalibrationMaxOffsetMm || correction_mm > RulerCalibrationMaxOffsetMm) {
        return false;
    }

    *offset_mm = (int16_t)correction_mm;
    return true;
}

uint16_t ruler_calibration_apply(uint16_t raw_mm, int16_t offset_mm) {
    const int32_t corrected_mm = (int32_t)raw_mm + offset_mm;
    if(corrected_mm < 0) return 0;
    if(corrected_mm > UINT16_MAX) return UINT16_MAX;
    return (uint16_t)corrected_mm;
}
