/**
 * @file   ril_http.c
 * @brief  Implementation of HTTP/HTTPS client for Quectel EC200/EG915U modems
 * @details Provides implementation for HTTP client operations using Quectel
 *          modem AT commands. This module covers the following operations:
 *          - HTTP configuration (QHTTPCFG family)
 *          - URL management (QHTTPURL)
 *          - HTTP request methods (QHTTPGET, QHTTPPOST, QHTTPPUT)
 *          - Response handling (QHTTPREAD, QHTTPREADFILE)
 *          - Connection management (QHTTPSTOP)
 *
 * @author Sepahtan Project Team
 * @version 1.0
 * @date 2024
 */
#include "ril_http.h"
#include <stdio.h>
#include <string.h>

/* ══════════════════════════════════════════════════════════════════════ */
/*                              Helper Functions                           */
/* ══════════════════════════════════════════════════════════════════════ */

/**
 * @brief Map Quectel error codes to RIL_HTTP_Err enum values
 * @param e Integer error code from modem response
 * @return Corresponding RIL_HTTP_Err enum value
 * @details Converts modem-specific error codes to standardized enum values.
 *          Error codes 701-733 are mapped directly, other values return unknown error.
 */
static inline RIL_HTTP_Err map_err(int e) {
    if (e == 0)
        return RIL_HTTP_OK;
    if (e >= 701 && e <= 733)
        return (RIL_HTTP_Err) e;
    return RIL_HTTP_ERR_UNKNOWN;
}

/**
 * @brief Helper function for boolean configuration commands
 * @param fmt Format string for AT command with %u placeholder for boolean value
 * @param en Boolean value to set (true = 1, false = 0)
 * @return RIL_HTTP_OK on success, RIL_HTTP_ERR_TIMEOUT on failure
 */
static RIL_HTTP_Err cfg_bool(const char* fmt, bool en) {
    char cmd[64];
    snprintf(cmd, sizeof(cmd), fmt, en ? 1 : 0);
    return (RIL_SendATCmd(cmd, strlen(cmd), NULL, NULL, 10000) == RIL_AT_SUCCESS)
               ? RIL_HTTP_OK
               : RIL_HTTP_ERR_TIMEOUT;
}

/**
 * @brief Helper function for 8-bit integer configuration commands
 * @param fmt Format string for AT command with %u placeholder for uint8_t value
 * @param v 8-bit unsigned integer value to set
 * @return RIL_HTTP_OK on success, RIL_HTTP_ERR_TIMEOUT on failure
 */
static RIL_HTTP_Err cfg_u8(const char* fmt, uint8_t v) {
    char cmd[64];
    snprintf(cmd, sizeof(cmd), fmt, v);
    return (RIL_SendATCmd(cmd, strlen(cmd), NULL, NULL, 10000) == RIL_AT_SUCCESS)
               ? RIL_HTTP_OK
               : RIL_HTTP_ERR_TIMEOUT;
}

/**
 * @brief Helper function for string configuration commands
 * @param fmt Format string for AT command with %s placeholder for string value
 * @param s String value to set (will be quoted in command)
 * @return RIL_HTTP_OK on success, RIL_HTTP_ERR_TIMEOUT on failure
 */
static RIL_HTTP_Err cfg_str(const char* fmt, const char* s) {
    char cmd[192];
    snprintf(cmd, sizeof(cmd), fmt, s);
    return (RIL_SendATCmd(cmd, strlen(cmd), NULL, NULL, 20000) == RIL_AT_SUCCESS)
               ? RIL_HTTP_OK
               : RIL_HTTP_ERR_TIMEOUT;
}

/* ══════════════════════════════════════════════════════════════════════ */
/*                        Initialization Functions                        */
/* ══════════════════════════════════════════════════════════════════════ */

/**
 * @brief Initialize HTTP client context with default values
 * @param cli Pointer to client context structure
 * @param cid PDP context ID (1-7)
 * @param sslctx SSL context ID (0 for HTTP, 1-5 for HTTPS)
 * @details Zeros out the entire structure and sets the specified context IDs.
 *          All other fields are initialized to safe default values.
 */
void RIL_HTTP_Init(RIL_HTTPClient* cli, uint8_t cid, uint8_t sslctx) {
    if (!cli)
        return;
    memset(cli, 0, sizeof(*cli));
    cli->cid = cid;
    cli->sslctx = sslctx;
    cli->lastErr = RIL_HTTP_OK;
}

/* ══════════════════════════════════════════════════════════════════════ */
/*                        Configuration Functions                         */
/* ══════════════════════════════════════════════════════════════════════ */

/**
 * @brief Configure PDP context ID for HTTP session
 * @param cli Pointer to client context
 * @param cid PDP context ID (1-7)
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Updates the client context and sends AT+QHTTPCFG="contextid",<cid>
 */
RIL_HTTP_Err RIL_HTTP_CfgContextId(RIL_HTTPClient* cli, uint8_t cid) {
    if (!cli)
        return RIL_HTTP_ERR_ARG;
    cli->cid = cid;
    return cfg_u8("AT+QHTTPCFG=\"contextid\",%u", cid);
}

/**
 * @brief Configure SSL context for HTTPS connections
 * @param cli Pointer to client context
 * @param sslctx SSL context ID (0=HTTP, 1-5=HTTPS)
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Updates the client context and sends AT+QHTTPCFG="sslctxid",<sslctx>
 */
