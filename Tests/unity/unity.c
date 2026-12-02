/* =========================================================================
    Unity - A Test Framework for C
    ThrowTheSwitch.org
    Copyright (c) 2007-26 Mike Karlesky, Mark VanderVoord, & Greg Williams
    SPDX-License-Identifier: MIT
    Source: https://github.com/ThrowTheSwitch/Unity
========================================================================= */

#include "unity.h"
#include <stdbool.h>

#ifndef UNITY_PROGMEM
#define UNITY_PROGMEM
#endif

#define UNITY_FAIL_AND_BAIL         do { Unity.CurrentTestFailed  = 1; UNITY_OUTPUT_FLUSH(); TEST_ABORT(); } while (0)
#define UNITY_IGNORE_AND_BAIL       do { Unity.CurrentTestIgnored = 1; UNITY_OUTPUT_FLUSH(); TEST_ABORT(); } while (0)
#define RETURN_IF_FAIL_OR_IGNORE    do { if (Unity.CurrentTestFailed || Unity.CurrentTestIgnored) { TEST_ABORT(); } } while (0)

struct UNITY_STORAGE_T Unity;

const char UNITY_PROGMEM UnityStrOk[]               = "OK";
const char UNITY_PROGMEM UnityStrPass[]              = "PASS";
const char UNITY_PROGMEM UnityStrFail[]              = "FAIL";
const char UNITY_PROGMEM UnityStrIgnore[]            = "IGNORE";
static const char UNITY_PROGMEM UnityStrNull[]       = "NULL";
static const char UNITY_PROGMEM UnityStrSpacer[]     = ":";
static const char UNITY_PROGMEM UnityStrExpected[]   = " Expected ";
static const char UNITY_PROGMEM UnityStrWas[]        = " Was ";
static const char UNITY_PROGMEM UnityStrGt[]         = " to be greater than ";
static const char UNITY_PROGMEM UnityStrLt[]         = " to be less than ";
static const char UNITY_PROGMEM UnityStrOrEqual[]    = "or equal to ";
static const char UNITY_PROGMEM UnityStrNotEqual[]   = " to be not equal to ";
static const char UNITY_PROGMEM UnityStrElement[]    = " Element ";
static const char UNITY_PROGMEM UnityStrByte[]       = " Byte ";
static const char UNITY_PROGMEM UnityStrMemory[]     = " Memory Mismatch.";
static const char UNITY_PROGMEM UnityStrDelta[]      = " Values Not Within Delta ";
static const char UNITY_PROGMEM UnityStrPointless[]  = " You Asked Me To Compare Nothing, Which Was Pointless.";
static const char UNITY_PROGMEM UnityStrNullPointerForExpected[] = " Expected pointer to be NULL";
static const char UNITY_PROGMEM UnityStrNullPointerForActual[]   = " Actual pointer was NULL";
static const char UNITY_PROGMEM UnityStrNot[]        = "Not ";
static const char UNITY_PROGMEM UnityStrInf[]        = "Infinity";
static const char UNITY_PROGMEM UnityStrNegInf[]     = "Negative Infinity";
static const char UNITY_PROGMEM UnityStrNaN[]        = "NaN";
static const char UNITY_PROGMEM UnityStrDet[]        = "Determinate";
static const char UNITY_PROGMEM UnityStrInvalidFloatTrait[] = "Invalid Float Trait";
const char UNITY_PROGMEM UnityStrErrShorthand[]      = "Unity Shorthand Support Disabled";
const char UNITY_PROGMEM UnityStrErrFloat[]          = "Unity Floating Point Disabled";
const char UNITY_PROGMEM UnityStrErrDouble[]         = "Unity Double Precision Disabled";
const char UNITY_PROGMEM UnityStrErr64[]             = "Unity 64-bit Support Disabled";
const char UNITY_PROGMEM UnityStrErrDetailStack[]    = "Unity Detail Stack Support Disabled";
static const char UNITY_PROGMEM UnityStrBreaker[]    = "-----------------------";
static const char UNITY_PROGMEM UnityStrResultsTests[]    = " Tests ";
static const char UNITY_PROGMEM UnityStrResultsFailures[] = " Failures ";
static const char UNITY_PROGMEM UnityStrResultsIgnored[]  = " Ignored ";
static const char UNITY_PROGMEM UnityStrDetail1Name[] = "Function ";
static const char UNITY_PROGMEM UnityStrDetail2Name[] = " Argument ";

static void UnityPrintChar(const char* pch)
{
    if ((32 <= *pch) && (*pch <= 126)) {
        UNITY_OUTPUT_CHAR(*pch);
    } else if (*pch == 13) {
        UNITY_OUTPUT_CHAR('\\'); UNITY_OUTPUT_CHAR('r');
    } else if (*pch == 10) {
        UNITY_OUTPUT_CHAR('\\'); UNITY_OUTPUT_CHAR('n');
    } else {
        UNITY_OUTPUT_CHAR('\\'); UNITY_OUTPUT_CHAR('x');
        UnityPrintNumberHex((UNITY_UINT)*pch, 2);
    }
}

void UnityPrint(const char* string)
{
    const char* pch = string;
    if (pch != NULL) {
        while (*pch) { UnityPrintChar(pch); pch++; }
    }
}

void UnityPrintLen(const char* string, const UNITY_UINT32 length)
{
    const char* pch = string;
    if (pch != NULL) {
        while (*pch && ((UNITY_UINT32)(pch - string) < length)) {
            if ((*pch <= 126) && (*pch >= 32)) { UNITY_OUTPUT_CHAR(*pch); }
            else if (*pch == 13) { UNITY_OUTPUT_CHAR('\\'); UNITY_OUTPUT_CHAR('r'); }
            else if (*pch == 10) { UNITY_OUTPUT_CHAR('\\'); UNITY_OUTPUT_CHAR('n'); }
            else { UNITY_OUTPUT_CHAR('\\'); UNITY_OUTPUT_CHAR('x'); UnityPrintNumberHex((UNITY_UINT)*pch, 2); }
            pch++;
        }
    }
}

