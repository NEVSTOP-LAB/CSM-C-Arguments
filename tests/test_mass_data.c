#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "test_util.h"

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#else
#  include <pthread.h>
#endif

#undef TEST_SUMMARY
#define TEST_SUMMARY()                                                   \
    (printf("test_mass_data: %d checks, %d failures\n", g_test_checks,   \
            g_test_failures),                                            \
     g_test_failures == 0 ? 0 : 1)

static csm_arg_str_view_t sv(const char *text)
{
    return csm_arg_str_view_of(text, strlen(text));
}

static csm_arg_str_view_t view_of_str(const csm_arg_str_t *str)
{
    return csm_arg_str_view_of(str->data, str->len);
}

static void reset_cache(size_t capacity)
{
    TEST_OK(csm_arg_config_massdata_parameter_cache_size(capacity, 1));
}

static int view_starts_with(csm_arg_str_view_t view, const char *prefix)
{
    size_t length = strlen(prefix);
    return view.len >= length && memcmp(view.data, prefix, length) == 0;
}

static int view_ends_with(csm_arg_str_view_t view, const char *suffix)
{
    size_t length = strlen(suffix);
    return view.len >= length &&
           memcmp(view.data + view.len - length, suffix, length) == 0;
}

static int view_contains(csm_arg_str_view_t view, const char *needle)
{
    size_t length = strlen(needle);
    size_t i;
    if (length == 0) {
        return 1;
    }
    if (view.len < length) {
        return 0;
    }
    for (i = 0; i + length <= view.len; ++i) {
        if (memcmp(view.data + i, needle, length) == 0) {
            return 1;
        }
    }
    return 0;
}

static void put_le32(uint8_t *dst, uint32_t value)
{
    dst[0] = (uint8_t)(value & 0xFFu);
    dst[1] = (uint8_t)((value >> 8) & 0xFFu);
    dst[2] = (uint8_t)((value >> 16) & 0xFFu);
    dst[3] = (uint8_t)((value >> 24) & 0xFFu);
}

static void expect_encode(const void *data, size_t size, const char *expected)
{
    csm_arg_str_t argument = {NULL, 0};
    TEST_OK(csm_arg_convert_massdata_to_argument(data, size, &argument));
    TEST_STR_EQ(view_of_str(&argument), expected);
    csm_arg_str_free(&argument);
}

static void expect_decode_view(csm_arg_str_view_t argument,
                               const uint8_t *expected, size_t expected_len,
                               const char *label)
{
    csm_arg_bytes_t bytes = {NULL, 0};
    TEST_OK(csm_arg_convert_argument_to_massdata(argument, &bytes));
    TEST_INT_EQ(bytes.len, expected_len);
    if (bytes.len == expected_len && expected_len > 0) {
        TEST_CHECK_MSG(memcmp(bytes.data, expected, expected_len) == 0,
                       "decoded bytes differ for %s", label);
    }
    csm_arg_bytes_free(&bytes);
}

static void expect_decode(const char *argument, const uint8_t *expected,
                          size_t expected_len)
{
    expect_decode_view(sv(argument), expected, expected_len, argument);
}

static void expect_decode_text(const char *argument, const char *expected)
{
    expect_decode(argument, (const uint8_t *)expected, strlen(expected));
}

static void expect_decode_zeros_view(csm_arg_str_view_t argument,
                                     size_t expected_len, const char *label)
{
    csm_arg_bytes_t bytes = {NULL, 0};
    size_t i;
    int all_zero = 1;
    TEST_OK(csm_arg_convert_argument_to_massdata(argument, &bytes));
    TEST_INT_EQ(bytes.len, expected_len);
    if (bytes.len == expected_len) {
        for (i = 0; i < expected_len; ++i) {
            if (bytes.data[i] != 0) {
                all_zero = 0;
                break;
            }
        }
        TEST_CHECK_MSG(all_zero, "decoded bytes are not all zero for %s", label);
    }
    csm_arg_bytes_free(&bytes);
}

static void expect_decode_zeros_text(const char *argument,
                                     size_t expected_len)
{
    expect_decode_zeros_view(sv(argument), expected_len, argument);
}

static void expect_decode_format_error(const char *argument)
{
    csm_arg_bytes_t bytes = {NULL, 0};
    TEST_FORMAT_ERROR(
        csm_arg_convert_argument_to_massdata(sv(argument), &bytes));
    csm_arg_bytes_free(&bytes);
}

static void expect_data_type_string_view(csm_arg_str_view_t argument,
                                         const char *expected)
{
    csm_arg_str_t data_type = {NULL, 0};
    TEST_OK(csm_arg_massdata_data_type_string(argument, &data_type));
    TEST_STR_EQ(view_of_str(&data_type), expected);
    csm_arg_str_free(&data_type);
}

static void expect_data_type_string(const char *argument,
                                    const char *expected)
{
    expect_data_type_string_view(sv(argument), expected);
}

