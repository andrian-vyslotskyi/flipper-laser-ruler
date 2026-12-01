#include "src/measurement/ruler.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_hold_and_release(void) {
    RulerMeasurement measurement = {.state = RulerWaiting};
    uint16_t distance = 0;
    assert(!ruler_display_distance(&measurement, &distance));
    assert(!ruler_toggle_hold(&measurement));

    ruler_record_sample(&measurement, 321, true);
    assert(ruler_display_distance(&measurement, &distance));
    assert(distance == 321);

    assert(ruler_toggle_hold(&measurement));
    for(int i = 0; i < RulerSampleWindow; i++) {
        ruler_record_sample(&measurement, 501, true);
    }
    assert(ruler_display_distance(&measurement, &distance));
    assert(distance == 321);

    assert(ruler_toggle_hold(&measurement));
    assert(ruler_display_distance(&measurement, &distance));
    assert(distance == 501);
}

static void test_live_smoothing(void) {
    RulerMeasurement measurement = {.state = RulerWaiting};
    uint16_t distance = 0;
    const uint16_t noisy_samples[] = {100, 101, 98, 102, 99, 900, 100, 101, 99, 100};
    for(size_t i = 0; i < sizeof(noisy_samples) / sizeof(noisy_samples[0]); i++) {
        ruler_record_sample(&measurement, noisy_samples[i], true);
        assert(ruler_display_distance(&measurement, &distance));
        assert(distance == 100);
    }

    for(int i = 0; i < RulerSampleWindow; i++) {
        ruler_record_sample(&measurement, 150, true);
    }
    assert(ruler_display_distance(&measurement, &distance));
    assert(distance == 150);

    measurement.state = RulerDisconnected;
    ruler_record_sample(&measurement, 40, true);
    assert(ruler_display_distance(&measurement, &distance));
    assert(distance == 40);
}

static void test_invalid_and_disconnected(void) {
    RulerMeasurement measurement = {.state = RulerWaiting};
    uint16_t distance = 0;
    ruler_record_sample(&measurement, 321, false);
    assert(!ruler_display_distance(&measurement, &distance));
    assert(!ruler_toggle_hold(&measurement));

    ruler_record_sample(&measurement, 444, true);
    assert(ruler_toggle_hold(&measurement));
    ruler_record_sample(&measurement, 321, false);
    assert(ruler_display_distance(&measurement, &distance));
    assert(distance == 444);

    measurement.state = RulerDisconnected;
    assert(ruler_display_distance(&measurement, &distance));
    assert(distance == 444);
    assert(ruler_toggle_hold(&measurement));
    assert(!ruler_display_distance(&measurement, &distance));

    ruler_record_sample(&measurement, 20, true);
    assert(ruler_display_distance(&measurement, &distance));
    assert(distance == 20);
}

static void test_centimeters(void) {
    char text[10];
    ruler_format_cm(9, text, sizeof(text));
    assert(strcmp(text, "0.9 cm") == 0);
    ruler_format_cm(1200, text, sizeof(text));
    assert(strcmp(text, "120.0 cm") == 0);
    ruler_format_cm(UINT16_MAX, text, sizeof(text));
    assert(strcmp(text, "6553.5 cm") == 0);
}

int main(void) {
    test_hold_and_release();
    test_live_smoothing();
    test_invalid_and_disconnected();
    test_centimeters();
    puts("Ruler tests passed");
    return 0;
}
