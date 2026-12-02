#include "ril.h"
#include "ril_transport_mock.h"
#include "unity.h"
#include <stdio.h>
#include <string.h>

#define MAX_CAPTURED_URCS 64

static RIL_MockTransport g_mock;
static RIL_URCInfo g_urcs[MAX_CAPTURED_URCS];
static int g_urcCount;
static int g_powerRestartCount;
static RIL_ATSndError g_initResult;
static bool g_initCbCalled;
static bool g_sendAtInUrcCb;
static RIL_ATSndError g_nestedAtErr;

static int32_t okCb(char* line, uint32_t len, void* ud);

static void onUrc(RIL_URCInfo* info) {
    if (g_urcCount < MAX_CAPTURED_URCS) {
        g_urcs[g_urcCount++] = *info;
    }
    if (g_sendAtInUrcCb && info->urcType == URC_CMTI) {
        g_sendAtInUrcCb = false;
        g_nestedAtErr = RIL_SendATCmd(RIL_STR("AT"), okCb, NULL, 500);
    }
}

static void onPower(RIL_PowerCommand cmd) {
    if (cmd == RIL_POWER_COMMAND_RESTART) {
        g_powerRestartCount++;
    }
}

static void onInitResult(RIL_ATSndError res) {
    g_initCbCalled = true;
    g_initResult = res;
}

static void initWithBootNoiseResponder(const char* tx, uint32_t len, RIL_MockTransport* m,
                                       void* ud) {
    (void) len;
    (void) ud;
    if (strncmp(tx, "AT\r\n", 4) == 0) {
        /* Boot URCs arriving during initialization must be ignored */
        RIL_Mock_PushRxString(m, "+CPIN: READY\r\n");
        RIL_Mock_PushRxString(m, "OK\r\n");
    } else if (strstr(tx, "AT") != NULL) {
        RIL_Mock_PushRxString(m, "OK\r\n");
    }
}

void setUp(void) {
    RIL_resetContext();
    RIL_Mock_Init(&g_mock);
    g_mock.autoEcho = true;
    memset(g_urcs, 0, sizeof(g_urcs));
    g_urcCount = 0;
    g_powerRestartCount = 0;
    g_initResult = RIL_AT_UNINITIALIZED;
    g_initCbCalled = false;
    g_sendAtInUrcCb = false;
    g_nestedAtErr = RIL_AT_UNINITIALIZED;
}

void tearDown(void) {
    RIL_resetContext();
}

static void initStandard(void) {
    RIL_Mock_SetOnTx(&g_mock, initWithBootNoiseResponder, NULL);
    TEST_ASSERT_EQUAL(
        RIL_AT_SUCCESS,
        RIL_initializeWithTransport(&g_mock.transport, onUrc, onPower, onInitResult));
    RIL_Mock_SetOnTx(&g_mock, NULL, NULL);
    RIL_Mock_ClearTxLog(&g_mock);
}

void test_init_suppresses_boot_urcs_and_restarts_once(void) {
    initStandard();

    TEST_ASSERT_TRUE(g_initCbCalled);
    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS, g_initResult);
    TEST_ASSERT_EQUAL(1, g_powerRestartCount);

    /* Boot URC sent during init must NOT be queued or dispatched */
    RIL_ServiceRoutine();
    TEST_ASSERT_EQUAL(0, g_urcCount);
}

static void alwaysOnInitResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) len;
    int* atCount = (int*) ud;
    if (strncmp(tx, "AT\r\n", 4) == 0) {
        (*atCount)++;
        RIL_Mock_PushRxString(m, "OK\r\n");
    } else if (strstr(tx, "AT") != NULL) {
        RIL_Mock_PushRxString(m, "OK\r\n");
    }
}

