cmake_minimum_required(VERSION 3.13)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)   # write build/compile_commands.json so clangd knows the flags

include(pico_sdk_import.cmake)    # finds ~/pico-sdk via $PICO_SDK_PATH; must come before project()

project(pico_i2c C CXX ASM)       # project name + languages the SDK needs (ASM for startup code)
pico_sdk_init()                   # loads all SDK modules so you can link them

add_executable(pico_i2c src/main.c src/cmd.c src/bus.c src/sniff.c)  # "build a program called pico_i2c from these sources"
pico_generate_pio_header(pico_i2c ${CMAKE_CURRENT_LIST_DIR}/src/sniff.pio)
target_link_libraries(pico_i2c pico_stdlib hardware_i2c hardware_pio hardware_dma)  # which SDK modules to compile in (gpio, time, stdio...)

pico_enable_stdio_usb(pico_i2c 1)   # printf/getchar over USB -> /dev/ttyACM0
pico_enable_stdio_uart(pico_i2c 0)  # not over GP0/GP1
pico_add_extra_outputs(pico_i2c)    # also produce the .uf2 (and .bin/.hex/.dis)
