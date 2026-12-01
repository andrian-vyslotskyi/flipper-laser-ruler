#include "precision.h"

enum {
    // The sigma limit follows ST's ULD guide. The signal limit matches the driver config.
    RulerMaxSigmaMm = 15,
    RulerMinSignalKcps = 1024,
    RulerSigmaFloorMm = 3,
    RulerVarianceWeightScale = 900,
    RulerBurstTrimCount = 2,
    RulerBurstMaxSpreadMm = 12,
    RulerBurstDriftSamples = 5,
    RulerBurstMaxDriftMm = 6,
};

bool ruler_precision_usable(RulerPrecisionSample sample) {
    return sample.sigma_mm != 0 && sample.sigma_mm <= RulerMaxSigmaMm &&
           sample.signal_kcps >= RulerMinSignalKcps;
}

uint16_t ruler_precision_weighted_mean(const RulerPrecisionSample* samples, size_t count) {
    uint32_t weighted_sum = 0;
    uint32_t total_weight = 0;
    for(size_t i = 0; i < count; i++) {
        const uint32_t sigma = samples[i].sigma_mm < RulerSigmaFloorMm ? RulerSigmaFloorMm :
                                                                        samples[i].sigma_mm;
        // A noise floor prevents one low reported sigma from dominating the estimate.
        const uint32_t weight = RulerVarianceWeightScale / (sigma * sigma);
        weighted_sum += weight * samples[i].distance_mm;
        total_weight += weight;
    }

    return (uint16_t)((weighted_sum + total_weight / 2) / total_weight);
}

static void sort_distances(
    uint16_t* sorted, const RulerPrecisionSample* samples, size_t count) {
    for(size_t i = 0; i < count; i++) {
        const uint16_t distance = samples[i].distance_mm;
        size_t position = i;
        while(position > 0 && sorted[position - 1] > distance) {
            sorted[position] = sorted[position - 1];
            position--;
        }
        sorted[position] = distance;
    }
}

static uint16_t trimmed_mean(const uint16_t* sorted, size_t count, size_t trim_count) {
    uint32_t total = 0;
    for(size_t i = trim_count; i < count - trim_count; i++) {
        total += sorted[i];
    }
    const size_t kept = count - 2 * trim_count;
    return (uint16_t)((total + kept / 2) / kept);
}

bool ruler_precision_burst(
    const RulerPrecisionSample samples[RulerBurstSamples],
    uint16_t* distance_mm,
    uint16_t* spread_mm) {
    uint16_t sorted[RulerBurstSamples];
    sort_distances(sorted, samples, RulerBurstSamples);
    const uint16_t spread =
        sorted[RulerBurstSamples - 1 - RulerBurstTrimCount] - sorted[RulerBurstTrimCount];
    if(spread > RulerBurstMaxSpreadMm) return false;

    // Sorting the entire burst would hide a target that slowly moves in one direction.
    uint16_t edges[RulerBurstDriftSamples];
    sort_distances(edges, samples, RulerBurstDriftSamples);
    const int first = trimmed_mean(edges, RulerBurstDriftSamples, 1);
    sort_distances(
        edges, samples + RulerBurstSamples - RulerBurstDriftSamples, RulerBurstDriftSamples);
    const int last = trimmed_mean(edges, RulerBurstDriftSamples, 1);
    const int drift = last - first;
    if(drift < -RulerBurstMaxDriftMm || drift > RulerBurstMaxDriftMm) return false;

    *distance_mm = trimmed_mean(sorted, RulerBurstSamples, RulerBurstTrimCount);
    *spread_mm = spread;
    return true;
}
