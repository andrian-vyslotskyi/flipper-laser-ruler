#pragma once

#include <gui/gui.h>
#include <stdbool.h>
#include <stdint.h>

bool ruler_number_entry(
    Gui* gui, ViewPort* current, const char* heading, int32_t* value,
    int32_t minimum, int32_t maximum);