RIL_HTTP_Err RIL_HTTP_CfgSSL(RIL_HTTPClient* cli, uint8_t sslctx) {
    if (!cli)
        return RIL_HTTP_ERR_ARG;
    cli->sslctx = sslctx;
    return cfg_u8("AT+QHTTPCFG=\"sslctxid\",%u", sslctx);
}

/**
 * @brief Enable/disable custom request headers
 * @param cli Pointer to client context
 * @param enable If true, enable sending custom request headers from MCU
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Updates the client context and sends AT+QHTTPCFG="requestheader",<0|1>
 */
RIL_HTTP_Err RIL_HTTP_CfgReqHeader(RIL_HTTPClient* cli, bool enable) {
    if (!cli)
        return RIL_HTTP_ERR_ARG;
    cli->custHdr = enable;
    return cfg_bool("AT+QHTTPCFG=\"requestheader\",%u", enable);
}

/**
 * @brief Enable/disable response header inclusion
 * @param cli Pointer to client context
 * @param enable If true, include HTTP response headers when reading
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Updates the client context and sends AT+QHTTPCFG="responseheader",<0|1>
 */
RIL_HTTP_Err RIL_HTTP_CfgRspHeader(RIL_HTTPClient* cli, bool enable) {
    if (!cli)
        return RIL_HTTP_ERR_ARG;
    cli->respHdr = enable;
    return cfg_bool("AT+QHTTPCFG=\"responseheader\",%u", enable);
}

/**
 * @brief Configure Content-Type for request body
 * @param cli Pointer to client context
 * @param mime MIME type string (e.g., "application/json", "text/plain")
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Sends AT+QHTTPCFG="contenttype",<contentType>
 */
RIL_HTTP_Err RIL_HTTP_CfgContentType(RIL_HTTPClient* cli, RIL_HTTP_ContentType contentType) {
    if (!cli)
        return RIL_HTTP_ERR_ARG;
    return cfg_u8("AT+QHTTPCFG=\"contenttype\",%u", contentType);
}

/**
 * @brief Configure User-Agent header
 * @param cli Pointer to client context
 * @param ua User-Agent string
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Sends AT+QHTTPCFG="useragent","<string>"
 */
RIL_HTTP_Err RIL_HTTP_CfgUserAgent(RIL_HTTPClient* cli, const char* ua) {
    if (!cli || !ua)
        return RIL_HTTP_ERR_ARG;
    return cfg_str("AT+QHTTPCFG=\"useragent\",\"%s\"", ua);
}

/**
 * @brief Configure HTTP Basic Authentication
 * @param cli Pointer to client context
 * @param user Username for authentication
 * @param pass Password for authentication
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Sends AT+QHTTPCFG="auth","user:pass"
 */
RIL_HTTP_Err RIL_HTTP_CfgAuthBasic(RIL_HTTPClient* cli, const char* user, const char* pass) {
    if (!cli || !user || !pass)
        return RIL_HTTP_ERR_ARG;
    char cmd[192];
    snprintf(cmd, sizeof(cmd), "AT+QHTTPCFG=\"auth\",\"%s:%s\"", user, pass);
    return (RIL_SendATCmd(cmd, strlen(cmd), NULL, NULL, 10000) == RIL_AT_SUCCESS)
               ? RIL_HTTP_OK
               : RIL_HTTP_ERR_TIMEOUT;
}

/**
 * @brief Configure multipart form data parameters
 * @param cli Pointer to client context
 * @param name Field name for form-data (e.g., "File"). If NULL, disables form-data mode
 * @param file_name Filename for form-data (e.g., "File.jpg"). Can be NULL if name is NULL
 * @param content_type Content-Type value for form-data (0-3). Use -1 to omit this parameter
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Sends AT+QHTTPCFG="form/data"[,<name>[,<file_name>[,<content_type>]]]
 *          According to Quectel EC200U Application Note:
 *          - content_type: 0=application/x-www-form-urlencoded, 1=text/plain,
 *            2=application/octet-stream, 3=multipart/form-data
 *          - Format examples:
 *            * AT+QHTTPCFG="form/data" - disable form-data
 *            * AT+QHTTPCFG="form/data","<name>" - enable with field name
 *            * AT+QHTTPCFG="form/data","<name>","<file_name>" - with field name and filename
 *            * AT+QHTTPCFG="form/data","<name>","<file_name>",<content_type> - with all parameters
 */