static void expect_op(const csm_arg_massdata_operation_t *operation,
                      int expected_start, int expected_size,
                      int expected_total)
{
    TEST_INT_EQ(operation->start, expected_start);
    TEST_INT_EQ(operation->size, expected_size);
    TEST_INT_EQ(operation->total, expected_total);
}

/* ------------------------------------------------------------------------- */

static void test_marker_and_argument_type(void)
{
    csm_arg_str_t argument = {NULL, 0};
    csm_arg_str_t type = {NULL, 0};
    csm_arg_bytes_t bytes = {NULL, 0};

    reset_cache(4096);
    TEST_OK(csm_arg_convert_massdata_to_argument("abc", 3, &argument));
    TEST_CHECK(view_starts_with(view_of_str(&argument), "<MassData>Start:"));
    TEST_STR_EQ(view_of_str(&argument), "<MassData>Start:0;Size:3");
    TEST_OK(csm_arg_argument_type(view_of_str(&argument), &type));
    TEST_STR_EQ(view_of_str(&type), "MassData");
    TEST_OK(csm_arg_convert_argument_to_massdata(view_of_str(&argument),
                                                 &bytes));
    TEST_INT_EQ(bytes.len, 3);
    TEST_CHECK(bytes.data != NULL && memcmp(bytes.data, "abc", 3) == 0);
    csm_arg_bytes_free(&bytes);
    csm_arg_str_free(&type);
    csm_arg_str_free(&argument);
}

static void test_round_trip_without_datatype(void)
{
    uint8_t all_bytes[256];
    uint8_t little_endian[32];
    uint8_t special[] = {0x00, 0xff, 0x10, 0x0a, 0x0d, 0x3b, 0x3c, 0x3e, 0x25};
    uint8_t *payload_data[5];
    size_t payload_len[5];
    size_t i;

    for (i = 0; i < 256; ++i) {
        all_bytes[i] = (uint8_t)i;
    }
    for (i = 0; i < 8; ++i) {
        put_le32(little_endian + i * 4, (uint32_t)((i + 1) * 10));
    }

    payload_data[0] = NULL;
    payload_len[0] = 0;
    payload_data[1] = (uint8_t *)"abc";
    payload_len[1] = 3;
    payload_data[2] = all_bytes;
    payload_len[2] = sizeof(all_bytes);
    payload_data[3] = little_endian;
    payload_len[3] = sizeof(little_endian);
    payload_data[4] = special;
    payload_len[4] = sizeof(special);

    reset_cache(4096);
    expect_encode(NULL, 0, "<MassData>Start:0;Size:0");
    for (i = 0; i < 5; ++i) {
        csm_arg_str_t argument = {NULL, 0};
        csm_arg_bytes_t bytes = {NULL, 0};
        csm_arg_str_t data_type = {NULL, 0};

        TEST_OK(csm_arg_convert_massdata_to_argument(
            payload_data[i], payload_len[i], &argument));
        TEST_CHECK(view_starts_with(view_of_str(&argument),
                                    "<MassData>Start:"));
        TEST_CHECK_MSG(!view_contains(view_of_str(&argument), ";DataType:"),
                       "unexpected DataType field in %.*s",
                       (int)argument.len, argument.data);
        TEST_OK(csm_arg_massdata_data_type_string(view_of_str(&argument),
                                                  &data_type));
        TEST_STR_EQ(view_of_str(&data_type), "");
        csm_arg_str_free(&data_type);

        TEST_OK(csm_arg_convert_argument_to_massdata(view_of_str(&argument),
                                                     &bytes));
        TEST_INT_EQ(bytes.len, payload_len[i]);
        if (payload_len[i] > 0) {
            TEST_CHECK(bytes.data != NULL &&
                       memcmp(bytes.data, payload_data[i], payload_len[i]) == 0);
        }
        csm_arg_bytes_free(&bytes);
        csm_arg_str_free(&argument);
    }
    expect_decode("", NULL, 0);
}

static void build_flat_dbl_array(uint8_t out[36])
{
    static const uint64_t bits[4] = {
        0x3FF8000000000000ULL, /* 1.5 */
        0xC004000000000000ULL, /* -2.5 */
        0x400C000000000000ULL, /* 3.5 */
        0xC012000000000000ULL  /* -4.5 */
    };
    size_t i;
    size_t byte;

    out[0] = 0;
    out[1] = 0;
    out[2] = 0;
    out[3] = 4;
    for (i = 0; i < 4; ++i) {
        for (byte = 0; byte < 8; ++byte) {
            out[4 + i * 8 + byte] =
                (uint8_t)(bits[i] >> (56 - byte * 8));
        }
    }
}

