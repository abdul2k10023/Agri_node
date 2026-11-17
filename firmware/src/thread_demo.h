#ifndef MOIST_NODE_THREAD_DEMO_H
#define MOIST_NODE_THREAD_DEMO_H

#include <stdbool.h>
#include <stdint.h>
#include "moisture.h"

int thread_demo_init(void);
void thread_demo_poll(bool terminal_open, int64_t moisture_elapsed [MOISTURE_SAMPLE_COUNT]);

#endif