RIL_HTTP_Err RIL_HTTP_CfgFormData(RIL_HTTPClient* cli, const char* name, const char* file_name,
                                  char* content_type) {
    if (!cli)
        return RIL_HTTP_ERR_ARG;

    char cmd[256];

    // If name is NULL or empty, disable form-data mode
    // According to Quectel docs: AT+QHTTPCFG="form/data" (without parameters) disables form-data
    if (!name || name[0] == '\0') {
        return (RIL_SendATCmd("AT+QHTTPCFG=\"form/data\"", 22, NULL, NULL, 10000) == RIL_AT_SUCCESS)
                   ? RIL_HTTP_OK
                   : RIL_HTTP_ERR_TIMEOUT;
    }

    // Build command based on provided parameters
    // Format: AT+QHTTPCFG="form/data"[,<name>[,<file_name>[,<content_type>]]]
    // name and file_name are strings (quoted), content_type is integer (not quoted)
    if (content_type && file_name) {
        // All parameters provided: "form/data","name","file_name",content_type
        snprintf(cmd, sizeof(cmd), "AT+QHTTPCFG=\"form/data\",\"%s\",\"%s\",\"%s\"", name,
                 file_name, content_type);
    } else if (file_name) {
        // Name and filename provided: "form/data","name","file_name"
        snprintf(cmd, sizeof(cmd), "AT+QHTTPCFG=\"form/data\",\"%s\",\"%s\"", name, file_name);
    } else {
        // Only name provided: "form/data","name"
        snprintf(cmd, sizeof(cmd), "AT+QHTTPCFG=\"form/data\",\"%s\"", name);
    }

    return (RIL_SendATCmd(cmd, strlen(cmd), NULL, NULL, 10000) == RIL_AT_SUCCESS)
               ? RIL_HTTP_OK
               : RIL_HTTP_ERR_TIMEOUT;
}

/**
 * @brief Enable/disable connection close notifications
 * @param cli Pointer to client context
 * @param enable If true, request URC notification when HTTP connection closes
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Sends AT+QHTTPCFG="closedind",<0|1>
 */
RIL_HTTP_Err RIL_HTTP_CfgClosedInd(RIL_HTTPClient* cli, bool enable) {
    if (!cli)
        return RIL_HTTP_ERR_ARG;
    return cfg_bool("AT+QHTTPCFG=\"closedind\",%u", enable);
}

/**
 * @brief Reset all HTTP configuration to defaults
 * @param cli Pointer to client context (not used but kept for API consistency)
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Sends AT+QHTTPCFG="del" to restore factory defaults
 */
RIL_HTTP_Err RIL_HTTP_ResetCfg(RIL_HTTPClient* cli) {
    (void) cli;
    return (RIL_SendATCmd("AT+QHTTPCFG=\"del\"", 15, NULL, NULL, 10000) == RIL_AT_SUCCESS)
               ? RIL_HTTP_OK
               : RIL_HTTP_ERR_TIMEOUT;
}

/* ══════════════════════════════════════════════════════════════════════ */
/*                            URL Management                              */
/* ══════════════════════════════════════════════════════════════════════ */

/**
 * @brief Callback for parsing QHTTPURL command responses
 * @param line Response line from modem
 * @param len Length of response line
 * @param userData User data (not used)
 * @return RIL_ATRSP_SUCCESS for CONNECT/OK responses, RIL_ATRSP_CONTINUE otherwise
 * @details Handles CONNECT and OK responses during URL upload process
 */
int32_t AT_QHTTPURL(char* line, uint32_t len, void* userData) {
    if (strncmp(line, "CONNECT", 7) == 0 || strncmp(line, "OK", 2) == 0) {
        return RIL_ATRSP_SUCCESS;
    }
    return RIL_ATRSP_CONTINUE;
}

/**
 * @brief Upload URL to the modem for HTTP operations
 * @param cli Pointer to client context
 * @param url Zero-terminated URL string (max 65535 bytes)
 * @param timeoutSec Timeout for URL upload operation in seconds
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Performs a two-phase URL upload:
 *          Phase 1: Send AT+QHTTPURL=<len>,<timeout> and wait for CONNECT
 *          Phase 2: Send URL data and wait for final OK
 */
RIL_HTTP_Err RIL_HTTP_SetURL(RIL_HTTPClient* cli, const char* url, uint16_t timeoutSec) {
    if (!cli || !url)
        return RIL_HTTP_ERR_ARG;

    size_t len = strlen(url);
    if (len == 0 || len > 65535)
        return RIL_HTTP_ERR_ARG;

    RIL_LOG_TRACE("RIL_HTTP_SetURL, url: %s, len: %lu, timeoutSec: %u", url, (unsigned long) len,
                  timeoutSec);

    /* Phase 1: Announce URL length and timeout, wait for CONNECT */
    char cmd[48];
    snprintf(cmd, sizeof(cmd), "AT+QHTTPURL=%lu,%u", (unsigned long) len, timeoutSec);

    if (RIL_SendATCmd(cmd, strlen(cmd), AT_QHTTPURL, NULL, (timeoutSec + 5) * 1000) !=
        RIL_AT_SUCCESS)
        return RIL_HTTP_ERR_TIMEOUT;

    /* Phase 2: Send URL data and wait for final OK */
    if (RIL_SendBinaryData((const uint8_t*) url, (uint32_t) len, AT_QHTTPURL, NULL, 20000) !=
        RIL_AT_SUCCESS)
        return RIL_HTTP_ERR_TIMEOUT;

    cli->lastErr = RIL_HTTP_OK;
    return cli->lastErr;
}

/* ══════════════════════════════════════════════════════════════════════ */
/*                          HTTP Request Methods                          */
/* ══════════════════════════════════════════════════════════════════════ */

/**
 * @brief Structure for storing HTTP transaction results
 * @details Used by callbacks to capture response information from URC messages
 */
typedef struct {
    int err;      /**< Error code (0 or 701-733) */
    int code;     /**< HTTP status code (e.g., 200, 404) */
    uint32_t len; /**< Content-Length if provided by module */
} TrxRes;

