cmake_minimum_required(VERSION 3.13)
include(pico_sdk_import.cmake)
project(tu58_pico C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

add_executable(tu58_pico
    src/main.c src/tu58.c src/app.c src/ui.c src/gfx.c src/sdcard.c
    fatfs/ff.c fatfs/ffunicode.c)
target_include_directories(tu58_pico PRIVATE src fatfs)
target_compile_options(tu58_pico PRIVATE $<$<COMPILE_LANGUAGE:C>:-Wall -Wextra>)
target_compile_definitions(tu58_pico PRIVATE
    PICO_STDIO_USB_STDOUT_TIMEOUT_US=1000)
target_link_libraries(tu58_pico pico_stdlib hardware_spi hardware_pwm
    hardware_uart hardware_irq hardware_watchdog)
pico_set_program_name(tu58_pico "TU58 emulator")
pico_enable_stdio_uart(tu58_pico 0)     # UART0 belongs to the PDP-11
pico_enable_stdio_usb(tu58_pico 1)      # trace output
pico_add_extra_outputs(tu58_pico)       # makes tu58_pico.uf2
