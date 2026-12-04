#include "moisture.h"

#include <errno.h>
#include <inttypes.h>
#include <hal/nrf_gpio.h>
#include <hal/nrf_timer.h>
#include <zephyr/device.h>
#include <zephyr/drivers/counter.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#define GPIO_SENSE       22
#define GPIO_CHARGE      20
#define GPIO_DISCHARGE   24

#define TIMEOUT_US    100000
#define DISCHARGE_HOLD_MS  50
#define RELEASE_DELAY_US 10
#define CHARGE_TIMER_HZ 1000000U
static const struct device *const gpio_port = DEVICE_DT_GET(DT_NODELABEL(gpio0));
static const struct device *const charge_timer = DEVICE_DT_GET(DT_NODELABEL(timer2));

struct timer_test {
    int start_rc, read_start_rc, read_end_rc, stop_rc;
    uint32_t delta, rtc_us, prescaler, mode, bitmode;
};

struct gpio_snapshot {
    const char *stage;
    int charge_rc, discharge_rc, sense;
    uint32_t charge_latch, discharge_latch;
};

static struct timer_test timer_tests[3];
static bool timer_test_done;
static bool capture_gpio;
static struct gpio_snapshot gpio_snapshots[3];
static unsigned int gpio_snapshot_count;

struct moisture_timing moisture_get_timing(void)
{
    return (struct moisture_timing) {
        .timer_hz = CHARGE_TIMER_HZ,
        .discharge_ms = DISCHARGE_HOLD_MS,
        .release_us = RELEASE_DELAY_US,
        .timeout_us = TIMEOUT_US,
    };
}

static void run_timer_test(void)
{
    for (unsigned int i = 0; i < 3; ++i) {
        struct timer_test *test = &timer_tests[i];
        uint32_t before, after;
        *test = (struct timer_test) {
            .read_start_rc = -ECANCELED, .read_end_rc = -ECANCELED,
        };
        test->start_rc = counter_start(charge_timer);
        test->prescaler = nrf_timer_prescaler_get(NRF_TIMER2);
        test->mode = (uint32_t)nrf_timer_mode_get(NRF_TIMER2);
        test->bitmode = (uint32_t)nrf_timer_bit_width_get(NRF_TIMER2);
        if (test->start_rc == 0) {
            test->read_start_rc = counter_get_value(charge_timer, &before);
            if (test->read_start_rc == 0) {
                uint32_t rtc_before = k_cycle_get_32();
                k_busy_wait(1000);
                test->read_end_rc = counter_get_value(charge_timer, &after);
                test->rtc_us = (uint32_t)k_cyc_to_us_floor64(
                    (uint32_t)(k_cycle_get_32() - rtc_before));
                if (test->read_end_rc == 0) {
                    test->delta = after - before;
                }
            }
        }
        test->stop_rc = counter_stop(charge_timer);
    }
    timer_test_done = true;
}

static void save_gpio(const char *stage, int charge_rc, int discharge_rc)
{
    if (!capture_gpio || gpio_snapshot_count >= 3) {
        return;
    }
    gpio_snapshots[gpio_snapshot_count++] = (struct gpio_snapshot) {
        .stage = stage, .charge_rc = charge_rc, .discharge_rc = discharge_rc,
        .charge_latch = nrf_gpio_pin_out_read(GPIO_CHARGE),
        .discharge_latch = nrf_gpio_pin_out_read(GPIO_DISCHARGE),
        .sense = gpio_pin_get(gpio_port, GPIO_SENSE),
    };
}

void moisture_print_diagnostics(bool include_timer_test)
{
    if (include_timer_test && timer_test_done) {
        for (unsigned int i = 0; i < 3; ++i) {
            const struct timer_test *test = &timer_tests[i];
            printk("Timer diag round=%u start_rc=%d read_start_rc=%d read_end_rc=%d stop_rc=%d ticks_1ms=%" PRIu32
                   " rtc_us=%" PRIu32 " prescaler=%" PRIu32 " mode=%" PRIu32 " bitmode=%" PRIu32 "\n",
                   i + 1, test->start_rc, test->read_start_rc, test->read_end_rc,
                   test->stop_rc, test->delta, test->rtc_us, test->prescaler,
                   test->mode, test->bitmode);
        }
    }
    for (unsigned int i = 0; i < gpio_snapshot_count; ++i) {
        const struct gpio_snapshot *snapshot = &gpio_snapshots[i];
        printk("GPIO diag sample=0 stage=%s charge_rc=%d discharge_rc=%d charge_latch=%" PRIu32
               " discharge_latch=%" PRIu32 " sense=%d\n", snapshot->stage,
               snapshot->charge_rc, snapshot->discharge_rc, snapshot->charge_latch,
               snapshot->discharge_latch, snapshot->sense);
    }
}

