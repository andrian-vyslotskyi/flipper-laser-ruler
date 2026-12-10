#include "wiring_screen.h"

#include <stdio.h>

typedef struct {
    const char* sensor_pin;
    uint8_t gpio_pin;
    const char* gpio_label;
} WiringConnection;

// Adafruit 5396, viewed from the component side with the occupied socket facing down.
static const WiringConnection connections[] = {
    {"GND", 18, "GND"},
    {"VIN", 9, "3V3"},
    {"SDA", 15, "C1"},
    {"SCL", 16, "C0"},
};

void ruler_draw_wiring(Canvas* canvas) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 10, AlignCenter, AlignBottom, "STEMMA QT Wiring");
    canvas_draw_line(canvas, 4, 12, 123, 12);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 4, 22, "VL53L4CD");
    canvas_draw_str_aligned(canvas, 124, 22, AlignRight, AlignBottom, "Flipper");
    for(size_t i = 0; i < sizeof(connections) / sizeof(connections[0]); i++) {
        const WiringConnection* connection = &connections[i];
        const uint8_t baseline = 30 + 8 * i;
        const uint8_t wire_y = baseline - 3;
        char flipper_pin[8];
        snprintf(
            flipper_pin, sizeof(flipper_pin), "%u %s",
            (unsigned)connection->gpio_pin, connection->gpio_label);
        canvas_draw_str(canvas, 4, baseline, connection->sensor_pin);
        canvas_draw_str_aligned(
            canvas, 124, baseline, AlignRight, AlignBottom, flipper_pin);
        canvas_draw_line(canvas, 28, wire_y, 87, wire_y);
        canvas_draw_disc(canvas, 28, wire_y, 1);
        canvas_draw_disc(canvas, 87, wire_y, 1);
    }

    canvas_draw_line(canvas, 4, 56, 123, 56);
    canvas_draw_str(canvas, 4, 63, "Power off");
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "OK JST");
    canvas_draw_str_aligned(canvas, 124, 63, AlignRight, AlignBottom, "Back");
}

void ruler_draw_jst_wiring(Canvas* canvas) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 10, AlignCenter, AlignBottom, "JST-SH Cable");
    canvas_draw_line(canvas, 4, 12, 123, 12);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 20, AlignCenter, AlignBottom, "Sensor side up");
    canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignBottom, "Cable toward you");
    canvas_draw_frame(canvas, 21, 30, 99, 10);
    canvas_draw_str(canvas, 4, 56, "GPIO");
    for(size_t i = 0; i < sizeof(connections) / sizeof(connections[0]); i++) {
        const uint8_t x = 33 + 25 * i;
        char pin[4];
        snprintf(pin, sizeof(pin), "%u", (unsigned)(i + 1));
        canvas_draw_str_aligned(canvas, x, 38, AlignCenter, AlignBottom, pin);
        canvas_draw_line(canvas, x, 40, x, 42);
        canvas_draw_str_aligned(
            canvas, x, 49, AlignCenter, AlignBottom, connections[i].sensor_pin);
        snprintf(pin, sizeof(pin), "%u", (unsigned)connections[i].gpio_pin);
        canvas_draw_str_aligned(canvas, x, 56, AlignCenter, AlignBottom, pin);
    }

    canvas_draw_str(canvas, 4, 63, "OK Pins");
    canvas_draw_str_aligned(canvas, 124, 63, AlignRight, AlignBottom, "Back");
}
