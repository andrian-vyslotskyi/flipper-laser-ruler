#include "calibration_store.h"

#include "calibration.h"

#include <furi.h>
#include <storage/storage.h>

static const char settings_path[] = APP_DATA_PATH("calibration.txt");
static const char temporary_path[] = APP_DATA_PATH("calibration.tmp");
static const char backup_path[] = APP_DATA_PATH("calibration.bak");

enum { RulerCalibrationRecordSize = 5 };

static bool read_offset(Storage* storage, const char* path, int16_t* offset_mm) {
    char record[RulerCalibrationRecordSize];
    File* file = storage_file_alloc(storage);
    const bool read = storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING) &&
                      storage_file_size(file) == sizeof(record) &&
                      storage_file_read(file, record, sizeof(record)) == sizeof(record);
    const bool closed = storage_file_close(file);
    storage_file_free(file);
    if(!read || !closed || (record[0] != '+' && record[0] != '-') || record[4] != '\n') {
        return false;
    }

    int16_t magnitude = 0;
    for(size_t i = 1; i < 4; i++) {
        if(record[i] < '0' || record[i] > '9') return false;
        magnitude = magnitude * 10 + (record[i] - '0');
    }
    if(magnitude > RulerCalibrationMaxOffsetMm) return false;
    *offset_mm = record[0] == '-' ? -magnitude : magnitude;
    return true;
}

static bool write_offset(Storage* storage, const char* path, int16_t offset_mm) {
    const int magnitude = offset_mm < 0 ? -offset_mm : offset_mm;
    const char record[RulerCalibrationRecordSize] = {
        offset_mm < 0 ? '-' : '+',
        '0' + magnitude / 100,
        '0' + (magnitude / 10) % 10,
        '0' + magnitude % 10,
        '\n',
    };
    File* file = storage_file_alloc(storage);
    const bool written = storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
                         storage_file_write(file, record, sizeof(record)) == sizeof(record) &&
                         storage_file_sync(file);
    const bool closed = storage_file_close(file);
    storage_file_free(file);
    return written && closed;
}

int16_t ruler_calibration_load(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    int16_t offset_mm = 0;
    if(!read_offset(storage, settings_path, &offset_mm)) {
        read_offset(storage, backup_path, &offset_mm);
    }
    furi_record_close(RECORD_STORAGE);
    return offset_mm;
}

bool ruler_calibration_save(int16_t offset_mm) {
    if(offset_mm < -RulerCalibrationMaxOffsetMm || offset_mm > RulerCalibrationMaxOffsetMm) {
        return false;
    }

    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool saved = false;
    if(write_offset(storage, temporary_path, offset_mm)) {
        // Firmware may remove the destination before copying the replacement.
        // Keep the old value available until the replacement has been verified.
        int16_t previous_mm;
        if(!read_offset(storage, settings_path, &previous_mm) ||
           write_offset(storage, backup_path, previous_mm)) {
            storage_common_rename(storage, temporary_path, settings_path);
            int16_t persisted_mm;
            saved = read_offset(storage, settings_path, &persisted_mm) && persisted_mm == offset_mm;
            if(saved) storage_common_remove(storage, backup_path);
        }
    }
    storage_common_remove(storage, temporary_path);
    furi_record_close(RECORD_STORAGE);
    return saved;
}