/* Twice the median preserves half-microsecond quartiles without floating point. */
static int64_t median_twice(const int64_t *sorted, int count)
{
    if (count % 2 != 0) {
        return 2 * sorted[count / 2];
    }
    return sorted[count / 2 - 1] + sorted[count / 2];
}

int moisture_filter_average(const struct moisture_samples *samples,
                            struct moisture_summary *summary)
{
    if (summary == NULL) {
        return -EINVAL;
    }
    *summary = (struct moisture_summary){ .average_us = -1 };
    if (samples == NULL) {
        return -EINVAL;
    }

    int64_t sorted[MOISTURE_SAMPLE_COUNT];
    for (int i = 0; i < MOISTURE_SAMPLE_COUNT; ++i) {
        int64_t value = samples->elapsed_us[i];
        if (value < 0) {
            continue;
        }
        int pos = summary->valid_count;
        while (pos > 0 && sorted[pos - 1] > value) {
            sorted[pos] = sorted[pos - 1];
            --pos;
        }
        sorted[pos] = value;
        ++summary->valid_count;
    }
    if (summary->valid_count < MOISTURE_MIN_ACCEPTED) {
        return -ENODATA;
    }

    int half = summary->valid_count / 2;
    int64_t q1_twice = median_twice(sorted, half);
    int64_t q3_twice = median_twice(sorted + summary->valid_count - half, half);
    int64_t iqr_twice = q3_twice - q1_twice;
    /* Scale by 20 to retain fractional boundaries with an integer multiplier. */
    int64_t margin_scaled = MOISTURE_IQR_MULTIPLIER_TENTHS * iqr_twice;
    int64_t minimum_margin_scaled = 20LL * MOISTURE_MIN_MARGIN_US;
    if (margin_scaled < minimum_margin_scaled) {
        margin_scaled = minimum_margin_scaled;
    }
    int64_t lower_scaled = 10 * q1_twice - margin_scaled;
    int64_t upper_scaled = 10 * q3_twice + margin_scaled;
    int64_t sum = 0;

    for (int i = 0; i < summary->valid_count; ++i) {
        int64_t value_scaled = 20 * sorted[i];
        if (value_scaled >= lower_scaled && value_scaled <= upper_scaled) {
            sum += sorted[i];
            ++summary->accepted_count;
        }
    }
    if (summary->accepted_count < MOISTURE_MIN_ACCEPTED) {
        return -ENODATA;
    }
    summary->average_us = sum / summary->accepted_count;
    return 0;
}

int moisture_percent(int64_t elapsed_us)
{
    const int64_t dry_us = MOISTURE_DRY_US;
    const int64_t wet_us = MOISTURE_WET_US;

    if (elapsed_us < 0 || dry_us < 0 || wet_us <= dry_us) {
        return -EINVAL;
    }

    if (elapsed_us <= dry_us) {
        return 0;
    }
    if (elapsed_us >= wet_us) {
        return 100;
    }

    return (int)(100 * (elapsed_us - dry_us) / (wet_us - dry_us));
}


