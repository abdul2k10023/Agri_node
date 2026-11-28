#include <zephyr/devicetree.h>
#include <zephyr/sys/util.h>

BUILD_ASSERT(IS_ENABLED(CONFIG_OPENTHREAD_COPROCESSOR_RCP),
             "Build this application as an OpenThread Radio Co-Processor");
BUILD_ASSERT(DT_NODE_HAS_COMPAT(DT_CHOSEN(zephyr_ot_uart), zephyr_cdc_acm_uart),
             "Spinel must use the board's USB CDC ACM device");
BUILD_ASSERT(!IS_ENABLED(CONFIG_CONSOLE) && !IS_ENABLED(CONFIG_PRINTK) &&
             !IS_ENABLED(CONFIG_LOG) && !IS_ENABLED(CONFIG_SHELL),
             "USB Spinel must not share its port with console output");

int main(void)
{
    /* Zephyr/OpenThread initialization starts the RCP before main().
     * OTBR on the Pi controls the radio through Spinel; no sensor code runs here.
     * Returning only exits the main thread; system threads keep processing USB/radio.
     */
    return 0;
}
