#include "calibration.h"
#include "moisture.h"
#include <errno.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/printk.h>

static const struct gpio_dt_spec button =
    GPIO_DT_SPEC_GET(DT_PATH(zephyr_user), calibration_button_gpios);
static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);
static K_MUTEX_DEFINE(led_lock);
static K_THREAD_STACK_DEFINE(stack, 3072);
static struct k_thread worker;

/* Mean charge time in 0.0001 us units; -1 is an unset reference. */
struct references { int32_t dry, wet; };
#define STORE_KEY "moisture/reference_v1"
/* OPEN is handled under the OpenThread mutex. Keep flash access outside it. */
static struct references saved = {-1, -1};
static struct k_spinlock saved_lock;
static uint32_t revision;
static bool changed_wet;

uint32_t calibration_update(int32_t *dry, int32_t *wet, bool *wet_changed)
{
    k_spinlock_key_t key = k_spin_lock(&saved_lock);
    *dry = saved.dry;
    *wet = saved.wet;
    *wet_changed = changed_wet;
    uint32_t seq = revision;
    k_spin_unlock(&saved_lock, key);
    return seq;
}

static void cache_limits(struct references ref)
{
    k_spinlock_key_t key = k_spin_lock(&saved_lock);
    saved = ref;
    k_spin_unlock(&saved_lock, key);
}

bool calibration_get_limits(int32_t *dry, int32_t *wet)
{
    k_spinlock_key_t key = k_spin_lock(&saved_lock);
    struct references ref = saved;
    k_spin_unlock(&saved_lock, key);
    if (ref.dry < 0 || ref.dry >= ref.wet || ref.wet > 100000000) {
        return false;
    }
    *dry = ref.dry;
    *wet = ref.wet;
    return true;
}

static int load(struct references *ref)
{
    *ref = (struct references){-1, -1};
    int rc = settings_subsys_init();
    if (rc) {
        return rc;
    }
    ssize_t size = settings_load_one(STORE_KEY, ref, sizeof(*ref));
    if (size == -ENOENT || size == 0) {
        *ref = (struct references){-1, -1};
        return 0;
    }
    return size == sizeof(*ref) ? 0 : -EIO;
}

void calibration_load_limits(void)
{
    struct references ref;
    if (load(&ref) == 0) {
        cache_limits(ref);
    }
}

void calibration_report(void)
{
    struct references ref;
    if (load(&ref) == 0) {
        printk("Calibration [0.0001 us]: dry=%d wet=%d (-1=unset)\n", ref.dry, ref.wet);
    } else {
        printk("Calibration storage read failed\n");
    }
}

static int capture(bool wet)
{
    struct references ref;
    int err = load(&ref);
    if (err) {
        return err;
    }
    struct moisture_samples samples;
    ping_moisture_sensor(&samples);
    int64_t total = 0;
    int valid = 0;
    for (int i = 0; i < MOISTURE_SAMPLE_COUNT; ++i) {
        if (samples.elapsed_ticks[i] >= 0) {
            total += samples.elapsed_ticks[i];
            ++valid;
        }
    }
    if (!valid) {
        return -ENODATA;
    }
    /* Each 16 MHz tick is 0.0625 us. */
    int32_t mean = (total * 625 + valid / 2) / valid;
    if (wet) {
        ref.wet = mean;
    } else {
        ref.dry = mean;
    }
    if (ref.wet >= 0 && ref.dry >= ref.wet) {
        return -ERANGE;
    }
    err = settings_save_one(STORE_KEY, &ref, sizeof(ref));
    if (err == 0) {
        k_spinlock_key_t key = k_spin_lock(&saved_lock);
        saved = ref;
        changed_wet = wet;
        revision++;
        k_spin_unlock(&saved_lock, key);
    }
    return err;
}

int calibration_heartbeat(void)
{
    if (k_mutex_lock(&led_lock, K_NO_WAIT)) {
        return 0;
    }
    int err = gpio_pin_toggle_dt(&led);
    k_mutex_unlock(&led_lock);
    return err;
}

static void calibrate(bool wet)
{
    int err = capture(wet);
    int flashes = err ? 3 : (wet ? 5 : 2);
    int on_ms = err || wet ? 80 : 150;
    printk("Calibration %s result=%d\n", wet ? "wet" : "dry", err);
    calibration_report();
    k_mutex_lock(&led_lock, K_FOREVER);
    gpio_pin_set_dt(&led, 0);
    k_msleep(150);
    for (int i = 0; i < flashes; ++i) {
        gpio_pin_set_dt(&led, 1);
        k_msleep(on_ms);
        gpio_pin_set_dt(&led, 0);
        k_msleep(150);
    }
    k_mutex_unlock(&led_lock);
}

static void poll_button(void *a, void *b, void *c)
{
    bool candidate = false, stable = false, held = false;
    int64_t changed = 0, pressed = 0, previous_release = -1000;
    for (;;) {
        k_msleep(10);
        int level = gpio_pin_get_dt(&button);
        int64_t now = k_uptime_get();
        if (level < 0) {
            continue;
        }
        if (candidate != (bool)level) {
            candidate = level;
            changed = now;
        }
        if (candidate != stable && now - changed >= 30) {
            stable = candidate;
            if (stable) {
                pressed = changed;
                held = false;
            } else if (!held && changed - pressed <= 350) {
                if (pressed - previous_release <= 350) {
                    previous_release = -1000;
                    calibrate(false);
                } else {
                    previous_release = changed;
                }
            } else {
                previous_release = -1000;
            }
        }
        if (stable && candidate && !held && now - pressed >= 5000) {
            held = true;
            previous_release = -1000;
            calibrate(true);
        }
    }
}

void calibration_start(void)
{
    k_thread_create(&worker, stack, K_THREAD_STACK_SIZEOF(stack), poll_button,
                    NULL, NULL, NULL, 7, 0, K_NO_WAIT);
}
