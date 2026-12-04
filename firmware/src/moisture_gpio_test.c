#include "moisture_gpio_test.h"

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#define GPIO_SENSE 22
#define GPIO_CHARGE 20
#define GPIO_DISCHARGE 24
#define STATE_HOLD_MS 15000

static const struct device *const gpio_port = DEVICE_DT_GET(DT_NODELABEL(gpio0));

static const struct {
    const char *name;
    int charge;
    int discharge;
    const char *expected;
} states[] = {
    { "DISCHARGE", 0, 1, "P0.20=0V; P0.24=VDD; SENSE P0.22 near 0V" },
    { "RELEASED", 0, 0, "P0.20=0V; P0.24=0V; SENSE P0.22 should stay LOW" },
    { "CHARGING", 1, 0, "P0.20=VDD; P0.24=0V; SENSE P0.22 should rise toward VDD" },
};

static int apply_state(unsigned int state)
{
    /* Stop charging before changing the discharge control. */
    int error = gpio_pin_set(gpio_port, GPIO_CHARGE, 0);
    if (error == 0) {
        error = gpio_pin_set(gpio_port, GPIO_DISCHARGE, states[state].discharge);
    }
    if (error == 0) {
        error = gpio_pin_set(gpio_port, GPIO_CHARGE, states[state].charge);
    }
    return error;
}

int moisture_gpio_test_run(const struct device *console)
{
    if (!device_is_ready(gpio_port)) {
        printk("Slow GPIO test: GPIO controller not ready\n");
        return -ENODEV;
    }

    int error = gpio_pin_configure(gpio_port, GPIO_CHARGE, GPIO_OUTPUT_LOW);
    if (error == 0) {
        error = gpio_pin_configure(gpio_port, GPIO_SENSE, GPIO_INPUT);
    }
    if (error == 0) {
        error = gpio_pin_configure(gpio_port, GPIO_DISCHARGE, GPIO_OUTPUT_HIGH);
    }
    if (error < 0) {
        printk("Slow GPIO test configuration failed: %d\n", error);
        return error;
    }

    unsigned int state = 0;
    error = apply_state(state);
    int64_t deadline = k_uptime_get() + STATE_HOLD_MS;
    int64_t next_print = 0;
    bool terminal_was_open = false;
    bool announce_state = true;

    while (error == 0) {
        int64_t now = k_uptime_get();
        if (now >= deadline) {
            state = (state + 1U) % 3U;
            error = apply_state(state);
            if (error < 0) {
                break;
            }
            deadline = k_uptime_get() + STATE_HOLD_MS;
            announce_state = true;
        }

        now = k_uptime_get();
        uint32_t dtr = 0;
        bool terminal_open = device_is_ready(console) &&
            uart_line_ctrl_get(console, UART_LINE_CTRL_DTR, &dtr) == 0 && dtr;
        if (terminal_open) {
            if (!terminal_was_open) {
                printk("\nSLOW GPIO MULTIMETER TEST: normal sensor sampling disabled\n");
                printk("Black meter lead to circuit GND; DC volts; VDD is board logic supply (~3.3V).\n");
                printk("Each state lasts 15 seconds and repeats. No charge-time or moisture results.\n");
                announce_state = true;
            }
            if (announce_state) {
                printk("State %u/3 %s: %s\n", state + 1U,
                       states[state].name, states[state].expected);
                announce_state = false;
                next_print = 0;
            }
            if (now >= next_print) {
                int remaining = (int)((deadline - now + 999) / 1000);
                printk("GPIO slow: %s remaining=%ds commanded_charge=%d commanded_discharge=%d sense=%d\n",
                       states[state].name, remaining, states[state].charge,
                       states[state].discharge, gpio_pin_get(gpio_port, GPIO_SENSE));
                next_print = now + 1000;
            }
        }
        terminal_was_open = terminal_open;
        k_msleep(100);
    }

    /* Stop charging and request discharge if an output operation fails. */
    (void)gpio_pin_set(gpio_port, GPIO_CHARGE, 0);
    (void)gpio_pin_set(gpio_port, GPIO_DISCHARGE, 1);
    printk("Slow GPIO test output command failed: %d\n", error);
    return error;
}
