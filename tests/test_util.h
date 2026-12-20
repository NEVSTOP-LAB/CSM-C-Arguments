#ifndef CSM_ARGUMENTS_TEST_UTIL_H
#define CSM_ARGUMENTS_TEST_UTIL_H

#include "csm_arguments.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_test_failures = 0;
static int g_test_checks = 0;

#define TEST_CHECK(condition)                                                      \
    do {                                                                           \
        ++g_test_checks;                                                           \
        if (!(condition)) {                                                        \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__,       \
                    #condition);                                                   \
        }                                                                          \
    } while (0)

#define TEST_CHECK_MSG(condition, ...)                                             \
    do {                                                                           \
        ++g_test_checks;                                                           \
        if (!(condition)) {                                                        \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: CHECK failed: %s: ", __FILE__, __LINE__,       \
                    #condition);                                                   \
            fprintf(stderr, __VA_ARGS__);                                          \
            fputc('\n', stderr);                                                   \
        }                                                                          \
    } while (0)

#define TEST_OK(expression)                                                        \
    do {                                                                           \
        csm_arg_status_t test_status_ = (expression);                              \
        ++g_test_checks;                                                           \
        if (test_status_ != CSM_ARG_OK) {                                          \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: expected OK from %s, got %s: %s\n", __FILE__,  \
                    __LINE__, #expression, csm_arg_status_name(test_status_),      \
                    csm_arg_last_error());                                         \
        }                                                                          \
    } while (0)

#define TEST_ERROR(expression)                                                     \
    do {                                                                           \
        csm_arg_status_t test_status_ = (expression);                              \
        ++g_test_checks;                                                           \
        if (test_status_ == CSM_ARG_OK) {                                          \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: expected an error from %s, but it succeeded\n",\
                    __FILE__, __LINE__, #expression);                              \
        }                                                                          \
    } while (0)

#define TEST_FORMAT_ERROR(expression)                                              \
    do {                                                                           \
        csm_arg_status_t test_status_ = (expression);                              \
        ++g_test_checks;                                                           \
        if (test_status_ != CSM_ARG_ERROR_FORMAT) {                                \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: expected FORMAT error from %s, got %s: %s\n",  \
                    __FILE__, __LINE__, #expression, csm_arg_status_name(test_status_), \
                    csm_arg_last_error());                                         \
        }                                                                          \
    } while (0)

#define TEST_INT_EQ(actual, expected)                                              \
    do {                                                                           \
        long long test_actual_ = (long long)(actual);                              \
        long long test_expected_ = (long long)(expected);                          \
        ++g_test_checks;                                                           \
        if (test_actual_ != test_expected_) {                                      \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s == %lld, expected %lld\n", __FILE__,        \
                    __LINE__, #actual, test_actual_, test_expected_);              \
        }                                                                          \
    } while (0)

#define TEST_U64_EQ(actual, expected)                                              \
    do {                                                                           \
        unsigned long long test_actual_ = (unsigned long long)(actual);            \
        unsigned long long test_expected_ = (unsigned long long)(expected);        \
        ++g_test_checks;                                                           \
        if (test_actual_ != test_expected_) {                                      \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s == %llu, expected %llu\n", __FILE__,        \
                    __LINE__, #actual, test_actual_, test_expected_);              \
        }                                                                          \
    } while (0)

#define TEST_DOUBLE_EQ(actual, expected)                                           \
    do {                                                                           \
        double test_actual_ = (double)(actual);                                    \
        double test_expected_ = (double)(expected);                                \
        ++g_test_checks;                                                           \
        if (!(test_actual_ == test_expected_ ||                                    \
              (isnan(test_actual_) && isnan(test_expected_)))) {                   \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s == %.17g, expected %.17g\n", __FILE__,      \
                    __LINE__, #actual, test_actual_, test_expected_);              \
        }                                                                          \
    } while (0)

#define TEST_DOUBLE_NEAR(actual, expected, tolerance)                              \
    do {                                                                           \
        double test_actual_ = (double)(actual);                                    \
        double test_expected_ = (double)(expected);                                \
        double test_tolerance_ = (double)(tolerance);                              \
        ++g_test_checks;                                                           \
        if (!(fabs(test_actual_ - test_expected_) <= test_tolerance_)) {           \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s == %.17g, expected %.17g (+-%.17g)\n",      \
                    __FILE__, __LINE__, #actual, test_actual_, test_expected_,     \
                    test_tolerance_);                                              \
        }                                                                          \
    } while (0)

static inline int test_view_eq(csm_arg_str_view_t view, const char *expected)
{
    size_t expected_len = strlen(expected);
    return view.len == expected_len &&
           (expected_len == 0 || memcmp(view.data, expected, expected_len) == 0);
}

#define TEST_STR_EQ(view, expected)                                                \
    do {                                                                           \
        csm_arg_str_view_t test_view_ = (view);                                    \
        const char *test_expected_ = (expected);                                   \
        ++g_test_checks;                                                           \
        if (!test_view_eq(test_view_, test_expected_)) {                           \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s == \"%.*s\", expected \"%s\"\n", __FILE__,  \
                    __LINE__, #view, (int)test_view_.len,                          \
                    test_view_.data != NULL ? test_view_.data : "", test_expected_); \
        }                                                                          \
    } while (0)

static inline int test_hex_nibble(int ch)
{
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return ch - 'a' + 10;
    }
    if (ch >= 'A' && ch <= 'F') {
        return ch - 'A' + 10;
    }
    return -1;
}

static inline int test_hex_eq(const uint8_t *data, size_t len, const char *expected_hex)
{
    size_t index = 0;
    size_t pos = 0;
    int high = -1;
    for (; expected_hex[pos] != '\0'; ++pos) {
        int digit;
        if (expected_hex[pos] == ' ' || expected_hex[pos] == '\t' ||
            expected_hex[pos] == '\n' || expected_hex[pos] == '\r') {
            continue;
        }
        digit = test_hex_nibble((unsigned char)expected_hex[pos]);
        if (digit < 0) {
            return 0;
        }
        if (high < 0) {
            high = digit;
        } else {
            if (index >= len || data[index] != (uint8_t)((high << 4) | digit)) {
                return 0;
            }
            ++index;
            high = -1;
        }
    }
    return high < 0 && index == len;
}

#define TEST_BYTES_HEX_EQ(data, len, expected_hex)                                 \
    do {                                                                           \
        const uint8_t *test_data_ = (const uint8_t *)(data);                       \
        size_t test_len_ = (size_t)(len);                                          \
        const char *test_expected_ = (expected_hex);                               \
        ++g_test_checks;                                                           \
        if (!test_hex_eq(test_data_, test_len_, test_expected_)) {                 \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s bytes differ from expected hex\n",          \
                    __FILE__, __LINE__, #data);                                    \
        }                                                                          \
    } while (0)

#define TEST_HEXSTR_EQ(str, expected_hex)                                          \
    do {                                                                           \
        csm_arg_str_t test_str_ = (str);                                           \
        TEST_BYTES_HEX_EQ((const uint8_t *)test_str_.data, test_str_.len,          \
                          expected_hex);                                           \
    } while (0)

#define TEST_SUMMARY()                                                             \
    (printf("%s: %d checks, %d failures\n", __func__, g_test_checks,              \
            g_test_failures),                                                       \
     g_test_failures == 0 ? 0 : 1)

#endif /* CSM_ARGUMENTS_TEST_UTIL_H */
