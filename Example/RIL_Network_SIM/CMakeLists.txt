cmake_minimum_required(VERSION 3.16)
project(RIL_Network_SIM LANGUAGES C)

# STM32CubeMX / HAL interface target (consumed by RIL_HAL_TARGET)
add_library(stm32f4_hal INTERFACE)
target_include_directories(stm32f4_hal INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Inc
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Inc
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Inc/Legacy
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/CMSIS/Device/ST/STM32F4xx/Include
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/CMSIS/Include
    ${CMAKE_CURRENT_SOURCE_DIR}/Libs/SerialLog
)
target_compile_definitions(stm32f4_hal INTERFACE
    USE_HAL_DRIVER
    STM32F407xx
)
target_compile_options(stm32f4_hal INTERFACE
    -mcpu=cortex-m4
    -mthumb
)

# Pull in root RIL library
set(RIL_USE_OS OFF CACHE BOOL "" FORCE)
set(RIL_LOG_ENABLE ON CACHE BOOL "" FORCE)
set(RIL_TRANSPORT_UARTSTREAM ON CACHE BOOL "" FORCE)
set(RIL_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(RIL_HAL_TARGET stm32f4_hal CACHE STRING "" FORCE)
set(RIL_USER_CONFIG_DIR ${CMAKE_CURRENT_SOURCE_DIR}/Core/Inc CACHE PATH "" FORCE)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../.. ril_build)

# Application & STM32 HAL sources (compiled as static archive for cross-compile check;
# add your GCC startup_*.s + .ld linker script to produce a linkable ELF).
file(GLOB APP_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/*.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Libs/SerialLog/*.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/*.c
)

add_library(${PROJECT_NAME}_app STATIC ${APP_SOURCES})
target_link_libraries(${PROJECT_NAME}_app PUBLIC ril stm32f4_hal)
target_compile_options(${PROJECT_NAME}_app PRIVATE
    -mcpu=cortex-m4
    -mthumb
    -Wall
    -Wextra
    -Wno-unused-parameter
)
