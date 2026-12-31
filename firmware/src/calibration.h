#ifndef MOISTURE_CALIBRATION_H
#define MOISTURE_CALIBRATION_H

#include <stdbool.h>
#include <stdint.h>

uint32_t calibration_update(int32_t *dry, int32_t *wet, bool *wet_changed);
void calibration_load_limits(void);
bool calibration_get_limits(int32_t *dry, int32_t *wet);
void calibration_start(void);
void calibration_report(void);
int calibration_heartbeat(void);

#endif
