add_library(unity STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/unity/unity.c
)
target_include_directories(unity PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/unity)

add_library(ril_host STATIC
    ${CMAKE_SOURCE_DIR}/SourceCode/src/lib_ril_sms.c
    ${CMAKE_SOURCE_DIR}/SourceCode/src/ril.c
    ${CMAKE_SOURCE_DIR}/SourceCode/src/ril_dateTime.c
    ${CMAKE_SOURCE_DIR}/SourceCode/src/ril_file.c
    ${CMAKE_SOURCE_DIR}/SourceCode/src/ril_http.c
    ${CMAKE_SOURCE_DIR}/SourceCode/src/ril_mqtt_client.c
    ${CMAKE_SOURCE_DIR}/SourceCode/src/ril_network.c
    ${CMAKE_SOURCE_DIR}/SourceCode/src/ril_sim.c
    ${CMAKE_SOURCE_DIR}/SourceCode/src/ril_sms.c
    ${CMAKE_SOURCE_DIR}/SourceCode/src/ril_socket.c
    ${CMAKE_SOURCE_DIR}/SourceCode/src/ril_system.c
    ${CMAKE_SOURCE_DIR}/SourceCode/src/ril_telephony.c
    ${CMAKE_SOURCE_DIR}/SourceCode/src/ril_util.c
)
target_include_directories(ril_host PUBLIC ${CMAKE_SOURCE_DIR}/SourceCode/inc)
target_compile_definitions(ril_host
    PUBLIC
        RIL_USE_OS=0
        RIL_LOG_ENABLE=0
        RIL_TRANSPORT_UARTSTREAM=0
        RIL_POWER_RESTART_DELAY_MS=10
)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(ril_host PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

add_library(ril_test_mock STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/mock/ril_transport_mock.c
)
target_include_directories(ril_test_mock
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/mock
        ${CMAKE_SOURCE_DIR}/SourceCode/inc
)
target_link_libraries(ril_test_mock PUBLIC ril_host)

function(ril_add_unit_test TEST_NAME TEST_SOURCE)
    add_executable(${TEST_NAME} ${TEST_SOURCE})
    target_link_libraries(${TEST_NAME} PRIVATE ril_host ril_test_mock unity)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${TEST_NAME} PRIVATE -Wall -Wextra -Wno-unused-parameter)
    endif()
    add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
endfunction()

ril_add_unit_test(test_ril_urc test_ril_urc.c)
ril_add_unit_test(test_ril_core test_ril_core.c)
ril_add_unit_test(test_ril_file test_ril_file.c)
ril_add_unit_test(test_ril_protocols test_ril_protocols.c)
