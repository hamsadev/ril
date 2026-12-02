#include "ril_system.h"
#include "ril.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int32_t capacity;
    int32_t voltage;
} ST_SysPower;

static int32_t ATResponse_Handler(char* line, uint32_t len, void* param);
static int32_t Power_ATResponse_Hanlder(char* line, uint32_t len, void* param);
static int32_t PowerOff_ATResponse_Handler(char* line, uint32_t len, void* param);

RIL_ATSndError RIL_SYS_GetIMEI(char* imei) {
    if (imei == NULL)
        return RIL_AT_INVALID_PARAM;
    return RIL_SendATCmd("AT+GSN", 6, ATResponse_Handler, (void*)imei, 0);
}

RIL_ATSndError RIL_SYS_GetFirmwareVersion(char* firmware) {
    if (firmware == NULL)
        return RIL_AT_INVALID_PARAM;
    return RIL_SendATCmd("AT+CGMR", 7, ATResponse_Handler, (void*)firmware, 0);
}

RIL_ATSndError RIL_SYS_GetManufacturer(char* manufacturer) {
    if (manufacturer == NULL)
        return RIL_AT_INVALID_PARAM;
    return RIL_SendATCmd("AT+GMI", 6, ATResponse_Handler, (void*)manufacturer, 0);
}

RIL_ATSndError RIL_SYS_GetModel(char* model) {
    if (model == NULL)
        return RIL_AT_INVALID_PARAM;
    return RIL_SendATCmd("AT+GMM", 6, ATResponse_Handler, (void*)model, 0);
}

RIL_ATSndError RIL_SYS_GetSerialNumber(char* serial) {
    if (serial == NULL)
        return RIL_AT_INVALID_PARAM;
    return RIL_SendATCmd(RIL_STR("AT+CGSN=2"), ATResponse_Handler, (void*) serial, 0);
}

RIL_ATSndError RIL_SYS_GetCCID(char* ccid) {
    if (ccid == NULL)
        return RIL_AT_INVALID_PARAM;
    return RIL_SendATCmd("AT+CCID", 7, ATResponse_Handler, (void*)ccid, 0);
}

RIL_ATSndError RIL_SYS_GetCoreVersion(char* coreVersion) {
    if (coreVersion == NULL)
        return RIL_AT_INVALID_PARAM;
    return RIL_SendATCmd("AT+SBLVER", 9, ATResponse_Handler, (void*)coreVersion, 0);
}


RIL_ATSndError RIL_SYS_PowerOff(RIL_SYS_PowerOffMode mode) {
    if (mode != RIL_SYS_POWER_OFF_MODE_NORMAL && mode != RIL_SYS_POWER_OFF_MODE_IMMEDIATE)
        return RIL_AT_INVALID_PARAM;

    char cmd[12];
    uint8_t len = snprintf(cmd, sizeof(cmd), "AT+QPOWD=%d", mode);
    return RIL_SendATCmd(cmd, len, PowerOff_ATResponse_Handler, NULL, 500);
}

/**
 * @brief Retrieves all system details in a single formatted report.
 */
RIL_ATSndError RIL_SYS_GetFullSystemReport(char* report, uint32_t reportSize) {
    if (report == NULL || reportSize == 0)
        return RIL_AT_INVALID_PARAM;

    static const struct {
        const char* label;
        RIL_ATSndError (*getter)(char*);
    } items[] = {
        {"IMEI", RIL_SYS_GetIMEI},
        {"Firmware Version", RIL_SYS_GetFirmwareVersion},
        {"Manufacturer", RIL_SYS_GetManufacturer},
        {"Model", RIL_SYS_GetModel},
        {"Serial Number", RIL_SYS_GetSerialNumber},
        {"SIM CCID", RIL_SYS_GetCCID},
        {"Core Version", RIL_SYS_GetCoreVersion},
    };

    uint32_t pos = 0;
    int n = snprintf(report, reportSize, "System Report:\n");
    if (n > 0) {
        pos = ((uint32_t) n < reportSize) ? (uint32_t) n : (reportSize - 1u);
    }

    char field[64];
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
        memset(field, 0, sizeof(field));
        items[i].getter(field);
        if (pos < reportSize - 1u) {
            n = snprintf(report + pos, reportSize - pos, "%s: %s\n", items[i].label, field);
            if (n > 0) {
                uint32_t adv = (uint32_t) n;
                pos = (pos + adv < reportSize) ? (pos + adv) : (reportSize - 1u);
            }
        }
    }

    return RIL_AT_SUCCESS;
}

RIL_ATSndError RIL_SYS_GetPowerSupply(uint32_t* capacity, uint32_t* voltage) {
    RIL_ATSndError ret;
    ST_SysPower PowerSupply = {0};

    ret = RIL_SendATCmd("AT+CBC", 6, Power_ATResponse_Hanlder, (void*)&PowerSupply, 0);
    if (RIL_AT_SUCCESS == ret) {
        *capacity = PowerSupply.capacity;
        *voltage = PowerSupply.voltage;
    }
    return ret;
}

static int32_t ATResponse_Handler(char* line, uint32_t len, void* param) {
    char* _param = (char*) param;

    if (len == 2u && strncmp(line, "OK", 2) == 0) {
        return RIL_ATRSP_SUCCESS;
    }

    if (_param != NULL && len > 0u) {
        memcpy(_param, line, len);
        _param[len] = '\0';
    }

    return RIL_ATRSP_CONTINUE; // continue wait
}

static int32_t Power_ATResponse_Hanlder(char* line, uint32_t len, void* param) {
    ST_SysPower* PowerSupply;

    PowerSupply = (ST_SysPower*) param;
    char* head = strstr(line, "+CBC:"); // continue wait
    if (head) {
        char strTmp[10];
        char* p1;
        char* p2;
        p1 = strstr(head, ":");
        p2 = (p1 != NULL) ? strstr(p1 + 1, ",") : NULL;
        if (p1 && p2) {
            p1 = p2;
            p2 = strstr(p1 + 1, ",");
            if (p1 && p2) {
                size_t cLen = (size_t) (p2 - p1 - 1);
                if (cLen >= sizeof(strTmp)) {
                    cLen = sizeof(strTmp) - 1u;
                }
                memset(strTmp, 0x0, sizeof(strTmp));
                memcpy(strTmp, p1 + 1, cLen);
                PowerSupply->capacity = atoi(strTmp);
                p1 = p2;
                p2 = strstr(p1 + 1, "\r\n");
                size_t vLen = (p2 != NULL) ? (size_t) (p2 - p1 - 1) : strlen(p1 + 1);
                if (vLen >= sizeof(strTmp)) {
                    vLen = sizeof(strTmp) - 1u;
                }
                memset(strTmp, 0x0, sizeof(strTmp));
                memcpy(strTmp, p1 + 1, vLen);
                PowerSupply->voltage = atoi(strTmp);
            }
        }
        return RIL_ATRSP_CONTINUE;
    }

    if (len == 2u && strncmp(line, "OK", 2) == 0) {
        return RIL_ATRSP_SUCCESS;
    }

    return RIL_ATRSP_CONTINUE; // continue wait
}

static int32_t PowerOff_ATResponse_Handler(char* line, uint32_t len, void* param) {
    (void) param;
    if (len == 2u && strncmp(line, "OK", 2) == 0) {
        return RIL_ATRSP_CONTINUE;
    }

    if (len == 12u && strncmp(line, "POWERED DOWN", 12) == 0) {
        return RIL_ATRSP_SUCCESS;
    }

    return RIL_ATRSP_CONTINUE;
}