void test_init_without_power_cb_skips_restart_and_delay(void) {
    int atCount = 0;
    RIL_Mock_SetOnTx(&g_mock, alwaysOnInitResponder, &atCount);

    TEST_ASSERT_EQUAL(
        RIL_AT_SUCCESS,
        RIL_initializeWithTransport(&g_mock.transport, onUrc, NULL, onInitResult));

    TEST_ASSERT_TRUE(g_initCbCalled);
    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS, g_initResult);
    TEST_ASSERT_EQUAL(1, atCount);
    TEST_ASSERT_EQUAL(0u, g_mock.tickMs);

    /* Post-init URCs must be enabled immediately (urcReady == 1) */
    RIL_Mock_SetOnTx(&g_mock, NULL, NULL);
    RIL_Mock_PushRxString(&g_mock, "+CREG: 1\r\n");
    RIL_ServiceRoutine();
    TEST_ASSERT_EQUAL(1, g_urcCount);
    TEST_ASSERT_EQUAL(URC_CREG, g_urcs[0].urcType);
}

typedef struct {
    int atCalls;
} LateBootState;

static void lateBootAlwaysOnResponder(const char* tx, uint32_t len, RIL_MockTransport* m,
                                      void* ud) {
    (void) len;
    LateBootState* st = (LateBootState*) ud;
    if (strncmp(tx, "AT\r\n", 4) == 0) {
        st->atCalls++;
        if (st->atCalls > RIL_INIT_RETRY) {
            RIL_Mock_PushRxString(m, "OK\r\n");
        }
    } else if (strstr(tx, "AT") != NULL) {
        RIL_Mock_PushRxString(m, "OK\r\n");
    }
}

void test_init_without_power_cb_retries_until_modem_ready(void) {
    LateBootState st = {0};
    RIL_Mock_SetOnTx(&g_mock, lateBootAlwaysOnResponder, &st);

    TEST_ASSERT_EQUAL(
        RIL_AT_SUCCESS,
        RIL_initializeWithTransport(&g_mock.transport, onUrc, NULL, onInitResult));
    TEST_ASSERT_EQUAL(RIL_INIT_RETRY + 1, st.atCalls);
    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS, g_initResult);
}

static void urcDuringAtResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) len;
    (void) ud;
    if (strncmp(tx, "AT+CSQ\r\n", 8) == 0) {
        /* Inject one URC BEFORE echo, and one URC DURING response continuation */
        m->autoEcho = false;
        RIL_Mock_PushRxString(m, "+CMTI: \"SM\",7\r\n");
        RIL_Mock_PushRxString(m, "AT+CSQ\r\n");
        RIL_Mock_PushRxString(m, "+QIND: \"csq\",18,99\r\n");
        RIL_Mock_PushRxString(m, "+CSQ: 18,99\r\n");
        RIL_Mock_PushRxString(m, "OK\r\n");
    }
}

static int32_t csqRspCb(char* line, uint32_t len, void* ud) {
    int* rssi = (int*) ud;
    if (len == 2 && strncmp(line, "OK", 2) == 0) {
        return RIL_ATRSP_SUCCESS;
    }
    if (strncmp(line, "+CSQ:", 5) == 0) {
        sscanf(line, "+CSQ: %d", rssi);
    }
    return RIL_ATRSP_CONTINUE;
}

void test_at_time_urcs_are_queued_and_drained_by_service_routine(void) {
    initStandard();

    g_mock.autoEcho = false;
    RIL_Mock_SetOnTx(&g_mock, urcDuringAtResponder, NULL);

    int rssi = -1;
    RIL_ATSndError err = RIL_SendATCmd(RIL_STR("AT+CSQ"), csqRspCb, &rssi, 1000);
    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS, err);
    TEST_ASSERT_EQUAL(18, rssi);

    /* Neither URC should have fired synchronously inside RIL_SendATCmd */
    TEST_ASSERT_EQUAL(0, g_urcCount);

    /* Draining in RIL_ServiceRoutine should deliver both URCs in order */
    RIL_ServiceRoutine();
    TEST_ASSERT_EQUAL(2, g_urcCount);
    TEST_ASSERT_EQUAL(URC_CMTI, g_urcs[0].urcType);
    TEST_ASSERT_EQUAL_STRING("7", g_urcs[0].params[1].str);
    TEST_ASSERT_EQUAL(URC_QIND_CSQ, g_urcs[1].urcType);
    TEST_ASSERT_EQUAL_STRING("18", g_urcs[1].params[1].str);
}

