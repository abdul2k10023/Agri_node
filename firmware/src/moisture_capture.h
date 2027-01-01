#ifndef MOISTURE_CAPTURE_H
#define MOISTURE_CAPTURE_H

#include <stdint.h>

#define MOISTURE_TIMER_HZ 16000000U
#define MOISTURE_TICKS_PER_US 16U

/* Raw ticks preserve 62.5 ns resolution; -1 marks failure. */
int64_t moisture_capture_ticks(void);
/* Compatibility helper: successful results truncate to whole microseconds. */
int64_t moisture_capture_us(void);

#endif