static void test_round_trip_with_datatype(void)
{
    uint8_t payload[36];
    csm_arg_str_t argument = {NULL, 0};
    csm_arg_bytes_t bytes = {NULL, 0};
    csm_arg_str_t data_type = {NULL, 0};

    build_flat_dbl_array(payload);
    TEST_CHECK(payload[0] == 0x00 && payload[1] == 0x00 &&
               payload[2] == 0x00 && payload[3] == 0x04);

    reset_cache(4096);
    TEST_OK(csm_arg_convert_massdata_to_argument_with_datatype(
        payload, sizeof(payload), sv("1D DBL"), &argument));
    TEST_STR_EQ(view_of_str(&argument),
                "<MassData>Start:0;Size:36;DataType:1D DBL");
    TEST_CHECK(view_starts_with(view_of_str(&argument), "<MassData>Start:"));
    TEST_CHECK(view_ends_with(view_of_str(&argument), ";DataType:1D DBL"));
    TEST_OK(csm_arg_massdata_data_type_string(view_of_str(&argument),
                                              &data_type));
    TEST_STR_EQ(view_of_str(&data_type), "1D DBL");
    csm_arg_str_free(&data_type);

    TEST_OK(csm_arg_convert_argument_to_massdata(view_of_str(&argument),
                                                 &bytes));
    TEST_INT_EQ(bytes.len, sizeof(payload));
    TEST_CHECK(bytes.data != NULL &&
               memcmp(bytes.data, payload, sizeof(payload)) == 0);
    csm_arg_bytes_free(&bytes);
    csm_arg_str_free(&argument);
}

static void test_round_trip_with_special_datatypes(void)
{
    static const char *const data_types[] = {
        "", ";", "<", ">", "1D I32;extra", "中文类型"
    };
    static const char *const extracted_types[] = {
        "", "", "<", ">", "1D I32", "中文类型"
    };
    char long_type[129];
    size_t i;

    reset_cache(4096);
    for (i = 0; i < sizeof(data_types) / sizeof(data_types[0]); ++i) {
        char suffix[512];
        csm_arg_str_t argument = {NULL, 0};
        snprintf(suffix, sizeof(suffix), ";DataType:%s", data_types[i]);
        TEST_OK(csm_arg_convert_massdata_to_argument_with_datatype(
            "x", 1, sv(data_types[i]), &argument));
        TEST_CHECK(view_starts_with(view_of_str(&argument),
                                    "<MassData>Start:"));
        TEST_CHECK_MSG(view_ends_with(view_of_str(&argument), suffix),
                       "missing suffix %s in %.*s", suffix,
                       (int)argument.len, argument.data);
        expect_data_type_string_view(view_of_str(&argument),
                                     extracted_types[i]);
        expect_decode_view(view_of_str(&argument), (const uint8_t *)"x", 1,
                           argument.data);
        csm_arg_str_free(&argument);
    }

    memset(long_type, 'x', 128);
    long_type[128] = '\0';
    {
        csm_arg_str_t argument = {NULL, 0};
        char suffix[512];
        snprintf(suffix, sizeof(suffix), ";DataType:%s", long_type);
        TEST_OK(csm_arg_convert_massdata_to_argument_with_datatype(
            "x", 1, sv(long_type), &argument));
        TEST_CHECK(view_ends_with(view_of_str(&argument), suffix));
        expect_data_type_string_view(view_of_str(&argument), long_type);
        expect_decode_view(view_of_str(&argument), (const uint8_t *)"x", 1,
                           argument.data);
        csm_arg_str_free(&argument);
    }
}

static void test_bytes_like_and_empty(void)
{
    static const uint8_t payload[] = "hello world";

    reset_cache(4096);
    expect_encode(NULL, 0, "<MassData>Start:0;Size:0");
    expect_encode((const uint8_t *)"", 0, "<MassData>Start:0;Size:0");
    expect_decode_view(csm_arg_str_view_of(NULL, 0), NULL, 0, "NULL input");
    expect_decode_view(sv(""), NULL, 0, "empty argument");

    {
        csm_arg_str_t argument = {NULL, 0};
        csm_arg_bytes_t bytes = {NULL, 0};
        TEST_OK(csm_arg_convert_massdata_to_argument(
            payload, sizeof(payload) - 1, &argument));
        TEST_STR_EQ(view_of_str(&argument), "<MassData>Start:0;Size:11");
        TEST_OK(csm_arg_convert_argument_to_massdata(view_of_str(&argument),
                                                     &bytes));
        TEST_INT_EQ(bytes.len, sizeof(payload) - 1);
        TEST_CHECK(memcmp(bytes.data, payload, sizeof(payload) - 1) == 0);
        csm_arg_bytes_free(&bytes);
        csm_arg_str_free(&argument);
    }

    {
        csm_arg_str_t argument = {NULL, 0};
        TEST_OK(csm_arg_convert_massdata_to_argument(
            payload + 6, 5, &argument));
        TEST_STR_EQ(view_of_str(&argument), "<MassData>Start:11;Size:5");
        expect_decode_view(view_of_str(&argument), (const uint8_t *)"world",
                           5, "slice");
        csm_arg_str_free(&argument);
    }
}

