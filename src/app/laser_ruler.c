#include "src/app/ui/number_entry.h"
#include "src/app/ui/wiring_screen.h"
#include "src/measurement/calibration.h"
#include "src/measurement/precision.h"
#include "src/measurement/ruler.h"
#include "src/sensors/vl53l4cd/vl53l4cd.h"
#include "src/settings/store/settings_store.h"

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <stdio.h>

enum {
    RulerSensorPollMs = 20,
    RulerFastSensorPollMs = 5,
    RulerSensorTimeoutMs = 500,
    RulerCaptureTimeoutMs = 8000,
    RulerQualityTimeoutMs = 600,
};

typedef enum {
    RulerScreenLive,
    RulerScreenSettings,
    RulerScreenWiring,
    RulerScreenJstWiring,
    RulerScreenCalibration,
    RulerScreenTakingSamples,
    RulerScreenReview,
    RulerScreenClear,
    RulerScreenBurstCapture,
    RulerScreenBurstResult,
} RulerScreen;

typedef enum {
    RulerSettingOffset,
    RulerSettingTiming,
    RulerSettingMode,
    RulerSettingCalibration,
    RulerSettingWiring,
} RulerSetting;

typedef struct {
    RulerMeasurement measurement;
    RulerScreen screen;
    RulerSettings settings;
    RulerSettings draft;
    RulerSetting setting;
    bool settings_save_failed;
    int16_t proposed_mm;
    uint8_t sample_count;
    const char* calibration_error;
    const char* burst_error;
    uint16_t burst_mm;
    uint16_t burst_spread_mm;
} RulerView;

typedef struct {
    RulerPrecisionSample samples[RulerPrecisionWindow];
    uint8_t count;
    uint8_t next;
    uint32_t last_usable;
} RulerWeightedWindow;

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
    } else if(view->settings.mode == RulerModeBurst) {
        heading = "Burst Ready";
    } else if(view->settings.mode == RulerModeWeighted) {
        heading = "Weighted Live";
    } else if(view->settings.offset_mm != 0) {
        heading = "Laser Ruler (Cal)";
    }
    canvas_draw_str_aligned(canvas, 64, 12, AlignCenter, AlignBottom, heading);
    canvas_draw_line(canvas, 4, 14, 123, 14);

    canvas_set_font(canvas, FontSecondary);
    const char* action = "";
    uint16_t distance_mm;

    if(ruler_display_distance(&measurement, &distance_mm)) {
        ruler_draw_distance(canvas, distance_mm);
        action = measurement.holding ? "OK Release" :
                 (view->settings.mode == RulerModeBurst ? "OK Burst" : "OK Hold");
    } else {
        const char* message = "Waiting for reading";
        const char* detail = "";
        switch(measurement.state) {
        case RulerStarting:
            message = "Starting sensor";
            break;
        case RulerInvalid:
            message = view->settings.mode == RulerModeWeighted ? "Weak or noisy signal" :
                                                                "No usable reading";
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
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "> Set");
    canvas_draw_str_aligned(canvas, 124, 63, AlignRight, AlignBottom, "Back Exit");
}

static void ruler_draw_settings(Canvas* canvas, const RulerView* view) {
    const uint8_t first_row = 20;
    const uint8_t row_spacing = 8;
    canvas_draw_str_aligned(canvas, 64, 9, AlignCenter, AlignBottom, "Settings");
    canvas_draw_line(canvas, 4, 11, 123, 11);
    canvas_set_font(canvas, FontSecondary);
    char row[25];
    snprintf(row, sizeof(row), "Offset  <%+d mm>", (int)view->draft.offset_mm);
    canvas_draw_str(canvas, 16, first_row, row);
    snprintf(row, sizeof(row), "Reading  <%u ms>", (unsigned)view->draft.timing_ms);
    canvas_draw_str(canvas, 16, first_row + row_spacing, row);
    static const char* const mode_names[] = {
        [RulerModeMedian] = "Median",
        [RulerModeWeighted] = "Weighted",
        [RulerModeBurst] = "Burst",
    };
    snprintf(row, sizeof(row), "Mode  <%s>", mode_names[view->draft.mode]);
    canvas_draw_str(canvas, 16, first_row + 2 * row_spacing, row);
    canvas_draw_str(canvas, 16, first_row + 3 * row_spacing, "Calibrate at 100 mm");
    canvas_draw_str(canvas, 16, first_row + 4 * row_spacing, "Wiring diagram");
    canvas_draw_str(canvas, 4, first_row + row_spacing * view->setting, ">");
    canvas_draw_line(canvas, 4, 55, 123, 55);
    const char* action = "OK Type";
    if(view->settings_save_failed) {
        action = "Save failed";
    } else if(view->setting == RulerSettingCalibration || view->setting == RulerSettingWiring) {
        action = "OK Open";
    } else if(view->setting == RulerSettingMode) {
        action = "Left / Right";
    }
    canvas_draw_str(canvas, 4, 63, action);
    canvas_draw_str_aligned(canvas, 124, 63, AlignRight, AlignBottom, "Back Save");
}

