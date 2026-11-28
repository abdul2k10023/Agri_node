cmake_minimum_required(VERSION 3.28.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(moist_node_radio_rcp LANGUAGES C)

if(NOT CONFIG_OPENTHREAD_COPROCESSOR_RCP)
    message(FATAL_ERROR "This application requires the OpenThread RCP architecture")
endif()

target_sources(app PRIVATE src/main.c)
