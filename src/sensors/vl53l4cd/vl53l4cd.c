// Configuration and ranging are adapted from STMicroelectronics' VL53L4CD ULD
// (https://github.com/stm32duino/VL53L4CD/tree/b6ed0e21735ccd0f220cd8f35cf896f9e11d463d).
// Copyright (c) 2021 STMicroelectronics
// SPDX-License-Identifier: BSD-3-Clause
// See licenses/LICENSE-VL53L4CD.txt for the license.

#include "vl53l4cd.h"

#include <furi.h>
#include <furi_hal_i2c.h>
#include <limits.h>

enum {
    RegOscillatorFrequency = 0x0006,
    RegVhvLoopBound = 0x0008,
    RegVhvInit = 0x000B,
    RegVhvTarget = 0x0024,
    RegConfigStart = 0x002D,
    RegGpioMux = 0x0030,
    RegGpioStatus = 0x0031,
    RegRangeConfigA = 0x005E,
    RegRangeConfigB = 0x0061,
    RegIntermeasurement = 0x006C,
    RegInterruptClear = 0x0086,
    RegModeStart = 0x0087,
    RegResultRangeStatus = 0x0089,
    RegResultSpadCount = 0x008C,
    RegResultSignalRate = 0x008E,
    RegResultSigma = 0x0092,
    RegResultDistance = 0x0096,
    RegFirmwareStatus = 0x00E5,
    RegModelId = 0x010F,

    SensorAddress7Bit = 0x29,
    // The Furi HAL expects the address shifted past the I2C read/write bit.
    SensorAddressOnWire = SensorAddress7Bit << 1,
    SensorModelId = 0xEBAA,
    FirmwareBooted = 0x03,
    ModeStop = 0x00,
    ModeContinuous = 0x21,
    ModeAutonomous = 0x40,
    GpioInterruptActiveLowMask = 1 << 4,
    GpioInterruptHighMask = 1 << 0,
    ClearInterruptCommand = 0x01,
    VhvLoopBoundAfterCalibration = 0x09,
    VhvInitDisabled = 0x00,
    VhvTargetAfterCalibration = 0x0500,

    RawRangeStatusMask = 0x1F,
    RangeStatusValid = 0,
    RangeStatusUnknown = UINT8_MAX,
    ResultSpadCountOffset = RegResultSpadCount - RegResultRangeStatus,
    ResultSignalRateOffset = RegResultSignalRate - RegResultRangeStatus,
    ResultSigmaOffset = RegResultSigma - RegResultRangeStatus,
    ResultDistanceOffset = RegResultDistance - RegResultRangeStatus,
    SignalRateKcpsPerCount = 8,
    SigmaCountsPerMm = 4,

    I2cTimeoutMs = 30,
    ReadyTimeoutMs = 1000,
    ReadyPollIntervalMs = 5,
    MicrosecondsPerMillisecond = 1000,
    ContinuousOverheadUs = 2500,

    // Fixed-point timing constants from VL53L4CD_SetRangeTiming in ST's ULD.
    OscillatorReciprocalScale = 1u << 30,
    MacroPeriodClocks = 2304,
    PeriodScaleFractionBits = 6,
    RangeConfigAPeriodScale = 16,
    RangeConfigBPeriodScale = 12,
    TimingBudgetFractionBits = 12,
};

static const FuriHalI2cBusHandle* const sensor_bus = &furi_hal_i2c_handle_external;

// ST's VL53L4CD_DEFAULT_CONFIGURATION covers 0x002D through 0x0087.
// The first two bytes are the big-endian starting register address.
static const uint8_t default_configuration[] = {
    RegConfigStart >> CHAR_BIT, (uint8_t)RegConfigStart,
    0x12, 0x00, 0x00, 0x11, 0x02, 0x00, 0x02, 0x08, 0x00, 0x08, 0x10, 0x01, 0x01, 0x00, 0x00, 0x00,
    0x00, 0xff, 0x00, 0x0f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x0b, 0x00, 0x00, 0x02, 0x14, 0x21,
    0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0xc8, 0x00, 0x00, 0x38, 0xff, 0x01, 0x00, 0x08, 0x00,
    0x00, 0x01, 0xcc, 0x07, 0x01, 0xf1, 0x05, 0x00, 0xa0, 0x00, 0x80, 0x08, 0x38, 0x00, 0x00, 0x00,
    0x00, 0x0f, 0x89, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x07, 0x05, 0x06, 0x06, 0x00,
    0x00, 0x02, 0xc7, 0xff, 0x9b, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00,
};
_Static_assert(
    sizeof(default_configuration) == sizeof(uint16_t) + RegModeStart - RegConfigStart + 1,
    "VL53L4CD configuration has the wrong number of registers");

