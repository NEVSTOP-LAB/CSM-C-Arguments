/* LabVIEW measured ERRSTR samples. */

#ifndef CSM_ARGUMENTS_TESTS_SAMPLES_ERRSTR_SAMPLES_H
#define CSM_ARGUMENTS_TESTS_SAMPLES_ERRSTR_SAMPLES_H

#include <stddef.h>
#include <stdint.h>

typedef struct lv_error_to_argument_case {
    int status;
    int64_t code;
    const char *source;
    const char *expected;
} lv_error_to_argument_case_t;

static const lv_error_to_argument_case_t LV_ERROR_TO_ARGUMENT[] = {
    {1, -1LL, "plain", "<ErrStr>[Error: -1]plain"},
    {1, 42LL, "a,b;c", "<ErrStr>[Error: 42]a%2Cb%3Bc"},
    {1, 42LL, "100%", "<ErrStr>[Error: 42]100%25"},
    {0, 1LL, "warning text", "<ErrStr>[Warning: 1]warning text"},
    {1, 7LL, "line1\r\nline2", "<ErrStr>[Error: 7]line1%0D%0Aline2"},
    {0, 0LL, "text", ""},
    {1, 0LL, "", ""},
    {1, 0LL, "source", ""},
    {0, -2LL, "neg warning", "<ErrStr>[Warning: -2]neg warning"},
    {1, -2147483648LL, "min", "<ErrStr>[Error: -2147483648]min"},
    {1, 2147483647LL, "max", "<ErrStr>[Error: 2147483647]max"},
    {1, 1LL, "", "<ErrStr>[Error: 1]"},
    {1, 1LL, "<>", "<ErrStr>[Error: 1]<>"},
    {1, 1LL, "a->b", "<ErrStr>[Error: 1]a%2D%3Eb"},
    {1, 1LL, "a\tb", "<ErrStr>[Error: 1]a%09b"},
    {1, 1LL, "中文", "<ErrStr>[Error: 1]中文"},
    {1, 1LL, "[Error: 5]text", "<ErrStr>[Error: 1][Error: 5]text"},
    {1, 1LL, "a;b", "<ErrStr>[Error: 1]a%3Bb"},
    {1, 1LL, "C:\\path\\x", "<ErrStr>[Error: 1]C:\\path\\x"},
    {1, 1LL, "\"quoted text\"", "<ErrStr>[Error: 1]\"quoted text\""},
    {1, 1LL, ">>>>", "<ErrStr>[Error: 1]%3E%3E%3E%3E"},
    {1, 3LL, "", "<ErrStr>[Error: 3]"},
};
#define LV_ERROR_TO_ARGUMENT_COUNT ((size_t)(sizeof(LV_ERROR_TO_ARGUMENT) / sizeof(LV_ERROR_TO_ARGUMENT[0])))

typedef struct lv_argument_to_error_case {
    const char *argument;
    int status;
    int32_t code;
    const char *source;
} lv_argument_to_error_case_t;