void UnityPrintIntNumberByStyle(const UNITY_INT number, const UNITY_DISPLAY_STYLE_T style)
{
    if (style == UNITY_DISPLAY_STYLE_CHAR) {
        UNITY_OUTPUT_CHAR('\'');
        if ((number <= 126) && (number >= 32)) { UNITY_OUTPUT_CHAR((int)number); }
        else if (number == 13) { UNITY_OUTPUT_CHAR('\\'); UNITY_OUTPUT_CHAR('r'); }
        else if (number == 10) { UNITY_OUTPUT_CHAR('\\'); UNITY_OUTPUT_CHAR('n'); }
        else { UNITY_OUTPUT_CHAR('\\'); UNITY_OUTPUT_CHAR('x'); UnityPrintNumberHex((UNITY_UINT)number, 2); }
        UNITY_OUTPUT_CHAR('\'');
    } else if ((style & UNITY_DISPLAY_RANGE_INT) == UNITY_DISPLAY_RANGE_INT) {
        UnityPrintNumber(number);
    } else if ((style & UNITY_DISPLAY_RANGE_UINT) == UNITY_DISPLAY_RANGE_UINT) {
        UnityPrintNumberUnsigned((UNITY_UINT)number);
    } else {
        UNITY_OUTPUT_CHAR('0'); UNITY_OUTPUT_CHAR('x');
        UnityPrintNumberHex((UNITY_UINT)number, (char)((style & 0xF) * 2));
    }
}

void UnityPrintUintNumberByStyle(const UNITY_UINT number, const UNITY_DISPLAY_STYLE_T style)
{
    if ((style & UNITY_DISPLAY_RANGE_UINT) == UNITY_DISPLAY_RANGE_UINT) {
        UnityPrintNumberUnsigned(number);
    } else {
        UNITY_OUTPUT_CHAR('0'); UNITY_OUTPUT_CHAR('x');
        UnityPrintNumberHex((UNITY_UINT)number, (char)((style & 0xF) * 2));
    }
}

void UnityPrintNumber(const UNITY_INT number_to_print)
{
    UNITY_UINT number = (UNITY_UINT)number_to_print;
    if (number_to_print < 0) { UNITY_OUTPUT_CHAR('-'); number = (~number) + 1; }
    UnityPrintNumberUnsigned(number);
}

void UnityPrintNumberUnsigned(const UNITY_UINT number)
{
    UNITY_UINT divisor = 1;
    while (number / divisor > 9) { divisor *= 10; }
    do { UNITY_OUTPUT_CHAR((char)('0' + (number / divisor % 10))); divisor /= 10; } while (divisor > 0);
}

void UnityPrintNumberHex(const UNITY_UINT number, const char nibbles_to_print)
{
    int nibble;
    char nibbles = nibbles_to_print;
    if ((unsigned)nibbles > UNITY_MAX_NIBBLES) { nibbles = UNITY_MAX_NIBBLES; }
    while (nibbles > 0) {
        nibbles--;
        nibble = (int)(number >> (nibbles * 4)) & 0x0F;
        UNITY_OUTPUT_CHAR((char)(nibble <= 9 ? '0' + nibble : 'A' - 10 + nibble));
    }
}

void UnityPrintMask(const UNITY_UINT mask, const UNITY_UINT number)
{
    UNITY_UINT current_bit = (UNITY_UINT)1 << (UNITY_INT_WIDTH - 1);
    UNITY_INT32 i;
    for (i = 0; i < UNITY_INT_WIDTH; i++) {
        if (current_bit & mask) { UNITY_OUTPUT_CHAR((current_bit & number) ? '1' : '0'); }
        else { UNITY_OUTPUT_CHAR('X'); }
        current_bit >>= 1;
    }
}

void UnityPrintFloat(const UNITY_DOUBLE input_number)
{
    static const int sig_digits = 7;
    static const UNITY_INT32 min_scaled = 1000000;
    static const UNITY_INT32 max_scaled = 10000000;
    static const UNITY_DOUBLE epsilon = UNITY_FLOAT_PRECISION;

    UNITY_DOUBLE number = input_number;

    if (UNITY_ABS(number) < epsilon) {
        UnityPrint("0");
    } else if (UNITY_IS_NAN(number)) {
        UnityPrint(UnityStrNaN);
    } else if (UNITY_IS_INF(number)) {
        UnityPrint(number < 0.0f ? UnityStrNegInf : UnityStrInf);
    } else {
        UNITY_INT32 n_int = 0, n;
        int exponent = 0, decimals, digits;
        char buf[16] = {0};

        if (number < 0.0f) { UNITY_OUTPUT_CHAR('-'); number = -number; }

        if (number < 1.0f) {
            UNITY_DOUBLE factor = 1.0f;
            while (number < (UNITY_DOUBLE)max_scaled / 1e10f) { number *= 1e10f; exponent -= 10; }
            while (number * factor < (UNITY_DOUBLE)min_scaled) { factor *= 10.0f; exponent--; }
            number *= factor;
        } else if (number > (UNITY_DOUBLE)max_scaled) {
            UNITY_DOUBLE divisor = 1.0f;
            while (number > (UNITY_DOUBLE)min_scaled * 1e10f) { number /= 1e10f; exponent += 10; }
            while (number / divisor > (UNITY_DOUBLE)max_scaled) { divisor *= 10.0f; exponent++; }
            number /= divisor;
        } else {
            UNITY_DOUBLE factor = 1.0f;
            n_int = (UNITY_INT32)number;
            number -= (UNITY_DOUBLE)n_int;
            while (n_int < min_scaled) { n_int *= 10; factor *= 10.0f; exponent--; }
            number *= factor;
        }

        {
            UNITY_DOUBLE two_number = number + number;
            UNITY_INT32 two_n_trunc = (UNITY_INT32)two_number;
            n = (two_n_trunc + 1) / 2;
            if ((n & 1) && (two_n_trunc & 1) && !((UNITY_DOUBLE)two_n_trunc < two_number)) n--;
        }
        n += n_int;
        if (n >= max_scaled) { n = min_scaled; exponent++; }

        decimals = ((exponent <= 0) && (exponent >= -(sig_digits + 3))) ? (-exponent) : (sig_digits - 1);
        exponent += decimals;

        while ((decimals > 0) && ((n % 10) == 0)) { n /= 10; decimals--; }

        digits = 0;
        while ((n != 0) || (digits <= decimals)) { buf[digits++] = (char)('0' + n % 10); n /= 10; }

        while (digits > 0) {
            if (digits == decimals) { UNITY_OUTPUT_CHAR('.'); }
            UNITY_OUTPUT_CHAR(buf[--digits]);
        }

        if (exponent != 0) {
            UNITY_OUTPUT_CHAR('e');
            if (exponent < 0) { UNITY_OUTPUT_CHAR('-'); exponent = -exponent; }
            else { UNITY_OUTPUT_CHAR('+'); }
            digits = 0;
            while ((exponent != 0) || (digits < 2)) { buf[digits++] = (char)('0' + exponent % 10); exponent /= 10; }
            while (digits > 0) { UNITY_OUTPUT_CHAR(buf[--digits]); }
        }
    }
}

