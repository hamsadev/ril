#include "ril.h"
#include "ril_file.h"
#include "ril_transport_mock.h"
#include "unity.h"
#include <string.h>

static RIL_MockTransport g_mock;

static void initResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) len;
    (void) ud;
    if (strstr(tx, "AT") != NULL) {
        RIL_Mock_PushRxString(m, "OK\r\n");
    }
}

void setUp(void) {
    RIL_resetContext();
    RIL_Mock_Init(&g_mock);
    g_mock.autoEcho = true;
    RIL_Mock_SetOnTx(&g_mock, initResponder, NULL);
    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS,
                      RIL_initializeWithTransport(&g_mock.transport, NULL, NULL, NULL));
    RIL_Mock_SetOnTx(&g_mock, NULL, NULL);
    RIL_Mock_ClearTxLog(&g_mock);
}

void tearDown(void) {
    RIL_resetContext();
}

static void qfreadWithOkBytesResponder(const char* tx, uint32_t len, RIL_MockTransport* m,
                                        void* ud) {
    (void) tx;
    (void) len;
    (void) ud;
    const uint8_t payload[14] = {'H', 'E', 'L', 'L', 'O', '\r', '\n',
                                 'O', 'K', '\r', '\n', 0x00, 'X', 'Y'};
    RIL_Mock_PushRxString(m, "CONNECT 14\r\n");
    RIL_Mock_PushRxBytes(m, payload, sizeof(payload));
    RIL_Mock_PushRxString(m, "\r\nOK\r\n");
}

void test_qfread_binary_payload_containing_ok_and_nul(void) {
    RIL_Mock_SetOnTx(&g_mock, qfreadWithOkBytesResponder, NULL);

    uint8_t buf[32] = {0};
    uint32_t act = 0;
    RIL_FILE_Err err = RIL_FILE_Read(1, buf, 14, &act);

    const uint8_t expected[14] = {'H', 'E', 'L', 'L', 'O', '\r', '\n',
                                  'O', 'K', '\r', '\n', 0x00, 'X', 'Y'};
    TEST_ASSERT_EQUAL(RIL_FILE_OK, err);
    TEST_ASSERT_EQUAL_UINT32(14, act);
    TEST_ASSERT_EQUAL_MEMORY(expected, buf, 14);
}

static void qfreadLargeResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) tx;
    (void) len;
    (void) ud;
    uint8_t payload[600];
    for (uint32_t i = 0; i < sizeof(payload); i++) {
        payload[i] = (uint8_t) (i & 0xFFu);
    }
    RIL_Mock_PushRxString(m, "CONNECT 600\r\n");
    RIL_Mock_PushRxBytes(m, payload, sizeof(payload));
    RIL_Mock_PushRxString(m, "\r\nOK\r\n");
}

void test_qfread_payload_larger_than_line_len(void) {
    RIL_Mock_SetOnTx(&g_mock, qfreadLargeResponder, NULL);

    uint8_t buf[600] = {0};
    uint32_t act = 0;
    RIL_FILE_Err err = RIL_FILE_Read(1, buf, sizeof(buf), &act);

    TEST_ASSERT_EQUAL(RIL_FILE_OK, err);
    TEST_ASSERT_EQUAL_UINT32(600, act);
    for (uint32_t i = 0; i < 600; i++) {
        TEST_ASSERT_EQUAL_UINT8((uint8_t) (i & 0xFFu), buf[i]);
    }
}

static void qfreadEofResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) tx;
    (void) len;
    (void) ud;
    RIL_Mock_PushRxString(m, "+CME ERROR: 402\r\n");
}

void test_qfread_eof_returns_ok_zero_bytes(void) {
    RIL_Mock_SetOnTx(&g_mock, qfreadEofResponder, NULL);

    uint8_t buf[32];
    uint32_t act = 99;
    RIL_FILE_Err err = RIL_FILE_Read(1, buf, sizeof(buf), &act);

    TEST_ASSERT_EQUAL(RIL_FILE_OK, err);
    TEST_ASSERT_EQUAL_UINT32(0, act);
}

static void qfreadNotFoundResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) tx;
    (void) len;
    (void) ud;
    RIL_Mock_PushRxString(m, "+CME ERROR: 405\r\n");
}

void test_qfread_error_maps_to_file_err(void) {
    RIL_Mock_SetOnTx(&g_mock, qfreadNotFoundResponder, NULL);

    uint8_t buf[32];
    uint32_t act = 0;
    RIL_FILE_Err err = RIL_FILE_Read(1, buf, sizeof(buf), &act);

    TEST_ASSERT_EQUAL(RIL_FILE_ERR_NOTFOUND, err);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_qfread_binary_payload_containing_ok_and_nul);
    RUN_TEST(test_qfread_payload_larger_than_line_len);
    RUN_TEST(test_qfread_eof_returns_ok_zero_bytes);
    RUN_TEST(test_qfread_error_maps_to_file_err);
    return UNITY_END();
}
