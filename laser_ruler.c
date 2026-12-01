#include "calibration.h"
#include "calibration_store.h"
#include "ruler.h"
#include "vl53l4cd.h"

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <stdio.h>

typedef enum {
    RulerScreenLive,
    RulerScreenCalibration,
    RulerScreenTakingSamples,
    RulerScreenReview,
    RulerScreenClear,
} RulerScreen;

typedef struct {
    RulerMeasurement measurement;
    RulerScreen screen;
    int16_t offset_mm;
    int16_t proposed_mm;
    uint8_t sample_count;
    const char* calibration_error;
} RulerView;

typedef struct {
    FuriMessageQueue* input;
    FuriMutex* mutex;
    ViewPort* view_port;
    RulerView view;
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

static void ruler_draw_live(Canvas* canvas, const RulerView* view) {
    const RulerMeasurement measurement = view->measurement;
    const char* heading = "Laser Ruler";
    if(measurement.holding) {
        heading = measurement.state == RulerDisconnected ? "Held - sensor error" : "Laser Ruler - Held";
    } else if(view->offset_mm != 0) {
        heading = "Laser Ruler (Cal)";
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
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "> Cal");
    canvas_draw_str_aligned(canvas, 124, 63, AlignRight, AlignBottom, "Back Exit");
}

static void ruler_draw_calibration(Canvas* canvas, const RulerView* view) {
    char text[24];
    const char* action = "";
    canvas_draw_str_aligned(canvas, 64, 12, AlignCenter, AlignBottom, "Calibration");
    canvas_draw_line(canvas, 4, 14, 123, 14);
    canvas_set_font(canvas, FontSecondary);

    switch(view->screen) {
    case RulerScreenCalibration:
        snprintf(text, sizeof(text), "Offset: %+d mm", (int)view->offset_mm);
        canvas_draw_str_aligned(canvas, 64, 26, AlignCenter, AlignBottom, text);
        if(view->measurement.state == RulerDisconnected) {
            canvas_draw_str_aligned(canvas, 64, 37, AlignCenter, AlignBottom, "Sensor unavailable");
        } else {
            snprintf(text, sizeof(text), "Target at %u mm", (unsigned)RulerCalibrationTargetMm);
            canvas_draw_str_aligned(canvas, 64, 37, AlignCenter, AlignBottom, text);
            action = "OK Measure";
        }
        canvas_draw_str_aligned(
            canvas,
            64,
            49,
            AlignCenter,
            AlignBottom,
            view->calibration_error ? view->calibration_error :
                (view->offset_mm != 0 ? "Down Clear offset" : "Measure from sensor face"));
        break;
    case RulerScreenTakingSamples:
        canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignBottom, "Keep target still");
        snprintf(
            text, sizeof(text), "%u / %u readings", (unsigned)view->sample_count,
            (unsigned)RulerCalibrationSamples);
        canvas_draw_str_aligned(canvas, 64, 45, AlignCenter, AlignBottom, text);
        break;
    case RulerScreenReview:
        canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignBottom, "Proposed offset");
        snprintf(text, sizeof(text), "%+d mm", (int)view->proposed_mm);
        canvas_draw_str_aligned(canvas, 64, 45, AlignCenter, AlignBottom, text);
        action = "OK Save";
        break;
    case RulerScreenClear:
        canvas_draw_str_aligned(canvas, 64, 37, AlignCenter, AlignBottom, "Clear saved offset?");
        action = "OK Clear";
        break;
    case RulerScreenLive:
        break;
    }

    canvas_draw_line(canvas, 4, 52, 123, 52);
    canvas_draw_str_aligned(canvas, 4, 63, AlignLeft, AlignBottom, action);
    canvas_draw_str_aligned(canvas, 124, 63, AlignRight, AlignBottom, "Back");
}

static void ruler_draw(Canvas* canvas, void* context) {
    RulerApp* app = context;
    furi_check(furi_mutex_acquire(app->mutex, FuriWaitForever) == FuriStatusOk);
    const RulerView view = app->view;
    furi_mutex_release(app->mutex);

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    if(view.screen == RulerScreenLive) {
        ruler_draw_live(canvas, &view);
    } else {
        ruler_draw_calibration(canvas, &view);
    }
}

static void ruler_input(InputEvent* event, void* context) {
    RulerApp* app = context;
    const bool back = event->key == InputKeyBack &&
                      (event->type == InputTypeShort || event->type == InputTypeLong);
    const bool action = event->type == InputTypeShort &&
                        (event->key == InputKeyOk || event->key == InputKeyRight ||
                         event->key == InputKeyDown);
    if(back || action) furi_message_queue_put(app->input, &event->key, 0);
}

static void ruler_publish(RulerApp* app, const RulerView* view) {
    furi_check(furi_mutex_acquire(app->mutex, FuriWaitForever) == FuriStatusOk);
    app->view = *view;
    furi_mutex_release(app->mutex);
    view_port_update(app->view_port);
}

