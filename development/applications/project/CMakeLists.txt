cmake_minimum_required(VERSION 3.20)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CUSTOM_LIBS_DIR "/workspace/development/libs")

project(avr_template)

add_executable(firmware)

target_sources(firmware
    PRIVATE
        src/main.c
        src/blocks.c
)

target_link_libraries(firmware PRIVATE ssd1306)

add_compile_definitions(F_CPU=16000000UL)
add_compile_options(
    -mmcu=atmega328p
)

add_subdirectory(
    ${CUSTOM_LIBS_DIR}/ssd1306
    ${CMAKE_CURRENT_SOURCE_DIR}/build/ssd1306
)

target_compile_options(firmware
    PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -Wconversion
        -Os
        -g
)

add_custom_command(TARGET firmware POST_BUILD
    COMMAND ${CMAKE_OBJCOPY}
        -O ihex
        -R .eeprom
        $<TARGET_FILE:firmware>
        ${CMAKE_CURRENT_BINARY_DIR}/firmware.hex

    COMMAND ${CMAKE_SIZE}
        $<TARGET_FILE:firmware>
)