/**
 * @brief Callback for parsing QHTTPGET URC responses
 * @param line Response line from modem
 * @param len Length of response line
 * @param userData Pointer to TrxRes structure
 * @return RIL_ATRSP_SUCCESS when URC is found, RIL_ATRSP_CONTINUE otherwise
 * @details Parses "+QHTTPGET: <err>,<code>,<len>" URC messages
 */
int32_t AT_QHTTPGET(char* line, uint32_t len, void* userData) {
    TrxRes* r = (TrxRes*) userData;

    if (!strncmp(line, "+QHTTPGET:", 10)) {
        sscanf(line, "+QHTTPGET: %d,%d,%u", &r->err, &r->code, &r->len);
        return RIL_ATRSP_SUCCESS;
    }
    return RIL_ATRSP_CONTINUE;
}

/**
 * @brief Finish HTTP transaction by updating client context
 * @param cli Pointer to client context
 * @param r Pointer to transaction result structure
 * @return Mapped error code from transaction result
 * @details Updates client's lastErr, lastStatus, and lastLength fields
 */
static RIL_HTTP_Err finish_trx(RIL_HTTPClient* cli, TrxRes* r) {
    cli->lastErr = map_err(r->err);
    cli->lastStatus = r->code;
    cli->lastLength = r->len;
    return cli->lastErr;
}

/**
 * @brief Perform HTTP GET request
 * @param cli Pointer to client context
 * @param rspTimeSec Timeout for response in seconds
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Sends AT+QHTTPGET=<timeout> and waits for URC response.
 *          Includes additional margin time for network operations.
 */
RIL_HTTP_Err RIL_HTTP_Get(RIL_HTTPClient* cli, uint16_t rspTimeSec) {
    if (!cli)
        return RIL_HTTP_ERR_ARG;

    TrxRes res = {-1, -1, 0};
    char cmd[32];
    snprintf(cmd, sizeof(cmd), "AT+QHTTPGET=%u", rspTimeSec);

    /* Add margin time: rspTimeSec + 10 seconds */
    uint32_t tout = (rspTimeSec + 10) * 1000;

    /* Send command and wait for URC response */
    if (RIL_SendATCmd(cmd, strlen(cmd), AT_QHTTPGET, &res, tout) != RIL_AT_SUCCESS)
        return RIL_HTTP_ERR_TIMEOUT;

    return finish_trx(cli, &res);
}

/**
 * @brief Perform HTTP GET request with range
 * @param cli Pointer to client context
 * @param offset Starting byte offset for range request
 * @param len Number of bytes to request
 * @param rspTimeSec Timeout for response in seconds
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Sends AT+QHTTPGET=<timeout>,<offset>,<len> and waits for URC response.
 *          According to Quectel Application Note, this command supports HTTP Range requests.
 *          Includes additional margin time for network operations.
 */
RIL_HTTP_Err RIL_HTTP_GetRange(RIL_HTTPClient* cli, uint32_t offset, uint32_t len,
                               uint16_t rspTimeSec) {
    if (!cli)
        return RIL_HTTP_ERR_ARG;

    TrxRes res = {-1, -1, 0};
    char cmd[64];
    snprintf(cmd, sizeof(cmd), "AT+QHTTPGET=%u,%u,%u", rspTimeSec, offset, len);

    /* Add margin time: rspTimeSec + 10 seconds */
    uint32_t tout = (rspTimeSec + 10) * 1000;

    /* Send command and wait for URC response */
    if (RIL_SendATCmd(cmd, strlen(cmd), AT_QHTTPGET, &res, tout) != RIL_AT_SUCCESS)
        return RIL_HTTP_ERR_TIMEOUT;

    return finish_trx(cli, &res);
}

/**
 * @brief Callback for parsing QHTTPPOST URC responses
 * @param line Response line from modem
 * @param len Length of response line
 * @param userData Pointer to TrxRes structure
 * @return RIL_ATRSP_SUCCESS when URC is found, RIL_ATRSP_CONTINUE otherwise
 * @details Parses "+QHTTPPOST: <err>,<code>,<len>" URC messages
 *          According to Quectel Application Note, format is same as QHTTPGET.
 */
static int32_t AT_QHTTPPOST(char* line, uint32_t len, void* userData) {
    TrxRes* r = (TrxRes*) userData;

    if (!strncmp(line, "+QHTTPPOST:", 11)) {
        sscanf(line, "+QHTTPPOST: %d,%d,%u", &r->err, &r->code, &r->len);
        return RIL_ATRSP_SUCCESS;
    }
    return RIL_ATRSP_CONTINUE;
}

/**
 * @brief Callback for handling CONNECT prompt during POST/PUT data transfer
 * @param line Response line from modem
 * @param len Length of response line
 * @param userData User data (not used)
 * @return RIL_ATRSP_SUCCESS for CONNECT, RIL_ATRSP_CONTINUE otherwise
 * @details Waits for CONNECT prompt before sending binary data.
 *          According to Quectel Application Note, modem sends CONNECT after AT+QHTTPPOST/PUT.
 */
static int32_t AT_QHTTPPOST_CONNECT(char* line, uint32_t len, void* userData) {
    (void) userData;
    if (strncmp(line, "CONNECT", 7) == 0)
        return RIL_ATRSP_SUCCESS;
    return RIL_ATRSP_CONTINUE;
}