static bool sensor_write(const uint8_t* packet, size_t size) {
    furi_hal_i2c_acquire(sensor_bus);
    const bool success = furi_hal_i2c_tx(sensor_bus, SensorAddressOnWire, packet, size, I2cTimeoutMs);
    furi_hal_i2c_release(sensor_bus);
    return success;
}

static bool write_byte(uint16_t reg, uint8_t value) {
    const uint8_t packet[] = {(uint8_t)(reg >> CHAR_BIT), (uint8_t)reg, value};
    return sensor_write(packet, sizeof(packet));
}

static bool write_word(uint16_t reg, uint16_t value) {
    const uint8_t packet[] = {
        (uint8_t)(reg >> CHAR_BIT), (uint8_t)reg, (uint8_t)(value >> CHAR_BIT), (uint8_t)value};
    return sensor_write(packet, sizeof(packet));
}

static bool read_register(uint16_t reg, uint8_t* data, size_t size) {
    const uint8_t address[] = {(uint8_t)(reg >> CHAR_BIT), (uint8_t)reg};
    furi_hal_i2c_acquire(sensor_bus);
    const bool success = furi_hal_i2c_trx(
        sensor_bus, SensorAddressOnWire, address, sizeof(address), data, size, I2cTimeoutMs);
    furi_hal_i2c_release(sensor_bus);
    return success;
}

static uint16_t read_big_endian_word(const uint8_t* data) {
    return ((uint16_t)data[0] << CHAR_BIT) | data[1];
}

static bool wait_for_boot(void) {
    const uint32_t started = furi_get_tick();
    const uint32_t timeout = furi_ms_to_ticks(ReadyTimeoutMs);
    do {
        uint8_t status;
        if(!read_register(RegFirmwareStatus, &status, sizeof(status))) {
            return false;
        }
        if(status == FirmwareBooted) {
            return true;
        }
        furi_delay_ms(ReadyPollIntervalMs);
    } while(furi_get_tick() - started < timeout);
    return false;
}

static bool check_data_ready(bool* ready) {
    uint8_t gpio[RegGpioStatus - RegGpioMux + 1];
    if(!read_register(RegGpioMux, gpio, sizeof(gpio))) {
        return false;
    }
    const bool active_low = (gpio[0] & GpioInterruptActiveLowMask) != 0;
    const bool pin_high = (gpio[RegGpioStatus - RegGpioMux] & GpioInterruptHighMask) != 0;
    *ready = pin_high != active_low;
    return true;
}

static bool wait_for_sample(void) {
    const uint32_t started = furi_get_tick();
    const uint32_t timeout = furi_ms_to_ticks(ReadyTimeoutMs);
    do {
        bool ready;
        if(!check_data_ready(&ready)) {
            return false;
        }
        if(ready) {
            return true;
        }
        furi_delay_ms(ReadyPollIntervalMs);
    } while(furi_get_tick() - started < timeout);
    return false;
}

// The high byte is a base-two exponent and the low byte is the mantissa.
static uint16_t encode_timeout(uint32_t clocks) {
    uint16_t exponent = 0;
    uint32_t mantissa = clocks - 1;
    while(mantissa > UINT8_MAX) {
        mantissa >>= 1;
        exponent++;
    }
    return (exponent << CHAR_BIT) | (uint16_t)mantissa;
}

static bool configure_continuous_timing(uint16_t timing_ms) {
    uint8_t frequency_bytes[sizeof(uint16_t)];
    if(!read_register(RegOscillatorFrequency, frequency_bytes, sizeof(frequency_bytes))) {
        return false;
    }
    const uint16_t frequency = read_big_endian_word(frequency_bytes);
    if(frequency == 0) {
        return false;
    }

    const uint32_t oscillator_period = OscillatorReciprocalScale / frequency;
    const uint64_t macro_period =
        ((uint64_t)MacroPeriodClocks * oscillator_period) >> PeriodScaleFractionBits;
    const uint64_t period_a = (macro_period * RangeConfigAPeriodScale) >> PeriodScaleFractionBits;
    const uint64_t period_b = (macro_period * RangeConfigBPeriodScale) >> PeriodScaleFractionBits;
    const uint32_t timing_us = (uint32_t)timing_ms * MicrosecondsPerMillisecond;
    const uint32_t budget = (timing_us - ContinuousOverheadUs) << TimingBudgetFractionBits;
    // The rounded clock counts must be nonzero before they are encoded.
    if(period_b == 0 || period_a > (uint64_t)budget * 2) {
        return false;
    }
    const uint32_t period_a_32 = (uint32_t)period_a;
    const uint32_t period_b_32 = (uint32_t)period_b;
    const uint32_t clocks_a = (budget + period_a_32 / 2) / period_a_32;
    const uint32_t clocks_b = (budget + period_b_32 / 2) / period_b_32;
    // A zero intermeasurement register selects continuous ranging.
    const uint8_t continuous_period[sizeof(uint16_t) + sizeof(uint32_t)] = {
        RegIntermeasurement >> CHAR_BIT, (uint8_t)RegIntermeasurement};
    return sensor_write(continuous_period, sizeof(continuous_period)) &&
           write_word(RegRangeConfigA, encode_timeout(clocks_a)) &&
           write_word(RegRangeConfigB, encode_timeout(clocks_b));
}