static const lv_argument_to_error_case_t LV_ARGUMENT_TO_ERROR[] = {
    {"<ErrStr>[Error: -1]plain", 1, -1LL, "plain"},
    {"<ErrStr>[Warning: 42]warn", 0, 42LL, "warn"},
    {"<ErrStr>[Error: 0]x", 1, 0LL, "x"},
    {"", 0, 0LL, ""},
    {"plain text", 1, 0LL, "plain text"},
    {"<ErrStr>[error: 5]lower", 1, 5LL, "lower"},
    {"<errstr>[Error: -1]a%2Cb", 1, -1LL, "a,b"},
    {"<ErrStr>[Error: 5]", 1, 5LL, ""},
    {"<ErrStr>[Error:5]no space", 1, 5LL, "no space"},
    {"<ErrStr>[Error: abc]x", 1, 0LL, "[Error: abc]x"},
    {"<ErrStr>[Error: 5]100%25", 1, 5LL, "100%"},
    {"<HEXSTR>2600", 1, 0LL, "<HEXSTR>2600"},
    {"<ErrStr>[Error: 1][inner]rest", 1, 1LL, "[inner]rest"},
    {"<ErrStr>[Warning: -7]neg", 0, -7LL, "neg"},
    {"<ErrStr>[Error: 2147483647]big", 1, 2147483647LL, "big"},
    {"<ErrStr>[Error: 2147483648]overflow", 1, 2147483647LL, "overflow"},
    {"[Error: 5]no marker", 1, 5LL, "no marker"},
    {"<ErrStr>[Error: 1]a%2D%3Eb", 1, 1LL, "a->b"},
    {"<ErrStr>[Error: 1]a%09b", 1, 1LL, "a\tb"},
    {"<HEXSTR>[Error: 1]x", 1, 0LL, "<HEXSTR>[Error: 1]x"},
    {"<SAFESTR>[Error: 1]x", 1, 0LL, "[Error: 1]x"},
    {"<Anything>[Error: 1]x", 1, 0LL, "<Anything>[Error: 1]x"},
    {"<ErrStr>xx[Error: 5]y", 1, 0LL, "xx[Error: 5]y"},
    {"xx[Error: 5]y", 1, 0LL, "xx[Error: 5]y"},
    {"<ErrStr[Error: 5]y", 1, 0LL, "<ErrStr[Error: 5]y"},
    {"<ErrStr>[Error: 5y", 1, 0LL, "[Error: 5y"},
    {"<ErrStr>\r\n[Error: 5]y", 1, 5LL, "y"},
    {"<ErrStr>[[Error: 5]]y", 1, 0LL, "[[Error: 5]]y"},
    {"<ErrStr>[Error: -0]y", 1, 0LL, "y"},
    {"<ErrStr>[Error: -2147483649]y", 1, -2147483648LL, "y"},
    {"<ErrStr>[: 5]y", 1, 0LL, "[: 5]y"},
    {"<ErrStr>[Err:or: 5]y", 1, 0LL, "[Err:or: 5]y"},
    {"<ErrStr>[Error: 5 ]y", 1, 0LL, "[Error: 5 ]y"},
    {"<ErrStr>[Error:   5]y", 1, 5LL, "y"},
    {"<ErrStr>[Error 5]y", 1, 0LL, "[Error 5]y"},
    {"<errstr>plain text", 1, 0LL, "plain text"},
    {"<ErrStr>[WARNING: 1]w", 0, 1LL, "w"},
};
#define LV_ARGUMENT_TO_ERROR_COUNT ((size_t)(sizeof(LV_ARGUMENT_TO_ERROR) / sizeof(LV_ARGUMENT_TO_ERROR[0])))

static const lv_argument_to_error_case_t LV_ARGUMENT_TO_ERROR_BYTES[] = {
    {"<ErrStr>[Error: 1]a%41b", 1, 1LL, "a%41b"},
    {"<ErrStr>[Error: 1]a%20b", 1, 1LL, "a%20b"},
    {"<ErrStr>[Error: 1]a%2cb", 1, 1LL, "a%2cb"},
    {"<ErrStr>[Error: 1]a%C3%A9b", 1, 1LL, "a%C3%A9b"},
    {"<ErrStr>[Error: 1]a%0D%0Ab", 1, 1LL, "a\r\nb"},
    {"<ErrStr>[Error: 1]a%252Cb", 1, 1LL, "a%2Cb"},
    {"<ErrStr>[Error: 1]", 1, 1LL, ""},
    {"<ErrStr>[warning: 3]w", 0, 3LL, "w"},
    {"<ErrStr>[ERROR: 3]e", 1, 3LL, "e"},
    {"<ErrStr>[Notice: 3]n", 1, 3LL, "n"},
    {"<ErrStr>[ Error : 3 ]s", 1, 0LL, "[ Error : 3 ]s"},
    {"<ErrStr>[Error: +3]p", 1, 3LL, "p"},
    {"<ErrStr>", 1, 0LL, ""},
    {"   ", 0, 0LL, ""},
};
#define LV_ARGUMENT_TO_ERROR_BYTES_COUNT ((size_t)(sizeof(LV_ARGUMENT_TO_ERROR_BYTES) / sizeof(LV_ARGUMENT_TO_ERROR_BYTES[0])))