/**
 * @brief Perform HTTP POST request with data
 * @param cli Pointer to client context
 * @param body Pointer to request body data
 * @param bodyLen Length of request body in bytes
 * @param inputTimeSec Timeout for data input in seconds
 * @param rspTimeSec Timeout for response in seconds
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Performs a two-phase POST operation:
 *          Phase 1: Send AT+QHTTPPOST=<bodyLen>,<inputTimeSec>,<rspTimeSec> and wait for CONNECT
 *          Phase 2: Send body data and wait for URC response
 *          According to Quectel EC200U HTTP(S) AT Commands Manual.
 */
RIL_HTTP_Err RIL_HTTP_Post(RIL_HTTPClient* cli, const void* body, uint32_t bodyLen,
                           uint16_t inputTimeSec, uint16_t rspTimeSec) {
    if (!cli || !body || !bodyLen)
        return RIL_HTTP_ERR_ARG;

    /* Phase 1: Send POST command and wait for CONNECT prompt */
    char cmd[48];
    snprintf(cmd, sizeof(cmd), "AT+QHTTPPOST=%lu,%u,%u", (unsigned long) bodyLen, inputTimeSec,
             rspTimeSec);

    if (RIL_SendATCmd(cmd, strlen(cmd), AT_QHTTPPOST_CONNECT, NULL, (inputTimeSec + 5) * 1000) !=
        RIL_AT_SUCCESS)
        return RIL_HTTP_ERR_TIMEOUT;

    /* Phase 2: Send body data and wait for URC response */
    TrxRes res = {-1, -1, 0};
    uint32_t tout = (rspTimeSec + 10) * 1000;

    if (RIL_SendBinaryData((const uint8_t*) body, bodyLen, AT_QHTTPPOST, &res, tout) !=
        RIL_AT_SUCCESS)
        return RIL_HTTP_ERR_TIMEOUT;

    return finish_trx(cli, &res);
}

/**
 * @brief Callback for parsing QHTTPPUT URC responses
 * @param line Response line from modem
 * @param len Length of response line
 * @param userData Pointer to TrxRes structure
 * @return RIL_ATRSP_SUCCESS when URC is found, RIL_ATRSP_CONTINUE otherwise
 * @details Parses "+QHTTPPUT: <err>,<code>,<len>" URC messages
 *          According to Quectel Application Note, format is same as QHTTPGET.
 */
static int32_t AT_QHTTPPUT(char* line, uint32_t len, void* userData) {
    TrxRes* r = (TrxRes*) userData;

    if (!strncmp(line, "+QHTTPPUT:", 10)) {
        sscanf(line, "+QHTTPPUT: %d,%d,%u", &r->err, &r->code, &r->len);
        return RIL_ATRSP_SUCCESS;
    }
    return RIL_ATRSP_CONTINUE;
}

/**
 * @brief Perform HTTP PUT request with data
 * @param cli Pointer to client context
 * @param body Pointer to request body data
 * @param bodyLen Length of request body in bytes
 * @param inputTimeSec Timeout for data input in seconds
 * @param rspTimeSec Timeout for response in seconds
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Performs a two-phase PUT operation:
 *          Phase 1: Send AT+QHTTPPUT=<bodyLen>,<inputTimeSec>,<rspTimeSec> and wait for CONNECT
 *          Phase 2: Send body data and wait for URC response
 *          According to Quectel EC200U HTTP(S) AT Commands Manual.
 */
RIL_HTTP_Err RIL_HTTP_Put(RIL_HTTPClient* cli, const void* body, uint32_t bodyLen,
                          uint16_t inputTimeSec, uint16_t rspTimeSec) {
    if (!cli || !body || !bodyLen)
        return RIL_HTTP_ERR_ARG;

    /* Phase 1: Send PUT command and wait for CONNECT prompt */
    char cmd[48];
    snprintf(cmd, sizeof(cmd), "AT+QHTTPPUT=%lu,%u,%u", (unsigned long) bodyLen, inputTimeSec,
             rspTimeSec);

    if (RIL_SendATCmd(cmd, strlen(cmd), AT_QHTTPPOST_CONNECT, NULL, (inputTimeSec + 5) * 1000) !=
        RIL_AT_SUCCESS)
        return RIL_HTTP_ERR_TIMEOUT;

    /* Phase 2: Send body data and wait for URC response */
    TrxRes res = {-1, -1, 0};
    uint32_t tout = (rspTimeSec + 10) * 1000;

    if (RIL_SendBinaryData((const uint8_t*) body, bodyLen, AT_QHTTPPUT, &res, tout) !=
        RIL_AT_SUCCESS)
        return RIL_HTTP_ERR_TIMEOUT;

    return finish_trx(cli, &res);
}

/**
 * @brief Callback for parsing QHTTPPOSTFILE URC responses
 * @param line Response line from modem
 * @param len Length of response line
 * @param userData Pointer to TrxRes structure
 * @return RIL_ATRSP_SUCCESS when URC is found, RIL_ATRSP_CONTINUE otherwise
 * @details Parses "+QHTTPPOSTFILE: <err>,<code>,<len>" URC messages
 *          According to Quectel Application Note, format is same as QHTTPGET.
 */