static void test_invalid_datatype(void)
{
    static const char nul_type[] = {'a', '\0', 'b'};
    static const char nul_only[] = {'\0'};
    static const char nul_tail[] = {'a', 'b', '\0'};
    csm_arg_str_t argument = {NULL, 0};

    reset_cache(4096);
    TEST_FORMAT_ERROR(csm_arg_convert_massdata_to_argument_with_datatype(
        "x", 1, csm_arg_str_view_of(nul_type, 3), &argument));
    csm_arg_str_free(&argument);
    argument.data = NULL;
    argument.len = 0;
    TEST_FORMAT_ERROR(csm_arg_convert_massdata_to_argument_with_datatype(
        "x", 1, csm_arg_str_view_of(nul_only, 1), &argument));
    csm_arg_str_free(&argument);
    argument.data = NULL;
    argument.len = 0;
    TEST_FORMAT_ERROR(csm_arg_convert_massdata_to_argument_with_datatype(
        "x", 1, csm_arg_str_view_of(nul_tail, 3), &argument));
    csm_arg_str_free(&argument);

    /* 失败的编码不推进游标 */
    expect_encode("abc", 3, "<MassData>Start:0;Size:3");
}

static void test_data_type_string_rules(void)
{
    static const struct {
        const char *argument;
        const char *expected;
    } cases[] = {
        {"<MassData>Start:0;Size:0", ""},
        {"<MassData>Start:0;Size:0;DataType:1D I32", "1D I32"},
        {"<MassData>Start:0;Size:0;DataType:", ""},
        {"garbage", ""},
        {"prefix DataType:I32;other", "I32"},
        {"DataType:A;DataType:B", "A"},
        {"datatype:I32", ""},
        {";DataType:abc;", "abc"},
        {"", ""},
        {"DataType:abc", "abc"},
        {"DataType:;x", ""},
        {"<HEXSTR>DataType:x;y", "x"},
    };
    char long_argument[512];
    char long_type[129];
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        expect_data_type_string(cases[i].argument, cases[i].expected);
    }

    memset(long_type, 'x', 128);
    long_type[128] = '\0';
    snprintf(long_argument, sizeof(long_argument),
             "<MassData>Start:0;Size:0;DataType:%s", long_type);
    expect_data_type_string(long_argument, long_type);
    expect_data_type_string_view(csm_arg_str_view_of(NULL, 0), "");
}

static void test_valid_reference_variants(void)
{
    static const char *const variants[] = {
        "<MassData>Start:0;Size:1",
        "<MassData>Start:000000;Size:00001",
        "<MassData>Start:0;Size:1;other",
        "<MassData>Start:0;Size:1;DataType:1D I32",
        "<MassData>Start:0;Size:1 ",
        "<MassData>Start:0;Size:1x",
    };
    csm_arg_str_t argument = {NULL, 0};
    csm_arg_bytes_t bytes = {NULL, 0};
    size_t i;

    reset_cache(4096);
    TEST_OK(csm_arg_convert_massdata_to_argument("A", 1, &argument));
    TEST_STR_EQ(view_of_str(&argument), "<MassData>Start:0;Size:1");
    expect_decode_view(view_of_str(&argument), (const uint8_t *)"A", 1,
                       "original argument");

    for (i = 0; i < sizeof(variants) / sizeof(variants[0]); ++i) {
        expect_decode_text(variants[i], "A");
    }

    TEST_OK(csm_arg_convert_argument_to_massdata(
        csm_arg_str_view_of(NULL, 0), &bytes));
    TEST_INT_EQ(bytes.len, 0);
    csm_arg_bytes_free(&bytes);

    expect_decode_zeros_text("<MassData>Start:63;Size:0", 0);

    csm_arg_str_free(&argument);
}

static void test_parse_rejects_invalid_arguments(void)
{
    static const char *const bad_arguments[] = {
        "garbage",
        " <MassData>Start:0;Size:0",
        "<massdata>Start:0;Size:0",
        "<MassData>",
        "<MassData>Start:",
        "<MassData>Start:;Size:0",
        "<MassData>Start:-1;Size:0",
        "<MassData>Start:+1;Size:0",
        "<MassData>Start:0x10;Size:0",
        "<MassData>Start: 1;Size:0",
        "<MassData>Start:1Size:0",
        "<MassData>Start:1;Size:",
        "<MassData>Start:1;Size:-1",
        "<MassData>Start:1;Size:+1",
        "<MassData>Start:1;Size: 1",
        "<HEXSTR>2600",
        "<MassData>Start:18446744073709551616;Size:0",
        "<MassData>Start:0;Size:18446744073709551616",
        "<MassData>Start:0;Size",
    };
    size_t i;

    reset_cache(4096);
    for (i = 0; i < sizeof(bad_arguments) / sizeof(bad_arguments[0]); ++i) {
        expect_decode_format_error(bad_arguments[i]);
    }
}

