#include "ril.h"
#include "ril_transport_mock.h"
#include "unity.h"
#include <string.h>

static RIL_MockTransport g_mock;
static RIL_URCInfo g_lastUrc;
static int g_urcCount;

static void onUrc(RIL_URCInfo* info) {
    g_lastUrc = *info;
    g_urcCount++;
}

static void initMockResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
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
    memset(&g_lastUrc, 0, sizeof(g_lastUrc));
    g_urcCount = 0;

    RIL_Mock_SetOnTx(&g_mock, initMockResponder, NULL);
    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS,
                      RIL_initializeWithTransport(&g_mock.transport, onUrc, NULL, NULL));
    RIL_Mock_SetOnTx(&g_mock, NULL, NULL);
    RIL_Mock_ClearTxLog(&g_mock);
}

void tearDown(void) {
    RIL_resetContext();
}

void test_parse_cmti_quoted_and_whitespace_params(void) {
    RIL_Mock_PushRxString(&g_mock, "+CMTI: \"SM\", 3\r\n");
    RIL_ServiceRoutine();

    TEST_ASSERT_EQUAL(1, g_urcCount);
    TEST_ASSERT_EQUAL(URC_CMTI, g_lastUrc.urcType);
    TEST_ASSERT_EQUAL(2, g_lastUrc.paramCount);
    TEST_ASSERT_EQUAL_STRING("SM", g_lastUrc.params[0].str);
    TEST_ASSERT_EQUAL(2, g_lastUrc.params[0].len);
    TEST_ASSERT_EQUAL_STRING("3", g_lastUrc.params[1].str);
    TEST_ASSERT_EQUAL(1, g_lastUrc.params[1].len);
}

void test_parse_creg_multiple_params(void) {
    RIL_Mock_PushRxString(&g_mock, "+CREG: 1,\"1A2B\",\"003C\",7\r\n");
    RIL_ServiceRoutine();

    TEST_ASSERT_EQUAL(1, g_urcCount);
    TEST_ASSERT_EQUAL(URC_CREG, g_lastUrc.urcType);
    TEST_ASSERT_EQUAL(4, g_lastUrc.paramCount);
    TEST_ASSERT_EQUAL_STRING("1", g_lastUrc.params[0].str);
    TEST_ASSERT_EQUAL_STRING("1A2B", g_lastUrc.params[1].str);
    TEST_ASSERT_EQUAL_STRING("003C", g_lastUrc.params[2].str);
    TEST_ASSERT_EQUAL_STRING("7", g_lastUrc.params[3].str);
}

void test_parse_qind_csq_leftmost_match(void) {
    RIL_Mock_PushRxString(&g_mock, "+QIND: \"csq\",20,99\r\n");
    RIL_ServiceRoutine();

    TEST_ASSERT_EQUAL(1, g_urcCount);
    TEST_ASSERT_EQUAL(URC_QIND_CSQ, g_lastUrc.urcType);
    TEST_ASSERT_EQUAL(3, g_lastUrc.paramCount);
    TEST_ASSERT_EQUAL_STRING("csq", g_lastUrc.params[0].str);
    TEST_ASSERT_EQUAL_STRING("20", g_lastUrc.params[1].str);
    TEST_ASSERT_EQUAL_STRING("99", g_lastUrc.params[2].str);
}

void test_parse_param_truncation_and_max_params(void) {
    char longUrc[256];
    memset(longUrc, 0, sizeof(longUrc));
    strcpy(longUrc, "+QMTRECV: 0,1,\"");
    for (int i = 0; i < 80; i++) {
        strcat(longUrc, "A");
    }
    strcat(longUrc, "\",1,2,3,4,5,6,7\r\n");

    RIL_Mock_PushRxString(&g_mock, longUrc);
    RIL_ServiceRoutine();

    TEST_ASSERT_EQUAL(1, g_urcCount);
    TEST_ASSERT_EQUAL(URC_QMTRECV, g_lastUrc.urcType);
    TEST_ASSERT_EQUAL(MAX_URC_PARAMS, g_lastUrc.paramCount);
    TEST_ASSERT_EQUAL(RIL_PARAM_MAX_LEN - 1, g_lastUrc.params[2].len);
}

void test_non_urc_lines_are_ignored(void) {
    RIL_Mock_PushRxString(&g_mock, "OK\r\n");
    RIL_ServiceRoutine();
    RIL_Mock_PushRxString(&g_mock, "AT+CSQ\r\n");
    RIL_ServiceRoutine();

    TEST_ASSERT_EQUAL(0, g_urcCount);
}

void test_parse_inplace_edge_cases(void) {
    /* Empty quoted param, tabs/spaces around tokens, empty leading param */
    RIL_Mock_PushRxString(&g_mock, "+CREG:   1 ,\t \"1A2B\"\t , \"\"  \r\n");
    RIL_ServiceRoutine();

    TEST_ASSERT_EQUAL(1, g_urcCount);
    TEST_ASSERT_EQUAL(URC_CREG, g_lastUrc.urcType);
    TEST_ASSERT_EQUAL(3, g_lastUrc.paramCount);
    TEST_ASSERT_EQUAL_STRING("1", g_lastUrc.params[0].str);
    TEST_ASSERT_EQUAL_STRING("1A2B", g_lastUrc.params[1].str);
    TEST_ASSERT_EQUAL_STRING("", g_lastUrc.params[2].str);
    TEST_ASSERT_EQUAL(0, g_lastUrc.params[2].len);

    /* Empty first parameter before comma and trailing comma */
    RIL_Mock_PushRxString(&g_mock, "+CMTI: , 5,\r\n");
    RIL_ServiceRoutine();

    TEST_ASSERT_EQUAL(2, g_urcCount);
    TEST_ASSERT_EQUAL(URC_CMTI, g_lastUrc.urcType);
    TEST_ASSERT_EQUAL(2, g_lastUrc.paramCount);
    TEST_ASSERT_EQUAL_STRING("", g_lastUrc.params[0].str);
    TEST_ASSERT_EQUAL_STRING("5", g_lastUrc.params[1].str);

    /* URC without colon */
    RIL_Mock_PushRxString(&g_mock, "+CPIN\r\n");
    RIL_ServiceRoutine();

    TEST_ASSERT_EQUAL(3, g_urcCount);
    TEST_ASSERT_EQUAL(URC_CPIN, g_lastUrc.urcType);
    TEST_ASSERT_EQUAL(0, g_lastUrc.paramCount);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_parse_cmti_quoted_and_whitespace_params);
    RUN_TEST(test_parse_creg_multiple_params);
    RUN_TEST(test_parse_qind_csq_leftmost_match);
    RUN_TEST(test_parse_param_truncation_and_max_params);
    RUN_TEST(test_non_urc_lines_are_ignored);
    RUN_TEST(test_parse_inplace_edge_cases);
    return UNITY_END();
}