static int32_t AT_QHTTPPOSTFILE(char* line, uint32_t len, void* userData) {
    TrxRes* r = (TrxRes*) userData;

    if (!strncmp(line, "+QHTTPPOSTFILE:", 15)) {
        sscanf(line, "+QHTTPPOSTFILE: %d,%d,%u", &r->err, &r->code, &r->len);
        return RIL_ATRSP_SUCCESS;
    }
    return RIL_ATRSP_CONTINUE;
}

/**
 * @brief Perform HTTP POST request with file data
 * @param cli Pointer to client context
 * @param fileName Name of file on modem storage to send
 * @param rspTimeSec Timeout for response in seconds
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Sends AT+QHTTPPOSTFILE="<fileName>",<rspTimeSec> and waits for URC response.
 *          The file must exist on modem storage (UFS, SD, etc.).
 *          According to Quectel Application Note v1.1, Section 4.5.
 */
RIL_HTTP_Err RIL_HTTP_PostFile(RIL_HTTPClient* cli, const char* fileName, uint16_t rspTimeSec) {
    if (!cli || !fileName)
        return RIL_HTTP_ERR_ARG;

    TrxRes res = {-1, -1, 0};
    char cmd[192];
    snprintf(cmd, sizeof(cmd), "AT+QHTTPPOSTFILE=\"%s\",%u", fileName, rspTimeSec);

    /* Add margin time: rspTimeSec + 10 seconds */
    uint32_t tout = (rspTimeSec + 10) * 1000;

    /* Send command and wait for URC response */
    if (RIL_SendATCmd(cmd, strlen(cmd), AT_QHTTPPOSTFILE, &res, tout) != RIL_AT_SUCCESS)
        return RIL_HTTP_ERR_TIMEOUT;

    return finish_trx(cli, &res);
}

/**
 * @brief Callback for parsing QHTTPPUTFILE URC responses
 * @param line Response line from modem
 * @param len Length of response line
 * @param userData Pointer to TrxRes structure
 * @return RIL_ATRSP_SUCCESS when URC is found, RIL_ATRSP_CONTINUE otherwise
 * @details Parses "+QHTTPPUTFILE: <err>,<code>,<len>" URC messages
 *          According to Quectel Application Note, format is same as QHTTPGET.
 */
static int32_t AT_QHTTPPUTFILE(char* line, uint32_t len, void* userData) {
    TrxRes* r = (TrxRes*) userData;

    if (!strncmp(line, "+QHTTPPUTFILE:", 14)) {
        sscanf(line, "+QHTTPPUTFILE: %d,%d,%u", &r->err, &r->code, &r->len);
        return RIL_ATRSP_SUCCESS;
    }
    return RIL_ATRSP_CONTINUE;
}

/**
 * @brief Perform HTTP PUT request with file data
 * @param cli Pointer to client context
 * @param fileName Name of file on modem storage to send
 * @param rspTimeSec Timeout for response in seconds
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Sends AT+QHTTPPUTFILE="<fileName>",<rspTimeSec> and waits for URC response.
 *          The file must exist on modem storage (UFS, SD, etc.).
 *          According to Quectel Application Note v1.1, Section 4.6.
 */
RIL_HTTP_Err RIL_HTTP_PutFile(RIL_HTTPClient* cli, const char* fileName, uint16_t rspTimeSec) {
    if (!cli || !fileName)
        return RIL_HTTP_ERR_ARG;

    TrxRes res = {-1, -1, 0};
    char cmd[192];
    snprintf(cmd, sizeof(cmd), "AT+QHTTPPUTFILE=\"%s\",%u", fileName, rspTimeSec);

    /* Add margin time: rspTimeSec + 10 seconds */
    uint32_t tout = (rspTimeSec + 10) * 1000;

    /* Send command and wait for URC response */
    if (RIL_SendATCmd(cmd, strlen(cmd), AT_QHTTPPUTFILE, &res, tout) != RIL_AT_SUCCESS)
        return RIL_HTTP_ERR_TIMEOUT;

    return finish_trx(cli, &res);
}

/* ══════════════════════════════════════════════════════════════════════ */
/*                       Response Reading Functions                       */
/* ══════════════════════════════════════════════════════════════════════ */

/**
 * @brief Context structure for HTTP response reading operations
 * @details Used by response reading callbacks to manage data buffering and streaming
 */
typedef struct {
    uint8_t* buf;        /**< Destination buffer for data */
    uint32_t cap;        /**< Buffer capacity in bytes */
    uint32_t used;       /**< Bytes currently stored in buffer */
    RIL_HTTP_ChunkCB cb; /**< User callback for streaming (NULL for buffering) */
    void* usr;           /**< User context for callback */
    int err;             /**< Error code from response parsing */
} HttpReadCtx;

/**
 * @brief Universal callback for handling HTTP response data
 * @param line Response line from modem
 * @param len Length of response line
 * @param ud User data (pointer to HttpReadCtx structure)
 * @return RIL_ATRSP_SUCCESS when end URC is found, RIL_ATRSP_CONTINUE otherwise
 * @details Handles both QHTTPREAD and QFREAD data streams.
 *          Supports both buffering and streaming modes based on context configuration.
 */