static void ruler_draw_calibration(Canvas* canvas, const RulerView* view) {
    char text[24];
    const char* action = "";
    canvas_draw_str_aligned(canvas, 64, 12, AlignCenter, AlignBottom, "Calibration");
    canvas_draw_line(canvas, 4, 14, 123, 14);
    canvas_set_font(canvas, FontSecondary);

    switch(view->screen) {
    case RulerScreenCalibration:
        snprintf(text, sizeof(text), "Offset: %+d mm", (int)view->settings.offset_mm);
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
                (view->settings.offset_mm != 0 ? "Down Clear offset" : "Measure from sensor face"));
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
    case RulerScreenSettings:
    case RulerScreenWiring:
    case RulerScreenJstWiring:
    case RulerScreenBurstCapture:
    case RulerScreenBurstResult:
        break;
    }

    canvas_draw_line(canvas, 4, 52, 123, 52);
    canvas_draw_str_aligned(canvas, 4, 63, AlignLeft, AlignBottom, action);
    canvas_draw_str_aligned(canvas, 124, 63, AlignRight, AlignBottom, "Back");
}

static void ruler_draw_burst(Canvas* canvas, const RulerView* view) {
    canvas_draw_str_aligned(canvas, 64, 12, AlignCenter, AlignBottom, "Precision Burst");
    canvas_draw_line(canvas, 4, 14, 123, 14);
    canvas_set_font(canvas, FontSecondary);
    char text[24];

    if(view->screen == RulerScreenBurstCapture) {
        canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignBottom, "Keep target still");
        snprintf(
            text, sizeof(text), "%u / %u readings", (unsigned)view->sample_count,
            (unsigned)RulerBurstSamples);
        canvas_draw_str_aligned(canvas, 64, 45, AlignCenter, AlignBottom, text);
    } else {
        if(view->burst_error) {
            canvas_draw_str_aligned(canvas, 64, 35, AlignCenter, AlignBottom, view->burst_error);
        } else {
            snprintf(text, sizeof(text), "%u mm", (unsigned)view->burst_mm);
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignBottom, text);
            canvas_set_font(canvas, FontSecondary);
            snprintf(text, sizeof(text), "Spread: %u mm", (unsigned)view->burst_spread_mm);
            canvas_draw_str_aligned(canvas, 64, 46, AlignCenter, AlignBottom, text);
        }
        if(view->measurement.state != RulerDisconnected) {
            canvas_draw_str(canvas, 4, 63, "OK Again");
        }
    }

    canvas_draw_line(canvas, 4, 52, 123, 52);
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
    } else if(view.screen == RulerScreenSettings) {
        ruler_draw_settings(canvas, &view);
    } else if(view.screen == RulerScreenWiring) {
        ruler_draw_wiring(canvas);
    } else if(view.screen == RulerScreenJstWiring) {
        ruler_draw_jst_wiring(canvas);
    } else if(view.screen == RulerScreenBurstCapture || view.screen == RulerScreenBurstResult) {
        ruler_draw_burst(canvas, &view);
    } else {
        ruler_draw_calibration(canvas, &view);
    }
}

