#include "ril.h"
#include "ril_http.h"
#include "ril_mqtt_client.h"
#include "ril_sms.h"
#include "ril_system.h"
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

static void okResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) tx;
    (void) len;
    (void) ud;
    RIL_Mock_PushRxString(m, "OK\r\n");
}

void test_http_cfg_ssl_uses_single_sslctx_argument(void) {
    RIL_Mock_SetOnTx(&g_mock, okResponder, NULL);

    RIL_HTTPClient cli;
    RIL_HTTP_Init(&cli, 1, 0);
    RIL_Mock_ClearTxLog(&g_mock);

    TEST_ASSERT_EQUAL(RIL_HTTP_OK, RIL_HTTP_CfgSSL(&cli, 2));
    TEST_ASSERT_EQUAL_UINT8(2, cli.sslctx);
    TEST_ASSERT_EQUAL_STRING("AT+QHTTPCFG=\"sslctxid\",2\r\n", RIL_Mock_GetTxLog(&g_mock));
}

static void sysInfoResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) len;
    (void) ud;
    if (strncmp(tx, "AT+CGSN=2\r\n", 11) == 0) {
        RIL_Mock_PushRxString(m, "SN123456\r\nOK\r\n");
    } else if (strncmp(tx, "AT+GSN\r\n", 8) == 0) {
        RIL_Mock_PushRxString(m, "123456789012345\r\nOK\r\n");
    } else if (strncmp(tx, "AT+CGMR\r\n", 9) == 0) {
        RIL_Mock_PushRxString(m, "EC200UCNAA\r\nOK\r\n");
    } else if (strncmp(tx, "AT+GMI\r\n", 8) == 0) {
        RIL_Mock_PushRxString(m, "Quectel\r\nOK\r\n");
    } else if (strncmp(tx, "AT+GMM\r\n", 8) == 0) {
        RIL_Mock_PushRxString(m, "EC200U\r\nOK\r\n");
    } else if (strncmp(tx, "AT+CCID\r\n", 9) == 0) {
        RIL_Mock_PushRxString(m, "8998000000000000001\r\nOK\r\n");
    } else if (strncmp(tx, "AT+SBLVER\r\n", 11) == 0) {
        RIL_Mock_PushRxString(m, "1.0.0\r\nOK\r\n");
    }
}

void test_sys_get_serial_number_exact_length_and_report_bounds(void) {
    RIL_Mock_SetOnTx(&g_mock, sysInfoResponder, NULL);

    char sn[32] = {0};
    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS, RIL_SYS_GetSerialNumber(sn));
    TEST_ASSERT_EQUAL_STRING("SN123456", sn);
    TEST_ASSERT_EQUAL_STRING("AT+CGSN=2\r\n", RIL_Mock_GetTxLog(&g_mock));

    char smallReport[24];
    memset(smallReport, 0xAA, sizeof(smallReport));
    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS, RIL_SYS_GetFullSystemReport(smallReport, 16));
    /* Must not write past byte 15, and must null-terminate */
    TEST_ASSERT_EQUAL_UINT8(0, (uint8_t) smallReport[15]);
    TEST_ASSERT_EQUAL_UINT8(0xAA, (uint8_t) smallReport[16]);
}

static void smsResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) len;
    (void) ud;
    if (strncmp(tx, "AT+CMGF=0\r\n", 11) == 0) {
        RIL_Mock_PushRxString(m, "OK\r\n");
    } else if (strncmp(tx, "AT+CMGS=", 8) == 0) {
        RIL_Mock_PushRxString(m, "\r\n>");
    } else if (strchr(tx, 0x1A) != NULL) {
        RIL_Mock_PushRxString(m, "+CMGS: 42\r\nOK\r\n");
    }
}

