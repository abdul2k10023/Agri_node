cmake_minimum_required(VERSION 3.28.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(moist_node_sensor_debug LANGUAGES C)
target_sources(app PRIVATE src/main.c src/moisture.c src/moisture_capture.c)
if(CONFIG_MOISTURE_SLOW_GPIO_TEST)
    target_sources(app PRIVATE src/moisture_gpio_test.c)
endif()

