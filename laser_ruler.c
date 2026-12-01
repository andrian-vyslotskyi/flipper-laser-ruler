#include "ruler.h"
#include "vl53l4cd.h"

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <stdio.h>

typedef struct {
    FuriMessageQueue* input;
    FuriMutex* mutex;
    ViewPort* view_port;
    RulerMeasurement measurement;
} RulerApp;

static void ruler_draw_distance(Canvas* canvas, uint16_t distance_mm) {
    char mm[6];
    char cm[10];
    snprintf(mm, sizeof(mm), "%u", (unsigned)distance_mm);
    ruler_format_cm(distance_mm, cm, sizeof(cm));

    canvas_set_font(canvas, FontSecondary);
    const uint16_t unit_width = canvas_string_width(canvas, "mm");
    canvas_set_font(canvas, FontBigNumbers);
    const uint16_t number_width = canvas_string_width(canvas, mm);
    const uint16_t x = (128 - number_width - unit_width - 3) / 2;
    canvas_draw_str(canvas, x, 38, mm);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, x + number_width + 3, 38, "mm");
    canvas_draw_str_aligned(canvas, 64, 50, AlignCenter, AlignBottom, cm);
}

static void ruler_draw(Canvas* canvas, void* context) {
    RulerApp* app = context;
    furi_check(furi_mutex_acquire(app->mutex, FuriWaitForever) == FuriStatusOk);
    const RulerMeasurement measurement = app->measurement;
    furi_mutex_release(app->mutex);

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    const char* heading = "Laser Ruler";
    if(measurement.holding) {
        heading = measurement.state == RulerDisconnected ? "Held - sensor error" : "Laser Ruler - Held";
    }
    canvas_draw_str_aligned(canvas, 64, 12, AlignCenter, AlignBottom, heading);
    canvas_draw_line(canvas, 4, 14, 123, 14);

    canvas_set_font(canvas, FontSecondary);
    const char* action = "";
    uint16_t distance_mm;

    if(ruler_display_distance(&measurement, &distance_mm)) {
        ruler_draw_distance(canvas, distance_mm);
        action = measurement.holding ? "OK Release" : "OK Hold";
    } else {
        const char* message = "Waiting for reading";
        const char* detail = "";
        switch(measurement.state) {
        case RulerStarting:
            message = "Starting sensor";
            break;
        case RulerInvalid:
            message = "No usable reading";
            detail = "Try a different target";
            break;
        case RulerDisconnected:
            message = "Sensor unavailable";
            detail = "Check power and I2C";
            action = "OK Retry";
            break;
        default:
            break;
        }

        canvas_draw_str_aligned(canvas, 64, 33, AlignCenter, AlignBottom, message);
        canvas_draw_str_aligned(canvas, 64, 46, AlignCenter, AlignBottom, detail);
    }

    canvas_draw_line(canvas, 4, 52, 123, 52);
    canvas_draw_str_aligned(canvas, 4, 63, AlignLeft, AlignBottom, action);
    canvas_draw_str_aligned(canvas, 124, 63, AlignRight, AlignBottom, "Back Exit");
}

static void ruler_input(InputEvent* event, void* context) {
    RulerApp* app = context;
    const bool back = event->key == InputKeyBack &&
                      (event->type == InputTypeShort || event->type == InputTypeLong);
    const bool ok = event->key == InputKeyOk && event->type == InputTypeShort;
    if(back || ok) furi_message_queue_put(app->input, &event->key, 0);
}

static void ruler_publish(RulerApp* app, const RulerMeasurement* measurement) {
    furi_check(furi_mutex_acquire(app->mutex, FuriWaitForever) == FuriStatusOk);
    app->measurement = *measurement;
    furi_mutex_release(app->mutex);
    view_port_update(app->view_port);
}

static bool ruler_start_sensor(RulerApp* app, RulerMeasurement* measurement) {
    measurement->state = RulerStarting;
    ruler_publish(app, measurement);

    const bool running = vl53l4cd_init() && vl53l4cd_start();
    measurement->state = running ? RulerWaiting : RulerDisconnected;
    ruler_publish(app, measurement);
    return running;
}

int32_t laser_ruler_app(void* context) {
    UNUSED(context);

    RulerApp app = {
        .input = furi_message_queue_alloc(8, sizeof(InputKey)),
        .mutex = furi_mutex_alloc(FuriMutexTypeNormal),
        .view_port = view_port_alloc(),
        .measurement = {.state = RulerStarting},
    };
    view_port_draw_callback_set(app.view_port, ruler_draw, &app);
    view_port_input_callback_set(app.view_port, ruler_input, &app);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, app.view_port, GuiLayerFullscreen);

    RulerMeasurement measurement = app.measurement;
    bool running = ruler_start_sensor(&app, &measurement);
    const uint32_t poll_ticks = furi_ms_to_ticks(20);
    const uint32_t timeout_ticks = furi_ms_to_ticks(500);
    uint32_t last_sample = furi_get_tick();
    uint32_t last_poll = last_sample - poll_ticks;

    while(true) {
        const uint32_t now = furi_get_tick();
        if(running && now - last_poll >= poll_ticks) {
            last_poll = now;
            Vl53l4cdSample sample;
            const Vl53l4cdPoll result = vl53l4cd_poll(&sample);
            if(result == Vl53l4cdPollSample) {
                last_sample = now;
                ruler_record_sample(&measurement, sample.distance_mm, sample.valid);
                ruler_publish(&app, &measurement);
            } else if(result == Vl53l4cdPollError || now - last_sample >= timeout_ticks) {
                vl53l4cd_stop();
                running = false;
                measurement.state = RulerDisconnected;
                ruler_publish(&app, &measurement);
            }
        }

        InputKey key;
        const uint32_t wait_ticks = running ? poll_ticks : FuriWaitForever;
        if(furi_message_queue_get(app.input, &key, wait_ticks) != FuriStatusOk) continue;
        if(key == InputKeyBack) break;

        if(!running && !measurement.holding) {
            running = ruler_start_sensor(&app, &measurement);
            last_sample = furi_get_tick();
            last_poll = last_sample - poll_ticks;
        } else if(ruler_toggle_hold(&measurement)) {
            ruler_publish(&app, &measurement);
        }
    }

    if(running) vl53l4cd_stop();
    view_port_enabled_set(app.view_port, false);
    gui_remove_view_port(gui, app.view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app.view_port);
    furi_mutex_free(app.mutex);
    furi_message_queue_free(app.input);
    return 0;
}