static void ruler_input(InputEvent* event, void* context) {
    RulerApp* app = context;
    const bool back = event->key == InputKeyBack &&
                      (event->type == InputTypeShort || event->type == InputTypeLong);
    const bool repeat = event->type == InputTypeRepeat &&
                        (event->key == InputKeyLeft || event->key == InputKeyRight);
    if(back || repeat || event->type == InputTypeShort) {
        furi_message_queue_put(app->input, event, 0);
    }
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

    const bool running = vl53l4cd_init(view->settings.timing_ms) && vl53l4cd_start();
    view->measurement.state = running ? RulerWaiting : RulerDisconnected;
    ruler_publish(app, view);
    return running;
}

static void ruler_open_settings(RulerView* view) {
    view->draft = view->settings;
    view->setting = RulerSettingOffset;
    view->settings_save_failed = false;
    view->screen = RulerScreenSettings;
}

static bool ruler_save_settings(RulerView* view, const RulerSettings* settings, bool running) {
    if(settings->offset_mm == view->settings.offset_mm &&
       settings->timing_ms == view->settings.timing_ms && settings->mode == view->settings.mode) {
        return true;
    }
    if(!ruler_settings_save(settings)) return false;

    view->settings = *settings;
    view->measurement = (RulerMeasurement){.state = running ? RulerWaiting : RulerDisconnected};
    return true;
}

static void ruler_edit_setting(RulerApp* app, Gui* gui, RulerView* view, InputKey key) {
    if(view->setting == RulerSettingMode) {
        if(key == InputKeyLeft) {
            view->draft.mode = (view->draft.mode + RulerModeCount - 1) % RulerModeCount;
        } else if(key == InputKeyRight || key == InputKeyOk) {
            view->draft.mode = (view->draft.mode + 1) % RulerModeCount;
        }
        return;
    }
    const bool offset = view->setting == RulerSettingOffset;
    const int32_t minimum = offset ? -RulerCalibrationMaxOffsetMm : Vl53l4cdMinTimingMs;
    const int32_t maximum = offset ? RulerCalibrationMaxOffsetMm : Vl53l4cdMaxTimingMs;
    int32_t value = offset ? view->draft.offset_mm : view->draft.timing_ms;
    if(key == InputKeyOk) {
        ruler_number_entry(
            gui, app->view_port, offset ? "Offset (mm)" : "Reading time (ms)",
            &value, minimum, maximum);
    } else if(key == InputKeyLeft && value > minimum) {
        value--;
    } else if(key == InputKeyRight && value < maximum) {
        value++;
    }
    if(offset) {
        view->draft.offset_mm = (int16_t)value;
    } else {
        view->draft.timing_ms = (uint16_t)value;
    }
}

static void ruler_settings_input(
    RulerApp* app, Gui* gui, RulerView* view, const InputEvent* event, bool running) {
    const InputKey key = event->key;
    if(key == InputKeyBack && event->type == InputTypeLong) {
        view->screen = RulerScreenLive;
    } else if(key == InputKeyOk && view->setting == RulerSettingWiring) {
        view->screen = RulerScreenWiring;
    } else if(key == InputKeyBack ||
              (key == InputKeyOk && view->setting == RulerSettingCalibration)) {
        view->settings_save_failed = !ruler_save_settings(view, &view->draft, running);
        if(!view->settings_save_failed) {
            view->screen = key == InputKeyBack ? RulerScreenLive : RulerScreenCalibration;
            view->calibration_error = NULL;
        }
    } else if(key == InputKeyUp && view->setting > RulerSettingOffset) {
        view->setting--;
    } else if(key == InputKeyDown && view->setting < RulerSettingWiring) {
        view->setting++;
    } else if(view->setting < RulerSettingCalibration &&
              (key == InputKeyLeft || key == InputKeyRight || key == InputKeyOk)) {
        ruler_edit_setting(app, gui, view, key);
        view->settings_save_failed = false;
    }
}