static int32_t cb_copyData(char* line, uint32_t len, void* ud) {
    HttpReadCtx* c = ud;

    /* Check for end-of-stream URC messages */
    if (!strncmp(line, "+QHTTPREAD:", 11) || !strncmp(line, "+QFREAD:", 8)) {
        sscanf(line, "+%*[^:]: %d", &c->err);
        if (c->cb && c->used) /* Flush remaining data in streaming mode */
            c->cb(c->buf, c->used, c->usr);
        return RIL_ATRSP_SUCCESS;
    }

    /* Skip control tokens */
    if ((strncmp(line, "CONNECT", 7) == 0 &&
         (len == 7u || line[7] == '\r' || line[7] == '\n')) ||
        (strncmp(line, "OK", 2) == 0 && (len == 2u || line[2] == '\r' || line[2] == '\n')))
        return RIL_ATRSP_CONTINUE;

    /* Process payload data */
    const uint8_t* src = (const uint8_t*) line;
    while (len) {
        uint32_t space = c->cap - c->used;
        if (space == 0u) {
            if (c->cb) {
                c->cb(c->buf, c->cap, c->usr);
                c->used = 0;
                space = c->cap;
            } else {
                break; /* Buffer full in non-streaming mode; discard remainder */
            }
        }
        uint32_t take = (len < space) ? len : space;

        if (take)
            memcpy(c->buf + c->used, src, take);
        c->used += take;
        src += take;
        len -= take;

        /* Emit chunk when buffer is full (streaming mode only) */
        if (c->cb && c->used == c->cap) {
            c->cb(c->buf, c->cap, c->usr);
            c->used = 0;
        }
    }
    return RIL_ATRSP_CONTINUE;
}

/**
 * @brief Stream response data line-by-line
 * @param cli Pointer to client context
 * @param cb Callback function invoked for each line
 * @param ctx User context passed to callback
 * @param waitSec Timeout for read operation in seconds
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Uses a scratch buffer sized to match internal RIL line buffer (256 bytes).
 *          Suitable for text responses with regular line breaks.
 */
RIL_HTTP_Err RIL_HTTP_ReadLineStream(RIL_HTTPClient* cli, RIL_HTTP_ChunkCB cb, void* ctx,
                                     uint16_t waitSec) {
    if (!cli || !cb)
        return RIL_HTTP_ERR_ARG;

    /* Use scratch buffer matching internal RIL line buffer size */
    uint8_t scratch[256];
    HttpReadCtx hc = {scratch, sizeof scratch, 0, cb, ctx, -1};

    char cmd[32];
    snprintf(cmd, sizeof cmd, "AT+QHTTPREAD=%u", waitSec);

    /* Calculate timeout with content-based estimation */
    uint32_t tout = (waitSec + cli->lastLength / 50 + 30) * 1000;

    if (RIL_SendATCmd(cmd, strlen(cmd), cb_copyData, &hc, tout) != RIL_AT_SUCCESS)
        return RIL_HTTP_ERR_TIMEOUT;

    cli->lastErr = map_err(hc.err);
    return cli->lastErr;
}

/**
 * @brief Read full response into user-provided buffer
 * @param cli Pointer to client context
 * @param buf User buffer for response data
 * @param bufLen Capacity of user buffer in bytes
 * @param actual Pointer to store actual bytes read (can be NULL)
 * @param waitSec Timeout for read operation in seconds
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Copies the entire response into the provided buffer.
 *          If response is larger than buffer, only bufLen bytes are copied.
 */
RIL_HTTP_Err RIL_HTTP_ReadToBuf(RIL_HTTPClient* cli, uint8_t* buf, uint32_t bufLen,
                                uint32_t* actual, uint16_t waitSec) {
    if (!cli || !buf || !bufLen)
        return RIL_HTTP_ERR_ARG;

    HttpReadCtx hc = {buf, bufLen, 0, NULL, NULL, -1};

    char cmd[32];
    snprintf(cmd, sizeof cmd, "AT+QHTTPREAD=%u", waitSec);

    /* Calculate timeout with content-based estimation */
    uint32_t tout = (waitSec + cli->lastLength / 50 + 30) * 1000;

    if (RIL_SendATCmd(cmd, strlen(cmd), cb_copyData, &hc, tout) != RIL_AT_SUCCESS)
        return RIL_HTTP_ERR_TIMEOUT;

    if (actual)
        *actual = hc.used;

    cli->lastErr = map_err(hc.err);
    return cli->lastErr;
}

/**
 * @brief Callback for parsing QHTTPREADFILE responses
 * @param line Response line from modem
 * @param len Length of response line
 * @param ud User data (pointer to integer for error code)
 * @return RIL_ATRSP_SUCCESS when URC is found, RIL_ATRSP_CONTINUE otherwise
 * @details Parses "+QHTTPREADFILE: <err>" URC messages
 */
static int32_t cb_QHTTPREADFILE(char* line, uint32_t len, void* ud) {
    int* e = ud;
    if (!strncmp(line, "+QHTTPREADFILE:", 15)) {
        sscanf(line, "+QHTTPREADFILE: %d", e);
        return RIL_ATRSP_SUCCESS;
    }
    return RIL_ATRSP_CONTINUE;
}

/**
 * @brief Save response body directly to modem file system
 * @param cli Pointer to client context
 * @param fileName Destination filename on modem storage
 * @param waitSec Timeout for operation in seconds
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Executes AT+QHTTPREADFILE to save response directly to a file
 *          on the modem's internal file system.
 */
