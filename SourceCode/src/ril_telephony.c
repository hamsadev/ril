#include <stdio.h>
#include <string.h>
#include "ril_telephony.h"
#include "ril.h"
#include "ril_util.h"
#include <stdint.h>

static int32_t Telephony_Dial_AT_handler(char* line, uint32_t len, void* userdata) {
    Enum_CallState* state = (Enum_CallState*) userdata;

    if (len == 11u && strncmp(line, "NO DIALTONE", 11) == 0) {
        if (state != NULL) {
            *state = CALL_STATE_NO_DIALTONE;
        }
        return RIL_ATRSP_SUCCESS;
    }

    if (len == 4u && strncmp(line, "BUSY", 4) == 0) {
        if (state != NULL) {
            *state = CALL_STATE_BUSY;
        }
        return RIL_ATRSP_SUCCESS;
    }

    if (len == 10u && strncmp(line, "NO CARRIER", 10) == 0) {
        if (state != NULL) {
            *state = CALL_STATE_NO_CARRIER;
        }
        return RIL_ATRSP_SUCCESS;
    }

    if (len == 2u && strncmp(line, "OK", 2) == 0) {
        if (state != NULL) {
            *state = CALL_STATE_OK;
        }
        return RIL_ATRSP_SUCCESS;
    }

    return RIL_ATRSP_CONTINUE; // continue wait
}

RIL_ATSndError RIL_Telephony_Dial(uint8_t type, char* phoneNumber, Enum_CallState* result) {
    (void) type;
    char strAT[40];
    if (NULL == phoneNumber) {
        return RIL_AT_INVALID_PARAM;
    }
    memset(strAT, 0x0, sizeof(strAT));
    snprintf(strAT, sizeof(strAT), "ATD%s;", phoneNumber);
    return RIL_SendATCmd(strAT, strlen(strAT), Telephony_Dial_AT_handler, (void*) result, 0);
}

static int32_t Telephony_Answer_AT_handler(char* line, uint32_t len, void* userdata) {
    int32_t* state = (int32_t*) userdata;
    if (len == 2u && strncmp(line, "OK", 2) == 0) {
        if (state != NULL) {
            *state = CALL_STATE_OK;
        }
        return RIL_ATRSP_SUCCESS;
    }

    if (len == 10u && strncmp(line, "NO CARRIER", 10) == 0) {
        if (state != NULL) {
            *state = CALL_STATE_NO_CARRIER;
        }
        return RIL_ATRSP_SUCCESS;
    }

    return RIL_ATRSP_CONTINUE; // continue wait
}

RIL_ATSndError RIL_Telephony_Answer(int32_t* result) {
    return RIL_SendATCmd("ATA", 3, Telephony_Answer_AT_handler, result, 0);
}

RIL_ATSndError RIL_Telephony_Hangup(void) {
    return RIL_SendATCmd("ATH", 3, NULL, NULL, 0);
}