bool vl53l4cd_init(uint16_t timing_ms) {
    if(timing_ms < Vl53l4cdMinTimingMs || timing_ms > Vl53l4cdMaxTimingMs) {
        return false;
    }

    uint8_t model_id[sizeof(uint16_t)];
    if(!wait_for_boot() || !read_register(RegModelId, model_id, sizeof(model_id)) ||
       read_big_endian_word(model_id) != SensorModelId) {
        return false;
    }
    if(!write_byte(RegModeStart, ModeStop) ||
       !sensor_write(default_configuration, sizeof(default_configuration))) {
        return false;
    }

    // Run one autonomous measurement to perform the sensor's VHV calibration.
    const bool calibrated = write_byte(RegModeStart, ModeAutonomous) && wait_for_sample() &&
                            write_byte(RegInterruptClear, ClearInterruptCommand);
    const bool stopped = write_byte(RegModeStart, ModeStop);
    return calibrated && stopped && write_byte(RegVhvLoopBound, VhvLoopBoundAfterCalibration) &&
           write_byte(RegVhvInit, VhvInitDisabled) &&
           write_word(RegVhvTarget, VhvTargetAfterCalibration) &&
           configure_continuous_timing(timing_ms);
}

bool vl53l4cd_start(void) {
    // The first result is discarded as in the ULD. Later results are polled by the app.
    if(write_byte(RegModeStart, ModeContinuous) && wait_for_sample() &&
       write_byte(RegInterruptClear, ClearInterruptCommand)) {
        return true;
    }
    vl53l4cd_stop();
    return false;
}

void vl53l4cd_stop(void) {
    write_byte(RegModeStart, ModeStop);
}

Vl53l4cdPoll vl53l4cd_poll(Vl53l4cdSample* sample) {
    // Raw hardware codes mapped to status values from ST's VL53L4CD_GetResult.
    static const uint8_t range_statuses[] = {
        RangeStatusUnknown, RangeStatusUnknown, RangeStatusUnknown, 5, 2, 4, 1, 7,
        3, RangeStatusValid, RangeStatusUnknown, RangeStatusUnknown, 9, 13, RangeStatusUnknown,
        RangeStatusUnknown, RangeStatusUnknown, RangeStatusUnknown, 10, 6, RangeStatusUnknown,
        RangeStatusUnknown, 11, 12,
    };
    bool ready;
    if(!check_data_ready(&ready)) {
        return Vl53l4cdPollError;
    }
    if(!ready) {
        return Vl53l4cdPollPending;
    }

    uint8_t result[ResultDistanceOffset + sizeof(uint16_t)];
    if(!read_register(RegResultRangeStatus, result, sizeof(result)) ||
       !write_byte(RegInterruptClear, ClearInterruptCommand)) {
        return Vl53l4cdPollError;
    }

    const uint8_t status = result[0] & RawRangeStatusMask;
    // The high byte of the SPAD count contains the whole-number portion.
    const uint8_t spads = result[ResultSpadCountOffset];
    const bool known_status = spads != 0 && status < sizeof(range_statuses);
    sample->range_status = known_status ? range_statuses[status] : RangeStatusUnknown;
    sample->valid = sample->range_status == RangeStatusValid;
    sample->distance_mm = read_big_endian_word(result + ResultDistanceOffset);
    sample->sigma_mm = read_big_endian_word(result + ResultSigmaOffset) / SigmaCountsPerMm;
    const uint32_t signal_kcps =
        (uint32_t)read_big_endian_word(result + ResultSignalRateOffset) * SignalRateKcpsPerCount;
    sample->signal_kcps = signal_kcps > UINT16_MAX ? UINT16_MAX : (uint16_t)signal_kcps;
    return Vl53l4cdPollSample;
}
