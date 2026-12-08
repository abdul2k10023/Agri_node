#include "moisture_capture.h"

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio/gpio_nrf.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <hal/nrf_comp.h>
#include <hal/nrf_gpio.h>
#include <hal/nrf_gpiote.h>
#include <hal/nrf_timer.h>
#include <nrfx_gpiote.h>
#include <helpers/nrfx_gppi.h>

/* Application ownership: TIMER2 and COMP must have no other driver enabled. */
BUILD_ASSERT(!DT_NODE_HAS_STATUS(DT_NODELABEL(timer2), okay),
             "TIMER2 must be disabled in devicetree; application owns its registers");
BUILD_ASSERT(!IS_ENABLED(CONFIG_COMPARATOR), "COMP is owned by moisture capture");

#define SENSE_PIN 2 /* P0.02 / AIN0: P0.22 cannot feed COMP. */
#define CHARGE_PIN 20
#define DISCHARGE_PIN 24
#define TIMEOUT_US 10000U
#define START_US 10U
#define START_TICKS (START_US * MOISTURE_TICKS_PER_US)
#define TIMEOUT_TICKS (TIMEOUT_US * MOISTURE_TICKS_PER_US)

static nrfx_gppi_handle_t start_link, capture_link;
static uint8_t charge_channel;
static bool initialized;

static int capture_init(void)
{
    if (initialized) {
        return 0;
    }
    const struct device *port = DEVICE_DT_GET(DT_NODELABEL(gpio0));
    nrfx_gpiote_t *gpiote = gpio_nrf_gpiote_by_port_get(port);
    if (gpiote == NULL || !nrfx_gpiote_init_check(gpiote)) {
        return -ENODEV;
    }
    int err = nrfx_gpiote_channel_alloc(gpiote, &charge_channel);
    if (err != 0) {
        return err;
    }
    uint32_t start_event = nrf_timer_event_address_get(NRF_TIMER2, NRF_TIMER_EVENT_COMPARE0);
    uint32_t charge_task = nrf_gpiote_task_address_get(NRF_GPIOTE,
                                      nrf_gpiote_set_task_get(charge_channel));
    uint32_t capture_event = nrf_comp_event_address_get(NRF_COMP, NRF_COMP_EVENT_UP);
    uint32_t capture_task = nrf_timer_task_address_get(NRF_TIMER2, NRF_TIMER_TASK_CAPTURE1);
    err = nrfx_gppi_conn_alloc(start_event, charge_task, &start_link);
    if (err != 0) {
        nrfx_gpiote_channel_free(gpiote, charge_channel);
        return err;
    }
    err = nrfx_gppi_conn_alloc(capture_event, capture_task, &capture_link);
    if (err != 0) {
        nrfx_gppi_conn_free(start_event, charge_task, start_link);
        nrfx_gpiote_channel_free(gpiote, charge_channel);
        return err;
    }
    /* Stop at the first crossing: subsequent chatter cannot overwrite its time. */
    err = nrfx_gppi_ep_attach(nrf_timer_task_address_get(NRF_TIMER2, NRF_TIMER_TASK_STOP), capture_link);
    if (err != 0) {
        nrfx_gppi_conn_free(capture_event, capture_task, capture_link);
        nrfx_gppi_conn_free(start_event, charge_task, start_link);
        nrfx_gpiote_channel_free(gpiote, charge_channel);
        return err;
    }
    nrf_timer_mode_set(NRF_TIMER2, NRF_TIMER_MODE_TIMER);
    nrf_timer_bit_width_set(NRF_TIMER2, NRF_TIMER_BIT_WIDTH_32);
    NRF_TIMER2->PRESCALER = 0; /* 16 MHz / 1: one tick = 62.5 ns. */
    nrf_gpio_pin_clear(CHARGE_PIN);
    nrf_gpio_pin_clear(DISCHARGE_PIN);
    nrf_gpio_cfg_output(CHARGE_PIN);
    nrf_gpio_cfg_output(DISCHARGE_PIN);
    nrf_gpio_cfg_input(SENSE_PIN, NRF_GPIO_PIN_NOPULL);
    nrf_gpio_input_disconnect(SENSE_PIN);
    nrf_comp_enable(NRF_COMP);
    nrf_comp_main_mode_set(NRF_COMP, NRF_COMP_MAIN_MODE_SE);
    nrf_comp_speed_mode_set(NRF_COMP, NRF_COMP_SP_MODE_HIGH);
    nrf_comp_ref_set(NRF_COMP, NRF_COMP_REF_VDD);
    nrf_comp_input_select(NRF_COMP, NRF_COMP_INPUT_0);
    /* Voltage = (TH + 1) / 64 * VDD: 31 selects VDD/2. */
    nrf_comp_th_set(NRF_COMP, (nrf_comp_th_t){ .th_down = 31, .th_up = 31 });
    nrf_comp_hysteresis_set(NRF_COMP, NRF_COMP_HYST_NO_HYST);
#if NRF_COMP_HAS_ISOURCE
    nrf_comp_isource_set(NRF_COMP, NRF_COMP_ISOURCE_OFF);
#endif
    initialized = true;
    return 0;
}

