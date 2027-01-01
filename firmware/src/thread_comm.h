#ifndef MOIST_NODE_THREAD_COMM_H
#define MOIST_NODE_THREAD_COMM_H

#include <stdbool.h>

/* Call once, then poll regularly from the same application thread. */
int thread_comm_init(void);
void thread_comm_poll(bool terminal_open);

#endif