static void test_parse_long_digit_run_rejected_fast(void)
{
    static const char prefix[] = "<MassData>Start:";
    static const char suffix[] = ";Size:0";
    const size_t digits = 1000000;
    const size_t prefix_len = sizeof(prefix) - 1;
    const size_t suffix_len = sizeof(suffix) - 1;
    const size_t total = prefix_len + digits + suffix_len;
    char *bad = (char *)malloc(total + 1);

    TEST_CHECK(bad != NULL);
    if (bad != NULL) {
        csm_arg_bytes_t bytes = {NULL, 0};
        memcpy(bad, prefix, prefix_len);
        memset(bad + prefix_len, '9', digits);
        memcpy(bad + prefix_len + digits, suffix, suffix_len + 1);
        reset_cache(4096);
        TEST_FORMAT_ERROR(csm_arg_convert_argument_to_massdata(
            csm_arg_str_view_of(bad, total), &bytes));
        csm_arg_bytes_free(&bytes);
        free(bad);
    }
}

static void test_range_checks_against_cache_capacity(void)
{
    static const int bad_starts[] = {16, 17, 999};
    static const int bad_sizes[] = {17, 100};
    char argument[64];
    size_t i;

    reset_cache(16);
    for (i = 0; i < sizeof(bad_starts) / sizeof(bad_starts[0]); ++i) {
        snprintf(argument, sizeof(argument), "<MassData>Start:%d;Size:0",
                 bad_starts[i]);
        expect_decode_format_error(argument);
    }
    for (i = 0; i < sizeof(bad_sizes) / sizeof(bad_sizes[0]); ++i) {
        snprintf(argument, sizeof(argument), "<MassData>Start:0;Size:%d",
                 bad_sizes[i]);
        expect_decode_format_error(argument);
    }

    expect_decode_zeros_text("<MassData>Start:15;Size:0", 0);
    expect_decode_zeros_text("<MassData>Start:10;Size:6", 6);
    expect_decode_zeros_text("<MassData>Start:0;Size:16", 16);
    expect_decode_zeros_text("<MassData>Start:0;Size:0", 0);
}

static void test_ring_write_and_read_wrap(void)
{
    reset_cache(8);
    expect_encode("abcde", 5, "<MassData>Start:0;Size:5");
    expect_encode("VWXYZ", 5, "<MassData>Start:5;Size:5");
    expect_decode_text("<MassData>Start:5;Size:5", "VWXYZ");
    expect_decode_text("<MassData>Start:0;Size:5", "YZcde");
}

static void test_overwritten_argument_reads_current_data(void)
{
    uint8_t first_payload[8];
    uint8_t second_payload[32];
    uint8_t expected_old[8];
    csm_arg_str_t first = {NULL, 0};
    size_t i;

    for (i = 0; i < 8; ++i) {
        first_payload[i] = (uint8_t)(i + 1);
        expected_old[i] = (uint8_t)(24 + i);
    }
    for (i = 0; i < 32; ++i) {
        second_payload[i] = (uint8_t)i;
    }

    reset_cache(32);
    TEST_OK(csm_arg_convert_massdata_to_argument(
        first_payload, sizeof(first_payload), &first));
    TEST_STR_EQ(view_of_str(&first), "<MassData>Start:0;Size:8");

    expect_encode(second_payload, sizeof(second_payload),
                  "<MassData>Start:8;Size:32");
    expect_decode_view(view_of_str(&first), expected_old,
                       sizeof(expected_old), "overwritten argument");
    {
        csm_arg_bytes_t bytes = {NULL, 0};
        TEST_OK(csm_arg_convert_argument_to_massdata(
            sv("<MassData>Start:8;Size:32"), &bytes));
        TEST_INT_EQ(bytes.len, 32);
        TEST_CHECK(memcmp(bytes.data, second_payload, 32) == 0);
        csm_arg_bytes_free(&bytes);
    }
    csm_arg_str_free(&first);
}

static void test_cache_too_small_and_failed_encode_does_not_advance(void)
{
    uint8_t too_big[17];
    char long_type[301];
    csm_arg_str_t failed = {NULL, 0};

    memset(too_big, 0, sizeof(too_big));
    memset(long_type, 'x', 300);
    long_type[300] = '\0';

    reset_cache(16);
    TEST_FORMAT_ERROR(csm_arg_convert_massdata_to_argument(
        too_big, sizeof(too_big), &failed));
    csm_arg_str_free(&failed);
    expect_encode("abc", 3, "<MassData>Start:0;Size:3");

    reset_cache(64);
    expect_encode("ab", 2, "<MassData>Start:0;Size:2");
    failed.data = NULL;
    failed.len = 0;
    TEST_FORMAT_ERROR(csm_arg_convert_massdata_to_argument_with_datatype(
        "cd", 2, sv(long_type), &failed));
    csm_arg_str_free(&failed);
    expect_encode("cd", 2, "<MassData>Start:2;Size:2");
    expect_decode_text("<MassData>Start:2;Size:2", "cd");
}

