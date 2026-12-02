cmake_minimum_required(VERSION 3.16)

project(ril LANGUAGES C)

# ==============================================================================
# Options
# ==============================================================================
option(RIL_USE_OS "Enable CMSIS-RTOS v2 mutex and tick/delay integration" OFF)
option(RIL_LOG_ENABLE "Enable RIL logging" OFF)
option(RIL_TRANSPORT_UARTSTREAM "Use default STM32 UARTStream transport backend" ON)
option(RIL_BUILD_TESTS "Build host unit and integration tests (Unity + CTest)" OFF)
set(RIL_USER_CONFIG_DIR "" CACHE PATH "Optional directory containing user ril_config.h")
set(RIL_HAL_TARGET "" CACHE STRING "Optional CMake target providing STM32 HAL / main.h (e.g., stm32cubemx)")

# ==============================================================================
# Core RIL Sources
# ==============================================================================
set(RIL_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/SourceCode/src/lib_ril_sms.c
    ${CMAKE_CURRENT_SOURCE_DIR}/SourceCode/src/ril.c
    ${CMAKE_CURRENT_SOURCE_DIR}/SourceCode/src/ril_dateTime.c
    ${CMAKE_CURRENT_SOURCE_DIR}/SourceCode/src/ril_file.c
    ${CMAKE_CURRENT_SOURCE_DIR}/SourceCode/src/ril_http.c
    ${CMAKE_CURRENT_SOURCE_DIR}/SourceCode/src/ril_mqtt_client.c
    ${CMAKE_CURRENT_SOURCE_DIR}/SourceCode/src/ril_network.c
    ${CMAKE_CURRENT_SOURCE_DIR}/SourceCode/src/ril_sim.c
    ${CMAKE_CURRENT_SOURCE_DIR}/SourceCode/src/ril_sms.c
    ${CMAKE_CURRENT_SOURCE_DIR}/SourceCode/src/ril_socket.c
    ${CMAKE_CURRENT_SOURCE_DIR}/SourceCode/src/ril_system.c
    ${CMAKE_CURRENT_SOURCE_DIR}/SourceCode/src/ril_telephony.c
    ${CMAKE_CURRENT_SOURCE_DIR}/SourceCode/src/ril_transport_uartstream.c
    ${CMAKE_CURRENT_SOURCE_DIR}/SourceCode/src/ril_util.c
)

set(RIL_UARTSTREAM_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/Libs/Stream/InputStream.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Libs/Stream/OutputStream.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Libs/Stream/StreamBuffer.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Libs/UARTStream/UARTStream.c
)

# ==============================================================================
# Library Target: ril (skipped only when building host-only tests without HAL)
# ==============================================================================
if(NOT RIL_BUILD_TESTS OR NOT RIL_TRANSPORT_UARTSTREAM)
    add_library(ril STATIC ${RIL_CORE_SOURCES})
    add_library(ril::ril ALIAS ril)

    target_include_directories(ril
        PUBLIC
            ${CMAKE_CURRENT_SOURCE_DIR}/SourceCode/inc
    )

    if(RIL_USER_CONFIG_DIR)
        target_include_directories(ril PUBLIC ${RIL_USER_CONFIG_DIR})
    endif()

    target_compile_definitions(ril
        PUBLIC
            RIL_USE_OS=$<BOOL:${RIL_USE_OS}>
            RIL_LOG_ENABLE=$<BOOL:${RIL_LOG_ENABLE}>
            RIL_TRANSPORT_UARTSTREAM=$<BOOL:${RIL_TRANSPORT_UARTSTREAM}>
    )

    if(RIL_TRANSPORT_UARTSTREAM)
        target_sources(ril PRIVATE ${RIL_UARTSTREAM_SOURCES})
        target_include_directories(ril
            PUBLIC
                ${CMAKE_CURRENT_SOURCE_DIR}/Libs/Stream
                ${CMAKE_CURRENT_SOURCE_DIR}/Libs/UARTStream
        )
        if(RIL_HAL_TARGET AND TARGET ${RIL_HAL_TARGET})
            target_link_libraries(ril PUBLIC ${RIL_HAL_TARGET})
        elseif(TARGET stm32cubemx)
            target_link_libraries(ril PUBLIC stm32cubemx)
        endif()
    endif()
endif()

# ==============================================================================
# Host Unit & Integration Tests
# ==============================================================================
if(RIL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(Tests)
endif()
