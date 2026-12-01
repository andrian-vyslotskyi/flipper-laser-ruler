#pragma once

#include <stdbool.h>
#include <stdint.h>

enum {
    RulerCalibrationSamples = 20,
    RulerCalibrationTargetMm = 100,
    RulerCalibrationMaxOffsetMm = 100,
};

bool ruler_calibration_offset(const uint16_t samples[RulerCalibrationSamples], int16_t* offset_mm);
uint16_t ruler_calibration_apply(uint16_t raw_mm, int16_t offset_mm);