void test_sms_send_text_heap_free(void) {
    RIL_Mock_SetOnTx(&g_mock, smsResponder, NULL);

    uint32_t msgRef = 0;
    const char* num = "+989121234567";
    const char* msg = "Hello RIL";
    int32_t res = RIL_SMS_SendSMS_Text((char*) num, (uint8_t) strlen(num), LIB_SMS_CHARSET_GSM,
                                       (uint8_t*) msg, (uint32_t) strlen(msg), &msgRef);

    TEST_ASSERT_EQUAL(RIL_AT_SUCCESS, res);
    TEST_ASSERT_EQUAL_UINT32(42, msgRef);
}

static void mqttResponder(const char* tx, uint32_t len, RIL_MockTransport* m, void* ud) {
    (void) len;
    (void) ud;
    if (strncmp(tx, "AT+QMTRECV=0,0\r\n", 16) == 0) {
        RIL_Mock_PushRxString(m, "+QMTRECV: 0,0,\"cmd/topic\",4,\"ABCD\"\r\n\r\nOK\r\n");
    } else if (strncmp(tx, "AT+QMTPUBEX=", 12) == 0) {
        RIL_Mock_PushRxString(m, "\r\n>");
    } else if (strncmp(tx, "PING", 4) == 0) {
        RIL_Mock_PushRxString(m, "OK\r\n+QMTPUBEX: 0,1,0\r\n");
    } else if (strncmp(tx, "AT+QMTDISC=0\r\n", 14) == 0) {
        RIL_Mock_PushRxString(m, "+QMTDISC: 0,-1\r\n");
    } else if (strncmp(tx, "AT+QMTCLOSE=0\r\n", 15) == 0) {
        RIL_Mock_PushRxString(m, "+QMTCLOSE: 0,0\r\n");
    }
}

void test_mqtt_read_consumes_ok_then_publish_and_close_recovers(void) {
    RIL_Mock_SetOnTx(&g_mock, mqttResponder, NULL);

    char topic[64] = {0};
    uint8_t buf[32] = {0};
    uint16_t bufLen = sizeof(buf);
    TEST_ASSERT_EQUAL(RIL_MQTT_ERR_OK,
                      RIL_MQTT_ReadMessage(0, 0, topic, sizeof(topic), buf, &bufLen));
    TEST_ASSERT_EQUAL_STRING("cmd/topic", topic);
    TEST_ASSERT_EQUAL_UINT16(4, bufLen);
    TEST_ASSERT_EQUAL_MEMORY("ABCD", buf, 4);
    /* Trailing OK must already have been consumed from the RX stream */
    TEST_ASSERT_EQUAL_UINT32(0, g_mock.transport.available(g_mock.transport.ctx));

    RIL_MQTTClient cli;
    TEST_ASSERT_EQUAL(RIL_MQTT_ERR_OK,
                      RIL_MQTT_InitClient(&cli, "cid", "u", "p", 60, false));
    cli.isConnected = true;
    const uint8_t pub[4] = {'P', 'I', 'N', 'G'};
    TEST_ASSERT_EQUAL(RIL_MQTT_ERR_OK,
                      RIL_MQTT_Publish(&cli, 1, "tel/topic", pub, 4, QOS_1, false));

    /* Even if AT+QMTDISC fails (+QMTDISC: 0,-1), RIL_MQTT_Close must still send AT+QMTCLOSE=0 */
    RIL_Mock_ClearTxLog(&g_mock);
    TEST_ASSERT_EQUAL(RIL_MQTT_ERR_OK, RIL_MQTT_Close(&cli));
    TEST_ASSERT_NOT_NULL(strstr(RIL_Mock_GetTxLog(&g_mock), "AT+QMTCLOSE=0\r\n"));
    TEST_ASSERT_FALSE(cli.isConnected);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_http_cfg_ssl_uses_single_sslctx_argument);
    RUN_TEST(test_sys_get_serial_number_exact_length_and_report_bounds);
    RUN_TEST(test_sms_send_text_heap_free);
    RUN_TEST(test_mqtt_read_consumes_ok_then_publish_and_close_recovers);
    return UNITY_END();
}