static void test_argument_length_boundary(void)
{
    char data_type_ok[222];
    char data_type_bad[223];
    char expected[300];
    csm_arg_str_t argument = {NULL, 0};
    csm_arg_str_t data_type = {NULL, 0};
    csm_arg_str_t failed = {NULL, 0};

    memset(data_type_ok, 'x', 221);
    data_type_ok[221] = '\0';
    memset(data_type_bad, 'x', 222);
    data_type_bad[222] = '\0';

    reset_cache(64);
    /* 参数文本 255 字节 + 结尾 NUL = 256 是上限 */
    TEST_OK(csm_arg_convert_massdata_to_argument_with_datatype(
        "ab", 2, sv(data_type_ok), &argument));
    snprintf(expected, sizeof(expected),
             "<MassData>Start:0;Size:2;DataType:%s", data_type_ok);
    TEST_STR_EQ(view_of_str(&argument), expected);
    TEST_OK(csm_arg_massdata_data_type_string(view_of_str(&argument),
                                              &data_type));
    TEST_STR_EQ(view_of_str(&data_type), data_type_ok);
    csm_arg_str_free(&data_type);
    expect_decode_view(view_of_str(&argument), (const uint8_t *)"ab", 2,
                       argument.data);
    csm_arg_str_free(&argument);

    TEST_FORMAT_ERROR(csm_arg_convert_massdata_to_argument_with_datatype(
        "cd", 2, sv(data_type_bad), &failed));
    csm_arg_str_free(&failed);
    expect_encode("cd", 2, "<MassData>Start:2;Size:2");
}

static void test_config_validation(void)
{
    size_t invalid_sizes[3];
    const int invalid_resets[] = {2, -1};
    csm_arg_massdata_operation_t read_op;
    csm_arg_massdata_operation_t write_op;
    size_t cache_size = 0;
    size_t i;

    invalid_sizes[0] = 0;
    invalid_sizes[1] = CSM_ARG_MASSDATA_MAX_CACHE_SIZE + 1;
    invalid_sizes[2] = SIZE_MAX;

    reset_cache(1024);
    for (i = 0; i < 3; ++i) {
        TEST_FORMAT_ERROR(csm_arg_config_massdata_parameter_cache_size(
            invalid_sizes[i], 1));
        TEST_OK(csm_arg_massdata_parameter_status(&read_op, &write_op,
                                                  &cache_size));
        TEST_U64_EQ(cache_size, 1024);
    }
    TEST_FORMAT_ERROR(csm_arg_config_massdata_parameter_cache_size(0, 0));
    TEST_FORMAT_ERROR(csm_arg_config_massdata_parameter_cache_size(
        CSM_ARG_MASSDATA_MAX_CACHE_SIZE + 1, 0));
    for (i = 0; i < sizeof(invalid_resets) / sizeof(invalid_resets[0]); ++i) {
        TEST_FORMAT_ERROR(csm_arg_config_massdata_parameter_cache_size(
            1024, invalid_resets[i]));
        TEST_FORMAT_ERROR(csm_arg_config_massdata_parameter_cache_size(
            64, invalid_resets[i]));
        TEST_OK(csm_arg_massdata_parameter_status(&read_op, &write_op,
                                                  &cache_size));
        TEST_U64_EQ(cache_size, 1024);
        expect_op(&read_op, 0, 0, 1024);
        expect_op(&write_op, 0, 0, 1024);
    }
}

static void test_config_same_capacity_keeps_data_without_reset(void)
{
    csm_arg_str_t argument = {NULL, 0};
    csm_arg_massdata_operation_t read_op;
    csm_arg_massdata_operation_t write_op;
    size_t cache_size = 0;

    reset_cache(1024);
    TEST_OK(csm_arg_convert_massdata_to_argument("payload", 7, &argument));
    TEST_STR_EQ(view_of_str(&argument), "<MassData>Start:0;Size:7");
    TEST_OK(csm_arg_config_massdata_parameter_cache_size(1024, 0));
    TEST_OK(csm_arg_massdata_parameter_status(&read_op, &write_op,
                                              &cache_size));
    TEST_U64_EQ(cache_size, 1024);
    expect_decode_view(view_of_str(&argument), (const uint8_t *)"payload", 7,
                       argument.data);
    expect_encode("x", 1, "<MassData>Start:7;Size:1");
    csm_arg_str_free(&argument);
}