static void errorCodeResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) tx;
    (void) len;
    (void) ud;
    RIL_Mock_PushRxString(m, "+CME ERROR: 405\r\n");
}

void test_cme_error_sets_error_code(void) {
    initStandard();
    RIL_Mock_SetOnTx(&g_mock, errorCodeResponder, NULL);

    RIL_ATSndError err = RIL_SendATCmd(RIL_STR("AT+QFOPEN=\"missing\""), NULL, NULL, 1000);
    TEST_ASSERT_EQUAL(RIL_AT_FAILED, err);
    TEST_ASSERT_EQUAL(405, RIL_AT_GetErrCode());
}

void test_at_timeout_returns_timeout(void) {
    initStandard();
    /* No responder -> modem stays silent */
    RIL_ATSndError err = RIL_SendATCmd(RIL_STR("AT+CREG?"), NULL, NULL, 50);
    TEST_ASSERT_EQUAL(RIL_AT_TIMEOUT, err);
}

static void promptResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) tx;
    (void) len;
    (void) ud;
    RIL_Mock_PushRxString(m, "\r\n>");
}

static int32_t okCb(char* line, uint32_t len, void* ud) {
    (void) ud;
    return (len == 2 && strncmp(line, "OK", 2) == 0) ? RIL_ATRSP_SUCCESS : RIL_ATRSP_CONTINUE;
}

static void binaryAckResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) tx;
    (void) len;
    (void) ud;
    RIL_Mock_PushRxString(m, "OK\r\n");
}

void test_prompt_and_binary_send_flow(void) {
    initStandard();

    RIL_Mock_SetOnTx(&g_mock, promptResponder, NULL);
    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS,
                      RIL_SendATCmdWithPrompt(RIL_STR("AT+QISEND=0,5"), NULL, NULL, 500));

    g_mock.autoEcho = false;
    RIL_Mock_SetOnTx(&g_mock, binaryAckResponder, NULL);
    const uint8_t payload[5] = {'H', 'E', 'L', 'L', 'O'};
    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS, RIL_SendBinaryData(payload, 5, okCb, NULL, 500));
}

void test_ate0_no_echo_ok_succeeds(void) {
    initStandard();
    g_mock.autoEcho = false;
    RIL_Mock_SetOnTx(&g_mock, binaryAckResponder, NULL);

    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS, RIL_SendATCmd(RIL_STR("AT"), okCb, NULL, 500));
}

static void manyShortUrcsResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) len;
    (void) ud;
    if (strncmp(tx, "AT+CSQ\r\n", 8) == 0) {
        for (int i = 0; i < 20; i++) {
            char buf[32];
            snprintf(buf, sizeof(buf), "+CREG: %d\r\n", i);
            RIL_Mock_PushRxString(m, buf);
        }
        RIL_Mock_PushRxString(m, "+CSQ: 22,99\r\nOK\r\n");
    }
}

void test_many_short_urcs_fit_in_byte_ring(void) {
    initStandard();
    RIL_Mock_SetOnTx(&g_mock, manyShortUrcsResponder, NULL);

    int rssi = -1;
    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS, RIL_SendATCmd(RIL_STR("AT+CSQ"), csqRspCb, &rssi, 1000));
    TEST_ASSERT_EQUAL(22, rssi);
    TEST_ASSERT_EQUAL(0, g_urcCount);

    RIL_ServiceRoutine();
    TEST_ASSERT_EQUAL(20, g_urcCount);
    for (int i = 0; i < 20; i++) {
        char expected[8];
        snprintf(expected, sizeof(expected), "%d", i);
        TEST_ASSERT_EQUAL(URC_CREG, g_urcs[i].urcType);
        TEST_ASSERT_EQUAL_STRING(expected, g_urcs[i].params[0].str);
    }
}

typedef struct {
    int phase;
} WrapTestState;

static void pushLongUrc(RIL_MockTransport* m, const char* tag, int totalParamLen) {
    char line[256];
    int n = snprintf(line, sizeof(line), "+QMTRECV: %s,", tag);
    for (int i = 0; i < totalParamLen && n < (int) sizeof(line) - 4; i++) {
        line[n++] = (char) ('A' + (i % 26));
    }
    line[n++] = '\r';
    line[n++] = '\n';
    line[n] = '\0';
    RIL_Mock_PushRxString(m, line);
}

