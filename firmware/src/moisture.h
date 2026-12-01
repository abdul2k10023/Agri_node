#ifndef MOIST_NODE_MOISTURE_H
#define MOIST_NODE_MOISTURE_H

#include <stdint.h>

#define MOISTURE_SAMPLE_COUNT 5

/* Provisional endpoints, not measured calibration. Replace with sensor readings. */
#define MOISTURE_DRY_US 100
#define MOISTURE_WET_US 1000

struct moisture_samples {
    /* Raw charge times in microseconds; -1 marks a failed measurement. */
    int64_t elapsed_us[MOISTURE_SAMPLE_COUNT];
};

/* Collect one batch. Returns 0 on success, or a negative error code.
 * On measurement failure, all five are still attempted and results retained.
 * Sleeps during each discharge; call from a thread, not an interrupt.
 */
int ping_moisture_sensor(struct moisture_samples *samples);

/* Relative wetness, clamped to 0..100; negative error for invalid input/endpoints. */
int moisture_percent(int64_t elapsed_us);

#endif
