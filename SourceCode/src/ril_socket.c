#include "ril_socket.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t* pCid;
    int err;
} _QiOpenCtx;

static int32_t ATHandler_QIOPEN(char* line, uint32_t len, void* userData) {
    _QiOpenCtx* ctx = (_QiOpenCtx*) userData;
    int cid = -1, err = -1;
    if (strncmp(line, "+QIOPEN:", 8) == 0) {
        if (sscanf(line, "+QIOPEN: %d,%d", &cid, &err) == 2) {
            if (ctx) {
                ctx->err = err;
                if (err == 0 && ctx->pCid) {
                    *(ctx->pCid) = (uint8_t) cid;
                }
            }
            return (err == 0) ? RIL_ATRSP_SUCCESS : RIL_ATRSP_FAILED;
        }
        return RIL_ATRSP_FAILED;
    }
    if (len == 2u && strncmp(line, "OK", 2) == 0) {
        return RIL_ATRSP_CONTINUE;
    }
    if (strstr(line, "ERROR") != NULL) {
        return RIL_ATRSP_FAILED;
    }

    return RIL_ATRSP_CONTINUE;
}

RIL_SocErrCode RIL_SOC_Open(uint8_t contextId, RIL_SocType type, const char* host,
                            uint16_t remotePort, uint16_t localPort, RIL_SocAccessMode mode,
                            uint8_t* out_connectId) {
    if (host == NULL) {
        return RIL_SOC_ERR_PARAM;
    }
    char cmd[128];
    const char* srv = (type == RIL_SOC_TYPE_TCP            ? "TCP"
                       : type == RIL_SOC_TYPE_UDP          ? "UDP"
                       : type == RIL_SOC_TYPE_TCP_LISTENER ? "TCP LISTENER"
                                                           : "UDP SERVICE");
    snprintf(cmd, sizeof(cmd), "AT+QIOPEN=%u,0,\"%s\",\"%s\",%u,%u,%u", contextId, srv, host,
             remotePort, localPort, mode);
    _QiOpenCtx ctx = {out_connectId, -1};
    RIL_ATSndError res = RIL_SendATCmd(cmd, (uint32_t) strlen(cmd), ATHandler_QIOPEN, &ctx, 60000);
    return (res == RIL_AT_SUCCESS && ctx.err == 0) ? RIL_SOC_SUCCESS : RIL_SOC_ERR_GENERAL;
}

// Close socket
static int32_t ATHandler_QICLOSE(char* line, uint32_t len, void* userData) {
    (void) userData;
    if ((len == 2u && strncmp(line, "OK", 2) == 0) || strstr(line, "+QICLOSE:") != NULL) {
        return RIL_ATRSP_SUCCESS;
    }
    if (strstr(line, "ERROR") != NULL) {
        return RIL_ATRSP_FAILED;
    }
    return RIL_ATRSP_CONTINUE;
}

RIL_SocErrCode RIL_SOC_Close(uint8_t connectId) {
    char cmd[32];
    snprintf(cmd, sizeof(cmd), "AT+QICLOSE=%u", connectId);
    RIL_ATSndError res = RIL_SendATCmd(cmd, (uint32_t) strlen(cmd), ATHandler_QICLOSE, NULL, 10000);
    return (res == RIL_AT_SUCCESS ? RIL_SOC_SUCCESS : RIL_SOC_ERR_GENERAL);
}

// Send data (buffer/direct modes)
static int32_t ATHandler_QISEND(char* line, uint32_t len, void* userData) {
    (void) len;
    (void) userData;
    if (strstr(line, "SEND OK") != NULL) {
        return RIL_ATRSP_SUCCESS;
    }
    if (strstr(line, "SEND FAIL") != NULL || strstr(line, "ERROR") != NULL) {
        return RIL_ATRSP_FAILED;
    }
    return RIL_ATRSP_CONTINUE;
}

RIL_SocErrCode RIL_SOC_Send(uint8_t connectId, const uint8_t* data, uint32_t length,
                            const char* peerIp, uint16_t peerPort) {
    if (data == NULL && length > 0u) {
        return RIL_SOC_ERR_PARAM;
    }
    char cmd[64];
    if (peerIp) {
        snprintf(cmd, sizeof(cmd), "AT+QISEND=%u,%lu,\"%s\",%u", connectId,
                 (unsigned long) length, peerIp, peerPort);
    } else {
        snprintf(cmd, sizeof(cmd), "AT+QISEND=%u,%lu", connectId, (unsigned long) length);
    }
    if (RIL_SendATCmdWithPrompt(cmd, (uint32_t) strlen(cmd), NULL, NULL, 10000) != RIL_AT_SUCCESS) {
        return RIL_SOC_ERR_GENERAL;
    }
    if (RIL_SendBinaryData(data, length, ATHandler_QISEND, NULL, 30000) != RIL_AT_SUCCESS) {
        return RIL_SOC_ERR_GENERAL;
    }
    return RIL_SOC_SUCCESS;
}