static int64_t measure_sensor_us(void)
{

    // Hold the MOS on even if SENSE already reads LOW: LOW does not
    // guarantee that the capacitor has fully discharged.
    int charge_rc = gpio_pin_set(gpio_port, GPIO_CHARGE, 0);
    int discharge_rc = gpio_pin_set(gpio_port, GPIO_DISCHARGE, 1);
    k_msleep(DISCHARGE_HOLD_MS);
    save_gpio("discharge", charge_rc, discharge_rc);

    if (gpio_pin_get(gpio_port, GPIO_SENSE) != 0)
    {
        gpio_pin_set(gpio_port, GPIO_DISCHARGE, 0);
        printk("Sensor still HIGH after discharge\n");
        return -1;
    }

    // Release the sensor node before charging it.
    discharge_rc = gpio_pin_set(gpio_port, GPIO_DISCHARGE, 0);
    k_busy_wait(RELEASE_DELAY_US);
    save_gpio("released", charge_rc, discharge_rc);

    if (gpio_pin_get(gpio_port, GPIO_SENSE) != 0)
    {
        printk("Sensor became HIGH before charging\n");
        return -1;
    }

    /* TIMER2 ticks once per microsecond; do not use the 32768 Hz system RTC. */
    uint32_t start_ticks;
    uint32_t now_ticks;
    int64_t charge_time_us = -1;

    if (counter_start(charge_timer) < 0) {
        printk("Charge timer start failed\n");
        return -1;
    }
    if (counter_get_value(charge_timer, &start_ticks) < 0) {
        goto timer_read_error;
    }

    // Start charging through 1 MΩ
    charge_rc = gpio_pin_set(gpio_port, GPIO_CHARGE, 1);

    while (gpio_pin_get(gpio_port, GPIO_SENSE) == 0)
    {
        if (counter_get_value(charge_timer, &now_ticks) < 0) {
            goto timer_read_error;
        }
        uint32_t elapsed_us = now_ticks - start_ticks;

        if (elapsed_us > TIMEOUT_US)
        {
            save_gpio("timeout", charge_rc, discharge_rc);
            gpio_pin_set(gpio_port, GPIO_CHARGE, 0);
            printk("Sensor did not reach HIGH within %d us\n", TIMEOUT_US);
            goto done;
        }

        // Keep microsecond timing; the short timeout bounds this busy wait.
    }

    if (counter_get_value(charge_timer, &now_ticks) < 0) {
        goto timer_read_error;
    }
    charge_time_us = (uint32_t)(now_ticks - start_ticks);
    save_gpio("high", charge_rc, discharge_rc);

done:
    /* Stop both charging and the high-frequency timer, including on failure. */
    gpio_pin_set(gpio_port, GPIO_CHARGE, 0);
    if (counter_stop(charge_timer) < 0) {
        printk("Charge timer stop failed\n");
        return -1;
    }

    return charge_time_us;

timer_read_error:
    gpio_pin_set(gpio_port, GPIO_CHARGE, 0);
    printk("Charge timer read failed\n");
    goto done;
}

int ping_moisture_sensor(struct moisture_samples *samples)
{
    int result = 0;

    if (samples == NULL)
    {
        return -EINVAL;
    }

    for (int i = 0; i < MOISTURE_SAMPLE_COUNT; ++i)
    {
        samples->elapsed_us[i] = -1;
    }
    gpio_snapshot_count = 0;
    capture_gpio = false;

    if (!device_is_ready(gpio_port))
    {
        printk("GPIO0 controller is not ready\n");
        return -ENODEV;
    }

    if (!device_is_ready(charge_timer)) {
        printk("Charge timer is not ready\n");
        return -ENODEV;
    }
    if (counter_get_frequency(charge_timer) != CHARGE_TIMER_HZ ||
        counter_get_max_top_value(charge_timer) != UINT32_MAX) {
        printk("Charge timer requires 1 MHz and 32-bit counting\n");
        return -EINVAL;
    }

    if (gpio_pin_configure(gpio_port, GPIO_DISCHARGE, GPIO_OUTPUT_LOW) < 0 ||
        gpio_pin_configure(gpio_port, GPIO_SENSE, GPIO_INPUT) < 0 ||
        gpio_pin_configure(gpio_port, GPIO_CHARGE, GPIO_OUTPUT_LOW) < 0)
    {
        printk("Sensor GPIO configuration failed\n");
        return -EIO;
    }

    if (!timer_test_done) {
        run_timer_test();
    }

    for (int i = 0; i < MOISTURE_SAMPLE_COUNT; ++i)
    {
        capture_gpio = (i == 0);
        samples->elapsed_us[i] = measure_sensor_us();

        if (samples->elapsed_us[i] < 0)
        {
            printk("Sensor measurement failed\n");
            result = -EIO;
        }
    }
    capture_gpio = false;

    return result;
}
