#pragma once

#include <stdbool.h>
#include <stdint.h>

int16_t ruler_calibration_load(void);
bool ruler_calibration_save(int16_t offset_mm);
