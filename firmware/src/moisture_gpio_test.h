#ifndef MOIST_NODE_GPIO_TEST_H
#define MOIST_NODE_GPIO_TEST_H

struct device;

/* Repeating multimeter test; replaces sampling until reset/reflashed. */
int moisture_gpio_test_run(const struct device *console);

#endif
