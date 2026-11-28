#include <zephyr/devicetree.h>
#include <zephyr/sys/util.h>

BUILD_ASSERT(IS_ENABLED(CONFIG_OPENTHREAD_COPROCESSOR_RCP),
             "Build this application as an OpenThread Radio Co-Processor");
BUILD_ASSERT(DT_NODE_HAS_COMPAT(DT_CHOSEN(zephyr_ot_uart), zephyr_cdc_acm_uart) ||
             DT_NODE_HAS_COMPAT(DT_CHOSEN(zephyr_ot_uart), nordic_nrf_uarte),
             "Spinel requires USB CDC ACM or Nordic hardware UART");
BUILD_ASSERT(DT_NODE_HAS_STATUS(DT_CHOSEN(zephyr_ot_uart), okay),
             "The selected Spinel device must be enabled");
#if DT_NODE_HAS_COMPAT(DT_CHOSEN(zephyr_ot_uart), nordic_nrf_uarte)
BUILD_ASSERT(DT_PROP(DT_CHOSEN(zephyr_ot_uart), current_speed) == 115200,
             "The initial UART profile requires 115200 baud");
BUILD_ASSERT(!DT_PROP_OR(DT_CHOSEN(zephyr_ot_uart), hw_flow_control, 0),
             "The initial UART profile uses TX/RX without RTS/CTS");
#endif
BUILD_ASSERT(!IS_ENABLED(CONFIG_CONSOLE) && !IS_ENABLED(CONFIG_PRINTK) &&
             !IS_ENABLED(CONFIG_LOG) && !IS_ENABLED(CONFIG_SHELL),
             "Spinel must not share its port with console output");

int main(void)
{
    /* Zephyr/OpenThread initialization starts the RCP before main().
     * OTBR on the Pi controls the radio through Spinel; no sensor code runs here.
     * Returning only exits the main thread; system threads keep processing transport/radio.
     */
    return 0;
}