static bool ruler_start_sensor(RulerApp* app, RulerView* view) {
    view->measurement.state = RulerStarting;
    ruler_publish(app, view);

    const bool running = vl53l4cd_init() && vl53l4cd_start();
    view->measurement.state = running ? RulerWaiting : RulerDisconnected;
    ruler_publish(app, view);
    return running;
}

static void ruler_calibration_input(
    RulerView* view, InputKey key, bool running, uint32_t* capture_started) {
    if(key == InputKeyBack) {
        view->screen = view->screen == RulerScreenCalibration ? RulerScreenLive :
                                                               RulerScreenCalibration;
        view->calibration_error = NULL;
        return;
    }

    if(view->screen == RulerScreenCalibration) {
        if(key == InputKeyOk && running) {
            view->sample_count = 0;
            *capture_started = furi_get_tick();
            view->screen = RulerScreenTakingSamples;
        } else if(key == InputKeyDown && view->offset_mm != 0) {
            view->screen = RulerScreenClear;
        }
    } else if(key == InputKeyOk &&
              (view->screen == RulerScreenReview || view->screen == RulerScreenClear)) {
        const int16_t offset = view->screen == RulerScreenReview ? view->proposed_mm : 0;
        if(ruler_calibration_save(offset)) {
            view->offset_mm = offset;
            view->measurement = (RulerMeasurement){.state = running ? RulerWaiting :
                                                                      RulerDisconnected};
            view->screen = RulerScreenLive;
        } else {
            view->calibration_error = "Could not save to SD";
            view->screen = RulerScreenCalibration;
        }
    }
}

int32_t laser_ruler_app(void* context) {
    UNUSED(context);

    RulerView view = {
        .measurement = {.state = RulerStarting},
        .offset_mm = ruler_calibration_load(),
    };
    RulerApp app = {
        .input = furi_message_queue_alloc(8, sizeof(InputKey)),
        .mutex = furi_mutex_alloc(FuriMutexTypeNormal),
        .view_port = view_port_alloc(),
        .view = view,
    };
    view_port_draw_callback_set(app.view_port, ruler_draw, &app);
    view_port_input_callback_set(app.view_port, ruler_input, &app);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, app.view_port, GuiLayerFullscreen);

    bool running = ruler_start_sensor(&app, &view);
    const uint32_t poll_ticks = furi_ms_to_ticks(20);
    const uint32_t timeout_ticks = furi_ms_to_ticks(500);
    const uint32_t capture_timeout_ticks = furi_ms_to_ticks(8000);
    uint32_t capture_started = 0;
    uint16_t calibration_samples[RulerCalibrationSamples];
    uint32_t last_sample = furi_get_tick();
    uint32_t last_poll = last_sample - poll_ticks;

    while(true) {
        const uint32_t now = furi_get_tick();
        if(view.screen == RulerScreenTakingSamples &&
           now - capture_started >= capture_timeout_ticks) {
            view.calibration_error = "Too few valid readings";
            view.screen = RulerScreenCalibration;
            ruler_publish(&app, &view);
        }

        if(running && now - last_poll >= poll_ticks) {
            last_poll = now;
            Vl53l4cdSample sample;
            const Vl53l4cdPoll result = vl53l4cd_poll(&sample);
            if(result == Vl53l4cdPollSample) {
                last_sample = now;
                ruler_record_sample(
                    &view.measurement,
                    ruler_calibration_apply(sample.distance_mm, view.offset_mm),
                    sample.valid);
                if(view.screen == RulerScreenTakingSamples && sample.valid) {
                    calibration_samples[view.sample_count++] = sample.distance_mm;
                    if(view.sample_count == RulerCalibrationSamples) {
                        if(ruler_calibration_offset(calibration_samples, &view.proposed_mm)) {
                            view.screen = RulerScreenReview;
                        } else {
                            view.calibration_error = "Check target and retry";
                            view.screen = RulerScreenCalibration;
                        }
                    }
                }
                ruler_publish(&app, &view);
            } else if(result == Vl53l4cdPollError || now - last_sample >= timeout_ticks) {
                vl53l4cd_stop();
                running = false;
                view.measurement.state = RulerDisconnected;
                if(view.screen == RulerScreenTakingSamples) {
                    view.screen = RulerScreenCalibration;
                }
                ruler_publish(&app, &view);
            }
        }

        InputKey key;
        const uint32_t wait_ticks = running ? poll_ticks : FuriWaitForever;
        if(furi_message_queue_get(app.input, &key, wait_ticks) != FuriStatusOk) continue;
        if(view.screen != RulerScreenLive) {
            ruler_calibration_input(&view, key, running, &capture_started);
            ruler_publish(&app, &view);
            continue;
        }
        if(key == InputKeyBack) break;
        if(key == InputKeyRight) {
            view.screen = RulerScreenCalibration;
            view.calibration_error = NULL;
            ruler_publish(&app, &view);
            continue;
        }
        if(key != InputKeyOk) continue;

        if(!running && !view.measurement.holding) {
            running = ruler_start_sensor(&app, &view);
            last_sample = furi_get_tick();
            last_poll = last_sample - poll_ticks;
        } else if(ruler_toggle_hold(&view.measurement)) {
            ruler_publish(&app, &view);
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