static void test_config_reset_clears_data_and_cursor(void)
{
    csm_arg_str_t argument = {NULL, 0};
    csm_arg_massdata_operation_t read_op;
    csm_arg_massdata_operation_t write_op;
    size_t cache_size = 0;

    reset_cache(1024);
    TEST_OK(csm_arg_convert_massdata_to_argument("payload", 7, &argument));
    TEST_STR_EQ(view_of_str(&argument), "<MassData>Start:0;Size:7");
    TEST_OK(csm_arg_config_massdata_parameter_cache_size(1024, 1));
    TEST_OK(csm_arg_massdata_parameter_status(&read_op, &write_op,
                                              &cache_size));
    expect_op(&read_op, 0, 0, 1024);
    expect_op(&write_op, 0, 0, 1024);
    TEST_U64_EQ(cache_size, 1024);
    expect_decode_zeros_view(view_of_str(&argument), 7, argument.data);
    expect_encode("abc", 3, "<MassData>Start:0;Size:3");
    csm_arg_str_free(&argument);
}

static void test_config_change_capacity_without_reset(void)
{
    csm_arg_str_t old_argument = {NULL, 0};
    csm_arg_massdata_operation_t read_op;
    csm_arg_massdata_operation_t write_op;
    size_t cache_size = 0;

    reset_cache(16);
    TEST_OK(csm_arg_convert_massdata_to_argument("abcd", 4, &old_argument));
    TEST_STR_EQ(view_of_str(&old_argument), "<MassData>Start:0;Size:4");
    TEST_OK(csm_arg_config_massdata_parameter_cache_size(32, 0));
    TEST_OK(csm_arg_massdata_parameter_status(&read_op, &write_op,
                                              &cache_size));
    TEST_U64_EQ(cache_size, 32);
    expect_op(&read_op, 0, 0, 32);
    expect_op(&write_op, 0, 0, 32);
    expect_decode_zeros_view(view_of_str(&old_argument), 4,
                             old_argument.data);
    expect_encode("x", 1, "<MassData>Start:5;Size:1");
    expect_decode_text("<MassData>Start:5;Size:1", "x");
    csm_arg_str_free(&old_argument);
}

static void test_parameter_status(void)
{
    static const uint8_t payload[] = {9, 8, 7, 6, 5};
    csm_arg_massdata_operation_t read_op;
    csm_arg_massdata_operation_t write_op;
    size_t cache_size = 0;
    csm_arg_str_t argument = {NULL, 0};
    csm_arg_bytes_t bytes = {NULL, 0};

    reset_cache(1024);
    TEST_OK(csm_arg_massdata_parameter_status(&read_op, &write_op,
                                              &cache_size));
    expect_op(&read_op, 0, 0, 1024);
    expect_op(&write_op, 0, 0, 1024);
    TEST_U64_EQ(cache_size, 1024);

    TEST_OK(csm_arg_convert_massdata_to_argument(
        payload, sizeof(payload), &argument));
    TEST_OK(csm_arg_massdata_parameter_status(&read_op, &write_op,
                                              &cache_size));
    expect_op(&write_op, 0, 5, 1024);
    expect_op(&read_op, 0, 0, 1024);
    TEST_U64_EQ(cache_size, 1024);

    TEST_OK(csm_arg_convert_argument_to_massdata(view_of_str(&argument),
                                                 &bytes));
    TEST_INT_EQ(bytes.len, sizeof(payload));
    TEST_CHECK(memcmp(bytes.data, payload, sizeof(payload)) == 0);
    csm_arg_bytes_free(&bytes);
    TEST_OK(csm_arg_massdata_parameter_status(&read_op, &write_op,
                                              &cache_size));
    expect_op(&read_op, 0, 5, 1024);
    expect_op(&write_op, 0, 5, 1024);
    TEST_U64_EQ(cache_size, 1024);
    csm_arg_str_free(&argument);
}

/* ------------------------------------------------------------------------- */
/* 线程安全                                                                  */
/* ------------------------------------------------------------------------- */

typedef struct {
    int tid;
    int failures;
} massdata_thread_arg_t;

static void thread_worker_body(massdata_thread_arg_t *arg)
{
    int index;
    for (index = 0; index < 100; ++index) {
        uint8_t payload[64];
        int repeat;
        csm_arg_str_t argument = {NULL, 0};
        csm_arg_bytes_t restored = {NULL, 0};
        csm_arg_status_t status;

        for (repeat = 0; repeat < 8; ++repeat) {
            put_le32(payload + repeat * 8, (uint32_t)arg->tid);
            put_le32(payload + repeat * 8 + 4, (uint32_t)index);
        }
        status = csm_arg_convert_massdata_to_argument(
            payload, sizeof(payload), &argument);
        if (status != CSM_ARG_OK) {
            ++arg->failures;
            csm_arg_str_free(&argument);
            return;
        }
        status = csm_arg_convert_argument_to_massdata(
            view_of_str(&argument), &restored);
        if (status != CSM_ARG_OK || restored.len != sizeof(payload) ||
            restored.data == NULL ||
            memcmp(restored.data, payload, sizeof(payload)) != 0) {
            ++arg->failures;
            csm_arg_bytes_free(&restored);
            csm_arg_str_free(&argument);
            return;
        }
        csm_arg_bytes_free(&restored);
        csm_arg_str_free(&argument);
    }
}