static void ruler_calibration_input(
    RulerView* view, InputKey key, bool running, uint32_t* capture_started) {
    if(key == InputKeyBack) {
        if(view->screen == RulerScreenCalibration) {
            ruler_open_settings(view);
        } else {
            view->screen = RulerScreenCalibration;
        }
        view->calibration_error = NULL;
        return;
    }

    if(view->screen == RulerScreenCalibration) {
        if(key == InputKeyOk && running) {
            view->sample_count = 0;
            *capture_started = furi_get_tick();
            view->screen = RulerScreenTakingSamples;
        } else if(key == InputKeyDown && view->settings.offset_mm != 0) {
            view->screen = RulerScreenClear;
        }
    } else if(key == InputKeyOk &&
              (view->screen == RulerScreenReview || view->screen == RulerScreenClear)) {
        RulerSettings settings = view->settings;
        settings.offset_mm = view->screen == RulerScreenReview ? view->proposed_mm : 0;
        if(ruler_save_settings(view, &settings, running)) {
            view->screen = RulerScreenLive;
        } else {
            view->calibration_error = "Could not save to SD";
            view->screen = RulerScreenCalibration;
        }
    }
}

static void ruler_record_weighted(
    RulerMeasurement* measurement, RulerWeightedWindow* window, RulerPrecisionSample sample,
    bool usable, int16_t offset_mm, uint32_t now) {
    if(!usable) {
        if(measurement->state != RulerLive ||
           now - window->last_usable >= furi_ms_to_ticks(RulerQualityTimeoutMs)) {
            measurement->state = RulerInvalid;
        }
        return;
    }

    if(measurement->state != RulerLive) {
        window->count = 0;
        window->next = 0;
    }
    window->last_usable = now;
    window->samples[window->next] = sample;
    window->next = (window->next + 1) % RulerPrecisionWindow;
    if(window->count < RulerPrecisionWindow) window->count++;
    const uint16_t estimate = ruler_precision_weighted_mean(window->samples, window->count);
    ruler_record_estimate(measurement, ruler_calibration_apply(estimate, offset_mm));
}

static void ruler_start_burst(RulerView* view, uint32_t* capture_started) {
    view->sample_count = 0;
    view->burst_error = NULL;
    *capture_started = furi_get_tick();
    view->screen = RulerScreenBurstCapture;
}

static void ruler_finish_burst(RulerView* view, const char* error) {
    view->burst_error = error;
    view->screen = RulerScreenBurstResult;
}