static void wrapAroundResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) tx;
    (void) len;
    WrapTestState* st = (WrapTestState*) ud;
    if (st->phase == 0) {
        /* 5 * (2 + 190) = 960 bytes -> advances head & tail to 960 after drain */
        for (int i = 0; i < 5; i++) {
            char tag[8];
            snprintf(tag, sizeof(tag), "P%d", i);
            pushLongUrc(m, tag, 190 - (int) strlen("+QMTRECV: P0,"));
        }
        RIL_Mock_PushRxString(m, "OK\r\n");
    } else {
        /* 6 * (2 + 150) = 912 bytes (first entry wraps across 1024 boundary),
           then 7th entry (2 + 120 = 122 bytes) exceeds 1024 - 912 = 112 free bytes -> dropped */
        for (int i = 0; i < 6; i++) {
            char tag[8];
            snprintf(tag, sizeof(tag), "W%d", i);
            pushLongUrc(m, tag, 150 - (int) strlen("+QMTRECV: W0,"));
        }
        pushLongUrc(m, "DROP", 120 - (int) strlen("+QMTRECV: DROP,"));
        RIL_Mock_PushRxString(m, "OK\r\n");
    }
}

void test_urc_ring_wrap_around_and_clean_drop(void) {
    initStandard();
    WrapTestState st = {0};
    RIL_Mock_SetOnTx(&g_mock, wrapAroundResponder, &st);

    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS, RIL_SendATCmd(RIL_STR("AT"), okCb, NULL, 1000));
    RIL_ServiceRoutine();
    TEST_ASSERT_EQUAL(5, g_urcCount);

    g_urcCount = 0;
    st.phase = 1;
    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS, RIL_SendATCmd(RIL_STR("AT"), okCb, NULL, 1000));
    RIL_ServiceRoutine();

    /* Only the 6 fitting URCs must be delivered; the 7th overflowing URC is dropped cleanly */
    TEST_ASSERT_EQUAL(6, g_urcCount);
    for (int i = 0; i < 6; i++) {
        char expectedTag[8];
        snprintf(expectedTag, sizeof(expectedTag), "W%d", i);
        TEST_ASSERT_EQUAL(URC_QMTRECV, g_urcs[i].urcType);
        TEST_ASSERT_EQUAL_STRING(expectedTag, g_urcs[i].params[0].str);
        TEST_ASSERT_EQUAL(RIL_PARAM_MAX_LEN - 1, g_urcs[i].params[1].len);
    }
}

static void nestedAtResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) len;
    (void) ud;
    if (strncmp(tx, "AT+CSQ\r\n", 8) == 0) {
        RIL_Mock_PushRxString(m, "+CMTI: \"SM\",9\r\n+CSQ: 15,99\r\nOK\r\n");
    } else if (strncmp(tx, "AT\r\n", 4) == 0) {
        RIL_Mock_PushRxString(m, "+CREG: 1\r\nOK\r\n");
    }
}

void test_urc_callback_can_send_at_command_safely(void) {
    initStandard();
    g_sendAtInUrcCb = true;
    RIL_Mock_SetOnTx(&g_mock, nestedAtResponder, NULL);

    int rssi = -1;
    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS, RIL_SendATCmd(RIL_STR("AT+CSQ"), csqRspCb, &rssi, 1000));
    TEST_ASSERT_EQUAL(15, rssi);

    RIL_ServiceRoutine();
    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS, g_nestedAtErr);
    TEST_ASSERT_EQUAL(2, g_urcCount);
    TEST_ASSERT_EQUAL(URC_CMTI, g_urcs[0].urcType);
    TEST_ASSERT_EQUAL_STRING("9", g_urcs[0].params[1].str);
    TEST_ASSERT_EQUAL(URC_CREG, g_urcs[1].urcType);
    TEST_ASSERT_EQUAL_STRING("1", g_urcs[1].params[0].str);
}