RIL_HTTP_Err RIL_HTTP_ReadFile(RIL_HTTPClient* cli, const char* fileName, uint16_t waitSec) {
    if (!cli || !fileName)
        return RIL_HTTP_ERR_ARG;

    int err = -1;
    char cmd[160];
    snprintf(cmd, sizeof cmd, "AT+QHTTPREADFILE=\"%s\",%u", fileName, waitSec);

    uint32_t tout = (waitSec + 10) * 1000;

    if (RIL_SendATCmd(cmd, strlen(cmd), cb_QHTTPREADFILE, &err, tout) != RIL_AT_SUCCESS)
        return RIL_HTTP_ERR_TIMEOUT;

    cli->lastErr = map_err(err);
    return cli->lastErr;
}

/**
 * @brief Stream previously saved file in chunks
 * @param cli Pointer to client context
 * @param fileName Name of file on modem storage to read
 * 1. The file name indicates the storage location. When the file name begins with "UFS:", it means
 * that the file is stored in UFS. When the file name begins with "SD:", it means that the file is
 * stored in SD card. And if there are no prefix characters in the file name, then the file is also
 * stored in UFS.
 * 2. Currently EC200U series and EG915U series modules do not support the storage medium "RAM:"
 * Random Access Memory.
 * 3. Currently EG915U series modules do not support the storage mediums "SD:" SD Card and "EFS:"
 * External Flash File System.
 * @param chunkSize Number of bytes per callback invocation
 * @param cb Callback function for data chunks
 * @param userCtx User context passed to callback
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Reads a file saved by RIL_HTTP_ReadFile() chunk by chunk using
 *          the RIL_FILE module for efficient streaming. The file is opened
 *          in read-only mode and read in the specified chunk size.
 */
RIL_HTTP_Err RIL_HTTP_ReadFileStream(RIL_HTTPClient* cli, const char* fileName, uint32_t chunkSize,
                                     RIL_HTTP_ChunkCB cb, void* userCtx) {
    if (!cli || !fileName || !cb || !chunkSize)
        return RIL_HTTP_ERR_ARG;

    RIL_FILE_Handle fh;

    /* Phase 1: Open file in read-only mode */
    if (RIL_FILE_Open(fileName, RIL_FILE_MODE_READONLY, &fh) != RIL_FILE_OK)
        return RIL_HTTP_ERR; /* Could extend error mapping if needed */

    uint8_t scratch[256];
    uint32_t readLen = (chunkSize < sizeof(scratch)) ? chunkSize : (uint32_t) sizeof(scratch);

    /* Phase 2: Read file in chunks and stream to user */
    while (1) {
        uint32_t got = 0;
        RIL_FILE_Err fe = RIL_FILE_Read(fh, scratch, readLen, &got);

        if (fe == RIL_FILE_OK && got) {
            if (!cb(scratch, got, userCtx)) {
                cli->lastErr = RIL_HTTP_ERR_CHUNK_FAILED;
                break;
            }
        }

        /* Check for end of file or error */
        if (fe == RIL_FILE_ERR_EOF || got == 0)
            break; /* End of file reached */

        if (fe != RIL_FILE_OK && fe != RIL_FILE_ERR_EOF) {
            cli->lastErr = RIL_HTTP_ERR;
            break;
        }
    }

    /* Phase 3: Clean up resources */
    RIL_FILE_Err fe = RIL_FILE_Close(fh);
    if (fe != RIL_FILE_OK) {
        cli->lastErr = RIL_HTTP_ERR;
        return cli->lastErr;
    }

    if (cli->lastErr == RIL_HTTP_ERR || cli->lastErr == RIL_HTTP_ERR_CHUNK_FAILED)
        return cli->lastErr;

    cli->lastErr = RIL_HTTP_OK;
    return cli->lastErr;
}

/* ══════════════════════════════════════════════════════════════════════ */
/*                        Connection Management                           */
/* ══════════════════════════════════════════════════════════════════════ */

/**
 * @brief Callback for parsing QHTTPSTOP responses
 * @param line Response line from modem
 * @param len Length of response line
 * @param userData User data (not used)
 * @return RIL_ATRSP_SUCCESS for OK, RIL_ATRSP_CONTINUE otherwise
 * @details Waits for OK response after sending QHTTPSTOP command.
 *          According to Quectel Application Note, QHTTPSTOP terminates current HTTP session.
 */
static int32_t AT_QHTTPSTOP(char* line, uint32_t len, void* userData) {
    (void) userData;
    if (strncmp(line, "OK", 2) == 0)
        return RIL_ATRSP_SUCCESS;
    return RIL_ATRSP_CONTINUE;
}

/**
 * @brief Stop/abort current HTTP operation
 * @param cli Pointer to client context
 * @return RIL_HTTP_OK on success, error code on failure
 * @details Sends AT+QHTTPSTOP to terminate current HTTP session.
 *          This command can be used to abort ongoing HTTP operations.
 *          According to Quectel Application Note v1.1, Section 4.7.
 */
RIL_HTTP_Err RIL_HTTP_Stop(RIL_HTTPClient* cli) {
    if (!cli)
        return RIL_HTTP_ERR_ARG;

    /* Send stop command and wait for OK */
    if (RIL_SendATCmd("AT+QHTTPSTOP", 12, AT_QHTTPSTOP, NULL, 10000) != RIL_AT_SUCCESS)
        return RIL_HTTP_ERR_TIMEOUT;

    cli->lastErr = RIL_HTTP_OK;
    return cli->lastErr;
}
