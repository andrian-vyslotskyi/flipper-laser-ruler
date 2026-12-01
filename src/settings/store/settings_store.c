#include "settings_store.h"

#include "src/measurement/calibration.h"
#include "src/sensors/vl53l4cd/vl53l4cd.h"

#include <furi.h>
#include <storage/storage.h>

static const char settings_path[] = APP_DATA_PATH("settings.txt");
static const char temporary_path[] = APP_DATA_PATH("settings.tmp");
static const char backup_path[] = APP_DATA_PATH("settings.bak");
static const char legacy_path[] = APP_DATA_PATH("calibration.txt");
static const char legacy_backup_path[] = APP_DATA_PATH("calibration.bak");

enum {
    // Signed offset, unsigned timing budget, then one mode digit. Older files end after timing.
    RecordFieldDigits = 3,
    OffsetSignIndex = 0,
    OffsetDigitsIndex = OffsetSignIndex + 1,
    OffsetNewlineIndex = OffsetDigitsIndex + RecordFieldDigits,
    OffsetRecordSize = OffsetNewlineIndex + 1,
    TimingDigitsIndex = OffsetRecordSize,
    TimingNewlineIndex = TimingDigitsIndex + RecordFieldDigits,
    SettingsWithoutModeSize = TimingNewlineIndex + 1,
    ModeDigitIndex = SettingsWithoutModeSize,
    ModeNewlineIndex = ModeDigitIndex + 1,
    SettingsRecordSize = ModeNewlineIndex + 1,
};

static bool read_record(Storage* storage, const char* path, char* record, size_t size) {
    File* file = storage_file_alloc(storage);
    const bool read = storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING) &&
                      storage_file_size(file) == size &&
                      storage_file_read(file, record, size) == size;
    const bool closed = storage_file_close(file);
    storage_file_free(file);
    return read && closed;
}

static bool parse_three_digits(const char* record, uint16_t* value) {
    uint16_t number = 0;
    for(size_t i = 0; i < RecordFieldDigits; i++) {
        if(record[i] < '0' || record[i] > '9') return false;
        number = number * 10 + (record[i] - '0');
    }
    *value = number;
    return true;
}

static bool parse_offset(const char* record, int16_t* offset_mm) {
    uint16_t magnitude;
    const char sign = record[OffsetSignIndex];
    if((sign != '+' && sign != '-') || record[OffsetNewlineIndex] != '\n' ||
       !parse_three_digits(record + OffsetDigitsIndex, &magnitude) ||
       magnitude > RulerCalibrationMaxOffsetMm) {
        return false;
    }
    *offset_mm = sign == '-' ? -(int16_t)magnitude : (int16_t)magnitude;
    return true;
}

static bool valid_timing(uint16_t timing_ms) {
    return timing_ms >= Vl53l4cdMinTimingMs && timing_ms <= Vl53l4cdMaxTimingMs;
}

static bool read_settings(Storage* storage, const char* path, RulerSettings* settings) {
    char record[SettingsRecordSize];
    RulerSettings parsed = {.mode = RulerModeMedian};
    if(read_record(storage, path, record, sizeof(record))) {
        const char mode = record[ModeDigitIndex];
        if(mode < '0' || mode >= '0' + RulerModeCount || record[ModeNewlineIndex] != '\n') {
            return false;
        }
        parsed.mode = (RulerMeasurementMode)(mode - '0');
    } else if(!read_record(storage, path, record, SettingsWithoutModeSize)) {
        return false;
    }

    if(!parse_offset(record, &parsed.offset_mm) || record[TimingNewlineIndex] != '\n' ||
       !parse_three_digits(record + TimingDigitsIndex, &parsed.timing_ms) ||
       !valid_timing(parsed.timing_ms)) {
        return false;
    }
    *settings = parsed;
    return true;
}

static bool read_legacy_offset(Storage* storage, const char* path, int16_t* offset_mm) {
    char record[OffsetRecordSize];
    return read_record(storage, path, record, sizeof(record)) && parse_offset(record, offset_mm);
}

static void format_three_digits(char* record, uint16_t value) {
    record[0] = '0' + value / 100;
    record[1] = '0' + (value / 10) % 10;
    record[2] = '0' + value % 10;
}

static bool write_settings(Storage* storage, const char* path, const RulerSettings* settings) {
    const int16_t offset = settings->offset_mm;
    char record[SettingsRecordSize] = {
        [OffsetSignIndex] = offset < 0 ? '-' : '+',
        [OffsetNewlineIndex] = '\n',
        [TimingNewlineIndex] = '\n',
        [ModeDigitIndex] = '0' + settings->mode,
        [ModeNewlineIndex] = '\n',
    };
    format_three_digits(
        record + OffsetDigitsIndex, offset < 0 ? (uint16_t)-offset : (uint16_t)offset);
    format_three_digits(record + TimingDigitsIndex, settings->timing_ms);

    File* file = storage_file_alloc(storage);
    const bool written = storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
                         storage_file_write(file, record, sizeof(record)) == sizeof(record) &&
                         storage_file_sync(file);
    const bool closed = storage_file_close(file);
    storage_file_free(file);
    return written && closed;
}

RulerSettings ruler_settings_load(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    RulerSettings settings = {.timing_ms = Vl53l4cdDefaultTimingMs};
    if(!read_settings(storage, settings_path, &settings) &&
       !read_settings(storage, backup_path, &settings) &&
       !read_legacy_offset(storage, legacy_path, &settings.offset_mm)) {
        read_legacy_offset(storage, legacy_backup_path, &settings.offset_mm);
    }
    furi_record_close(RECORD_STORAGE);
    return settings;
}

bool ruler_settings_save(const RulerSettings* settings) {
    if(settings->offset_mm < -RulerCalibrationMaxOffsetMm ||
       settings->offset_mm > RulerCalibrationMaxOffsetMm || !valid_timing(settings->timing_ms) ||
       (unsigned)settings->mode >= RulerModeCount) {
        return false;
    }

    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool saved = false;
    if(write_settings(storage, temporary_path, settings)) {
        // Firmware may remove the destination before copying the replacement.
        // Keep the old value available until the replacement has been verified.
        RulerSettings previous;
        if(!read_settings(storage, settings_path, &previous) ||
           write_settings(storage, backup_path, &previous)) {
            storage_common_rename(storage, temporary_path, settings_path);
            RulerSettings persisted;
            saved = read_settings(storage, settings_path, &persisted) &&
                    persisted.offset_mm == settings->offset_mm &&
                    persisted.timing_ms == settings->timing_ms && persisted.mode == settings->mode;
            if(saved) storage_common_remove(storage, backup_path);
        }
    }
    storage_common_remove(storage, temporary_path);
    furi_record_close(RECORD_STORAGE);
    return saved;
}
