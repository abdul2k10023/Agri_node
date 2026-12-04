#include <errno.h>
#include <inttypes.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>
#include <zephyr/version.h>

#include "moisture.h"

#define SAMPLE_INTERVAL_MS 1000

BUILD_ASSERT(DT_NODE_HAS_COMPAT(DT_CHOSEN(zephyr_console), zephyr_cdc_acm_uart),
             "This application requires a USB CDC ACM console");

static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);

int main(void)
{
    const struct device *console = DEVICE_DT_GET(DT_CHOSEN(zephyr_console));
    bool terminal_was_open = false;
    uint32_t batch = 0;

    if (!gpio_is_ready_dt(&led)) {
        printk("LED controller is not ready\n");
        return -ENODEV;
    }

    int err = gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);

    if (err < 0) {
        printk("LED configuration failed: %d\n", err);
        return err;
    }

    int64_t next_sample = k_uptime_get();

    for (;;) {
        uint32_t dtr = 0;
        bool terminal_open = device_is_ready(console) &&
            uart_line_ctrl_get(console, UART_LINE_CTRL_DTR, &dtr) == 0 && dtr;

        int led_error = gpio_pin_toggle_dt(&led);
        if (terminal_open) {
            if (!terminal_was_open) {
                printk("\nMoist Node sensor debug: Zephyr %s\n", KERNEL_VERSION_STRING);
                printk("Board: %s | UF2 application | USB console ready\n",
                       CONFIG_BOARD_TARGET);
                printk("SENSE=P0.22 CHARGE=P0.20 DISCHARGE=P0.24\n");
                struct moisture_timing timing = moisture_get_timing();
                printk("Charge timer=TIMER2 at %" PRIu32 " Hz; discharge=%" PRIu32
                       " ms; release=%" PRIu32 " us; timeout=%" PRIu32 " us\n",
                       timing.timer_hz, timing.discharge_ms, timing.release_us, timing.timeout_us);
                printk("%d raw charge times every %d ms; -1=failed sample; %d.%dx IQR filter\n",
                       MOISTURE_SAMPLE_COUNT, SAMPLE_INTERVAL_MS,
                       MOISTURE_IQR_MULTIPLIER_TENTHS / 10,
                       MOISTURE_IQR_MULTIPLIER_TENTHS % 10);
                printk("Minimum IQR margin: %d us\n", MOISTURE_MIN_MARGIN_US);
                printk("Provisional wetness endpoints: dry=%d us, wet=%d us\n",
                       MOISTURE_DRY_US, MOISTURE_WET_US);
            }
        }

        struct moisture_samples samples;
        int status = ping_moisture_sensor(&samples);
        struct moisture_summary summary;
        int filter_status = moisture_filter_average(&samples, &summary);
        int percent = filter_status == 0 ? moisture_percent(summary.average_us) : -1;
        ++batch;
        if (terminal_open) {
            moisture_print_diagnostics(!terminal_was_open);
            printk("uptime=%" PRId64 " ms batch=%" PRIu32 " status=%d us=",
                   k_uptime_get(), batch, status);
            for (int i = 0; i < MOISTURE_SAMPLE_COUNT; ++i) {
                printk("%s%" PRId64, i == 0 ? "" : ",", samples.elapsed_us[i]);
            }
            printk(" valid=%d accepted=%d filter_status=%d average_us=",
                   summary.valid_count, summary.accepted_count,
                   filter_status);
            if (filter_status < 0) {
                printk("NA");
            } else {
                printk("%" PRId64, summary.average_us);
            }
            if (percent < 0) {
                printk(" moisture_pct=NA");
            } else {
                printk(" moisture_pct=%d", percent);
            }
            printk(" LED=%s\n", led_error < 0 ? "GPIO error" : "heartbeat running");
        }
        terminal_was_open = terminal_open;
        /* Fixed deadlines keep measurement duration out of the sampling interval. */
        int64_t now = k_uptime_get();
        do {
            next_sample += SAMPLE_INTERVAL_MS;
        } while (next_sample <= now);
        k_sleep(K_MSEC(next_sample - now));
    }
}