static void UnityTestResultsBegin(const char* file, const UNITY_LINE_TYPE line)
{
    UnityPrint(file); UNITY_OUTPUT_CHAR(':');
    UnityPrintNumber((UNITY_INT)line); UNITY_OUTPUT_CHAR(':');
    UnityPrint(Unity.CurrentTestName); UNITY_OUTPUT_CHAR(':');
}

static void UnityTestResultsFailBegin(const UNITY_LINE_TYPE line)
{
    UnityTestResultsBegin(Unity.TestFile, line);
    UnityPrint(UnityStrFail); UNITY_OUTPUT_CHAR(':');
}

void UnityConcludeTest(void)
{
    if (Unity.CurrentTestIgnored) { Unity.TestIgnores++; }
    else if (!Unity.CurrentTestFailed) {
        UnityTestResultsBegin(Unity.TestFile, Unity.CurrentTestLineNumber);
        UnityPrint(UnityStrPass);
    } else { Unity.TestFailures++; }
    Unity.CurrentTestFailed = 0;
    Unity.CurrentTestIgnored = 0;
    UNITY_PRINT_EXEC_TIME();
    UNITY_PRINT_EOL();
    UNITY_FLUSH_CALL();
}

static void UnityAddMsgIfSpecified(const char* msg)
{
    if (Unity.CurrentDetail1) {
        UnityPrint(UnityStrSpacer); UnityPrint(UnityStrDetail1Name); UnityPrint(Unity.CurrentDetail1);
        if (Unity.CurrentDetail2) { UnityPrint(UnityStrDetail2Name); UnityPrint(Unity.CurrentDetail2); }
    }
    if (msg) { UnityPrint(UnityStrSpacer); UnityPrint(msg); }
}

static void UnityPrintExpectedAndActualStrings(const char* expected, const char* actual, UNITY_UINT32 i_diff)
{
    UnityPrint(UnityStrExpected);
    if (expected != NULL) { UNITY_OUTPUT_CHAR('\''); UnityPrint(expected); UNITY_OUTPUT_CHAR('\''); }
    else { UnityPrint(UnityStrNull); }
    UnityPrint(UnityStrWas);
    if (actual != NULL) { UNITY_OUTPUT_CHAR('\''); UnityPrint(actual); UNITY_OUTPUT_CHAR('\''); }
    else { UnityPrint(UnityStrNull); }
    (void)i_diff;
}

static int UnityIsOneArrayNull(UNITY_INTERNAL_PTR expected, UNITY_INTERNAL_PTR actual,
                               const UNITY_LINE_TYPE lineNumber, const char* msg)
{
    if (expected == actual) { return 0; }
    if (expected == NULL) {
        UnityTestResultsFailBegin(lineNumber); UnityPrint(UnityStrNullPointerForExpected);
        UnityAddMsgIfSpecified(msg); return 1;
    }
    if (actual == NULL) {
        UnityTestResultsFailBegin(lineNumber); UnityPrint(UnityStrNullPointerForActual);
        UnityAddMsgIfSpecified(msg); return 1;
    }
    return 0;
}

#define UnityPrintPointlessAndBail() \
do { UnityTestResultsFailBegin(lineNumber); UnityPrint(UnityStrPointless); UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL; } while (0)

