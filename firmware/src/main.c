#include <errno.h>
#include <inttypes.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>
#include <zephyr/version.h>

#include "moisture_capture.h"


BUILD_ASSERT(DT_NODE_HAS_COMPAT(DT_CHOSEN(zephyr_console), zephyr_cdc_acm_uart),
             "This application requires a USB CDC ACM console");

static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);

int main(void)
{
    const struct device *console = DEVICE_DT_GET(DT_CHOSEN(zephyr_console));
    bool terminal_was_open = false;
    uint32_t sample = 0;
    static const char *const media[] = { "SOIL", "DRY", "WATER" };
    unsigned int medium = 0;
    bool recording = false;
    int64_t phase_end = k_uptime_get() + 10000;

    if (!gpio_is_ready_dt(&led)) {
        printk("LED controller is not ready\n");
        return -ENODEV;
    }

    int err = gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);

    if (err < 0) {
        printk("LED configuration failed: %d\n", err);
        return err;
    }



    for (;;) {
        uint32_t dtr = 0;
        bool terminal_open = device_is_ready(console) &&
            uart_line_ctrl_get(console, UART_LINE_CTRL_DTR, &dtr) == 0 && dtr;

        if (sample % 16 == 0) {
            (void)gpio_pin_toggle_dt(&led);
        }
        if (terminal_open) {
            if (!terminal_was_open) {
                printk("\nMoist Node sensor debug: Zephyr %s\n", KERNEL_VERSION_STRING);
                printk("Board: %s | UF2 application | USB console ready\n",
                       CONFIG_BOARD_TARGET);
                printk("SENSE=P0.02/AIN0 CHARGE=P0.20 DISCHARGE=P0.24\n");
                printk("Continuous unfiltered raw readings; -1=failed sample\n");
                printk("COMP VDD/2; TIMER2 16 MHz (0.0625 us); discharge 10 ms\n");
                printk("SOIL -> DRY -> WATER; record 60 s each; change medium 10 s\n");
            }
        }

        int64_t now = k_uptime_get();
        if (now >= phase_end) {
            if (recording) {
                medium = (medium + 1) % ARRAY_SIZE(media);
                recording = false;
                phase_end = now + 10000;
            } else {
                recording = true;
                phase_end = now + 60000;
                if (terminal_open) {
                    printk("MEDIUM=%s phase=RECORD duration_s=60\n", media[medium]);
                }
            }
        }
        if (!recording) {
            if (terminal_open) {
                printk("MEDIUM=%s phase=CHANGE remaining_s=%" PRId64 "\n",
                       media[medium], (phase_end - now + 999) / 1000);
            }
            terminal_was_open = terminal_open;
            k_msleep(1000);
            continue;
        }
        int64_t ticks = moisture_capture_ticks();
        char elapsed_us[24];
        if (ticks < 0) {
            snprintk(elapsed_us, sizeof(elapsed_us), "-1");
        } else {
            snprintk(elapsed_us, sizeof(elapsed_us), "%" PRId64 ".%04" PRId64,
                     ticks / MOISTURE_TICKS_PER_US,
                     (ticks % MOISTURE_TICKS_PER_US) * (10000 / MOISTURE_TICKS_PER_US));
        }
        ++sample;
        if (terminal_open) {
            printk("uptime=%" PRId64 " ms sample=%" PRIu32 " elapsed_us=%s medium=%s\n",
                   k_uptime_get(), sample, elapsed_us, media[medium]);
        }
        terminal_was_open = terminal_open;
        /* Discharge sleeps each measurement; no additional batch delay. */
    }
}
