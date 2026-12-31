#include <errno.h>
#include <inttypes.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>
#include <zephyr/version.h>

#include "thread_comm.h"
#include "calibration.h"

BUILD_ASSERT(DT_NODE_HAS_COMPAT(DT_CHOSEN(zephyr_console), zephyr_cdc_acm_uart),
             "This application requires a USB CDC ACM console");

static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);
static const struct gpio_dt_spec calibration_button =
    GPIO_DT_SPEC_GET(DT_PATH(zephyr_user), calibration_button_gpios);

int main(void)
{
    const struct device *console = DEVICE_DT_GET(DT_CHOSEN(zephyr_console));
    bool terminal_was_open = false;
    uint32_t ticks = 0;

    if (!gpio_is_ready_dt(&led)) {
        printk("LED controller is not ready\n");
        return -ENODEV;
    }

    int err = gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);

    if (err < 0) {
        printk("LED configuration failed: %d\n", err);
        return err;
    }

    calibration_load_limits();
    int button_error = gpio_is_ready_dt(&calibration_button) ?
        gpio_pin_configure_dt(&calibration_button, GPIO_INPUT) : -ENODEV;
    if (button_error == 0) {
        calibration_start();
    }
    int thread_error = thread_comm_init();

    for (;;) {
        uint32_t dtr = 0;
        bool terminal_open = device_is_ready(console) &&
            uart_line_ctrl_get(console, UART_LINE_CTRL_DTR, &dtr) == 0 && dtr;

        err = calibration_heartbeat();
        if (terminal_open) {
            if (!terminal_was_open) {
                printk("\nMoist Node: Zephyr %s\n", KERNEL_VERSION_STRING);
                printk("Board: %s | UF2 application | USB console ready\n",
                       CONFIG_BOARD_TARGET);
                if (button_error < 0) {
                    printk("Calibration button configuration failed: %d\n", button_error);
                }
                calibration_report();
                printk("SENSE=P0.02/AIN0; COMP VDD/2; 16 MHz (0.0625 us); discharge 10 ms; 10 raw samples/20 min\n");
                printk("Thread child: _moisture._udp port 4242; waiting for OPEN\n");
                if (thread_error != 0) {
                    printk("Thread communication initialization failed: %d\n", thread_error);
                }
            }
            if (ticks % 4U == 0U || !terminal_was_open) {
                printk("uptime=%" PRId64 " ms, LED=%s\n", k_uptime_get(),
                       err < 0 ? "GPIO error" : "heartbeat running");
            }
        }

        if (thread_error == 0) {
            thread_comm_poll(terminal_open);
        }
        terminal_was_open = terminal_open;
        ++ticks;
        k_sleep(K_MSEC(1000));
    }
}