static void leftoverOkOnlyResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) tx;
    (void) len;
    (void) ud;
    RIL_Mock_PushRxString(m, "OK\r\n+QMTSTAT: 0,0\r\n");
}

void test_wait_for_prompt_does_not_succeed_on_leftover_ok(void) {
    initStandard();
    RIL_Mock_SetOnTx(&g_mock, leftoverOkOnlyResponder, NULL);

    /* Without '>', leftover OK must not be mistaken for prompt success */
    TEST_ASSERT_EQUAL(
        RIL_AT_TIMEOUT,
        RIL_SendATCmdWithPrompt(RIL_STR("AT+QMTPUBEX=0,1,1,0,\"t\",5"), NULL, NULL, 50));

    /* +QMTSTAT URC seen while waiting for prompt must still be queued */
    g_urcCount = 0;
    RIL_ServiceRoutine();
    TEST_ASSERT_EQUAL(1, g_urcCount);
    TEST_ASSERT_EQUAL(URC_QMTSTAT, g_urcs[0].urcType);
}

static void atomicPromptBinaryResponder(const char* tx, uint32_t len, RIL_MockTransport* m,
                                        void* ud) {
    (void) len;
    (void) ud;
    if (strncmp(tx, "AT+QMTPUBEX=", 12) == 0) {
        RIL_Mock_PushRxString(m, "\r\n>");
    } else if (strncmp(tx, "HELLO", 5) == 0) {
        RIL_Mock_PushRxString(m, "OK\r\n+QMTPUBEX: 0,1,0\r\n");
    }
}

static int32_t qmtpubexCb(char* line, uint32_t len, void* ud) {
    (void) len;
    int* res = (int*) ud;
    if (strncmp(line, "+QMTPUBEX:", 10) == 0) {
        *res = 0;
        return RIL_ATRSP_SUCCESS;
    }
    return RIL_ATRSP_CONTINUE;
}

void test_send_at_cmd_with_binary_data_atomic_flow(void) {
    initStandard();
    RIL_Mock_SetOnTx(&g_mock, atomicPromptBinaryResponder, NULL);

    const uint8_t payload[5] = {'H', 'E', 'L', 'L', 'O'};
    int res = -1;
    TEST_ASSERT_EQUAL(
        RIL_AT_SUCCESS,
        RIL_SendATCmdWithBinaryData(RIL_STR("AT+QMTPUBEX=0,1,1,0,\"t\",5"), payload, 5,
                                    qmtpubexCb, &res, 500, 500));
    TEST_ASSERT_EQUAL(0, res);
}

static void promptErrorResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) tx;
    (void) len;
    (void) ud;
    RIL_Mock_PushRxString(m, "ERROR\r\n");
}

void test_wait_for_prompt_aborts_on_error(void) {
    initStandard();
    RIL_Mock_SetOnTx(&g_mock, promptErrorResponder, NULL);
    TEST_ASSERT_EQUAL(RIL_AT_FAILED,
                      RIL_SendATCmdWithPrompt(RIL_STR("AT+QMTPUBEX=0,1,1,0,\"t\",5"), NULL, NULL, 500));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_init_suppresses_boot_urcs_and_restarts_once);
    RUN_TEST(test_init_without_power_cb_skips_restart_and_delay);
    RUN_TEST(test_init_without_power_cb_retries_until_modem_ready);
    RUN_TEST(test_at_time_urcs_are_queued_and_drained_by_service_routine);
    RUN_TEST(test_cme_error_sets_error_code);
    RUN_TEST(test_at_timeout_returns_timeout);
    RUN_TEST(test_prompt_and_binary_send_flow);
    RUN_TEST(test_ate0_no_echo_ok_succeeds);
    RUN_TEST(test_many_short_urcs_fit_in_byte_ring);
    RUN_TEST(test_urc_ring_wrap_around_and_clean_drop);
    RUN_TEST(test_urc_callback_can_send_at_command_safely);
    RUN_TEST(test_wait_for_prompt_does_not_succeed_on_leftover_ok);
    RUN_TEST(test_send_at_cmd_with_binary_data_atomic_flow);
    RUN_TEST(test_wait_for_prompt_aborts_on_error);
    return UNITY_END();
}