typedef struct lv_argument_error_roundtrip_case {
    int status;
    int32_t code;
    const char *source;
    const char *written;
    int decoded_status;
    int32_t decoded_code;
    const char *decoded_source;
} lv_argument_error_roundtrip_case_t;

static const lv_argument_error_roundtrip_case_t LV_ARGUMENT_ERROR_ROUNDTRIP[] = {
    {1, -1LL, "plain", "<ErrStr>[Error: -1]plain", 1, -1LL, "plain"},
    {1, 42LL, "a,b;c", "<ErrStr>[Error: 42]a%2Cb%3Bc", 1, 42LL, "a,b;c"},
    {1, 42LL, "100%", "<ErrStr>[Error: 42]100%25", 1, 42LL, "100%"},
    {0, 1LL, "warning text", "<ErrStr>[Warning: 1]warning text", 0, 1LL, "warning text"},
    {1, 7LL, "line1\r\nline2", "<ErrStr>[Error: 7]line1%0D%0Aline2", 1, 7LL, "line1\r\nline2"},
    {0, 0LL, "text", "", 0, 0LL, ""},
    {1, 0LL, "", "", 0, 0LL, ""},
    {1, 0LL, "source", "", 0, 0LL, ""},
    {0, -2LL, "neg warning", "<ErrStr>[Warning: -2]neg warning", 0, -2LL, "neg warning"},
    {1, -2147483648LL, "min", "<ErrStr>[Error: -2147483648]min", 1, -2147483648LL, "min"},
    {1, 2147483647LL, "max", "<ErrStr>[Error: 2147483647]max", 1, 2147483647LL, "max"},
    {1, 1LL, "", "<ErrStr>[Error: 1]", 1, 1LL, ""},
    {1, 1LL, "<>", "<ErrStr>[Error: 1]<>", 1, 1LL, "<>"},
    {1, 1LL, "a->b", "<ErrStr>[Error: 1]a%2D%3Eb", 1, 1LL, "a->b"},
    {1, 1LL, "a\tb", "<ErrStr>[Error: 1]a%09b", 1, 1LL, "a\tb"},
    {1, 1LL, "[Error: 5]text", "<ErrStr>[Error: 1][Error: 5]text", 1, 1LL, "[Error: 5]text"},
    {1, 1LL, "a;b", "<ErrStr>[Error: 1]a%3Bb", 1, 1LL, "a;b"},
    {1, 1LL, "C:\\path\\x", "<ErrStr>[Error: 1]C:\\path\\x", 1, 1LL, "C:\\path\\x"},
    {1, 1LL, "\"quoted text\"", "<ErrStr>[Error: 1]\"quoted text\"", 1, 1LL, "\"quoted text\""},
    {1, 1LL, ">>>>", "<ErrStr>[Error: 1]%3E%3E%3E%3E", 1, 1LL, ">>>>"},
    {1, 3LL, "", "<ErrStr>[Error: 3]", 1, 3LL, ""},
};
#define LV_ARGUMENT_ERROR_ROUNDTRIP_COUNT ((size_t)(sizeof(LV_ARGUMENT_ERROR_ROUNDTRIP) / sizeof(LV_ARGUMENT_ERROR_ROUNDTRIP[0])))

#endif /* CSM_ARGUMENTS_TESTS_SAMPLES_ERRSTR_SAMPLES_H */
