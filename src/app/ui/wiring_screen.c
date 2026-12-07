#include "wiring_screen.h"

typedef struct {
    const char* sensor_pin;
    const char* wire_color;
    const char* flipper_pin;
} WiringConnection;

static const WiringConnection connections[] = {
    {"VIN", "Red", "9  3V3"},
    {"GND", "Black", "18 GND"},
    {"SDA", "Blue", "15 C1"},
    {"SCL", "Yellow", "16 C0"},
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
        const uint8_t color_half_width = (canvas_string_width(canvas, connection->wire_color) + 1) / 2;
        canvas_draw_str(canvas, 4, baseline, connection->sensor_pin);
        canvas_draw_str_aligned(
            canvas, 61, baseline, AlignCenter, AlignBottom, connection->wire_color);
        canvas_draw_str_aligned(
            canvas, 124, baseline, AlignRight, AlignBottom, connection->flipper_pin);
        canvas_draw_line(canvas, 28, wire_y, 58 - color_half_width, wire_y);
        canvas_draw_line(canvas, 64 + color_half_width, wire_y, 87, wire_y);
        canvas_draw_disc(canvas, 28, wire_y, 1);
        canvas_draw_disc(canvas, 87, wire_y, 1);
    }

    canvas_draw_line(canvas, 4, 56, 123, 56);
    canvas_draw_str(canvas, 4, 63, "Power off to wire");
    canvas_draw_str_aligned(canvas, 124, 63, AlignRight, AlignBottom, "Back");
}