#if defined(_WIN32)
static DWORD WINAPI massdata_thread_worker(LPVOID param)
{
    thread_worker_body((massdata_thread_arg_t *)param);
    return 0;
}
#else
static void *massdata_thread_worker(void *param)
{
    thread_worker_body((massdata_thread_arg_t *)param);
    return NULL;
}
#endif

static void test_thread_safety(void)
{
    massdata_thread_arg_t args[8];
    int total_failures = 0;
    size_t i;

    reset_cache(1024 * 1024);
    for (i = 0; i < 8; ++i) {
        args[i].tid = (int)i;
        args[i].failures = 0;
    }

#if defined(_WIN32)
    {
        HANDLE handles[8];
        for (i = 0; i < 8; ++i) {
            handles[i] = CreateThread(NULL, 0, massdata_thread_worker,
                                      &args[i], 0, NULL);
            if (handles[i] == NULL) {
                ++args[i].failures;
            }
        }
        for (i = 0; i < 8; ++i) {
            if (handles[i] != NULL) {
                WaitForSingleObject(handles[i], INFINITE);
                CloseHandle(handles[i]);
            }
        }
    }
#else
    {
        pthread_t threads[8];
        int created[8];
        for (i = 0; i < 8; ++i) {
            created[i] = pthread_create(&threads[i], NULL,
                                        massdata_thread_worker, &args[i]) == 0;
            if (!created[i]) {
                ++args[i].failures;
            }
        }
        for (i = 0; i < 8; ++i) {
            if (created[i]) {
                pthread_join(threads[i], NULL);
            }
        }
    }
#endif

    for (i = 0; i < 8; ++i) {
        total_failures += args[i].failures;
    }
    TEST_CHECK_MSG(total_failures == 0, "thread safety failures: %d",
                   total_failures);
}

/* ------------------------------------------------------------------------- */
/* 随机参数                                                                  */
/* ------------------------------------------------------------------------- */

static uint64_t test_lcg_next(uint64_t *state)
{
    *state = *state * 6364136223846793005ULL + 1442695040888963407ULL;
    return *state >> 33;
}

static void test_random_arguments_only_ok_or_format(void)
{
    static const char alphabet[] =
        "<MassData>Start:Size:DataType:0123456789;abc xyz";
    const size_t alphabet_len = sizeof(alphabet) - 1;
    uint64_t state = 20261216ULL;
    int iteration;

    reset_cache(4096);
    for (iteration = 0; iteration < 300; ++iteration) {
        size_t length = (size_t)(test_lcg_next(&state) % 49);
        char text[64];
        size_t i;
        csm_arg_bytes_t bytes = {NULL, 0};
        csm_arg_status_t status;

        for (i = 0; i < length; ++i) {
            text[i] = alphabet[(size_t)(test_lcg_next(&state) % alphabet_len)];
        }
        text[length] = '\0';
        status = csm_arg_convert_argument_to_massdata(
            csm_arg_str_view_of(text, length), &bytes);
        TEST_CHECK_MSG(status == CSM_ARG_OK ||
                           status == CSM_ARG_ERROR_FORMAT,
                       "unexpected status %s for random argument \"%.*s\"",
                       csm_arg_status_name(status), (int)length, text);
        if (status == CSM_ARG_OK) {
            csm_arg_bytes_free(&bytes);
        }
    }
}

int main(void)
{
    test_marker_and_argument_type();
    test_round_trip_without_datatype();
    test_round_trip_with_datatype();
    test_round_trip_with_special_datatypes();
    test_bytes_like_and_empty();
    test_invalid_datatype();
    test_data_type_string_rules();
    test_valid_reference_variants();
    test_parse_rejects_invalid_arguments();
    test_parse_long_digit_run_rejected_fast();
    test_range_checks_against_cache_capacity();
    test_ring_write_and_read_wrap();
    test_overwritten_argument_reads_current_data();
    test_cache_too_small_and_failed_encode_does_not_advance();
    test_argument_length_boundary();
    test_config_validation();
    test_config_same_capacity_keeps_data_without_reset();
    test_config_reset_clears_data_and_cursor();
    test_config_change_capacity_without_reset();
    test_parameter_status();
    test_thread_safety();
    test_random_arguments_only_ok_or_format();

    TEST_OK(csm_arg_config_massdata_parameter_cache_size(
        CSM_ARG_MASSDATA_DEFAULT_CACHE_SIZE, 1));
    return TEST_SUMMARY();
}