int64_t moisture_capture_ticks(void)
{
    int err = capture_init();
    if (err != 0) {
        printk("COMP capture initialization failed: %d\n", err);
        return -1;
    }
    nrf_gpio_pin_clear(CHARGE_PIN);
    nrf_gpio_pin_set(DISCHARGE_PIN);
    k_msleep(10);
    nrf_comp_event_clear(NRF_COMP, NRF_COMP_EVENT_READY);
    nrf_comp_task_trigger(NRF_COMP, NRF_COMP_TASK_START);
    int64_t deadline = k_uptime_get() + 10;
    while (!nrf_comp_event_check(NRF_COMP, NRF_COMP_EVENT_READY)) {
        if (k_uptime_get() >= deadline) {
            printk("COMP did not become ready\n");
            goto failed;
        }
    }
    nrf_comp_task_trigger(NRF_COMP, NRF_COMP_TASK_SAMPLE);
    k_busy_wait(1);
    if (nrf_comp_result_get(NRF_COMP) != 0) {
        printk("Sensor above VDD/2 after discharge\n");
        goto failed;
    }
    nrf_gpio_pin_clear(DISCHARGE_PIN);
    k_busy_wait(10);
    nrf_comp_task_trigger(NRF_COMP, NRF_COMP_TASK_SAMPLE);
    k_busy_wait(1);
    if (nrf_comp_result_get(NRF_COMP) != 0) {
        printk("Sensor above VDD/2 before charge\n");
        goto failed;
    }
    nrf_timer_task_trigger(NRF_TIMER2, NRF_TIMER_TASK_CLEAR);
    nrf_timer_cc_set(NRF_TIMER2, NRF_TIMER_CC_CHANNEL0, START_TICKS);
    nrf_timer_cc_set(NRF_TIMER2, NRF_TIMER_CC_CHANNEL1, 0);
    nrf_timer_event_clear(NRF_TIMER2, NRF_TIMER_EVENT_COMPARE0);
    nrf_comp_event_clear(NRF_COMP, NRF_COMP_EVENT_UP);
    nrf_gpiote_task_configure(NRF_GPIOTE, charge_channel, CHARGE_PIN,
                             NRF_GPIOTE_POLARITY_LOTOHI, NRF_GPIOTE_INITIAL_VALUE_LOW);
    nrf_gpiote_task_enable(NRF_GPIOTE, charge_channel);
    nrfx_gppi_conn_enable(start_link);
    nrfx_gppi_conn_enable(capture_link);
    nrf_timer_task_trigger(NRF_TIMER2, NRF_TIMER_TASK_START);
    deadline = k_uptime_get() + 20;
    while (!nrf_comp_event_check(NRF_COMP, NRF_COMP_EVENT_UP)) {
        nrf_timer_task_trigger(NRF_TIMER2, NRF_TIMER_TASK_CAPTURE2);
        if (nrf_timer_cc_get(NRF_TIMER2, NRF_TIMER_CC_CHANNEL2) > TIMEOUT_TICKS + START_TICKS ||
            k_uptime_get() >= deadline) {
            printk("Sensor did not reach VDD/2 within %u us\n", TIMEOUT_US);
            goto failed;
        }
    }
    /* Let the PPI capture/stop tasks finish before accessing CC1. */
    k_busy_wait(1);
    uint32_t captured = nrf_timer_cc_get(NRF_TIMER2, NRF_TIMER_CC_CHANNEL1);
    nrfx_gppi_conn_disable(start_link);
    nrfx_gppi_conn_disable(capture_link);
    nrf_timer_task_trigger(NRF_TIMER2, NRF_TIMER_TASK_STOP);
    nrf_gpiote_task_disable(NRF_GPIOTE, charge_channel);
    nrf_gpio_pin_clear(CHARGE_PIN);
    nrf_comp_task_trigger(NRF_COMP, NRF_COMP_TASK_STOP);
    return captured >= START_TICKS && captured - START_TICKS <= TIMEOUT_TICKS ?
           (int64_t)(captured - START_TICKS) : -1;

failed:
    nrfx_gppi_conn_disable(start_link);
    nrfx_gppi_conn_disable(capture_link);
    nrf_timer_task_trigger(NRF_TIMER2, NRF_TIMER_TASK_STOP);
    nrf_gpiote_task_disable(NRF_GPIOTE, charge_channel);
    nrf_gpio_pin_clear(CHARGE_PIN);
    nrf_gpio_pin_clear(DISCHARGE_PIN);
    nrf_comp_task_trigger(NRF_COMP, NRF_COMP_TASK_STOP);
    return -1;
}

int64_t moisture_capture_us(void)
{
    int64_t ticks = moisture_capture_ticks();
    return ticks < 0 ? -1 : ticks / MOISTURE_TICKS_PER_US;
}