// Receive into internal buffer (buffer mode only)
typedef struct {
    uint8_t* buf;
    uint32_t bufLen;
    uint32_t expected;
    uint32_t consumed;
    uint32_t stored;
} _QirdCtx;

static int32_t ATHandler_QIRD(char* line, uint32_t len, void* userData) {
    _QirdCtx* ctx = (_QirdCtx*) userData;

    if (ctx->expected == 0u && len >= 6u && strncmp(line, "+QIRD:", 6) == 0) {
        int rd = 0;
        if (sscanf(line, "+QIRD: %d", &rd) == 1 && rd > 0) {
            ctx->expected = (uint32_t) rd;
            RIL_SetOperationBinary((uint16_t) rd);
        }
        return RIL_ATRSP_CONTINUE;
    }

    if (ctx->expected > 0u && ctx->consumed < ctx->expected) {
        uint32_t rem = ctx->expected - ctx->consumed;
        uint32_t take = (len <= rem) ? len : rem;
        if (ctx->buf != NULL && ctx->stored < ctx->bufLen) {
            uint32_t room = ctx->bufLen - ctx->stored;
            uint32_t copyLen = (take <= room) ? take : room;
            memcpy(ctx->buf + ctx->stored, line, copyLen);
            ctx->stored += copyLen;
        }
        ctx->consumed += take;

        if (len > rem && (len - rem) >= 2u && strncmp(line + len - 2u, "OK", 2) == 0) {
            return RIL_ATRSP_SUCCESS;
        }
        return RIL_ATRSP_CONTINUE;
    }

    if (len >= 2u && strncmp(line + len - 2u, "OK", 2) == 0) {
        return RIL_ATRSP_SUCCESS;
    }
    if (strstr(line, "ERROR") != NULL) {
        return RIL_ATRSP_FAILED;
    }
    return RIL_ATRSP_CONTINUE;
}

RIL_SocErrCode RIL_SOC_Recv(uint8_t connectId, uint8_t* buffer, uint32_t bufferLen,
                            uint32_t* out_len) {
    if (out_len == NULL || (buffer == NULL && bufferLen > 0u)) {
        return RIL_SOC_ERR_PARAM;
    }
    *out_len = 0;

    char cmd[32];
    snprintf(cmd, sizeof(cmd), "AT+QIRD=%u,%lu", connectId, (unsigned long) bufferLen);

    _QirdCtx ctx = {buffer, bufferLen, 0u, 0u, 0u};
    RIL_ATSndError res = RIL_SendATCmd(cmd, (uint32_t) strlen(cmd), ATHandler_QIRD, &ctx, 10000);
    if (res != RIL_AT_SUCCESS) {
        return RIL_SOC_ERR_GENERAL;
    }
    *out_len = ctx.stored;
    return RIL_SOC_SUCCESS;
}

// State query
static int32_t ATHandler_QISTATE(char* line, uint32_t len, void* userData) {
    (void) userData;
    if (strncmp(line, "+QISTATE:", 9) == 0) {
        // Example: +QISTATE: 0,"TCP","10.137.3.138",12345,1,1,1
        int cid = 0, rport = 0, state = 0;
        char type[8] = {0};
        char ip[32] = {0};
        sscanf(line, "+QISTATE: %d,\"%7[^\"]\",\"%31[^\"]\",%d,%*d,%*d,%d", &cid, type, ip,
               &rport, &state);
        RIL_LOG_TRACE("Socket[%d]: %s %s:%d (state=%d)\n", cid, type, ip, rport, state);
        return RIL_ATRSP_CONTINUE;
    }
    if (len == 2u && strncmp(line, "OK", 2) == 0) {
        return RIL_ATRSP_SUCCESS;
    }
    if (strstr(line, "ERROR") != NULL) {
        return RIL_ATRSP_FAILED;
    }
    return RIL_ATRSP_CONTINUE;
}

RIL_SocErrCode RIL_SOC_GetStates(void) {
    RIL_ATSndError res =
        RIL_SendATCmd("AT+QISTATE", strlen("AT+QISTATE"), ATHandler_QISTATE, NULL, 5000);
    return (res == RIL_AT_SUCCESS ? RIL_SOC_SUCCESS : RIL_SOC_ERR_GENERAL);
}