void UnityAssertBits(const UNITY_INT mask, const UNITY_INT expected, const UNITY_INT actual,
                     const char* msg, const UNITY_LINE_TYPE lineNumber)
{
    RETURN_IF_FAIL_OR_IGNORE;
    if ((mask & expected) != (mask & actual)) {
        UnityTestResultsFailBegin(lineNumber);
        UnityPrint(UnityStrExpected); UnityPrintMask((UNITY_UINT)mask, (UNITY_UINT)expected);
        UnityPrint(UnityStrWas); UnityPrintMask((UNITY_UINT)mask, (UNITY_UINT)actual);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertEqualIntNumber(const UNITY_INT expected, const UNITY_INT actual, const char* msg,
                               const UNITY_LINE_TYPE lineNumber, const UNITY_DISPLAY_STYLE_T style)
{
    RETURN_IF_FAIL_OR_IGNORE;
    if (expected != actual) {
        UnityTestResultsFailBegin(lineNumber);
        UnityPrint(UnityStrExpected); UnityPrintIntNumberByStyle(expected, style);
        UnityPrint(UnityStrWas); UnityPrintIntNumberByStyle(actual, style);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertEqualUintNumber(const UNITY_UINT expected, const UNITY_UINT actual, const char* msg,
                                const UNITY_LINE_TYPE lineNumber, const UNITY_DISPLAY_STYLE_T style)
{
    RETURN_IF_FAIL_OR_IGNORE;
    if (expected != actual) {
        UnityTestResultsFailBegin(lineNumber);
        UnityPrint(UnityStrExpected); UnityPrintUintNumberByStyle(expected, style);
        UnityPrint(UnityStrWas); UnityPrintUintNumberByStyle(actual, style);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertIntGreaterOrLessOrEqualNumber(const UNITY_INT threshold, const UNITY_INT actual,
                                              const UNITY_COMPARISON_T compare, const char *msg,
                                              const UNITY_LINE_TYPE lineNumber, const UNITY_DISPLAY_STYLE_T style)
{
    int failed = 0;
    RETURN_IF_FAIL_OR_IGNORE;
    if ((threshold == actual) && !(compare & UNITY_EQUAL_TO)) { failed = 1; }
    if ((actual > threshold) && (compare & UNITY_SMALLER_THAN)) { failed = 1; }
    if ((actual < threshold) && (compare & UNITY_GREATER_THAN)) { failed = 1; }
    if (failed) {
        UnityTestResultsFailBegin(lineNumber);
        UnityPrint(UnityStrExpected); UnityPrintIntNumberByStyle(actual, style);
        if (compare & UNITY_GREATER_THAN) { UnityPrint(UnityStrGt); }
        if (compare & UNITY_SMALLER_THAN) { UnityPrint(UnityStrLt); }
        if (compare & UNITY_EQUAL_TO) { UnityPrint(UnityStrOrEqual); }
        if (compare == UNITY_NOT_EQUAL) { UnityPrint(UnityStrNotEqual); }
        UnityPrintIntNumberByStyle(threshold, style);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertUintGreaterOrLessOrEqualNumber(const UNITY_UINT threshold, const UNITY_UINT actual,
                                               const UNITY_COMPARISON_T compare, const char *msg,
                                               const UNITY_LINE_TYPE lineNumber, const UNITY_DISPLAY_STYLE_T style)
{
    int failed = 0;
    RETURN_IF_FAIL_OR_IGNORE;
    if ((threshold == actual) && !(compare & UNITY_EQUAL_TO)) { failed = 1; }
    if ((actual > threshold) && (compare & UNITY_SMALLER_THAN)) { failed = 1; }
    if ((actual < threshold) && (compare & UNITY_GREATER_THAN)) { failed = 1; }
    if (failed) {
        UnityTestResultsFailBegin(lineNumber);
        UnityPrint(UnityStrExpected); UnityPrintUintNumberByStyle(actual, style);
        if (compare & UNITY_GREATER_THAN) { UnityPrint(UnityStrGt); }
        if (compare & UNITY_SMALLER_THAN) { UnityPrint(UnityStrLt); }
        if (compare & UNITY_EQUAL_TO) { UnityPrint(UnityStrOrEqual); }
        if (compare == UNITY_NOT_EQUAL) { UnityPrint(UnityStrNotEqual); }
        UnityPrintUintNumberByStyle(threshold, style);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertEqualIntArray(UNITY_INTERNAL_PTR expected, UNITY_INTERNAL_PTR actual,
                              const UNITY_UINT32 num_elements, const char* msg,
                              const UNITY_LINE_TYPE lineNumber, const UNITY_DISPLAY_STYLE_T style,
                              const UNITY_FLAGS_T flags)
{
    UNITY_INT expect_val = 0, actual_val = 0;
    UNITY_UINT32 elements = num_elements;
    unsigned int length = style & 0xF, increment = 0;
    RETURN_IF_FAIL_OR_IGNORE;
    if (num_elements == 0) { UnityPrintPointlessAndBail(); }
    if (expected == actual) { return; }
    if (UnityIsOneArrayNull(expected, actual, lineNumber, msg)) { UNITY_FAIL_AND_BAIL; }

    while ((elements > 0) && (elements--)) {
        switch (length) {
            case 1: expect_val = *(UNITY_PTR_ATTRIBUTE const UNITY_INT8*)expected;
                    actual_val = *(UNITY_PTR_ATTRIBUTE const UNITY_INT8*)actual;
                    if (style & (UNITY_DISPLAY_RANGE_UINT | UNITY_DISPLAY_RANGE_HEX)) { expect_val &= 0xFF; actual_val &= 0xFF; }
                    increment = sizeof(UNITY_INT8); break;
            case 2: expect_val = *(UNITY_PTR_ATTRIBUTE const UNITY_INT16*)expected;
                    actual_val = *(UNITY_PTR_ATTRIBUTE const UNITY_INT16*)actual;
                    if (style & (UNITY_DISPLAY_RANGE_UINT | UNITY_DISPLAY_RANGE_HEX)) { expect_val &= 0xFFFF; actual_val &= 0xFFFF; }
                    increment = sizeof(UNITY_INT16); break;
            default:
            case 4: expect_val = *(UNITY_PTR_ATTRIBUTE const UNITY_INT32*)expected;
                    actual_val = *(UNITY_PTR_ATTRIBUTE const UNITY_INT32*)actual;
                    increment = sizeof(UNITY_INT32); length = 4; break;
        }
        if (expect_val != actual_val) {
            UnityTestResultsFailBegin(lineNumber); UnityPrint(UnityStrElement);
            UnityPrintNumberUnsigned(num_elements - elements - 1);
            UnityPrint(UnityStrExpected); UnityPrintIntNumberByStyle(expect_val, style);
            UnityPrint(UnityStrWas); UnityPrintIntNumberByStyle(actual_val, style);
            UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
        }
        if (flags == UNITY_ARRAY_TO_ARRAY) { expected = (UNITY_INTERNAL_PTR)((const char*)expected + increment); }
        actual = (UNITY_INTERNAL_PTR)((const char*)actual + increment);
    }
}

static int UnityFloatsWithin(UNITY_FLOAT delta, UNITY_FLOAT expected, UNITY_FLOAT actual)
{
    UNITY_FLOAT diff;
    if (UNITY_IS_INF(expected) && UNITY_IS_INF(actual) && (((expected) < 0) == ((actual) < 0))) return 1;
    diff = (actual) - (expected);
    if ((diff) < 0) diff = -(diff);
    if ((delta) < 0) delta = -(delta);
    return !(UNITY_IS_NAN(diff) || UNITY_IS_INF(diff) || ((diff) > (delta)));
}

void UnityAssertWithinFloatArray(const UNITY_FLOAT delta, UNITY_PTR_ATTRIBUTE const UNITY_FLOAT* expected,
                                 UNITY_PTR_ATTRIBUTE const UNITY_FLOAT* actual, const UNITY_UINT32 num_elements,
                                 const char* msg, const UNITY_LINE_TYPE lineNumber, const UNITY_FLAGS_T flags)
{
    UNITY_UINT32 elements = num_elements;
    UNITY_PTR_ATTRIBUTE const UNITY_FLOAT* ptr_exp = expected;
    UNITY_PTR_ATTRIBUTE const UNITY_FLOAT* ptr_act = actual;
    UNITY_FLOAT in_delta = delta, current_delta = delta;
    RETURN_IF_FAIL_OR_IGNORE;
    if (elements == 0) { UnityPrintPointlessAndBail(); }
    if (UNITY_IS_INF(in_delta)) { return; }
    if (UNITY_IS_NAN(in_delta)) { UnityPrintPointlessAndBail(); }
    if (expected == actual) { return; }
    if (UnityIsOneArrayNull((UNITY_INTERNAL_PTR)expected, (UNITY_INTERNAL_PTR)actual, lineNumber, msg)) { UNITY_FAIL_AND_BAIL; }
    if (in_delta < 0) { in_delta = -in_delta; }
    while (elements--) {
        current_delta = *ptr_exp * UNITY_FLOAT_PRECISION;
        if (current_delta < 0) { current_delta = -current_delta; }
        if (!UnityFloatsWithin(in_delta + current_delta, *ptr_exp, *ptr_act)) {
            UnityTestResultsFailBegin(lineNumber); UnityPrint(UnityStrElement);
            UnityPrintNumberUnsigned(num_elements - elements - 1);
            UnityPrint(UnityStrExpected); UnityPrintFloat((UNITY_DOUBLE)*ptr_exp);
            UnityPrint(UnityStrWas); UnityPrintFloat((UNITY_DOUBLE)*ptr_act);
            UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
        }
        if (flags == UNITY_ARRAY_TO_ARRAY) { ptr_exp++; }
        ptr_act++;
    }
}

void UnityAssertFloatsWithin(const UNITY_FLOAT delta, const UNITY_FLOAT expected, const UNITY_FLOAT actual,
                             const char* msg, const UNITY_LINE_TYPE lineNumber)
{
    RETURN_IF_FAIL_OR_IGNORE;
    if (!UnityFloatsWithin(delta, expected, actual)) {
        UnityTestResultsFailBegin(lineNumber);
        UnityPrint(UnityStrExpected); UnityPrintFloat((UNITY_DOUBLE)expected);
        UnityPrint(UnityStrWas); UnityPrintFloat((UNITY_DOUBLE)actual);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertFloatsNotWithin(const UNITY_FLOAT delta, const UNITY_FLOAT expected, const UNITY_FLOAT actual,
                                const char* msg, const UNITY_LINE_TYPE lineNumber)
{
    RETURN_IF_FAIL_OR_IGNORE;
    if (UnityFloatsWithin(delta, expected, actual)) {
        UnityTestResultsFailBegin(lineNumber);
        UnityPrint(UnityStrExpected); UnityPrintFloat((UNITY_DOUBLE)expected);
        UnityPrint(UnityStrNotEqual); UnityPrintFloat((UNITY_DOUBLE)actual);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertGreaterOrLessFloat(const UNITY_FLOAT threshold, const UNITY_FLOAT actual,
                                   const UNITY_COMPARISON_T compare, const char* msg,
                                   const UNITY_LINE_TYPE lineNumber)
{
    int failed = 0;
    RETURN_IF_FAIL_OR_IGNORE;
    if (!(actual < threshold) && (compare & UNITY_SMALLER_THAN)) { failed = 1; }
    if (!(actual > threshold) && (compare & UNITY_GREATER_THAN)) { failed = 1; }
    if ((compare & UNITY_EQUAL_TO) && UnityFloatsWithin(threshold * UNITY_FLOAT_PRECISION, threshold, actual)) { failed = 0; }
    if (failed) {
        UnityTestResultsFailBegin(lineNumber);
        UnityPrint(UnityStrExpected); UnityPrintFloat(actual);
        if (compare & UNITY_GREATER_THAN) { UnityPrint(UnityStrGt); }
        if (compare & UNITY_SMALLER_THAN) { UnityPrint(UnityStrLt); }
        if (compare & UNITY_EQUAL_TO) { UnityPrint(UnityStrOrEqual); }
        UnityPrintFloat(threshold);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertFloatSpecial(const UNITY_FLOAT actual, const char* msg, const UNITY_LINE_TYPE lineNumber,
                             const UNITY_FLOAT_TRAIT_T style)
{
    const char* trait_names[] = {UnityStrInf, UnityStrNegInf, UnityStrNaN, UnityStrDet};
    UNITY_INT should_be_trait = ((UNITY_INT)style & 1);
    UNITY_INT is_trait = !should_be_trait;
    UNITY_INT trait_index = (UNITY_INT)(style >> 1);
    RETURN_IF_FAIL_OR_IGNORE;
    switch (style) {
        case UNITY_FLOAT_IS_INF: case UNITY_FLOAT_IS_NOT_INF: is_trait = UNITY_IS_INF(actual) && (actual > 0); break;
        case UNITY_FLOAT_IS_NEG_INF: case UNITY_FLOAT_IS_NOT_NEG_INF: is_trait = UNITY_IS_INF(actual) && (actual < 0); break;
        case UNITY_FLOAT_IS_NAN: case UNITY_FLOAT_IS_NOT_NAN: is_trait = UNITY_IS_NAN(actual) ? 1 : 0; break;
        case UNITY_FLOAT_IS_DET: case UNITY_FLOAT_IS_NOT_DET: is_trait = !UNITY_IS_INF(actual) && !UNITY_IS_NAN(actual); break;
        default: trait_index = 0; trait_names[0] = UnityStrInvalidFloatTrait; break;
    }
    if (is_trait != should_be_trait) {
        UnityTestResultsFailBegin(lineNumber);
        UnityPrint(UnityStrExpected);
        if (!should_be_trait) { UnityPrint(UnityStrNot); }
        UnityPrint(trait_names[trait_index]);
        UnityPrint(UnityStrWas); UnityPrintFloat((UNITY_DOUBLE)actual);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertIntNumbersWithin(const UNITY_UINT delta, const UNITY_INT expected, const UNITY_INT actual,
                                 const char* msg, const UNITY_LINE_TYPE lineNumber, const UNITY_DISPLAY_STYLE_T style)
{
    RETURN_IF_FAIL_OR_IGNORE;
    if (actual > expected) { Unity.CurrentTestFailed = (((UNITY_UINT)actual - (UNITY_UINT)expected) > delta); }
    else { Unity.CurrentTestFailed = (((UNITY_UINT)expected - (UNITY_UINT)actual) > delta); }
    if (Unity.CurrentTestFailed) {
        UnityTestResultsFailBegin(lineNumber);
        UnityPrint(UnityStrDelta); UnityPrintIntNumberByStyle((UNITY_INT)delta, style);
        UnityPrint(UnityStrExpected); UnityPrintIntNumberByStyle(expected, style);
        UnityPrint(UnityStrWas); UnityPrintIntNumberByStyle(actual, style);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertUintNumbersWithin(const UNITY_UINT delta, const UNITY_UINT expected, const UNITY_UINT actual,
                                  const char* msg, const UNITY_LINE_TYPE lineNumber, const UNITY_DISPLAY_STYLE_T style)
{
    RETURN_IF_FAIL_OR_IGNORE;
    if (actual > expected) { Unity.CurrentTestFailed = ((actual - expected) > delta); }
    else { Unity.CurrentTestFailed = ((expected - actual) > delta); }
    if (Unity.CurrentTestFailed) {
        UnityTestResultsFailBegin(lineNumber);
        UnityPrint(UnityStrDelta); UnityPrintUintNumberByStyle(delta, style);
        UnityPrint(UnityStrExpected); UnityPrintUintNumberByStyle(expected, style);
        UnityPrint(UnityStrWas); UnityPrintUintNumberByStyle(actual, style);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertNumbersArrayWithin(const UNITY_UINT delta, UNITY_INTERNAL_PTR expected, UNITY_INTERNAL_PTR actual,
                                   const UNITY_UINT32 num_elements, const char* msg,
                                   const UNITY_LINE_TYPE lineNumber, const UNITY_DISPLAY_STYLE_T style,
                                   const UNITY_FLAGS_T flags)
{
    UNITY_UINT32 elements = num_elements;
    unsigned int length = style & 0xF, increment = 0;
    RETURN_IF_FAIL_OR_IGNORE;
    if (num_elements == 0) { UnityPrintPointlessAndBail(); }
    if (expected == actual) { return; }
    if (UnityIsOneArrayNull(expected, actual, lineNumber, msg)) { UNITY_FAIL_AND_BAIL; }
    while ((elements > 0) && (elements--)) {
        UNITY_INT expect_val, actual_val;
        switch (length) {
            case 1: expect_val = (UNITY_INT)*(UNITY_PTR_ATTRIBUTE const UNITY_UINT8*)expected;
                    actual_val = (UNITY_INT)*(UNITY_PTR_ATTRIBUTE const UNITY_UINT8*)actual;
                    increment = sizeof(UNITY_UINT8); break;
            case 2: expect_val = (UNITY_INT)*(UNITY_PTR_ATTRIBUTE const UNITY_UINT16*)expected;
                    actual_val = (UNITY_INT)*(UNITY_PTR_ATTRIBUTE const UNITY_UINT16*)actual;
                    increment = sizeof(UNITY_UINT16); break;
            default:
            case 4: expect_val = *(UNITY_PTR_ATTRIBUTE const UNITY_INT32*)expected;
                    actual_val = *(UNITY_PTR_ATTRIBUTE const UNITY_INT32*)actual;
                    increment = sizeof(UNITY_INT32); length = 4; break;
        }
        if (actual_val > expect_val) { Unity.CurrentTestFailed = (((UNITY_UINT)actual_val - (UNITY_UINT)expect_val) > delta); }
        else { Unity.CurrentTestFailed = (((UNITY_UINT)expect_val - (UNITY_UINT)actual_val) > delta); }
        if (Unity.CurrentTestFailed) {
            UnityTestResultsFailBegin(lineNumber);
            UnityPrint(UnityStrDelta); UnityPrintIntNumberByStyle((UNITY_INT)delta, style);
            UnityPrint(UnityStrElement); UnityPrintNumberUnsigned(num_elements - elements - 1);
            UnityPrint(UnityStrExpected); UnityPrintIntNumberByStyle(expect_val, style);
            UnityPrint(UnityStrWas); UnityPrintIntNumberByStyle(actual_val, style);
            UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
        }
        if (flags == UNITY_ARRAY_TO_ARRAY) { expected = (UNITY_INTERNAL_PTR)((const char*)expected + increment); }
        actual = (UNITY_INTERNAL_PTR)((const char*)actual + increment);
    }
}

void UnityAssertEqualString(const char* expected, const char* actual, const char* msg,
                            const UNITY_LINE_TYPE lineNumber)
{
    UNITY_UINT32 i = 0, i_diff = 0;
    RETURN_IF_FAIL_OR_IGNORE;
    if (expected && actual) {
        for (i = 0; expected[i] || actual[i]; i++) {
            if (expected[i] != actual[i]) { Unity.CurrentTestFailed = 1; i_diff = i; break; }
        }
    } else { if (expected || actual) { Unity.CurrentTestFailed = 1; } }
    if (Unity.CurrentTestFailed) {
        UnityTestResultsFailBegin(lineNumber);
        UnityPrintExpectedAndActualStrings(expected, actual, i_diff);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertEqualStringLen(const char* expected, const char* actual, const UNITY_UINT32 length,
                               const char* msg, const UNITY_LINE_TYPE lineNumber)
{
    UNITY_UINT32 i = 0, i_diff = 0;
    RETURN_IF_FAIL_OR_IGNORE;
    if (expected && actual) {
        for (i = 0; (i < length) && (expected[i] || actual[i]); i++) {
            if (expected[i] != actual[i]) { Unity.CurrentTestFailed = 1; i_diff = i; break; }
        }
    } else { if (expected || actual) { Unity.CurrentTestFailed = 1; } }
    if (Unity.CurrentTestFailed) {
        UnityTestResultsFailBegin(lineNumber);
        UnityPrintExpectedAndActualStrings(expected, actual, i_diff);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertNotEqualString(const char* expected, const char* actual, const char* msg,
                               const UNITY_LINE_TYPE lineNumber)
{
    UNITY_UINT32 i;
    RETURN_IF_FAIL_OR_IGNORE;
    if (expected == actual) { Unity.CurrentTestFailed = 1; }
    else if ((expected == NULL) || (actual == NULL)) { return; }
    else {
        for (i = 0; expected[i] || actual[i]; i++) {
            if (expected[i] != actual[i]) { return; }
        }
        Unity.CurrentTestFailed = 1;
    }
    if (Unity.CurrentTestFailed) {
        UnityTestResultsFailBegin(lineNumber);
        UnityPrint(UnityStrExpected);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertNotEqualStringLen(const char* expected, const char* actual, const UNITY_UINT32 length,
                                  const char* msg, const UNITY_LINE_TYPE lineNumber)
{
    UNITY_UINT32 i;
    RETURN_IF_FAIL_OR_IGNORE;
    if (length == 0) { UnityPrintPointlessAndBail(); }
    if (expected == actual) { Unity.CurrentTestFailed = 1; }
    else if ((expected == NULL) || (actual == NULL)) { return; }
    else {
        for (i = 0; (i < length) && (expected[i] || actual[i]); i++) {
            if (expected[i] != actual[i]) { return; }
        }
        Unity.CurrentTestFailed = 1;
    }
    if (Unity.CurrentTestFailed) {
        UnityTestResultsFailBegin(lineNumber);
        UnityPrintExpectedAndActualStrings(expected, actual, length);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertEqualStringArray(UNITY_INTERNAL_PTR expected, const char** actual,
                                 const UNITY_UINT32 num_elements, const char* msg,
                                 const UNITY_LINE_TYPE lineNumber, const UNITY_FLAGS_T flags)
{
    UNITY_UINT32 i = 0, i_diff = 0, j = 0;
    const char* expd = NULL;
    const char* act = NULL;
    RETURN_IF_FAIL_OR_IGNORE;
    if (num_elements == 0) { UnityPrintPointlessAndBail(); }
    if ((const void*)expected == (const void*)actual) { return; }
    if (UnityIsOneArrayNull((UNITY_INTERNAL_PTR)expected, (UNITY_INTERNAL_PTR)actual, lineNumber, msg)) { UNITY_FAIL_AND_BAIL; }
    if (flags != UNITY_ARRAY_TO_ARRAY) { expd = (const char*)expected; }
    do {
        act = actual[j];
        if (flags == UNITY_ARRAY_TO_ARRAY) { expd = ((const char* const*)expected)[j]; }
        if (expd && act) {
            for (i = 0; expd[i] || act[i]; i++) {
                if (expd[i] != act[i]) { Unity.CurrentTestFailed = 1; i_diff = i; break; }
            }
        } else { if (expd != act) { Unity.CurrentTestFailed = 1; } }
        if (Unity.CurrentTestFailed) {
            UnityTestResultsFailBegin(lineNumber);
            if (num_elements > 1) { UnityPrint(UnityStrElement); UnityPrintNumberUnsigned(j); }
            UnityPrintExpectedAndActualStrings(expd, act, i_diff);
            UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
        }
    } while (++j < num_elements);
}

void UnityAssertNotEqualMemory(UNITY_INTERNAL_PTR expected, UNITY_INTERNAL_PTR actual,
                               const UNITY_UINT32 length, const char* msg, const UNITY_LINE_TYPE lineNumber)
{
    UNITY_PTR_ATTRIBUTE const unsigned char* ptr_exp = (UNITY_PTR_ATTRIBUTE const unsigned char*)expected;
    UNITY_PTR_ATTRIBUTE const unsigned char* ptr_act = (UNITY_PTR_ATTRIBUTE const unsigned char*)actual;
    UNITY_UINT32 bytes;
    RETURN_IF_FAIL_OR_IGNORE;
    if (length == 0) { UnityPrintPointlessAndBail(); }
    if (expected == actual) { Unity.CurrentTestFailed = 1; }
    else if (expected == NULL || actual == NULL) { return; }
    else {
        bytes = length;
        while (bytes--) { if (*ptr_exp != *ptr_act) { return; } ptr_exp++; ptr_act++; }
        Unity.CurrentTestFailed = 1;
    }
    if (Unity.CurrentTestFailed) {
        UnityTestResultsFailBegin(lineNumber); UnityPrint(UnityStrMemory);
        UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
    }
}

void UnityAssertEqualMemory(UNITY_INTERNAL_PTR expected, UNITY_INTERNAL_PTR actual,
                            const UNITY_UINT32 length, const UNITY_UINT32 num_elements,
                            const char* msg, const UNITY_LINE_TYPE lineNumber, const UNITY_FLAGS_T flags)
{
    UNITY_PTR_ATTRIBUTE const unsigned char* ptr_exp = (UNITY_PTR_ATTRIBUTE const unsigned char*)expected;
    UNITY_PTR_ATTRIBUTE const unsigned char* ptr_act = (UNITY_PTR_ATTRIBUTE const unsigned char*)actual;
    UNITY_UINT32 elements = num_elements, bytes;
    RETURN_IF_FAIL_OR_IGNORE;
    if (elements == 0 || length == 0) { UnityPrintPointlessAndBail(); }
    if (expected == actual) { return; }
    if (UnityIsOneArrayNull(expected, actual, lineNumber, msg)) { UNITY_FAIL_AND_BAIL; }
    while (elements--) {
        bytes = length;
        while (bytes--) {
            if (*ptr_exp != *ptr_act) {
                UnityTestResultsFailBegin(lineNumber); UnityPrint(UnityStrMemory);
                if (num_elements > 1) { UnityPrint(UnityStrElement); UnityPrintNumberUnsigned(num_elements - elements - 1); }
                UnityPrint(UnityStrByte); UnityPrintNumberUnsigned(length - bytes - 1);
                UnityPrint(UnityStrExpected); UnityPrintIntNumberByStyle(*ptr_exp, UNITY_DISPLAY_STYLE_HEX8);
                UnityPrint(UnityStrWas); UnityPrintIntNumberByStyle(*ptr_act, UNITY_DISPLAY_STYLE_HEX8);
                UnityAddMsgIfSpecified(msg); UNITY_FAIL_AND_BAIL;
            }
            ptr_exp++; ptr_act++;
        }
        if (flags == UNITY_ARRAY_TO_VAL) { ptr_exp = (UNITY_PTR_ATTRIBUTE const unsigned char*)expected; }
    }
}

static union {
    UNITY_INT8 i8; UNITY_INT16 i16; UNITY_INT32 i32;
#ifdef UNITY_SUPPORT_64
    UNITY_INT64 i64;
#endif
    float f;
} UnityQuickCompare;

UNITY_INTERNAL_PTR UnityNumToPtr(const UNITY_INT num, const UNITY_UINT8 size)
{
    switch (size) {
        case 1: UnityQuickCompare.i8 = (UNITY_INT8)num; return (UNITY_INTERNAL_PTR)(&UnityQuickCompare.i8);
        case 2: UnityQuickCompare.i16 = (UNITY_INT16)num; return (UNITY_INTERNAL_PTR)(&UnityQuickCompare.i16);
#ifdef UNITY_SUPPORT_64
        case 8: UnityQuickCompare.i64 = (UNITY_INT64)num; return (UNITY_INTERNAL_PTR)(&UnityQuickCompare.i64);
#endif
        default: UnityQuickCompare.i32 = (UNITY_INT32)num; return (UNITY_INTERNAL_PTR)(&UnityQuickCompare.i32);
    }
}

UNITY_INTERNAL_PTR UnityFloatToPtr(const float num)
{
    UnityQuickCompare.f = num;
    return (UNITY_INTERNAL_PTR)(&UnityQuickCompare.f);
}

void UnityFail(const char* msg, const UNITY_LINE_TYPE line)
{
    RETURN_IF_FAIL_OR_IGNORE;
    UnityTestResultsBegin(Unity.TestFile, line);
    UnityPrint(UnityStrFail);
    UnityAddMsgIfSpecified(msg);
    UNITY_FAIL_AND_BAIL;
}

void UnityIgnore(const char* msg, const UNITY_LINE_TYPE line)
{
    RETURN_IF_FAIL_OR_IGNORE;
    UnityTestResultsBegin(Unity.TestFile, line);
    UnityPrint(UnityStrIgnore);
    if (msg != NULL) { UNITY_OUTPUT_CHAR(':'); UNITY_OUTPUT_CHAR(' '); UnityPrint(msg); }
    UNITY_IGNORE_AND_BAIL;
}

void UnityMessage(const char* msg, const UNITY_LINE_TYPE line)
{
    UnityTestResultsBegin(Unity.TestFile, line);
    UnityPrint("INFO");
    if (msg != NULL) { UNITY_OUTPUT_CHAR(':'); UNITY_OUTPUT_CHAR(' '); UnityPrint(msg); }
    UNITY_PRINT_EOL();
}

#ifndef UNITY_SKIP_DEFAULT_RUNNER
void UnityDefaultTestRun(UnityTestFunction Func, const char* FuncName, const int FuncLineNum)
{
    Unity.CurrentTestName = FuncName;
    Unity.CurrentTestLineNumber = (UNITY_LINE_TYPE)FuncLineNum;
    Unity.NumberOfTests++;
    UNITY_CLR_DETAILS();
    UNITY_EXEC_TIME_START();
    if (TEST_PROTECT()) { setUp(); Func(); }
    if (TEST_PROTECT()) { tearDown(); }
    UNITY_EXEC_TIME_STOP();
    UnityConcludeTest();
}
#endif

void UnitySetTestFile(const char* filename) { Unity.TestFile = filename; }

void UnityBegin(const char* filename)
{
    Unity.TestFile = filename;
    Unity.CurrentTestName = NULL;
    Unity.CurrentTestLineNumber = 0;
    Unity.NumberOfTests = 0;
    Unity.TestFailures = 0;
    Unity.TestIgnores = 0;
    Unity.CurrentTestFailed = 0;
    Unity.CurrentTestIgnored = 0;
    UNITY_CLR_DETAILS();
    UNITY_OUTPUT_START();
}

int UnityEnd(void)
{
    UNITY_PRINT_EOL();
    UnityPrint(UnityStrBreaker); UNITY_PRINT_EOL();
    UnityPrintNumber((UNITY_INT)(Unity.NumberOfTests)); UnityPrint(UnityStrResultsTests);
    UnityPrintNumber((UNITY_INT)(Unity.TestFailures)); UnityPrint(UnityStrResultsFailures);
    UnityPrintNumber((UNITY_INT)(Unity.TestIgnores)); UnityPrint(UnityStrResultsIgnored);
    UNITY_PRINT_EOL();
    UnityPrint(Unity.TestFailures == 0U ? UnityStrOk : UnityStrFail);
    UNITY_PRINT_EOL();
    UNITY_FLUSH_CALL();
    UNITY_OUTPUT_COMPLETE();
    return (int)(Unity.TestFailures);
}
