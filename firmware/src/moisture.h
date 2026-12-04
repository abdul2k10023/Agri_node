#ifndef MOIST_NODE_MOISTURE_H
#define MOIST_NODE_MOISTURE_H

#include <stdint.h>
#include <stdbool.h>

#define MOISTURE_SAMPLE_COUNT 10
/* Multiplier in tenths: 15 means 1.5 x IQR. */
#define MOISTURE_IQR_MULTIPLIER_TENTHS 15
#define MOISTURE_MIN_MARGIN_US 40
#define MOISTURE_MIN_ACCEPTED 3

/* Provisional endpoints, not measured calibration. Replace with sensor readings. */
#define MOISTURE_DRY_US 30
#define MOISTURE_WET_US 1450

struct moisture_samples {
    /* Raw charge times in microseconds; -1 marks a failed measurement. */
    int64_t elapsed_us[MOISTURE_SAMPLE_COUNT];
};

struct moisture_timing {
    uint32_t timer_hz;
    uint32_t discharge_ms;
    uint32_t release_us;
    uint32_t timeout_us;
};

struct moisture_timing moisture_get_timing(void);
/* Print saved diagnostics after a batch; true also replays the one-time timer test. */
void moisture_print_diagnostics(bool include_timer_test);

struct moisture_summary {
    int valid_count;
    int accepted_count;
    /* -1 until enough accepted samples are available. */
    int64_t average_us;
};

/* Filter a sorted copy using median-of-halves quartiles (excluding the median
 * for odd counts), with margin max(1.5 x IQR, MOISTURE_MIN_MARGIN_US).
 * Requires at least MOISTURE_MIN_ACCEPTED valid and accepted
 * samples. Returns 0 on success; negative error otherwise. Raw data is retained.
 */
int moisture_filter_average(const struct moisture_samples *samples,
                            struct moisture_summary *summary);

/* Collect one batch. Returns 0 on success, or a negative error code.
 * On measurement failure, all samples are still attempted and results retained.
 * Sleeps during each discharge; call from a thread, not an interrupt.
 */
int ping_moisture_sensor(struct moisture_samples *samples);

/* Relative wetness, clamped to 0..100; negative error for invalid input/endpoints. */
int moisture_percent(int64_t elapsed_us);

#endif