int32_t laser_ruler_app(void* context) {
    UNUSED(context);

    RulerView view = {
        .measurement = {.state = RulerStarting},
        .settings = ruler_settings_load(),
    };
    RulerApp app = {
        .input = furi_message_queue_alloc(8, sizeof(InputEvent)),
        .mutex = furi_mutex_alloc(FuriMutexTypeNormal),
        .view_port = view_port_alloc(),
        .view = view,
    };
    view_port_draw_callback_set(app.view_port, ruler_draw, &app);
    view_port_input_callback_set(app.view_port, ruler_input, &app);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, app.view_port, GuiLayerFullscreen);

    bool running = ruler_start_sensor(&app, &view);
    const uint32_t timeout_ticks = furi_ms_to_ticks(RulerSensorTimeoutMs);
    const uint32_t capture_timeout_ticks = furi_ms_to_ticks(RulerCaptureTimeoutMs);
    uint32_t capture_started = 0;
    uint16_t calibration_samples[RulerCalibrationSamples];
    RulerPrecisionSample burst_samples[RulerBurstSamples];
    RulerWeightedWindow weighted = {0};
    uint32_t last_sample = furi_get_tick();
    uint32_t last_poll = last_sample - timeout_ticks;

    while(true) {
        const uint32_t now = furi_get_tick();
        const uint32_t poll_ticks = furi_ms_to_ticks(
            view.settings.timing_ms < RulerSensorPollMs ? RulerFastSensorPollMs :
                                                         RulerSensorPollMs);
        if(view.screen == RulerScreenTakingSamples &&
           now - capture_started >= capture_timeout_ticks) {
            view.calibration_error = "Too few valid readings";
            view.screen = RulerScreenCalibration;
            ruler_publish(&app, &view);
        } else if(view.screen == RulerScreenBurstCapture &&
                  now - capture_started >= capture_timeout_ticks) {
            ruler_finish_burst(&view, "Weak or noisy signal");
            ruler_publish(&app, &view);
        }

        if(running && now - last_poll >= poll_ticks) {
            last_poll = now;
            Vl53l4cdSample sample;
            const Vl53l4cdPoll result = vl53l4cd_poll(&sample);
            if(result == Vl53l4cdPollSample) {
                last_sample = now;
                const RulerPrecisionSample precision_sample = {
                    .distance_mm = sample.distance_mm,
                    .sigma_mm = sample.sigma_mm,
                    .signal_kcps = sample.signal_kcps,
                };
                const bool usable = sample.valid && ruler_precision_usable(precision_sample);
                if(view.settings.mode == RulerModeWeighted) {
                    ruler_record_weighted(
                        &view.measurement, &weighted, precision_sample, usable,
                        view.settings.offset_mm, now);
                } else {
                    ruler_record_sample(
                        &view.measurement,
                        ruler_calibration_apply(sample.distance_mm, view.settings.offset_mm),
                        sample.valid);
                }
                if(view.screen == RulerScreenBurstCapture && usable) {
                    burst_samples[view.sample_count++] = precision_sample;
                    if(view.sample_count == RulerBurstSamples) {
                        uint16_t estimate;
                        if(ruler_precision_burst(burst_samples, &estimate, &view.burst_spread_mm)) {
                            view.burst_mm = ruler_calibration_apply(estimate, view.settings.offset_mm);
                            ruler_finish_burst(&view, NULL);
                        } else {
                            ruler_finish_burst(&view, "Unstable. Try again.");
                        }
                    }
                }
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
                } else if(view.screen == RulerScreenBurstCapture) {
                    ruler_finish_burst(&view, "Sensor unavailable");
                }
                ruler_publish(&app, &view);
            }
        }

        InputEvent event;
        const uint32_t wait_ticks = running ? poll_ticks : FuriWaitForever;
        if(furi_message_queue_get(app.input, &event, wait_ticks) != FuriStatusOk) continue;
        const InputKey key = event.key;
        if(view.screen == RulerScreenSettings) {
            const uint16_t timing_before = view.settings.timing_ms;
            ruler_settings_input(&app, gui, &view, &event, running);
            if(running && view.settings.timing_ms != timing_before) {
                vl53l4cd_stop();
                running = ruler_start_sensor(&app, &view);
            }
            last_sample = furi_get_tick();
            last_poll = last_sample - poll_ticks;
            ruler_publish(&app, &view);
            continue;
        }
        if(event.type == InputTypeRepeat) continue;
        if(view.screen == RulerScreenWiring || view.screen == RulerScreenJstWiring) {
            if(key == InputKeyBack) {
                view.screen = view.screen == RulerScreenJstWiring ? RulerScreenWiring :
                                                                   RulerScreenSettings;
                ruler_publish(&app, &view);
            } else if(key == InputKeyOk) {
                view.screen = view.screen == RulerScreenWiring ? RulerScreenJstWiring :
                                                                RulerScreenWiring;
                ruler_publish(&app, &view);
            }
            continue;
        }
        if(view.screen == RulerScreenBurstCapture || view.screen == RulerScreenBurstResult) {
            if(key == InputKeyBack) {
                view.screen = RulerScreenLive;
            } else if(key == InputKeyOk && running && view.screen == RulerScreenBurstResult) {
                ruler_start_burst(&view, &capture_started);
            }
            ruler_publish(&app, &view);
            continue;
        }
        if(view.screen != RulerScreenLive) {
            ruler_calibration_input(&view, key, running, &capture_started);
            ruler_publish(&app, &view);
            continue;
        }
        if(key == InputKeyBack) break;
        if(key == InputKeyRight) {
            ruler_open_settings(&view);
            ruler_publish(&app, &view);
            continue;
        }
        if(key != InputKeyOk) continue;

        if(!running && !view.measurement.holding) {
            running = ruler_start_sensor(&app, &view);
            last_sample = furi_get_tick();
            last_poll = last_sample - poll_ticks;
        } else if(running && view.settings.mode == RulerModeBurst) {
            ruler_start_burst(&view, &capture_started);
            ruler_publish(&app, &view);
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
