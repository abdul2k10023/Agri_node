cmake_minimum_required(VERSION 3.28.0)

set(RCP_TRANSPORT usb CACHE STRING "Spinel transport: usb or uart")
set_property(CACHE RCP_TRANSPORT PROPERTY STRINGS usb uart)
string(TOLOWER "${RCP_TRANSPORT}" RCP_TRANSPORT)
if(RCP_TRANSPORT STREQUAL "usb")
    set(EXTRA_CONF_FILE "usb.conf")
    set(DTC_OVERLAY_FILE "app.overlay")
elseif(RCP_TRANSPORT STREQUAL "uart")
    set(EXTRA_CONF_FILE "uart.conf")
    set(DTC_OVERLAY_FILE "uart.overlay")
else()
    message(FATAL_ERROR "RCP_TRANSPORT must be usb or uart")
endif()

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(moist_node_radio_rcp LANGUAGES C)

if(NOT CONFIG_OPENTHREAD_COPROCESSOR_RCP)
    message(FATAL_ERROR "This application requires the OpenThread RCP architecture")
endif()

target_sources(app PRIVATE src/main.c)
