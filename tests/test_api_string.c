#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "test_util.h"

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#undef TEST_SUMMARY
#define TEST_SUMMARY()                                                     \
    (printf("test_api_string: %d checks, %d failures\n", g_test_checks,    \
            g_test_failures),                                              \
     g_test_failures == 0 ? 0 : 1)

#define TEST_PI 3.14159265358979323846
#define TEST_E 2.71828182845904523536

#define TS_SEC_20231031_144939 3781608579LL
#define TS_FRAC_597MS 11012706212004602314ULL
#define TS_SEC_20231011_145433 3779880873LL
#define TS_SEC_1900_0601_120000 (-113054400LL)
#define TS_FRAC_250MS 4611686018427387904ULL
#define TS_FRAC_123456US 2277361236363886404ULL
#define UNIX_TO_1904_SECONDS 2082844800LL

static csm_arg_str_view_t sv(const char *text)
{
    return csm_arg_str_view_of(text, strlen(text));
}

static csm_arg_str_view_t view_of_str(const csm_arg_str_t *str)
{
    return csm_arg_str_view_of(str->data, str->len);
}

static void ascii_upper_copy(char *dst, size_t capacity, const char *src)
{
    size_t i;
    size_t length = strlen(src);
    if (length >= capacity) {
        length = capacity > 0 ? capacity - 1 : 0;
    }
    for (i = 0; i < length; ++i) {
        char ch = src[i];
        if (ch >= 'a' && ch <= 'z') {
            ch = (char)(ch - 'a' + 'A');
        }
        dst[i] = ch;
    }
    if (capacity > 0) {
        dst[length] = '\0';
    }
}

static size_t hex_to_bytes(const char *hex, uint8_t *out, size_t capacity)
{
    size_t pos;
    size_t length = 0;
    int high = -1;
    for (pos = 0; hex[pos] != '\0'; ++pos) {
        int digit = test_hex_nibble((unsigned char)hex[pos]);
        if (digit < 0) {
            continue;
        }
        if (high < 0) {
            high = digit;
        } else {
            if (length < capacity) {
                out[length] = (uint8_t)((high << 4) | digit);
            }
            ++length;
            high = -1;
        }
    }
    return length;
}

static void bytes_to_hex_upper(const uint8_t *data, size_t len, char *out)
{
    static const char digits[] = "0123456789ABCDEF";
    size_t i;
    for (i = 0; i < len; ++i) {
        out[i * 2] = digits[(data[i] >> 4) & 0x0F];
        out[i * 2 + 1] = digits[data[i] & 0x0F];
    }
    out[len * 2] = '\0';
}

/* ------------------------------------------------------------------------- */
/* value constructors and assertions                                         */
/* ------------------------------------------------------------------------- */

static csm_arg_value_t *mk_bool(int value)
{
    return csm_arg_value_bool(value);
}

static csm_arg_value_t *mk_int(int64_t value)
{
    return csm_arg_value_int(value);
}

static csm_arg_value_t *mk_float(double value)
{
    return csm_arg_value_float(value);
}

static csm_arg_value_t *mk_complex(double real, double imaginary)
{
    return csm_arg_value_complex(real, imaginary);
}

static csm_arg_value_t *mk_str(const char *text)
{
    return csm_arg_value_string(text, strlen(text));
}

static void array_add_owned(csm_arg_value_t *array, csm_arg_value_t *item)
{
    TEST_OK(csm_arg_value_array_append(array, item));
    csm_arg_value_release(item);
}

static void cluster_add_owned(csm_arg_value_t *cluster, const char *name,
                              csm_arg_value_t *value)
{
    TEST_OK(csm_arg_value_cluster_append(cluster, sv(name), value));
    csm_arg_value_release(value);
}

static void cluster_add_int(csm_arg_value_t *cluster, const char *name,
                            int64_t value)
{
    cluster_add_owned(cluster, name, csm_arg_value_int(value));
}

static void cluster_add_bool(csm_arg_value_t *cluster, const char *name,
                             int value)
{
    cluster_add_owned(cluster, name, csm_arg_value_bool(value));
}

static void cluster_add_string(csm_arg_value_t *cluster, const char *name,
                               const char *text)
{
    cluster_add_owned(cluster, name, mk_str(text));
}

static void cluster_add_float(csm_arg_value_t *cluster, const char *name,
                              double value)
{
    cluster_add_owned(cluster, name, csm_arg_value_float(value));
}

static csm_arg_value_t *make_int_array(const int64_t *values, size_t count)
{
    csm_arg_value_t *array = csm_arg_value_array();
    size_t i;
    for (i = 0; i < count; ++i) {
        array_add_owned(array, csm_arg_value_int(values[i]));
    }
    return array;
}

static csm_arg_value_t *make_double_array(const double *values, size_t count)
{
    csm_arg_value_t *array = csm_arg_value_array();
    size_t i;
    for (i = 0; i < count; ++i) {
        array_add_owned(array, csm_arg_value_float(values[i]));
    }
    return array;
}

static csm_arg_value_t *make_bool_array(const int *values, size_t count)
{
    csm_arg_value_t *array = csm_arg_value_array();
    size_t i;
    for (i = 0; i < count; ++i) {
        array_add_owned(array, csm_arg_value_bool(values[i]));
    }
    return array;
}

static csm_arg_value_t *make_string_array(const char *const *values,
                                          size_t count)
{
    csm_arg_value_t *array = csm_arg_value_array();
    size_t i;
    for (i = 0; i < count; ++i) {
        array_add_owned(array, mk_str(values[i]));
    }
    return array;
}

static csm_arg_value_t *make_int_array_2d(const int64_t *values, size_t rows,
                                          size_t cols)
{
    csm_arg_value_t *outer = csm_arg_value_array();
    size_t row;
    for (row = 0; row < rows; ++row) {
        array_add_owned(outer, make_int_array(values + row * cols, cols));
    }
    return outer;
}

static csm_arg_value_t *make_double_array_2d(const double *values, size_t rows,
                                             size_t cols)
{
    csm_arg_value_t *outer = csm_arg_value_array();
    size_t row;
    for (row = 0; row < rows; ++row) {
        array_add_owned(outer, make_double_array(values + row * cols, cols));
    }
    return outer;
}

static int value_to_i64(const csm_arg_value_t *value, int64_t *out)
{
    if (value == NULL || csm_arg_value_kind(value) != CSM_ARG_VALUE_INT) {
        return 0;
    }
    if (csm_arg_value_is_unsigned(value)) {
        uint64_t unsigned_value = csm_arg_value_uint64(value);
        if (unsigned_value > (uint64_t)INT64_MAX) {
            return 0;
        }
        *out = (int64_t)unsigned_value;
    } else {
        *out = csm_arg_value_int64(value);
    }
    return 1;
}

static int value_to_u64(const csm_arg_value_t *value, uint64_t *out)
{
    if (value == NULL || csm_arg_value_kind(value) != CSM_ARG_VALUE_INT) {
        return 0;
    }
    if (csm_arg_value_is_unsigned(value)) {
        *out = csm_arg_value_uint64(value);
    } else {
        int64_t signed_value = csm_arg_value_int64(value);
        if (signed_value < 0) {
            return 0;
        }
        *out = (uint64_t)signed_value;
    }
    return 1;
}

static int value_bool_is(const csm_arg_value_t *value, int expected)
{
    return value != NULL && csm_arg_value_kind(value) == CSM_ARG_VALUE_BOOL &&
           (csm_arg_value_bool_get(value) != 0) == (expected != 0);
}

static int value_double_get(const csm_arg_value_t *value, double *out)
{
    if (value == NULL || csm_arg_value_kind(value) != CSM_ARG_VALUE_FLOAT) {
        return 0;
    }
    *out = csm_arg_value_double(value);
    return 1;
}

static int value_complex_get(const csm_arg_value_t *value, double *real,
                             double *imaginary)
{
    if (value == NULL || csm_arg_value_kind(value) != CSM_ARG_VALUE_COMPLEX) {
        return 0;
    }
    csm_arg_value_complex_parts(value, real, imaginary);
    return 1;
}

static int value_string_is(const csm_arg_value_t *value, const char *expected)
{
    if (value == NULL || csm_arg_value_kind(value) != CSM_ARG_VALUE_STRING) {
        return 0;
    }
    return test_view_eq(csm_arg_value_string_get(value), expected);
}

static int value_timestamp_parts(const csm_arg_value_t *value,
                                 int64_t *seconds, uint64_t *fraction)
{
    const csm_arg_timestamp_t *timestamp;
    if (value == NULL || csm_arg_value_kind(value) != CSM_ARG_VALUE_TIMESTAMP) {
        return 0;
    }
    timestamp = csm_arg_value_timestamp_get(value);
    if (timestamp == NULL) {
        return 0;
    }
    *seconds = timestamp->seconds;
    *fraction = timestamp->fraction;
    return 1;
}

static const csm_arg_value_t *value_array_at(const csm_arg_value_t *value,
                                             size_t index)
{
    if (value == NULL || csm_arg_value_kind(value) != CSM_ARG_VALUE_ARRAY ||
        index >= csm_arg_value_array_count(value)) {
        return NULL;
    }
    return csm_arg_value_array_at(value, index);
}

static int value_is_array_len(const csm_arg_value_t *value, size_t expected)
{
    return value != NULL && csm_arg_value_kind(value) == CSM_ARG_VALUE_ARRAY &&
           csm_arg_value_array_count(value) == expected;
}

static const csm_arg_value_t *value_cluster_field(const csm_arg_value_t *value,
                                                  const char *name)
{
    size_t count;
    size_t i;
    size_t name_len = strlen(name);
    if (value == NULL || csm_arg_value_kind(value) != CSM_ARG_VALUE_CLUSTER) {
        return NULL;
    }
    count = csm_arg_value_cluster_count(value);
    for (i = 0; i < count; ++i) {
        csm_arg_str_view_t field =
            csm_arg_value_cluster_field_name(value, i);
        if (field.len == name_len &&
            (name_len == 0 || memcmp(field.data, name, name_len) == 0)) {
            return csm_arg_value_cluster_at(value, i);
        }
    }
    return NULL;
}

static int value_cluster_has_fields(const csm_arg_value_t *value,
                                    const char *const *names, size_t count)
{
    size_t i;
    if (value == NULL || csm_arg_value_kind(value) != CSM_ARG_VALUE_CLUSTER ||
        csm_arg_value_cluster_count(value) != count) {
        return 0;
    }
    for (i = 0; i < count; ++i) {
        csm_arg_str_view_t field =
            csm_arg_value_cluster_field_name(value, i);
        if (!test_view_eq(field, names[i])) {
            return 0;
        }
    }
    return 1;
}

static int double_close_rel(double actual, double expected, double rel)
{
    double difference;
    double scale;
    if (actual == expected) {
        return 1;
    }
    if (isnan(actual) || isnan(expected) || isinf(actual) || isinf(expected)) {
        return 0;
    }
    difference = fabs(actual - expected);
    scale = fabs(expected);
    if (scale < 1e-300) {
        scale = 1e-300;
    }
    return difference <= rel * scale + 1e-300;
}

#define TEST_VALUE_INT64(value, expected)                                          \
    do {                                                                           \
        const csm_arg_value_t *tv_ = (value);                                      \
        int64_t ta_ = 0;                                                           \
        int tok_ = value_to_i64(tv_, &ta_);                                        \
        ++g_test_checks;                                                           \
        if (!tok_ || ta_ != (int64_t)(expected)) {                                 \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s expected int %lld, got %s%lld\n", __FILE__, \
                    __LINE__, #value, (long long)(int64_t)(expected),              \
                    tok_ ? "" : "(non-int) ", (long long)ta_);                     \
        }                                                                          \
    } while (0)

#define TEST_VALUE_U64(value, expected)                                            \
    do {                                                                           \
        const csm_arg_value_t *tv_ = (value);                                      \
        uint64_t ta_ = 0;                                                          \
        int tok_ = value_to_u64(tv_, &ta_);                                        \
        ++g_test_checks;                                                           \
        if (!tok_ || ta_ != (uint64_t)(expected)) {                                \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s expected uint %llu, got %s%llu\n", __FILE__, \
                    __LINE__, #value, (unsigned long long)(uint64_t)(expected),    \
                    tok_ ? "" : "(non-uint) ", (unsigned long long)ta_);           \
        }                                                                          \
    } while (0)

#define TEST_VALUE_BOOL(value, expected)                                           \
    do {                                                                           \
        const csm_arg_value_t *tv_ = (value);                                      \
        ++g_test_checks;                                                           \
        if (!value_bool_is(tv_, (expected))) {                                     \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s expected bool %d (kind %d)\n", __FILE__,    \
                    __LINE__, #value, (int)((expected) != 0),                      \
                    tv_ != NULL ? (int)csm_arg_value_kind(tv_) : -1);              \
        }                                                                          \
    } while (0)

#define TEST_VALUE_STRING(value, expected)                                         \
    do {                                                                           \
        const csm_arg_value_t *tv_ = (value);                                      \
        ++g_test_checks;                                                           \
        if (!value_string_is(tv_, (expected))) {                                   \
            csm_arg_str_view_t av_ = csm_arg_str_view_of("", 0);                   \
            if (tv_ != NULL &&                                                     \
                csm_arg_value_kind(tv_) == CSM_ARG_VALUE_STRING) {                 \
                av_ = csm_arg_value_string_get(tv_);                               \
            }                                                                      \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s expected string \"%s\", got \"%.*s\"\n",    \
                    __FILE__, __LINE__, #value, (expected), (int)av_.len,          \
                    av_.data != NULL ? av_.data : "");                             \
        }                                                                          \
    } while (0)

#define TEST_VALUE_DOUBLE_EXACT(value, expected)                                   \
    do {                                                                           \
        const csm_arg_value_t *tv_ = (value);                                      \
        double ta_ = 0.0;                                                          \
        int tok_ = value_double_get(tv_, &ta_);                                    \
        ++g_test_checks;                                                           \
        if (!tok_ || !(ta_ == (double)(expected))) {                               \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s expected double %.17g, got %s%.17g\n",      \
                    __FILE__, __LINE__, #value, (double)(expected),                \
                    tok_ ? "" : "(non-double) ", ta_);                             \
        }                                                                          \
    } while (0)

#define TEST_VALUE_DOUBLE_NEAR(value, expected, tolerance)                         \
    do {                                                                           \
        const csm_arg_value_t *tv_ = (value);                                      \
        double ta_ = 0.0;                                                          \
        double te_ = (double)(expected);                                           \
        double tt_ = (double)(tolerance);                                          \
        int tok_ = value_double_get(tv_, &ta_);                                    \
        ++g_test_checks;                                                           \
        if (!tok_ || !(fabs(ta_ - te_) <= tt_)) {                                  \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s expected double %.17g (+-%.17g), got %s%.17g\n", \
                    __FILE__, __LINE__, #value, te_, tt_,                          \
                    tok_ ? "" : "(non-double) ", ta_);                             \
        }                                                                          \
    } while (0)

#define TEST_VALUE_DOUBLE_REL(value, expected, rel)                                \
    do {                                                                           \
        const csm_arg_value_t *tv_ = (value);                                      \
        double ta_ = 0.0;                                                          \
        double te_ = (double)(expected);                                           \
        int tok_ = value_double_get(tv_, &ta_);                                    \
        ++g_test_checks;                                                           \
        if (!tok_ || !double_close_rel(ta_, te_, (rel))) {                         \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s expected ~%.17g, got %s%.17g\n", __FILE__,  \
                    __LINE__, #value, te_, tok_ ? "" : "(non-double) ", ta_);      \
        }                                                                          \
    } while (0)

#define TEST_VALUE_NAN(value)                                                      \
    do {                                                                           \
        const csm_arg_value_t *tv_ = (value);                                      \
        double ta_ = 0.0;                                                          \
        int tok_ = value_double_get(tv_, &ta_);                                    \
        ++g_test_checks;                                                           \
        if (!tok_ || !isnan(ta_)) {                                                \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s expected NaN, got %s%.17g\n", __FILE__,     \
                    __LINE__, #value, tok_ ? "" : "(non-double) ", ta_);           \
        }                                                                          \
    } while (0)

#define TEST_VALUE_COMPLEX_NEAR(value, expected_real, expected_imag, tolerance)    \
    do {                                                                           \
        const csm_arg_value_t *tv_ = (value);                                      \
        double tr_ = 0.0;                                                          \
        double ti_ = 0.0;                                                          \
        double ter_ = (double)(expected_real);                                     \
        double tei_ = (double)(expected_imag);                                     \
        int tok_ = value_complex_get(tv_, &tr_, &ti_);                             \
        ++g_test_checks;                                                           \
        if (!tok_ || !(fabs(tr_ - ter_) <= (double)(tolerance)) ||                 \
            !(fabs(ti_ - tei_) <= (double)(tolerance))) {                          \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s expected (%.17g, %.17g), got %s(%.17g, %.17g)\n", \
                    __FILE__, __LINE__, #value, ter_, tei_,                        \
                    tok_ ? "" : "(non-complex) ", tr_, ti_);                       \
        }                                                                          \
    } while (0)

#define TEST_VALUE_TIMESTAMP(value, expected_seconds, expected_fraction)           \
    do {                                                                           \
        const csm_arg_value_t *tv_ = (value);                                      \
        int64_t ts_ = 0;                                                           \
        uint64_t tf_ = 0;                                                          \
        int tok_ = value_timestamp_parts(tv_, &ts_, &tf_);                         \
        ++g_test_checks;                                                           \
        if (!tok_ || ts_ != (int64_t)(expected_seconds) ||                         \
            tf_ != (uint64_t)(expected_fraction)) {                                \
            ++g_test_failures;                                                     \
            fprintf(stderr, "%s:%d: %s expected timestamp (%lld, %llu), got %s(%lld, %llu)\n", \
                    __FILE__, __LINE__, #value,                                    \
                    (long long)(int64_t)(expected_seconds),                        \
                    (unsigned long long)(uint64_t)(expected_fraction),             \
                    tok_ ? "" : "(non-timestamp) ", (long long)ts_,                \
                    (unsigned long long)tf_);                                      \
        }                                                                          \
    } while (0)

#define TEST_ARRAY_LEN(value, expected)                                            \
    TEST_CHECK_MSG(value_is_array_len((value), (size_t)(expected)),                \
                   "%s expected %lu array elements", #value,                       \
                   (unsigned long)(size_t)(expected))

/* ------------------------------------------------------------------------- */
/* encode / decode helpers                                                   */
/* ------------------------------------------------------------------------- */

static csm_arg_status_t do_encode(const csm_arg_value_t *value,
                                  const csm_arg_type_t *type,
                                  csm_arg_str_t *out)
{
    out->data = NULL;
    out->len = 0;
    return csm_arg_convert_data_to_api_string_arguments(value, type, out);
}

static csm_arg_status_t do_decode(const char *text, const csm_arg_type_t *type,
                                  const csm_arg_value_t *prototype,
                                  csm_arg_value_t **out)
{
    *out = NULL;
    return csm_arg_convert_api_string_arguments_to_data(
        csm_arg_str_view_cstr(text), type, prototype, out);
}

static void expect_encode_str(const csm_arg_value_t *value,
                              const csm_arg_type_t *type, const char *expected)
{
    csm_arg_str_t out = {NULL, 0};
    TEST_OK(do_encode(value, type, &out));
    TEST_STR_EQ(view_of_str(&out), expected);
    csm_arg_str_free(&out);
}

static void expect_encode_format_error(const csm_arg_value_t *value,
                                       const csm_arg_type_t *type)
{
    csm_arg_str_t out = {NULL, 0};
    TEST_FORMAT_ERROR(do_encode(value, type, &out));
    csm_arg_str_free(&out);
}

static void expect_encode_bool_value(int truthy, const csm_arg_type_t *type,
                                     const char *expected)
{
    csm_arg_value_t *value = csm_arg_value_bool(truthy);
    expect_encode_str(value, type, expected);
    csm_arg_value_release(value);
}

static void expect_encode_i64_value(int64_t number, const csm_arg_type_t *type,
                                    const char *expected)
{
    csm_arg_value_t *value = csm_arg_value_int(number);
    expect_encode_str(value, type, expected);
    csm_arg_value_release(value);
}

static void expect_encode_u64_value(uint64_t number, const csm_arg_type_t *type,
                                    const char *expected)
{
    csm_arg_value_t *value = csm_arg_value_uint(number);
    expect_encode_str(value, type, expected);
    csm_arg_value_release(value);
}

static void expect_encode_float_value(double number, const csm_arg_type_t *type,
                                      const char *expected)
{
    csm_arg_value_t *value = csm_arg_value_float(number);
    expect_encode_str(value, type, expected);
    csm_arg_value_release(value);
}

static void expect_encode_complex_value(double real, double imaginary,
                                        const csm_arg_type_t *type,
                                        const char *expected)
{
    csm_arg_value_t *value = csm_arg_value_complex(real, imaginary);
    expect_encode_str(value, type, expected);
    csm_arg_value_release(value);
}

static void expect_encode_string_value(const char *text,
                                       const csm_arg_type_t *type,
                                       const char *expected)
{
    csm_arg_value_t *value = mk_str(text);
    expect_encode_str(value, type, expected);
    csm_arg_value_release(value);
}

static void expect_encode_timestamp_value(int64_t seconds, uint64_t fraction,
                                          const csm_arg_type_t *type,
                                          const char *expected)
{
    csm_arg_value_t *value = csm_arg_value_timestamp(seconds, fraction);
    expect_encode_str(value, type, expected);
    csm_arg_value_release(value);
}

static void expect_encode_i64_format_error(int64_t number,
                                           const csm_arg_type_t *type)
{
    csm_arg_value_t *value = csm_arg_value_int(number);
    expect_encode_format_error(value, type);
    csm_arg_value_release(value);
}

static void expect_encode_float_format_error(double number,
                                             const csm_arg_type_t *type)
{
    csm_arg_value_t *value = csm_arg_value_float(number);
    expect_encode_format_error(value, type);
    csm_arg_value_release(value);
}

static void expect_encode_bool_format_error(int truthy,
                                            const csm_arg_type_t *type)
{
    csm_arg_value_t *value = csm_arg_value_bool(truthy);
    expect_encode_format_error(value, type);
    csm_arg_value_release(value);
}

static void expect_encode_string_format_error(const char *text,
                                              const csm_arg_type_t *type)
{
    csm_arg_value_t *value = mk_str(text);
    expect_encode_format_error(value, type);
    csm_arg_value_release(value);
}

static void expect_decode_bool(const char *text, const csm_arg_type_t *type,
                               const csm_arg_value_t *prototype, int expected)
{
    csm_arg_value_t *out = NULL;
    TEST_OK(do_decode(text, type, prototype, &out));
    TEST_VALUE_BOOL(out, expected);
    csm_arg_value_release(out);
}

static void expect_decode_int(const char *text, const csm_arg_type_t *type,
                              const csm_arg_value_t *prototype,
                              int64_t expected)
{
    csm_arg_value_t *out = NULL;
    TEST_OK(do_decode(text, type, prototype, &out));
    TEST_VALUE_INT64(out, expected);
    csm_arg_value_release(out);
}

static void expect_decode_u64(const char *text, const csm_arg_type_t *type,
                              const csm_arg_value_t *prototype,
                              uint64_t expected)
{
    csm_arg_value_t *out = NULL;
    TEST_OK(do_decode(text, type, prototype, &out));
    TEST_VALUE_U64(out, expected);
    csm_arg_value_release(out);
}

static void expect_decode_double_exact(const char *text,
                                       const csm_arg_type_t *type,
                                       const csm_arg_value_t *prototype,
                                       double expected)
{
    csm_arg_value_t *out = NULL;
    TEST_OK(do_decode(text, type, prototype, &out));
    TEST_VALUE_DOUBLE_EXACT(out, expected);
    csm_arg_value_release(out);
}

static void expect_decode_double_near(const char *text,
                                      const csm_arg_type_t *type,
                                      const csm_arg_value_t *prototype,
                                      double expected, double tolerance)
{
    csm_arg_value_t *out = NULL;
    TEST_OK(do_decode(text, type, prototype, &out));
    TEST_VALUE_DOUBLE_NEAR(out, expected, tolerance);
    csm_arg_value_release(out);
}

static void expect_decode_double_rel(const char *text,
                                     const csm_arg_type_t *type,
                                     const csm_arg_value_t *prototype,
                                     double expected, double relative)
{
    csm_arg_value_t *out = NULL;
    TEST_OK(do_decode(text, type, prototype, &out));
    TEST_VALUE_DOUBLE_REL(out, expected, relative);
    csm_arg_value_release(out);
}

static void expect_decode_double_inf(const char *text,
                                     const csm_arg_type_t *type,
                                     const csm_arg_value_t *prototype, int sign)
{
    csm_arg_value_t *out = NULL;
    double actual = 0.0;
    int ok;
    TEST_OK(do_decode(text, type, prototype, &out));
    ok = value_double_get(out, &actual);
    TEST_CHECK_MSG(ok && isinf(actual) && (actual > 0 ? sign > 0 : sign < 0),
                   "expected %s, got %.17g", sign > 0 ? "inf" : "-inf", actual);
    csm_arg_value_release(out);
}

static void expect_decode_double_nan(const char *text,
                                     const csm_arg_type_t *type,
                                     const csm_arg_value_t *prototype)
{
    csm_arg_value_t *out = NULL;
    TEST_OK(do_decode(text, type, prototype, &out));
    TEST_VALUE_NAN(out);
    csm_arg_value_release(out);
}

static void expect_decode_complex_near(const char *text,
                                       const csm_arg_type_t *type,
                                       const csm_arg_value_t *prototype,
                                       double expected_real,
                                       double expected_imaginary,
                                       double tolerance)
{
    csm_arg_value_t *out = NULL;
    TEST_OK(do_decode(text, type, prototype, &out));
    TEST_VALUE_COMPLEX_NEAR(out, expected_real, expected_imaginary, tolerance);
    csm_arg_value_release(out);
}

static void expect_decode_string(const char *text, const csm_arg_type_t *type,
                                 const csm_arg_value_t *prototype,
                                 const char *expected)
{
    csm_arg_value_t *out = NULL;
    TEST_OK(do_decode(text, type, prototype, &out));
    TEST_VALUE_STRING(out, expected);
    csm_arg_value_release(out);
}

static void expect_decode_timestamp(const char *text,
                                    const csm_arg_type_t *type,
                                    const csm_arg_value_t *prototype,
                                    int64_t expected_seconds,
                                    uint64_t expected_fraction)
{
    csm_arg_value_t *out = NULL;
    TEST_OK(do_decode(text, type, prototype, &out));
    TEST_VALUE_TIMESTAMP(out, expected_seconds, expected_fraction);
    csm_arg_value_release(out);
}

static void expect_decode_timestamp_now(const char *text,
                                        const csm_arg_type_t *type,
                                        const csm_arg_value_t *prototype)
{
    csm_arg_value_t *out = NULL;
    int64_t seconds = 0;
    uint64_t fraction = 0;
    int64_t expected_now = (int64_t)time(NULL) + UNIX_TO_1904_SECONDS;
    TEST_OK(do_decode(text, type, prototype, &out));
    TEST_CHECK_MSG(value_timestamp_parts(out, &seconds, &fraction),
                   "expected timestamp value");
    TEST_CHECK_MSG(seconds >= expected_now - 60 &&
                       seconds <= expected_now + 60,
                   "timestamp %lld is not near current time %lld",
                   (long long)seconds, (long long)expected_now);
    (void)fraction;
    csm_arg_value_release(out);
}

static void expect_decode_format_error(const char *text,
                                       const csm_arg_type_t *type,
                                       const csm_arg_value_t *prototype)
{
    csm_arg_value_t *out = NULL;
    TEST_FORMAT_ERROR(csm_arg_convert_api_string_arguments_to_data(
        csm_arg_str_view_cstr(text), type, prototype, &out));
}

static void check_int_array_value(const csm_arg_value_t *value,
                                  const int64_t *expected, size_t count)
{
    size_t i;
    TEST_ARRAY_LEN(value, count);
    for (i = 0; i < count; ++i) {
        TEST_VALUE_INT64(value_array_at(value, i), expected[i]);
    }
}

static void check_int_matrix_value(const csm_arg_value_t *value,
                                   const int64_t *expected, size_t rows,
                                   size_t cols)
{
    size_t row;
    TEST_ARRAY_LEN(value, rows);
    for (row = 0; row < rows; ++row) {
        check_int_array_value(value_array_at(value, row),
                              expected + row * cols, cols);
    }
}

static void expect_decode_int_array(const char *text,
                                    const csm_arg_type_t *type,
                                    const csm_arg_value_t *prototype,
                                    const int64_t *expected, size_t count)
{
    csm_arg_value_t *out = NULL;
    TEST_OK(do_decode(text, type, prototype, &out));
    check_int_array_value(out, expected, count);
    csm_arg_value_release(out);
}

static void expect_decode_int_matrix(const char *text,
                                     const csm_arg_type_t *type,
                                     const csm_arg_value_t *prototype,
                                     const int64_t *expected, size_t rows,
                                     size_t cols)
{
    csm_arg_value_t *out = NULL;
    TEST_OK(do_decode(text, type, prototype, &out));
    check_int_matrix_value(out, expected, rows, cols);
    csm_arg_value_release(out);
}

static void expect_decode_bytes(const char *text, const csm_arg_type_t *type,
                                const csm_arg_value_t *prototype,
                                const uint8_t *expected, size_t expected_len)
{
    csm_arg_value_t *out = NULL;
    TEST_OK(do_decode(text, type, prototype, &out));
    ++g_test_checks;
    if (out == NULL || csm_arg_value_kind(out) != CSM_ARG_VALUE_BYTES) {
        ++g_test_failures;
        fprintf(stderr, "%s:%d: expected bytes value for \"%s\"\n", __FILE__,
                __LINE__, text);
    } else {
        csm_arg_bytes_view_t view = csm_arg_value_bytes_get(out);
        ++g_test_checks;
        if (view.len != expected_len ||
            (expected_len > 0 &&
             memcmp(view.data, expected, expected_len) != 0)) {
            ++g_test_failures;
            fprintf(stderr,
                    "%s:%d: bytes mismatch for \"%s\" (got %lu bytes, expected %lu)\n",
                    __FILE__, __LINE__, text, (unsigned long)view.len,
                    (unsigned long)expected_len);
        }
    }
    csm_arg_value_release(out);
}

static csm_arg_type_t *make_enum_type(uint8_t type_code,
                                      const char *const *items, size_t count)
{
    csm_arg_str_view_t views[16];
    size_t i;
    if (count > 16) {
        count = 16;
    }
    for (i = 0; i < count; ++i) {
        views[i] = sv(items[i]);
    }
    return csm_arg_type_enum(type_code, views, count);
}

static const char *const g_names_ab[] = {"a", "b"};
static const char *const g_names_a[] = {"a"};
static const char *const g_names_b[] = {"b", "str", "n", "sub"};
static const char *const g_names_bstrsub[] = {"b", "str", "sub"};
static const char *const g_names_b2[] = {"b2", "k"};
static const char *const g_names_b2_only[] = {"b2"};
static const char *const g_names_m[] = {"m"};
static const char *const g_names_sub1_sub2_z[] = {"sub1", "sub2", "z"};
static const char *const g_names_error[] = {"status", "code", "source"};

static csm_arg_type_t *cluster_ab_type(void)
{
    csm_arg_type_t *u8 = csm_arg_type_numeric(CSM_ARG_TYPE_U8);
    csm_arg_type_t *i32 = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    csm_arg_field_t fields[2];
    csm_arg_type_t *type;
    fields[0].name = sv("a");
    fields[0].type = u8;
    fields[1].name = sv("b");
    fields[1].type = i32;
    type = csm_arg_type_cluster(fields, 2);
    csm_arg_type_release(u8);
    csm_arg_type_release(i32);
    return type;
}

static csm_arg_type_t *cluster_b_type(void)
{
    csm_arg_type_t *bool_field = csm_arg_type_boolean();
    csm_arg_type_t *string_field = csm_arg_type_string();
    csm_arg_type_t *int_field = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    csm_arg_type_t *sub_bool = csm_arg_type_boolean();
    csm_arg_type_t *sub_int = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    csm_arg_field_t sub_fields[2];
    csm_arg_field_t fields[4];
    csm_arg_type_t *sub;
    csm_arg_type_t *type;
    sub_fields[0].name = sv("b2");
    sub_fields[0].type = sub_bool;
    sub_fields[1].name = sv("k");
    sub_fields[1].type = sub_int;
    sub = csm_arg_type_cluster(sub_fields, 2);
    fields[0].name = sv("b");
    fields[0].type = bool_field;
    fields[1].name = sv("str");
    fields[1].type = string_field;
    fields[2].name = sv("n");
    fields[2].type = int_field;
    fields[3].name = sv("sub");
    fields[3].type = sub;
    type = csm_arg_type_cluster(fields, 4);
    csm_arg_type_release(sub_bool);
    csm_arg_type_release(sub_int);
    csm_arg_type_release(sub);
    csm_arg_type_release(bool_field);
    csm_arg_type_release(string_field);
    csm_arg_type_release(int_field);
    return type;
}

static csm_arg_value_t *cluster_ab_value(int64_t a, int64_t b)
{
    csm_arg_value_t *cluster = csm_arg_value_cluster();
    cluster_add_int(cluster, "a", a);
    cluster_add_int(cluster, "b", b);
    return cluster;
}

static csm_arg_value_t *cluster_b_value(int b, const char *text, int64_t n,
                                        int b2, int64_t k)
{
    csm_arg_value_t *sub = csm_arg_value_cluster();
    csm_arg_value_t *cluster = csm_arg_value_cluster();
    cluster_add_bool(sub, "b2", b2);
    cluster_add_int(sub, "k", k);
    cluster_add_bool(cluster, "b", b);
    cluster_add_string(cluster, "str", text);
    cluster_add_int(cluster, "n", n);
    cluster_add_owned(cluster, "sub", sub);
    return cluster;
}

static csm_arg_value_t *cluster_b_proto_value(void)
{
    return cluster_b_value(0, "x", 0, 0, 0);
}

static void expect_cluster_ab_value(const csm_arg_value_t *value, int64_t a,
                                    int64_t b)
{
    TEST_CHECK_MSG(value_cluster_has_fields(value, g_names_ab, 2),
                   "cluster {a,b} field names mismatch");
    TEST_VALUE_INT64(value_cluster_field(value, "a"), a);
    TEST_VALUE_INT64(value_cluster_field(value, "b"), b);
}

static void expect_cluster_b_value(const csm_arg_value_t *value, int b,
                                   const char *text, int64_t n, int b2,
                                   int64_t k)
{
    const csm_arg_value_t *sub;
    TEST_CHECK_MSG(value_cluster_has_fields(value, g_names_b, 4),
                   "cluster B field names mismatch");
    sub = value_cluster_field(value, "sub");
    TEST_CHECK_MSG(value_cluster_has_fields(sub, g_names_b2, 2),
                   "cluster B.sub field names mismatch");
    TEST_VALUE_BOOL(value_cluster_field(value, "b"), b);
    TEST_VALUE_STRING(value_cluster_field(value, "str"), text);
    TEST_VALUE_INT64(value_cluster_field(value, "n"), n);
    TEST_VALUE_BOOL(value_cluster_field(sub, "b2"), b2);
    TEST_VALUE_INT64(value_cluster_field(sub, "k"), k);
}

static void expect_decode_cluster_ab(const char *text,
                                     const csm_arg_type_t *type,
                                     const csm_arg_value_t *prototype,
                                     int64_t a, int64_t b)
{
    csm_arg_value_t *out = NULL;
    TEST_OK(do_decode(text, type, prototype, &out));
    expect_cluster_ab_value(out, a, b);
    csm_arg_value_release(out);
}

static void expect_decode_cluster_b(const char *text,
                                    const csm_arg_type_t *type,
                                    const csm_arg_value_t *prototype, int b,
                                    const char *expected_text, int64_t n,
                                    int b2, int64_t k)
{
    csm_arg_value_t *out = NULL;
    TEST_OK(do_decode(text, type, prototype, &out));
    expect_cluster_b_value(out, b, expected_text, n, b2, k);
    csm_arg_value_release(out);
}

/* ------------------------------------------------------------------------- */
/* boolean                                                                   */
/* ------------------------------------------------------------------------- */

static void test_boolean(void)
{
    static const char *const pairs[][2] = {
        {"T", "F"},
        {"True", "False"},
        {"On", "Off"},
        {"Enable", "Disable"},
        {"Active", "Inactive"},
        {"valid", "Invalid"},
        {"1", "0"},
        {"Open", "Close"},
        {"Non-null", "null"},
    };
    csm_arg_type_t *type = csm_arg_type_boolean();
    csm_arg_value_t *proto_true = mk_bool(1);
    csm_arg_value_t *proto_false = mk_bool(0);
    size_t i;

    expect_encode_bool_value(1, type, "TRUE");
    expect_encode_bool_value(0, type, "FALSE");

    for (i = 0; i < sizeof(pairs) / sizeof(pairs[0]); ++i) {
        char upper[32];
        expect_decode_bool(pairs[i][0], type, NULL, 1);
        expect_decode_bool(pairs[i][1], type, NULL, 0);
        ascii_upper_copy(upper, sizeof(upper), pairs[i][0]);
        expect_decode_bool(upper, type, NULL, 1);
    }

    expect_decode_bool("TRUE", type, NULL, 1);
    expect_decode_bool("true", type, NULL, 1);
    expect_decode_bool("oN", type, NULL, 1);
    expect_decode_bool("fAlSe", type, NULL, 0);
    expect_decode_bool("b:On", type, NULL, 1);
    expect_decode_bool("Level:3:Off", type, NULL, 0);
    expect_decode_bool("n:0", type, NULL, 0);
    expect_decode_bool("b:1", type, NULL, 1);

    expect_decode_format_error("nope", type, NULL);
    expect_decode_format_error("TRUEish", type, NULL);
    expect_decode_format_error("yes", type, NULL);
    expect_decode_format_error("2", type, NULL);
    expect_decode_format_error("-1", type, NULL);
    expect_decode_format_error("enabled", type, NULL);

    expect_decode_bool("", type, proto_true, 1);
    expect_decode_bool("", type, proto_false, 0);
    expect_decode_bool("   ", type, proto_true, 1);
    expect_decode_bool("", type, NULL, 0);

    csm_arg_value_release(proto_true);
    csm_arg_value_release(proto_false);
    csm_arg_type_release(type);
}

/* ------------------------------------------------------------------------- */
/* integer                                                                   */
/* ------------------------------------------------------------------------- */

static void test_integer_formats(void)
{
    static const struct {
        const char *text;
        int64_t expected;
    } cases[] = {
        {"12345", 12345},
        {"0d12345", 12345},
        {"0x1234", 4660},
        {"0b10101010", 170},
        {"0o777", 511},
        {"1234H", 4660},
        {"7777O", 4095},
        {"10101010B", 170},
        {"10k", 10000},
        {"1M", 1000000},
        {"+5", 5},
        {"-5", -5},
        {"0", 0},
        {"255", 255},
        {"0xFFFFFFFF", 4294967295LL},
        {"FFH", 255},
        {"7O", 7},
        {"101B", 5},
        {"-0x10", -16},
        {"0X10", 16},
        {"0B101", 5},
        {"1K", 1000},
        {"1m", 1000000},
        {"1234h", 4660},
        {"ffh", 255},
        {"  + 5  ", 5},
        {" - 5 ", -5},
        {"n:0x10", 16},
        {"Level:13", 13},
        {"a:b:7", 7},
    };
    static const char *const bad_texts[] = {
        "D", "d", "0x", "0b", "0o", "0d", "+", "-", "0xZZ", "1+2", "1.5",
        "abc", "1,2"
    };
    csm_arg_type_t *i32 = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    csm_arg_type_t *i64 = csm_arg_type_numeric(CSM_ARG_TYPE_I64);
    csm_arg_type_t *u64 = csm_arg_type_numeric(CSM_ARG_TYPE_U64);
    csm_arg_value_t *proto = mk_int(7);
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        expect_decode_int(cases[i].text, i32, NULL, cases[i].expected);
    }
    for (i = 0; i < sizeof(bad_texts) / sizeof(bad_texts[0]); ++i) {
        expect_decode_format_error(bad_texts[i], i32, NULL);
    }

    expect_decode_int("", i32, proto, 7);
    expect_decode_int("   ", i32, proto, 7);
    expect_decode_int("", i32, NULL, 0);

    /* 解码不校验声明类型的取值范围 */
    {
        csm_arg_type_t *u8 = csm_arg_type_numeric(CSM_ARG_TYPE_U8);
        csm_arg_type_t *i8 = csm_arg_type_numeric(CSM_ARG_TYPE_I8);
        csm_arg_type_t *u16 = csm_arg_type_numeric(CSM_ARG_TYPE_U16);
        expect_decode_int("256", u8, NULL, 256);
        expect_decode_int("-1", u8, NULL, -1);
        expect_decode_int("128", i8, NULL, 128);
        expect_decode_int("65536", u16, NULL, 65536);
        expect_decode_int("2147483648", i32, NULL, 2147483648LL);
        expect_decode_int("-2147483649", i32, NULL, -2147483649LL);
        csm_arg_type_release(u8);
        csm_arg_type_release(i8);
        csm_arg_type_release(u16);
    }

    expect_encode_i64_value(42, i32, "42");
    expect_encode_i64_value(-5, i32, "-5");
    expect_encode_i64_value(0, i32, "0");
    expect_encode_i64_value(INT64_MIN, i64, "-9223372036854775808");
    expect_encode_i64_value(INT64_MAX, i64, "9223372036854775807");
    expect_encode_u64_value(UINT64_MAX, u64, "18446744073709551615");
    expect_encode_u64_value(0, u64, "0");

    expect_decode_int(2147483647LL == 0 ? "" : "-2147483648", i32, NULL,
                      INT32_MIN);
    expect_decode_int("2147483647", i32, NULL, INT32_MAX);
    expect_decode_int("-9223372036854775808", i64, NULL, INT64_MIN);
    expect_decode_int("9223372036854775807", i64, NULL, INT64_MAX);
    expect_decode_u64("18446744073709551615", u64, NULL, UINT64_MAX);

    /* 整数类型接受整值浮点，拒绝非整值浮点与字符串 */
    {
        csm_arg_value_t *value = mk_float(2.0);
        expect_encode_str(value, i32, "2");
        csm_arg_value_release(value);
        value = mk_float(-0.0);
        expect_encode_str(value, i32, "0");
        csm_arg_value_release(value);
    }
    expect_encode_float_format_error(1.5, i32);
    expect_encode_float_format_error(1e30, i32);
    expect_encode_string_format_error("5", i32);

    csm_arg_value_release(proto);
    csm_arg_type_release(i32);
    csm_arg_type_release(i64);
    csm_arg_type_release(u64);
}

static void check_int_accept_i64(uint8_t code, int64_t value,
                                 const char *expected)
{
    csm_arg_type_t *type = csm_arg_type_numeric(code);
    expect_encode_i64_value(value, type, expected);
    csm_arg_type_release(type);
}

static void check_int_accept_u64(uint8_t code, uint64_t value,
                                 const char *expected)
{
    csm_arg_type_t *type = csm_arg_type_numeric(code);
    expect_encode_u64_value(value, type, expected);
    csm_arg_type_release(type);
}

static void check_int_reject_i64(uint8_t code, int64_t value)
{
    csm_arg_type_t *type = csm_arg_type_numeric(code);
    expect_encode_i64_format_error(value, type);
    csm_arg_type_release(type);
}

static void check_int_reject_u64(uint8_t code, uint64_t value)
{
    csm_arg_type_t *type = csm_arg_type_numeric(code);
    csm_arg_value_t *v = csm_arg_value_uint(value);
    expect_encode_format_error(v, type);
    csm_arg_value_release(v);
    csm_arg_type_release(type);
}

static void test_integer_ranges(void)
{
    check_int_accept_i64(CSM_ARG_TYPE_I8, -128, "-128");
    check_int_accept_i64(CSM_ARG_TYPE_I8, 127, "127");
    check_int_accept_i64(CSM_ARG_TYPE_U8, 0, "0");
    check_int_accept_i64(CSM_ARG_TYPE_U8, 255, "255");
    check_int_accept_i64(CSM_ARG_TYPE_I16, -32768, "-32768");
    check_int_accept_i64(CSM_ARG_TYPE_I16, 32767, "32767");
    check_int_accept_i64(CSM_ARG_TYPE_U16, 0, "0");
    check_int_accept_i64(CSM_ARG_TYPE_U16, 65535, "65535");
    check_int_accept_i64(CSM_ARG_TYPE_I32, -2147483647LL - 1LL,
                         "-2147483648");
    check_int_accept_i64(CSM_ARG_TYPE_I32, 2147483647LL, "2147483647");
    check_int_accept_i64(CSM_ARG_TYPE_U32, 0, "0");
    check_int_accept_i64(CSM_ARG_TYPE_U32, 4294967295LL, "4294967295");
    check_int_accept_i64(CSM_ARG_TYPE_I64, INT64_MIN, "-9223372036854775808");
    check_int_accept_i64(CSM_ARG_TYPE_I64, INT64_MAX, "9223372036854775807");
    check_int_accept_u64(CSM_ARG_TYPE_U64, 0, "0");
    check_int_accept_u64(CSM_ARG_TYPE_U64, UINT64_MAX,
                         "18446744073709551615");

    check_int_reject_i64(CSM_ARG_TYPE_I8, -129);
    check_int_reject_i64(CSM_ARG_TYPE_I8, 128);
    check_int_reject_i64(CSM_ARG_TYPE_U8, -1);
    check_int_reject_i64(CSM_ARG_TYPE_U8, 256);
    check_int_reject_i64(CSM_ARG_TYPE_I16, -32769);
    check_int_reject_i64(CSM_ARG_TYPE_I16, 32768);
    check_int_reject_i64(CSM_ARG_TYPE_U16, -1);
    check_int_reject_i64(CSM_ARG_TYPE_U16, 65536);
    check_int_reject_i64(CSM_ARG_TYPE_I32, -2147483648LL - 1LL);
    check_int_reject_i64(CSM_ARG_TYPE_I32, 2147483648LL);
    check_int_reject_i64(CSM_ARG_TYPE_U32, -1);
    check_int_reject_i64(CSM_ARG_TYPE_U32, 4294967296LL);
    check_int_reject_u64(CSM_ARG_TYPE_I64, 1ULL << 63);
    check_int_reject_u64(CSM_ARG_TYPE_I64, UINT64_MAX);
    check_int_reject_i64(CSM_ARG_TYPE_U64, -1);
}

/* ------------------------------------------------------------------------- */
/* floating point                                                            */
/* ------------------------------------------------------------------------- */

static void test_float_encode(void)
{
    static const struct {
        double value;
        const char *expected;
    } cases[] = {
        {1.5, "1.5"},
        {0.1, "100m"},
        {0.3333333333333333, "333.333333m"},
        {100.0, "100"},
        {0.000001, "1u"},
        {0.0000001, "100n"},
        {1e20, "100E"},
        {1234567.89, "1.234568M"},
        {-2.5, "-2.5"},
        {1.0000005, "1.000001"},
        {1.23456789, "1.234568"},
        {0.0, "0"},
        {-0.0, "0"},
        {1e-24, "1y"},
        {1e-21, "1z"},
        {1e-18, "1a"},
        {1e-15, "1f"},
        {1e-12, "1p"},
        {1e-9, "1n"},
        {1e-6, "1u"},
        {1e-3, "1m"},
        {1.0, "1"},
        {1e3, "1k"},
        {1e6, "1M"},
        {1e9, "1G"},
        {1e12, "1T"},
        {1e15, "1P"},
        {1e18, "1E"},
        {1e21, "1Z"},
        {1e24, "1Y"},
    };
    static const double outside_range[] = {
        1e-40, 1e-300, 1e300, 1e27, -1e40, 5e-324,
        1.7976931348623157e308, 1.23456789e300, -1.23456789e300,
        1.2345678901234567e-300, 1e-25
    };
    csm_arg_type_t *dbl = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        expect_encode_float_value(cases[i].value, dbl, cases[i].expected);
    }

    expect_encode_float_value(NAN, dbl, "NaN");
    expect_encode_float_value(INFINITY, dbl, "inf");
    expect_encode_float_value(-INFINITY, dbl, "-inf");

    for (i = 0; i < sizeof(outside_range) / sizeof(outside_range[0]); ++i) {
        csm_arg_value_t *value = mk_float(outside_range[i]);
        csm_arg_str_t encoded = {NULL, 0};
        csm_arg_value_t *decoded = NULL;
        TEST_OK(do_encode(value, dbl, &encoded));
        TEST_CHECK_MSG(memchr(encoded.data, 'E', encoded.len) != NULL,
                       "expected scientific notation for %.17g, got %.*s",
                       outside_range[i], (int)encoded.len, encoded.data);
        TEST_OK(csm_arg_convert_api_string_arguments_to_data(
            view_of_str(&encoded), dbl, NULL, &decoded));
        TEST_VALUE_DOUBLE_EXACT(decoded, outside_range[i]);
        csm_arg_value_release(decoded);
        csm_arg_str_free(&encoded);
        csm_arg_value_release(value);
    }

    /* 科学计数法 fallback 不产生碰撞 */
    {
        csm_arg_value_t *first = mk_float(1.23456789e300);
        csm_arg_value_t *second = mk_float(1.23456780e300);
        csm_arg_str_t first_text = {NULL, 0};
        csm_arg_str_t second_text = {NULL, 0};
        TEST_OK(do_encode(first, dbl, &first_text));
        TEST_OK(do_encode(second, dbl, &second_text));
        TEST_CHECK_MSG(!test_view_eq(view_of_str(&first_text),
                                     ""), "empty encode result");
        TEST_CHECK_MSG(!(first_text.len == second_text.len &&
                         memcmp(first_text.data, second_text.data,
                                first_text.len) == 0),
                       "scientific fallback collided: %.*s",
                       (int)first_text.len, first_text.data);
        csm_arg_str_free(&first_text);
        csm_arg_str_free(&second_text);
        csm_arg_value_release(first);
        csm_arg_value_release(second);
    }

    /* 实数可接受整数、拒绝布尔与字符串 */
    {
        csm_arg_value_t *value = mk_int(2);
        expect_encode_str(value, dbl, "2");
        csm_arg_value_release(value);
    }
    expect_encode_bool_format_error(1, dbl);
    expect_encode_bool_format_error(0, dbl);
    expect_encode_string_format_error("1.5", dbl);

    /* 可配置精度：尾数小数位数，末尾 0 去掉；科学计数法不受影响 */
    {
        static const struct {
            double value;
            int precision;
            const char *expected;
        } precision_cases[] = {
            {1.23456789, 6, "1.234568"},
            {1.23456789, 8, "1.23456789"},
            {1.23456789, 2, "1.23"},
            {1.23456789, 0, "1"},
            {0.3333333333333333, 3, "333.333m"},
            {1234567.89, 1, "1.2M"},
            {-2.75, 0, "-3"},
            {1.5, 32, "1.5"},
            {NAN, 3, "NaN"},
            {-INFINITY, 3, "-inf"},
        };
        csm_arg_str_t text = {NULL, 0};
        csm_arg_str_t fallback = {NULL, 0};
        csm_arg_value_t *value;
        for (i = 0; i < sizeof(precision_cases) / sizeof(precision_cases[0]); ++i) {
            value = mk_float(precision_cases[i].value);
            TEST_OK(csm_arg_convert_float_to_api_string_arguments(
                value, precision_cases[i].precision, &text));
            TEST_CHECK_MSG(test_view_eq(view_of_str(&text), precision_cases[i].expected),
                           "precision %d of %.17g: got %.*s, expected %s",
                           precision_cases[i].precision, precision_cases[i].value,
                           (int)text.len, text.data != NULL ? text.data : "",
                           precision_cases[i].expected);
            csm_arg_str_free(&text);
            csm_arg_value_release(value);
        }

        value = mk_float(1.23456789e300);
        TEST_OK(csm_arg_convert_float_to_api_string_arguments(value, 1, &text));
        TEST_OK(do_encode(value, dbl, &fallback));
        TEST_CHECK(text.len == fallback.len && memcmp(text.data, fallback.data, text.len) == 0);
        csm_arg_str_free(&text);
        csm_arg_str_free(&fallback);

        TEST_CHECK(csm_arg_convert_float_to_api_string_arguments(value, -1, &text) ==
                   CSM_ARG_ERROR_INVALID_ARGUMENT);
        TEST_CHECK(text.data == NULL && text.len == 0);
        TEST_CHECK(csm_arg_convert_float_to_api_string_arguments(
                       value, CSM_ARG_FLOAT_PRECISION_MAX + 1, &text) ==
                   CSM_ARG_ERROR_INVALID_ARGUMENT);
        csm_arg_value_release(value);

        /* 缺省精度与通用编码逐条一致 */
        for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
            value = mk_float(cases[i].value);
            TEST_OK(csm_arg_convert_float_to_api_string_arguments(
                value, CSM_ARG_FLOAT_PRECISION_DEFAULT, &text));
            TEST_CHECK(test_view_eq(view_of_str(&text), cases[i].expected));
            csm_arg_str_free(&text);
            csm_arg_value_release(value);
        }

        value = mk_bool(1);
        TEST_FORMAT_ERROR(csm_arg_convert_float_to_api_string_arguments(value, 6, &text));
        csm_arg_value_release(value);
        TEST_FORMAT_ERROR(csm_arg_convert_float_to_api_string_arguments(NULL, 6, &text));
    }

    csm_arg_type_release(dbl);
}

static void test_float_decode(void)
{
    static const struct {
        const char *text;
        double expected;
        double relative;
    } cases[] = {
        {"1.23 mA", 1.23, 1e-12},
        {"1.23mA", 0.00123, 1e-12},
        {"1.23E+5mA", 123000.0, 1e-12},
        {"1.23E+5 mA", 123000.0, 1e-12},
        {"1.2345", 1.2345, 1e-12},
        {"1.23E+2", 123.0, 1e-12},
        {"1.23E-2", 0.0123, 1e-12},
        {"1.23Y", 1.23e24, 1e-12},
        {"1.23Z", 1.23e21, 1e-12},
        {"1.23E", 1.23e18, 1e-12},
        {"1.23P", 1.23e15, 1e-12},
        {"1.23T", 1.23e12, 1e-12},
        {"1.23G", 1.23e9, 1e-12},
        {"1.23M", 1.23e6, 1e-12},
        {"1.23k", 1.23e3, 1e-12},
        {"1.23m", 1.23e-3, 1e-12},
        {"1.23u", 1.23e-6, 1e-12},
        {"1.23n", 1.23e-9, 1e-12},
        {"1.23p", 1.23e-12, 1e-12},
        {"1.23f", 1.23e-15, 1e-12},
        {"1.23a", 1.23e-18, 1e-12},
        {"1.23z", 1.23e-21, 1e-12},
        {"1.23y", 1.23e-24, 1e-12},
        {"0", 0.0, 0.0},
        {"-2.5", -2.5, 0.0},
        {".5", 0.5, 0.0},
        {"5.", 5.0, 0.0},
        {"1.23k", 1230.0, 1e-12},
        {"n:1.5", 1.5, 1e-12},
        {"n:1.23k", 1230.0, 1e-12},
        {"+inf", INFINITY, -1.0},
    };
    static const char *const bad_texts[] = {
        "abc", "pi mA", "NaNmA", "--1", "+", "-", ".", "infx", "e mA"
    };
    csm_arg_type_t *dbl = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
    csm_arg_value_t *proto = mk_float(2.5);
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        if (cases[i].relative < 0.0) {
            expect_decode_double_inf(cases[i].text, dbl, NULL, 1);
        } else if (cases[i].relative == 0.0) {
            expect_decode_double_exact(cases[i].text, dbl, NULL,
                                       cases[i].expected);
        } else {
            expect_decode_double_rel(cases[i].text, dbl, NULL,
                                     cases[i].expected, cases[i].relative);
        }
    }

    expect_decode_double_near("pi", dbl, NULL, TEST_PI, 1e-12);
    expect_decode_double_near("-pi", dbl, NULL, -TEST_PI, 1e-12);
    expect_decode_double_near("e", dbl, NULL, TEST_E, 1e-12);
    expect_decode_double_near("-e", dbl, NULL, -TEST_E, 1e-12);
    expect_decode_double_near("PI", dbl, NULL, TEST_PI, 1e-12);
    expect_decode_double_near("E", dbl, NULL, TEST_E, 1e-12);
    expect_decode_double_inf("inf", dbl, NULL, 1);
    expect_decode_double_inf("-inf", dbl, NULL, -1);
    expect_decode_double_inf("+INF", dbl, NULL, 1);
    expect_decode_double_inf("-INF", dbl, NULL, -1);
    expect_decode_double_nan("NaN", dbl, NULL);
    expect_decode_double_nan("nan", dbl, NULL);

    expect_decode_double_exact("1E-40", dbl, NULL, 1e-40);
    expect_decode_double_exact("5E-324", dbl, NULL, 5e-324);

    for (i = 0; i < sizeof(bad_texts) / sizeof(bad_texts[0]); ++i) {
        expect_decode_format_error(bad_texts[i], dbl, NULL);
    }

    expect_decode_double_exact("", dbl, proto, 2.5);
    expect_decode_double_exact("   ", dbl, proto, 2.5);
    expect_decode_double_exact("", dbl, NULL, 0.0);

    csm_arg_value_release(proto);
    csm_arg_type_release(dbl);
}

static void test_float_sgl(void)
{
    csm_arg_type_t *sgl = csm_arg_type_numeric(CSM_ARG_TYPE_SGL);
    csm_arg_type_t *dbl = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);

    expect_encode_float_value(0.1, sgl, "100.000001m");
    expect_encode_float_value(0.1, dbl, "100m");
    expect_encode_float_value(1.0 / 3.0, sgl, "333.333343m");
    expect_encode_float_value(1.0 / 3.0, dbl, "333.333333m");
    expect_encode_float_value(1.5, sgl, "1.5");
    expect_encode_float_value(1e300, sgl, "inf");
    expect_encode_float_value(-1e300, sgl, "-inf");
    expect_encode_float_value(1e-300, sgl, "0");
    expect_encode_float_value(NAN, sgl, "NaN");
    expect_encode_float_value(INFINITY, sgl, "inf");

    expect_decode_double_near("0.1", sgl, NULL, 0.10000000149011612, 1e-12);
    expect_decode_double_near("333.333343m", sgl, NULL, 0.3333333432674408,
                              1e-12);
    expect_decode_double_exact("1.5", sgl, NULL, 1.5);
    expect_decode_double_near("0.1", dbl, NULL, 0.1, 1e-15);

    csm_arg_type_release(sgl);
    csm_arg_type_release(dbl);
}

/* ------------------------------------------------------------------------- */
/* complex                                                                   */
/* ------------------------------------------------------------------------- */

static void test_complex(void)
{
    csm_arg_type_t *csg = csm_arg_type_numeric(CSM_ARG_TYPE_CSG);
    csm_arg_type_t *cdb = csm_arg_type_numeric(CSM_ARG_TYPE_CDB);
    csm_arg_value_t *proto = mk_complex(3.0, 4.0);
    size_t i;

    expect_encode_complex_value(0.1, 0.3333333333333333, csg,
                                "100.000001m +333.333343mi");
    expect_encode_complex_value(1.5, -2.5, csg, "1.5 -2.5i");
    expect_encode_complex_value(0.1, 0.3333333333333333, cdb,
                                "100m +333.333333mi");
    expect_encode_complex_value(1.5, -2.5, cdb, "1.5 -2.5i");
    expect_encode_complex_value(0.0, 0.0, cdb, "0 +0i");
    expect_encode_complex_value(1.5, 0.0, cdb, "1.5 +0i");
    expect_encode_complex_value(0.0, 2.0, cdb, "0 +2i");

    expect_decode_complex_near("1.5 -2.5i", cdb, NULL, 1.5, -2.5, 1e-12);
    expect_decode_complex_near("1.5-2.5i", cdb, NULL, 1.5, -2.5, 1e-12);
    expect_decode_complex_near("100.000001m +333.333343mi", cdb, NULL,
                               0.100000001, 0.333333343, 1e-12);
    expect_decode_complex_near("100.000001m +333.333343mi", csg, NULL,
                               0.10000000149011612, 0.3333333432674408,
                               1e-12);
    expect_decode_complex_near("0.1 +0.3333333333333333i", csg, NULL,
                               0.10000000149011612, 0.3333333432674408,
                               1e-12);
    expect_decode_complex_near("1.5 -2.5i", csg, NULL, 1.5, -2.5, 1e-12);
    expect_decode_complex_near("2i", cdb, NULL, 0.0, 2.0, 1e-12);
    expect_decode_complex_near("i", cdb, NULL, 0.0, 1.0, 1e-12);
    expect_decode_complex_near("+2i", cdb, NULL, 0.0, 2.0, 1e-12);
    expect_decode_complex_near("c:1.5 -2.5i", cdb, NULL, 1.5, -2.5, 1e-12);

    expect_decode_complex_near("", cdb, proto, 3.0, 4.0, 1e-12);
    expect_decode_complex_near("", cdb, NULL, 0.0, 0.0, 1e-12);
    expect_decode_complex_near("", csg, NULL, 0.0, 0.0, 1e-12);

    {
        static const char *const bad_texts[] = {
            "abc", "1+2", "1.5 -2.5", "1.5 -2.5i extra", "1 +2j", "1 +2.5i extra"
        };
        for (i = 0; i < sizeof(bad_texts) / sizeof(bad_texts[0]); ++i) {
            expect_decode_format_error(bad_texts[i], cdb, NULL);
        }
    }

    csm_arg_value_release(proto);
    csm_arg_type_release(csg);
    csm_arg_type_release(cdb);
}

/* ------------------------------------------------------------------------- */
/* string / path / picture / refnum                                          */
/* ------------------------------------------------------------------------- */

static void test_string_types(void)
{
    csm_arg_type_t *types[4];
    static const char *const encoded_inputs[] = {
        "a,b;c", "100%", "C:\\temp\\a.txt", "Tag->Name", "中文,测试", "",
        "<SafeStr>a%2Cb", "a\tb\r\nc"
    };
    static const char *const encoded_expected[] = {
        "a%2Cb%3Bc", "100%25", "C:\\temp\\a.txt", "Tag%2D%3EName",
        "中文%2C测试", "", "<SafeStr>a%252Cb", "a%09b%0D%0Ac"
    };
    static const char *const decoded_inputs[] = {
        "a%2Cb%3Bc", "<SAFESTR>a%2Cb", "%41%2c%252C", "", "a%252Cb",
        "a%2Cb", "C:\\temp\\a.txt"
    };
    static const char *const decoded_expected[] = {
        "a,b;c", "a,b", "%41%2c%2C", "", "a%2Cb", "a,b", "C:\\temp\\a.txt"
    };
    size_t type_index;
    size_t i;

    types[0] = csm_arg_type_string();
    types[1] = csm_arg_type_path();
    types[2] = csm_arg_type_picture();
    types[3] = csm_arg_type_refnum();

    for (type_index = 0; type_index < 4; ++type_index) {
        for (i = 0; i < sizeof(encoded_inputs) / sizeof(encoded_inputs[0]);
             ++i) {
            expect_encode_string_value(encoded_inputs[i], types[type_index],
                                       encoded_expected[i]);
        }
        for (i = 0; i < sizeof(decoded_inputs) / sizeof(decoded_inputs[0]);
             ++i) {
            expect_decode_string(decoded_inputs[i], types[type_index], NULL,
                                 decoded_expected[i]);
        }
        expect_decode_string("%25%2C%3B", types[type_index], NULL, "%,;");
        expect_decode_string("", types[type_index], NULL, "");
    }

    expect_encode_string_value("GPIB0::1::INSTR", types[3],
                               "GPIB0::1::INSTR");
    expect_encode_string_value("a,b", types[3], "a%2Cb");

    for (type_index = 0; type_index < 4; ++type_index) {
        csm_arg_type_release(types[type_index]);
    }
}

/* ------------------------------------------------------------------------- */
/* timestamp                                                                 */
/* ------------------------------------------------------------------------- */

static void test_timestamp(void)
{
    static const struct {
        const char *text;
        int64_t seconds;
        uint64_t fraction;
    } valid_cases[] = {
        {"2023-10-31T14:49:39.597Z", TS_SEC_20231031_144939, TS_FRAC_597MS},
        {"2023-10-31T22:49:39.597+08:00", TS_SEC_20231031_144939,
         TS_FRAC_597MS},
        {"2023-10-31T14:49:39Z", TS_SEC_20231031_144939, 0},
        {"2023-10-31t14:49:39z", TS_SEC_20231031_144939, 0},
        {"2023-10-31T22:49:39+0800", TS_SEC_20231031_144939, 0},
        {"2023-10-31 14:49:39.597Z", TS_SEC_20231031_144939, TS_FRAC_597MS},
        {"2023-10-31T14:49:39.123456789Z", TS_SEC_20231031_144939,
         TS_FRAC_123456US},
        {"1900-06-01T12:00:00.250Z", TS_SEC_1900_0601_120000, TS_FRAC_250MS},
        {"2023-10-11 22:54:33(%<%Y-%m-%d %H:%M:%S>T)",
         TS_SEC_20231011_145433, 0},
        {"2023-10-11 22:54:33(\"%<%Y-%m-%d %H:%M:%S>T\")",
         TS_SEC_20231011_145433, 0},
    };
    static const char *const bad_texts[] = {
        "2023-10-31T14:49:39+99:99",
        "2023-10-31T14:49:39+24:00",
        "2023-10-31T14:49:39-00:60",
        "9999-12-31T23:59:59-23:59",
        "0001-01-01T00:00:00+23:59",
        "2020-13-45T99:99:99",
        "abc",
        "2023-10-11 22:54:33(%<%Y-%m-%d>T)",
    };
    csm_arg_type_t *type = csm_arg_type_timestamp();
    csm_arg_value_t *proto = csm_arg_value_timestamp(100, 0);
    size_t i;

    for (i = 0; i < sizeof(valid_cases) / sizeof(valid_cases[0]); ++i) {
        expect_decode_timestamp(valid_cases[i].text, type, NULL,
                                valid_cases[i].seconds,
                                valid_cases[i].fraction);
    }
    for (i = 0; i < sizeof(bad_texts) / sizeof(bad_texts[0]); ++i) {
        expect_decode_format_error(bad_texts[i], type, NULL);
    }

    expect_encode_timestamp_value(TS_SEC_20231031_144939, TS_FRAC_597MS, type,
                                  "2023-10-31T14:49:39.597Z");
    expect_encode_timestamp_value(TS_SEC_20231031_144939, 0, type,
                                  "2023-10-31T14:49:39.000Z");
    expect_encode_timestamp_value(TS_SEC_1900_0601_120000, TS_FRAC_250MS, type,
                                  "1900-06-01T12:00:00.250Z");
    expect_encode_timestamp_value(10, 0, type, "1904-01-01T00:00:10.000Z");

    expect_decode_timestamp("2023-10-31T14:49:39.597Z", type, NULL,
                            TS_SEC_20231031_144939, TS_FRAC_597MS);
    expect_decode_timestamp("1900-06-01T12:00:00.250Z", type, NULL,
                            TS_SEC_1900_0601_120000, TS_FRAC_250MS);

    /* 1904 前后的时刻：秒向下取整、小数部分非负，文本往返不变 */
    expect_decode_timestamp("1903-12-31T23:59:59.500Z", type, NULL, -1,
                            (uint64_t)1 << 63);
    {
        static const char *const moments[] = {
            "1900-06-01T12:00:00.250Z",
            "1903-12-31T23:59:59.500Z",
            "1904-01-01T00:00:00.000Z",
            "2024-02-29T01:02:03.400Z",
        };
        for (i = 0; i < sizeof(moments) / sizeof(moments[0]); ++i) {
            csm_arg_value_t *decoded = NULL;
            TEST_OK(do_decode(moments[i], type, NULL, &decoded));
            if (decoded != NULL) {
                expect_encode_str(decoded, type, moments[i]);
                csm_arg_value_release(decoded);
            }
        }
    }

    /* 空串取当前时间，忽略原型 */
    expect_decode_timestamp_now("", type, NULL);
    expect_decode_timestamp_now("", type, proto);
    expect_decode_timestamp_now("   ", type, proto);

    /* 自定义格式串：按本地时区（TZ=CST-8）写出 LabVIEW 实测文本，再读回同一时刻 */
    {
        static const char *const formats[] = {
            "%<%Y-%m-%d %H:%M:%S>T",
            "%<%d/%m/%Y %H:%M:%S>T",
        };
        csm_arg_value_t *moment = csm_arg_value_timestamp(TS_SEC_20231011_145433, 0);
        csm_arg_str_t text = {NULL, 0};
        TEST_OK(csm_arg_convert_timestamp_to_api_string_arguments(
            moment, csm_arg_str_view_cstr(formats[0]), &text));
        TEST_CHECK_MSG(test_view_eq(view_of_str(&text),
                                    "2023-10-11 22:54:33(%<%Y-%m-%d %H:%M:%S>T)"),
                       "got %.*s", (int)text.len, text.data != NULL ? text.data : "");
        csm_arg_str_free(&text);
        for (i = 0; i < sizeof(formats) / sizeof(formats[0]); ++i) {
            csm_arg_value_t *decoded = NULL;
            TEST_OK(csm_arg_convert_timestamp_to_api_string_arguments(
                moment, csm_arg_str_view_cstr(formats[i]), &text));
            TEST_OK(do_decode(text.data, type, NULL, &decoded));
            TEST_CHECK(decoded != NULL &&
                       csm_arg_value_timestamp_get(decoded) != NULL &&
                       csm_arg_value_timestamp_get(decoded)->seconds ==
                           TS_SEC_20231011_145433);
            csm_arg_value_release(decoded);
            csm_arg_str_free(&text);
        }

        /* 空格式串与缺省编码一致；数值秒数等价于时间戳值 */
        {
            csm_arg_value_t *seconds = mk_int(TS_SEC_20231011_145433);
            csm_arg_str_t fallback = {NULL, 0};
            TEST_OK(csm_arg_convert_timestamp_to_api_string_arguments(
                seconds, csm_arg_str_view_of(NULL, 0), &text));
            TEST_OK(do_encode(moment, type, &fallback));
            TEST_CHECK(text.len == fallback.len &&
                       memcmp(text.data, fallback.data, text.len) == 0);
            csm_arg_str_free(&text);
            csm_arg_str_free(&fallback);
            csm_arg_value_release(seconds);
        }

        TEST_FORMAT_ERROR(csm_arg_convert_timestamp_to_api_string_arguments(
            NULL, csm_arg_str_view_cstr(formats[0]), &text));
        TEST_CHECK(text.data == NULL && text.len == 0);
        TEST_CHECK(csm_arg_convert_timestamp_to_api_string_arguments(
                       moment, csm_arg_str_view_of(NULL, 3), &text) ==
                   CSM_ARG_ERROR_INVALID_ARGUMENT);
        TEST_CHECK(csm_arg_convert_timestamp_to_api_string_arguments(
                       moment, csm_arg_str_view_cstr(formats[0]), NULL) ==
                   CSM_ARG_ERROR_INVALID_ARGUMENT);
        csm_arg_value_release(moment);
    }

    csm_arg_value_release(proto);
    csm_arg_type_release(type);
}

/* ------------------------------------------------------------------------- */
/* enum                                                                      */
/* ------------------------------------------------------------------------- */

static void test_enum_basic(void)
{
    static const char *const items4[] = {"Spring", "Summer", "Autumn", "Winter"};
    static const char *const items2[] = {"a", "b"};
    static const uint8_t codes[] = {
        CSM_ARG_TYPE_ENUM_U8, CSM_ARG_TYPE_ENUM_U16, CSM_ARG_TYPE_ENUM_U32,
        CSM_ARG_TYPE_ENUM_U64
    };
    static const char *const decode_texts[] = {
        "Spring", "summer", "aut", "0x02", "1 == Summer",
        "0b0011 __ winter", "2 == Autumn", "0x03 -- Winter", "3",
        "0x01 -- Summer", "0b0010 __ summer", "  Autumn  "
    };
    static const int64_t decode_expected[] = {0, 1, 2, 2, 1, 3, 2, 3, 3, 1, 1, 2};
    static const char *const bad_texts[] = {"zzz", "4", "9", "-1", "nope"};
    csm_arg_type_t *et4 = make_enum_type(CSM_ARG_TYPE_ENUM_U8, items4, 4);
    csm_arg_type_t *et16;
    csm_arg_value_t *proto = mk_int(2);
    size_t i;

    for (i = 0; i < sizeof(decode_texts) / sizeof(decode_texts[0]); ++i) {
        expect_decode_int(decode_texts[i], et4, NULL, decode_expected[i]);
    }
    for (i = 0; i < sizeof(bad_texts) / sizeof(bad_texts[0]); ++i) {
        expect_decode_format_error(bad_texts[i], et4, NULL);
    }

    expect_encode_i64_value(0, et4, "Spring");
    expect_encode_i64_value(1, et4, "Summer");
    expect_encode_i64_value(2, et4, "Autumn");
    expect_encode_i64_value(3, et4, "Winter");
    expect_encode_i64_format_error(4, et4);
    expect_encode_i64_format_error(-1, et4);
    expect_encode_float_format_error(1.5, et4);
    expect_encode_string_format_error("1", et4);

    expect_decode_int("", et4, proto, 2);
    expect_decode_int("", et4, NULL, 0);

    et16 = make_enum_type(CSM_ARG_TYPE_ENUM_U16, items2, 2);
    expect_encode_i64_value(1, et16, "b");
    expect_decode_int("a", et16, NULL, 0);
    expect_decode_int("b", et16, NULL, 1);
    csm_arg_type_release(et16);

    for (i = 0; i < sizeof(codes) / sizeof(codes[0]); ++i) {
        csm_arg_type_t *et = make_enum_type(codes[i], items2, 2);
        expect_encode_i64_value(1, et, "b");
        expect_decode_int("a", et, NULL, 0);
        expect_decode_int("b", et, NULL, 1);
        csm_arg_type_release(et);
    }

    csm_arg_value_release(proto);
    csm_arg_type_release(et4);
}

static void test_enum_matching(void)
{
    static const char *const match_items[] = {
        "A[B]", "Autumn", "Run(1)", "C++", "Plan Z"
    };
    static const struct {
        const char *text;
        int64_t expected;
    } match_cases[] = {
        {"Autumn", 1}, {"aut", 1}, {"A[B]", 0}, {"Run(1)", 2},
        {"C++", 3}, {"[CP]lan Z", 4}, {"2", 2}
    };
    static const char *const exact_items[] = {"A[B]", "Autumn"};
    static const char *const fallback_items[] = {"AXB", "C++"};
    static const char *const unclosed_items[] = {"x(unclosedy"};
    static const char *const prefix_items10[] = {"10 -- Ten", "20 -- Twenty"};
    static const char *const prefix_items_single[] = {
        "1- AAA", "5 - BBBB", "9 - CCCC"
    };
    csm_arg_type_t *match_type =
        make_enum_type(CSM_ARG_TYPE_ENUM_U8, match_items, 5);
    csm_arg_type_t *exact_type =
        make_enum_type(CSM_ARG_TYPE_ENUM_U8, exact_items, 2);
    csm_arg_type_t *fallback_type =
        make_enum_type(CSM_ARG_TYPE_ENUM_U8, fallback_items, 2);
    csm_arg_type_t *unclosed_type =
        make_enum_type(CSM_ARG_TYPE_ENUM_U8, unclosed_items, 1);
    csm_arg_type_t *prefix10 =
        make_enum_type(CSM_ARG_TYPE_ENUM_U8, prefix_items10, 2);
    csm_arg_type_t *prefix_single =
        make_enum_type(CSM_ARG_TYPE_ENUM_U8, prefix_items_single, 3);
    size_t i;

    for (i = 0; i < sizeof(match_cases) / sizeof(match_cases[0]); ++i) {
        expect_decode_int(match_cases[i].text, match_type, NULL,
                          match_cases[i].expected);
    }
    expect_decode_format_error("zzz", match_type, NULL);
    expect_decode_format_error("a&&b", match_type, NULL);

    expect_decode_int("autumn", exact_type, NULL, 1);
    expect_decode_int("A[B]", exact_type, NULL, 0);
    expect_decode_int("C++", fallback_type, NULL, 1);
    expect_decode_int("(unclosed", unclosed_type, NULL, 0);
    expect_decode_format_error("(nope", unclosed_type, NULL);

    expect_decode_int("10 -- unknown", prefix10, NULL, 0);
    expect_decode_int("20 -- unknown", prefix10, NULL, 1);
    expect_decode_int("10", prefix10, NULL, 0);
    expect_decode_int("20", prefix10, NULL, 1);
    expect_decode_format_error("5", prefix10, NULL);

    expect_decode_int("5", prefix_single, NULL, 1);
    expect_decode_int("9 - CCCC", prefix_single, NULL, 2);
    expect_decode_int("AAA", prefix_single, NULL, 0);
    expect_decode_int("ccc", prefix_single, NULL, 2);
    expect_decode_int("1- AAA", prefix_single, NULL, 0);

    csm_arg_type_release(match_type);
    csm_arg_type_release(exact_type);
    csm_arg_type_release(fallback_type);
    csm_arg_type_release(unclosed_type);
    csm_arg_type_release(prefix10);
    csm_arg_type_release(prefix_single);
}

static void test_enum_match_blobs(void)
{
    static const char prefix_hex[] =
        "2600800000000001002500150005"
        "04415B425D06417574756D6E0652756E28312903432B2B06506C616E205A"
        "00000100";
    static const char *const items[] = {
        "A[B]", "Autumn", "Run(1)", "C++", "Plan Z"
    };
    static const struct {
        const char *text;
        int64_t index;
    } cases[] = {
        {"Autumn", 1}, {"aut", 1}, {"A[B]", 0}, {"Run(1)", 2},
        {"C++", 3}, {"[CP]lan Z", 4}, {"2", 2}
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        char blob_hex[160];
        uint8_t blob[80];
        size_t blob_len;
        csm_arg_value_t *value = NULL;
        csm_arg_type_t *type = NULL;
        csm_arg_decoded_attribute_t *attributes = NULL;
        size_t attribute_count = 0;
        size_t item_index;

        snprintf(blob_hex, sizeof(blob_hex), "%s00%02X00000000", prefix_hex,
                 (unsigned)cases[i].index);
        blob_len = hex_to_bytes(blob_hex, blob, sizeof(blob));
        TEST_OK(csm_arg_decode_blob(blob, blob_len, 0, &value, &type,
                                    &attributes, &attribute_count));
        TEST_VALUE_INT64(value, cases[i].index);
        TEST_CHECK_MSG(type != NULL &&
                           csm_arg_type_enum_item_count(type) == 5,
                       "decoded enum type items mismatch for %s",
                       cases[i].text);
        if (type != NULL && csm_arg_type_enum_item_count(type) == 5) {
            for (item_index = 0; item_index < 5; ++item_index) {
                TEST_STR_EQ(csm_arg_type_enum_item(type, item_index),
                            items[item_index]);
            }
        }
        if (attributes != NULL) {
            csm_arg_decoded_attributes_free(attributes, attribute_count);
        }
        csm_arg_type_release(type);
        csm_arg_value_release(value);
    }
}

/* ------------------------------------------------------------------------- */
/* arrays                                                                    */
/* ------------------------------------------------------------------------- */

static void test_array_basic(void)
{
    static const int64_t values123[] = {1, 2, 3};
    static const int64_t values12[] = {1, 2};
    static const int64_t values2d[] = {1, 2, 3, 4};
    static const int64_t values_column[] = {1, 2, 3};
    static const int64_t values_sparse[] = {1, 2};
    csm_arg_type_t *i32 = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    csm_arg_type_t *arr1 = csm_arg_type_array(i32, 1);
    csm_arg_type_t *arr2 = csm_arg_type_array(i32, 2);
    csm_arg_value_t *array;
    csm_arg_value_t *out = NULL;
    size_t i;

    csm_arg_type_release(i32);

    array = make_int_array(values123, 3);
    expect_encode_str(array, arr1, "[1,2,3]");
    csm_arg_value_release(array);

    array = make_int_array_2d(values2d, 2, 2);
    expect_encode_str(array, arr2, "[1,2;3,4]");
    csm_arg_value_release(array);

    expect_decode_int_array("[1,2,3]", arr1, NULL, values123, 3);
    expect_decode_int_array("1,2,3", arr1, NULL, values123, 3);
    expect_decode_int_array("1,,2", arr1, NULL, values_sparse, 2);
    expect_decode_int_matrix("[1,2;3,4]", arr2, NULL, values2d, 2, 2);
    expect_decode_int_matrix("1,2;3,4", arr2, NULL, values2d, 2, 2);
    expect_decode_int_matrix("[1;2;3]", arr2, NULL, values_column, 3, 1);

    array = csm_arg_value_array();
    expect_encode_str(array, arr1, "[]");
    expect_encode_str(array, arr2, "[]");
    csm_arg_value_release(array);

    for (i = 0; i < 2; ++i) {
        csm_arg_type_t *target = i == 0 ? arr1 : arr2;
        TEST_OK(do_decode("[]", target, NULL, &out));
        TEST_CHECK_MSG(value_is_array_len(out, 0),
                       "[] should decode to empty array (ndims=%lu)",
                       (unsigned long)(i + 1));
        csm_arg_value_release(out);
        out = NULL;
    }

    {
        static const int64_t proto_values[] = {9};
        csm_arg_value_t *proto9 = make_int_array(proto_values, 1);
        expect_decode_int_array("", arr1, proto9, proto_values, 1);
        TEST_OK(do_decode("[]", arr1, proto9, &out));
        TEST_CHECK_MSG(value_is_array_len(out, 0),
                       "[] should ignore prototype");
        csm_arg_value_release(out);
        out = NULL;
        csm_arg_value_release(proto9);
    }

    /* 一维目标忽略尾部空元素 */
    expect_decode_int_array("1,2,", arr1, NULL, values12, 2);

    csm_arg_type_release(arr1);
    csm_arg_type_release(arr2);
}

static void test_array_validation(void)
{
    static const int64_t row_values[] = {1, 2};
    static const int64_t one_value[] = {3};
    static const int64_t single_row[] = {1, 2};
    csm_arg_type_t *i32 = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    csm_arg_type_t *arr1 = csm_arg_type_array(i32, 1);
    csm_arg_type_t *arr2 = csm_arg_type_array(i32, 2);
    csm_arg_type_t *arr3 = csm_arg_type_array(i32, 3);
    csm_arg_value_t *value;

    csm_arg_type_release(i32);

    /* 编码：非矩形、层数不足、层数过多、三维 */
    value = csm_arg_value_array();
    array_add_owned(value, make_int_array(row_values, 2));
    array_add_owned(value, make_int_array(one_value, 1));
    expect_encode_format_error(value, arr2);
    csm_arg_value_release(value);

    value = make_int_array(row_values, 2);
    expect_encode_format_error(value, arr2);
    csm_arg_value_release(value);

    value = make_int_array_2d(single_row, 1, 2);
    expect_encode_format_error(value, arr1);
    csm_arg_value_release(value);

    value = make_int_array_2d(single_row, 1, 2);
    expect_encode_format_error(value, arr3);
    csm_arg_value_release(value);

    {
        static const int64_t cube_values[] = {1, 2, 3, 4};
        size_t plane;
        value = csm_arg_value_array();
        for (plane = 0; plane < 2; ++plane) {
            csm_arg_value_t *rows = csm_arg_value_array();
            array_add_owned(rows, make_int_array(&cube_values[plane * 2], 1));
            array_add_owned(rows, make_int_array(&cube_values[plane * 2 + 1], 1));
            array_add_owned(value, rows);
        }
        expect_encode_format_error(value, arr3);
        csm_arg_value_release(value);
    }

    {
        csm_arg_value_t *matrix = make_int_array_2d(single_row, 1, 2);
        expect_encode_str(matrix, arr2, "[1,2]");
        csm_arg_value_release(matrix);
    }

    /* 解码：非矩形、层数不符、三维目标 */
    expect_decode_format_error("[1,2;3]", arr2, NULL);
    expect_decode_format_error("[1,2;3,4]", arr1, NULL);
    expect_decode_format_error("[1,2;3,4]", arr3, NULL);
    expect_decode_format_error("[[1,2];[3,4]]", arr3, NULL);

    csm_arg_type_release(arr1);
    csm_arg_type_release(arr2);
    csm_arg_type_release(arr3);
}

static void test_array_elements(void)
{
    static const int bool_values[] = {1, 0};
    static const char *const string_values[] = {"a,b", "c;d"};
    static const int64_t cluster_values[] = {1, 2};
    static const int64_t cluster_fields_values[] = {1, 2, 3, 4};
    csm_arg_type_t *boolean = csm_arg_type_boolean();
    csm_arg_type_t *string = csm_arg_type_string();
    csm_arg_type_t *bool_arr = csm_arg_type_array(boolean, 1);
    csm_arg_type_t *string_arr = csm_arg_type_array(string, 1);
    csm_arg_value_t *array;
    csm_arg_value_t *out = NULL;
    size_t i;

    csm_arg_type_release(boolean);
    csm_arg_type_release(string);

    array = make_bool_array(bool_values, 2);
    expect_encode_str(array, bool_arr, "[TRUE,FALSE]");
    csm_arg_value_release(array);
    TEST_OK(do_decode("[TRUE,FALSE]", bool_arr, NULL, &out));
    TEST_ARRAY_LEN(out, 2);
    TEST_VALUE_BOOL(value_array_at(out, 0), 1);
    TEST_VALUE_BOOL(value_array_at(out, 1), 0);
    csm_arg_value_release(out);
    out = NULL;

    array = make_string_array(string_values, 2);
    expect_encode_str(array, string_arr, "[a%2Cb,c%3Bd]");
    csm_arg_value_release(array);
    TEST_OK(do_decode("[a%2Cb,c%3Bd]", string_arr, NULL, &out));
    TEST_ARRAY_LEN(out, 2);
    TEST_VALUE_STRING(value_array_at(out, 0), "a,b");
    TEST_VALUE_STRING(value_array_at(out, 1), "c;d");
    csm_arg_value_release(out);
    out = NULL;

    csm_arg_type_release(bool_arr);
    csm_arg_type_release(string_arr);

    /* 数组元素为簇 */
    {
        csm_arg_type_t *field_i32 = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
        csm_arg_field_t fields[1];
        csm_arg_type_t *cluster_type;
        csm_arg_type_t *cluster_arr;
        csm_arg_value_t *clusters;

        fields[0].name = sv("a");
        fields[0].type = field_i32;
        cluster_type = csm_arg_type_cluster(fields, 1);
        csm_arg_type_release(field_i32);
        cluster_arr = csm_arg_type_array(cluster_type, 1);
        csm_arg_type_release(cluster_type);

        clusters = csm_arg_value_array();
        for (i = 0; i < 2; ++i) {
            csm_arg_value_t *item = csm_arg_value_cluster();
            cluster_add_int(item, "a", cluster_values[i]);
            array_add_owned(clusters, item);
        }
        expect_encode_str(clusters, cluster_arr, "[{a:1},{a:2}]");
        csm_arg_value_release(clusters);

        TEST_OK(do_decode("[{a:1},{a:2}]", cluster_arr, NULL, &out));
        TEST_ARRAY_LEN(out, 2);
        TEST_CHECK_MSG(value_cluster_has_fields(value_array_at(out, 0),
                                                g_names_a, 1),
                       "array element should be cluster {a}");
        TEST_VALUE_INT64(
            value_cluster_field(value_array_at(out, 0), "a"), 1);
        TEST_VALUE_INT64(
            value_cluster_field(value_array_at(out, 1), "a"), 2);
        csm_arg_value_release(out);
        out = NULL;

        csm_arg_type_release(cluster_arr);
    }

    /* 一维数组元素为簇，元素内部的分号不作为行分隔符 */
    {
        csm_arg_type_t *cluster_type = cluster_ab_type();
        csm_arg_type_t *cluster_arr = csm_arg_type_array(cluster_type, 1);
        csm_arg_type_release(cluster_type);

        TEST_OK(do_decode("{a:1;b:2},{a:3;b:4}", cluster_arr, NULL, &out));
        TEST_ARRAY_LEN(out, 2);
        expect_cluster_ab_value(value_array_at(out, 0),
                                cluster_fields_values[0],
                                cluster_fields_values[1]);
        expect_cluster_ab_value(value_array_at(out, 1),
                                cluster_fields_values[2],
                                cluster_fields_values[3]);
        csm_arg_value_release(out);
        out = NULL;
        csm_arg_type_release(cluster_arr);
    }
}

/* ------------------------------------------------------------------------- */
/* clusters                                                                  */
/* ------------------------------------------------------------------------- */

static void test_cluster_basic(void)
{
    csm_arg_type_t *type = cluster_ab_type();
    csm_arg_value_t *proto = cluster_ab_value(7, 8);
    csm_arg_value_t *value = cluster_ab_value(1, 2);

    expect_encode_str(value, type, "{a:1;b:2}");
    csm_arg_value_release(value);

    expect_decode_cluster_ab("{a:1;b:2}", type, NULL, 1, 2);
    expect_decode_cluster_ab("1;2", type, NULL, 1, 2);
    expect_decode_cluster_ab("a:1;b:2", type, NULL, 1, 2);
    expect_decode_cluster_ab("{a:1;b:2}", type, NULL, 1, 2);
    expect_decode_cluster_ab("{A:1;B:2}", type, NULL, 1, 2);

    expect_decode_cluster_ab("b:2", type, proto, 7, 2);
    expect_decode_cluster_ab("b:2", type, NULL, 0, 2);
    expect_decode_cluster_ab("a:1", type, proto, 1, 8);
    expect_decode_cluster_ab("", type, proto, 7, 8);
    expect_decode_cluster_ab("", type, NULL, 0, 0);
    expect_decode_cluster_ab("   b:2   ", type, proto, 7, 2);

    csm_arg_value_release(proto);
    csm_arg_type_release(type);
}

static void test_cluster_nested_and_modes(void)
{
    csm_arg_type_t *type = cluster_b_type();
    csm_arg_value_t *proto = cluster_b_proto_value();
    csm_arg_value_t *value = cluster_b_value(1, "x", 7, 1, 3);

    expect_encode_str(value, type,
                      "{b:TRUE;str:x;n:7;sub.b2:TRUE;sub.k:3}");
    csm_arg_value_release(value);

    expect_decode_cluster_b("", type, NULL, 0, "", 0, 0, 0);
    expect_decode_cluster_b("", type, proto, 0, "x", 0, 0, 0);
    expect_decode_cluster_b("b:On", type, proto, 1, "x", 0, 0, 0);
    expect_decode_cluster_b("{b:On}", type, proto, 1, "x", 0, 0, 0);
    expect_decode_cluster_b("b:On;str:abcdef", type, proto, 1, "abcdef", 0,
                            0, 0);
    expect_decode_cluster_b("{b:On;str:abcdef}", type, proto, 1, "abcdef", 0,
                            0, 0);
    expect_decode_cluster_b("sub.b2:On", type, proto, 0, "x", 0, 1, 0);
    expect_decode_cluster_b("b2:On", type, proto, 0, "x", 0, 1, 0);
    expect_decode_cluster_b("{sub.k:3}", type, proto, 0, "x", 0, 0, 3);
    expect_decode_cluster_b("k:3", type, proto, 0, "x", 0, 0, 3);
    expect_decode_cluster_b("n:7", type, proto, 0, "x", 7, 0, 0);
    expect_decode_cluster_b("1", type, proto, 1, "x", 0, 0, 0);
    expect_decode_cluster_b("1;abc", type, proto, 1, "abc", 0, 0, 0);
    expect_decode_cluster_b("1;abc;7", type, proto, 1, "abc", 7, 0, 0);
    expect_decode_cluster_b("1;abc;7;false;9", type, proto, 1, "abc", 7, 0,
                            0);
    expect_decode_cluster_b("1;abc;7;false;9;extra", type, proto, 1, "abc",
                            7, 0, 0);
    expect_decode_cluster_b("{n:2;b:On}", type, proto, 1, "x", 2, 0, 0);
    expect_decode_cluster_b("str:x", type, proto, 0, "x", 0, 0, 0);
    expect_decode_cluster_b("0;z;0", type, proto, 0, "z", 0, 0, 0);
    expect_decode_cluster_b("{sub:{b2:On}}", type, proto, 0, "x", 0, 1, 0);

    csm_arg_value_release(proto);
    csm_arg_type_release(type);

    /* 嵌套簇：b / str / sub{b2} */
    {
        csm_arg_type_t *bool_type = csm_arg_type_boolean();
        csm_arg_type_t *string_type = csm_arg_type_string();
        csm_arg_type_t *sub_bool = csm_arg_type_boolean();
        csm_arg_field_t sub_fields[1];
        csm_arg_field_t fields[3];
        csm_arg_type_t *sub;
        csm_arg_type_t *nested;
        csm_arg_value_t *out = NULL;

        sub_fields[0].name = sv("b2");
        sub_fields[0].type = sub_bool;
        sub = csm_arg_type_cluster(sub_fields, 1);
        csm_arg_type_release(sub_bool);
        fields[0].name = sv("b");
        fields[0].type = bool_type;
        fields[1].name = sv("str");
        fields[1].type = string_type;
        fields[2].name = sv("sub");
        fields[2].type = sub;
        nested = csm_arg_type_cluster(fields, 3);
        csm_arg_type_release(bool_type);
        csm_arg_type_release(string_type);
        csm_arg_type_release(sub);

        TEST_OK(do_decode("{sub.b2:On}", nested, NULL, &out));
        TEST_CHECK_MSG(value_cluster_has_fields(out, g_names_bstrsub, 3),
                       "nested cluster field names mismatch");
        TEST_VALUE_BOOL(value_cluster_field(out, "b"), 0);
        TEST_VALUE_STRING(value_cluster_field(out, "str"), "");
        {
            const csm_arg_value_t *sub_value =
                value_cluster_field(out, "sub");
            TEST_CHECK_MSG(value_cluster_has_fields(sub_value, g_names_b2_only,
                                                    1),
                           "nested sub field names mismatch");
            TEST_VALUE_BOOL(value_cluster_field(sub_value, "b2"), 1);
        }
        csm_arg_value_release(out);

        {
            csm_arg_value_t *value_out = csm_arg_value_cluster();
            csm_arg_value_t *sub_value = csm_arg_value_cluster();
            csm_arg_value_t *sub_b2 = csm_arg_value_bool(1);
            csm_arg_value_t *str_value = mk_str("x");
            csm_arg_value_t *b_value = csm_arg_value_bool(0);
            csm_arg_str_t out_str = {NULL, 0};
            cluster_add_owned(sub_value, "b2", sub_b2);
            cluster_add_owned(value_out, "b", b_value);
            cluster_add_owned(value_out, "str", str_value);
            cluster_add_owned(value_out, "sub", sub_value);
            TEST_OK(do_encode(value_out, nested, &out_str));
            TEST_STR_EQ(view_of_str(&out_str),
                        "{b:FALSE;str:x;sub.b2:TRUE}");
            csm_arg_str_free(&out_str);
            csm_arg_value_release(value_out);
        }

        csm_arg_type_release(nested);
    }
}

static void test_cluster_arrays(void)
{
    static const double matrix[] = {1.0, 2.0, 3.0, 4.0};
    csm_arg_type_t *dbl = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
    csm_arg_type_t *arr2 = csm_arg_type_array(dbl, 2);
    csm_arg_field_t fields[1];
    csm_arg_type_t *type;
    csm_arg_value_t *cluster;
    csm_arg_value_t *out = NULL;

    csm_arg_type_release(dbl);
    fields[0].name = sv("m");
    fields[0].type = arr2;
    type = csm_arg_type_cluster(fields, 1);
    csm_arg_type_release(arr2);

    cluster = csm_arg_value_cluster();
    cluster_add_owned(cluster, "m", make_double_array_2d(matrix, 2, 2));

    expect_encode_str(cluster, type, "{m:[1,2;3,4]}");
    csm_arg_value_release(cluster);

    TEST_OK(do_decode("{m:[1,2;3,4]}", type, NULL, &out));
    TEST_CHECK_MSG(value_cluster_has_fields(out, g_names_m, 1),
                   "cluster {m} field names mismatch");
    {
        const csm_arg_value_t *m = value_cluster_field(out, "m");
        TEST_ARRAY_LEN(m, 2);
        TEST_ARRAY_LEN(value_array_at(m, 0), 2);
        TEST_ARRAY_LEN(value_array_at(m, 1), 2);
        TEST_VALUE_DOUBLE_NEAR(value_array_at(value_array_at(m, 0), 0), 1.0,
                               1e-12);
        TEST_VALUE_DOUBLE_NEAR(value_array_at(value_array_at(m, 0), 1), 2.0,
                               1e-12);
        TEST_VALUE_DOUBLE_NEAR(value_array_at(value_array_at(m, 1), 0), 3.0,
                               1e-12);
        TEST_VALUE_DOUBLE_NEAR(value_array_at(value_array_at(m, 1), 1), 4.0,
                               1e-12);
    }
    csm_arg_value_release(out);
    csm_arg_type_release(type);
}

static void test_cluster_errors(void)
{
    csm_arg_type_t *type = cluster_ab_type();
    csm_arg_type_t *i32a = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    csm_arg_type_t *i32b = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    csm_arg_type_t *i32z = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    csm_arg_field_t sub1_fields[1];
    csm_arg_field_t sub2_fields[1];
    csm_arg_field_t ambiguous_fields[3];
    csm_arg_type_t *sub1;
    csm_arg_type_t *sub2;
    csm_arg_type_t *ambiguous;
    csm_arg_value_t *out = NULL;

    expect_decode_format_error("{a:1;z:2}", type, NULL);
    expect_decode_format_error("a:1;2", type, NULL);
    expect_decode_format_error("{a:x}", type, NULL);
    expect_decode_format_error("b:maybe", type, NULL);

    sub1_fields[0].name = sv("x");
    sub1_fields[0].type = i32a;
    sub1 = csm_arg_type_cluster(sub1_fields, 1);
    sub2_fields[0].name = sv("x");
    sub2_fields[0].type = i32b;
    sub2 = csm_arg_type_cluster(sub2_fields, 1);
    csm_arg_type_release(i32a);
    csm_arg_type_release(i32b);
    ambiguous_fields[0].name = sv("sub1");
    ambiguous_fields[0].type = sub1;
    ambiguous_fields[1].name = sv("sub2");
    ambiguous_fields[1].type = sub2;
    ambiguous_fields[2].name = sv("z");
    ambiguous_fields[2].type = i32z;
    ambiguous = csm_arg_type_cluster(ambiguous_fields, 3);
    csm_arg_type_release(sub1);
    csm_arg_type_release(sub2);
    csm_arg_type_release(i32z);

    expect_decode_format_error("{z:1;x:2}", ambiguous, NULL);

    TEST_OK(do_decode("{z:1;sub1.x:2}", ambiguous, NULL, &out));
    TEST_CHECK_MSG(value_cluster_has_fields(out, g_names_sub1_sub2_z, 3),
                   "ambiguous cluster field names mismatch");
    TEST_VALUE_INT64(value_cluster_field(
                         value_cluster_field(out, "sub1"), "x"),
                     2);
    TEST_VALUE_INT64(value_cluster_field(
                         value_cluster_field(out, "sub2"), "x"),
                     0);
    TEST_VALUE_INT64(value_cluster_field(out, "z"), 1);
    csm_arg_value_release(out);

    csm_arg_type_release(ambiguous);
    csm_arg_type_release(type);
}

/* ------------------------------------------------------------------------- */
/* error cluster                                                             */
/* ------------------------------------------------------------------------- */

static void test_error_cluster(void)
{
    csm_arg_type_t *type = csm_arg_type_error_cluster();
    csm_arg_value_t *error_value = csm_arg_value_error(1, -1, sv("boom"));
    csm_arg_value_t *ok_value = csm_arg_value_error(0, 0, sv(""));
    csm_arg_value_t *warning_value = csm_arg_value_error(0, 1, sv("warning"));
    csm_arg_value_t *proto = csm_arg_value_error(1, -1, sv("boom"));
    csm_arg_value_t *out = NULL;

    expect_encode_str(error_value, type,
                      "{status:TRUE;code:-1;source:boom}");
    expect_encode_str(ok_value, type, "{status:FALSE;code:0;source:}");
    expect_encode_str(warning_value, type,
                      "{status:FALSE;code:1;source:warning}");

    TEST_OK(do_decode("{status:TRUE;code:-1;source:boom}", type, NULL, &out));
    TEST_CHECK_MSG(value_cluster_has_fields(out, g_names_error, 3),
                   "error cluster field names mismatch");
    TEST_VALUE_BOOL(value_cluster_field(out, "status"), 1);
    TEST_VALUE_INT64(value_cluster_field(out, "code"), -1);
    TEST_VALUE_STRING(value_cluster_field(out, "source"), "boom");
    csm_arg_value_release(out);
    out = NULL;

    TEST_OK(do_decode("{status:FALSE;code:0;source:}", type, NULL, &out));
    TEST_VALUE_BOOL(value_cluster_field(out, "status"), 0);
    TEST_VALUE_INT64(value_cluster_field(out, "code"), 0);
    TEST_VALUE_STRING(value_cluster_field(out, "source"), "");
    csm_arg_value_release(out);
    out = NULL;

    TEST_OK(do_decode("{code:5}", type, proto, &out));
    TEST_VALUE_BOOL(value_cluster_field(out, "status"), 1);
    TEST_VALUE_INT64(value_cluster_field(out, "code"), 5);
    TEST_VALUE_STRING(value_cluster_field(out, "source"), "boom");
    csm_arg_value_release(out);
    out = NULL;

    TEST_OK(do_decode("{code:5}", type, NULL, &out));
    TEST_VALUE_BOOL(value_cluster_field(out, "status"), 0);
    TEST_VALUE_INT64(value_cluster_field(out, "code"), 5);
    TEST_VALUE_STRING(value_cluster_field(out, "source"), "");
    csm_arg_value_release(out);

    csm_arg_value_release(proto);
    csm_arg_value_release(warning_value);
    csm_arg_value_release(ok_value);
    csm_arg_value_release(error_value);
    csm_arg_type_release(type);
}

/* ------------------------------------------------------------------------- */
/* waveform                                                                  */
/* ------------------------------------------------------------------------- */

static const csm_arg_waveform_t *value_waveform_get(
    const csm_arg_value_t *value)
{
    if (value == NULL || csm_arg_value_kind(value) != CSM_ARG_VALUE_WAVEFORM) {
        return NULL;
    }
    return csm_arg_value_waveform_get(value);
}

static csm_arg_value_t *make_waveform_value(int64_t t0_seconds,
                                            uint64_t t0_fraction, double dt,
                                            const double *y_values,
                                            size_t y_count, int error_status,
                                            int32_t error_code,
                                            const char *error_source,
                                            const uint8_t *attributes,
                                            size_t attributes_len)
{
    csm_arg_timestamp_t t0;
    csm_arg_value_t *samples = make_double_array(y_values, y_count);
    csm_arg_value_t *value;
    t0.seconds = t0_seconds;
    t0.fraction = t0_fraction;
    value = csm_arg_value_waveform(&t0, dt, samples, error_status, error_code,
                                   sv(error_source), attributes,
                                   attributes_len);
    csm_arg_value_release(samples);
    return value;
}

static void expect_decode_waveform(const char *text,
                                   const csm_arg_type_t *type,
                                   const csm_arg_value_t *prototype,
                                   int64_t t0_seconds, uint64_t t0_fraction,
                                   double dt, const double *y_values,
                                   size_t y_count, int error_status,
                                   int32_t error_code, const char *error_source,
                                   const uint8_t *attributes,
                                   size_t attributes_len)
{
    csm_arg_value_t *out = NULL;
    const csm_arg_waveform_t *waveform;
    size_t i;

    TEST_OK(do_decode(text, type, prototype, &out));
    waveform = value_waveform_get(out);
    ++g_test_checks;
    if (waveform == NULL) {
        ++g_test_failures;
        fprintf(stderr, "%s:%d: expected waveform value\n", __FILE__, __LINE__);
        csm_arg_value_release(out);
        return;
    }
    TEST_INT_EQ(waveform->t0.seconds, t0_seconds);
    TEST_U64_EQ(waveform->t0.fraction, t0_fraction);
    TEST_DOUBLE_NEAR(waveform->dt, dt, 1e-12);
    ++g_test_checks;
    if (!value_is_array_len(waveform->samples, y_count)) {
        ++g_test_failures;
        fprintf(stderr, "%s:%d: waveform samples length mismatch\n", __FILE__,
                __LINE__);
    } else {
        for (i = 0; i < y_count; ++i) {
            TEST_VALUE_DOUBLE_NEAR(
                value_array_at(waveform->samples, i), y_values[i], 1e-12);
        }
    }
    TEST_INT_EQ(waveform->error.status != 0, error_status != 0);
    TEST_INT_EQ(waveform->error.code, error_code);
    TEST_CHECK_MSG(
        test_view_eq(csm_arg_str_view_of(waveform->error.source.data,
                                         waveform->error.source.len),
                     error_source),
        "waveform error source mismatch");
    ++g_test_checks;
    if (waveform->attributes.len != attributes_len ||
        (attributes_len > 0 &&
         memcmp(waveform->attributes.data, attributes, attributes_len) != 0)) {
        ++g_test_failures;
        fprintf(stderr,
                "%s:%d: waveform attributes mismatch (got %lu bytes, expected %lu)\n",
                __FILE__, __LINE__, (unsigned long)waveform->attributes.len,
                (unsigned long)attributes_len);
    }
    csm_arg_value_release(out);
}

static void test_waveform(void)
{
    static const double y_values[] = {1.0, 2.0};
    static const char *const expected_text =
        "{t0:1904-01-01T00:00:10.000Z;dt:500m;Y:[1,2];"
        "error.status:FALSE;error.code:0;error.source:}";
    static const char attribute_hex[] =
        "26008000000000010005000300000100000000000700000000";
    uint8_t attributes[32];
    size_t attributes_len;
    csm_arg_bytes_view_t empty_blob = csm_arg_empty_variant_blob();
    csm_arg_type_t *dbl = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
    csm_arg_type_t *waveform_type = csm_arg_type_waveform(dbl);
    csm_arg_value_t *prototype;

    csm_arg_type_release(dbl);

    attributes_len = hex_to_bytes(attribute_hex, attributes,
                                  sizeof(attributes));
    TEST_INT_EQ(attributes_len, 25);

    prototype = make_waveform_value(10, 0, 0.5, y_values, 2, 0, 0, "",
                                    attributes, attributes_len);
    expect_encode_str(prototype, waveform_type, expected_text);
    {
        csm_arg_str_t encoded = {NULL, 0};
        TEST_OK(do_encode(prototype, waveform_type, &encoded));
        TEST_CHECK_MSG(strstr(encoded.data, "attributes") == NULL,
                       "waveform text must not include attributes");
        csm_arg_str_free(&encoded);
    }

    expect_decode_waveform(expected_text, waveform_type, prototype, 10, 0,
                           0.5, y_values, 2, 0, 0, "", attributes,
                           attributes_len);
    expect_decode_waveform(expected_text, waveform_type, NULL, 10, 0, 0.5,
                           y_values, 2, 0, 0, "", empty_blob.data,
                           empty_blob.len);
    expect_decode_waveform("", waveform_type, prototype, 10, 0, 0.5, y_values,
                           2, 0, 0, "", attributes, attributes_len);

    expect_decode_format_error("abc", waveform_type, NULL);
    expect_decode_format_error("{bad:1}", waveform_type, NULL);

    csm_arg_value_release(prototype);
    csm_arg_type_release(waveform_type);
}

/* ------------------------------------------------------------------------- */
/* variant / HEXSTR fallback                                                 */
/* ------------------------------------------------------------------------- */

static void test_variant_fallback(void)
{
    static const uint8_t two_bytes[] = {0x26, 0x00};
    static const uint8_t other_bytes[] = {0xAB, 0xCD};
    csm_arg_type_t *variant = csm_arg_type_variant();
    csm_arg_bytes_view_t empty_blob = csm_arg_empty_variant_blob();
    csm_arg_value_t *value;
    size_t i;

    value = csm_arg_value_bytes(two_bytes, 2);
    expect_encode_str(value, variant, "<HEXSTR>2600");
    csm_arg_value_release(value);

    {
        char expected_hex[128];
        char expected[512];
        TEST_CHECK(empty_blob.len * 2 + 1 <= sizeof(expected_hex));
        bytes_to_hex_upper(empty_blob.data, empty_blob.len, expected_hex);
        snprintf(expected, sizeof(expected), "<HEXSTR>%s", expected_hex);
        value = csm_arg_value_bytes(empty_blob.data, empty_blob.len);
        expect_encode_str(value, variant, expected);
        csm_arg_value_release(value);
    }

    expect_decode_bytes("<HEXSTR>2600", variant, NULL, two_bytes, 2);
    expect_decode_bytes("2600", variant, NULL, two_bytes, 2);
    expect_decode_bytes("26 00", variant, NULL, two_bytes, 2);
    expect_decode_bytes("  <HEXSTR> 2600  ", variant, NULL, two_bytes, 2);
    expect_decode_bytes("<hexstr>26 00", variant, NULL, two_bytes, 2);
    expect_decode_bytes("aBcD", variant, NULL, other_bytes, 2);
    expect_decode_bytes("<HEXSTR>", variant, NULL, NULL, 0);
    expect_decode_bytes("   ", variant, NULL, NULL, 0);
    expect_decode_bytes("", variant, NULL, NULL, 0);

    {
        csm_arg_value_t *proto = csm_arg_value_bytes(two_bytes, 2);
        expect_decode_bytes("", variant, proto, two_bytes, 2);
        csm_arg_value_release(proto);
    }

    {
        static const char *const bad_texts[] = {
            "<SafeStr>2600", "<ErrStr>2600", "<HEXSTRX>2600", "260", "26G0",
            "<SafeStr>26 00"
        };
        for (i = 0; i < sizeof(bad_texts) / sizeof(bad_texts[0]); ++i) {
            expect_decode_format_error(bad_texts[i], variant, NULL);
        }
    }

    value = mk_int(7);
    expect_encode_format_error(value, variant);
    csm_arg_value_release(value);
    value = mk_str("x");
    expect_encode_format_error(value, variant);
    csm_arg_value_release(value);

    csm_arg_type_release(variant);
}

/* ------------------------------------------------------------------------- */
/* type inference and empty-string prototypes                                */
/* ------------------------------------------------------------------------- */

static void expect_encode_inferred(const csm_arg_value_t *value,
                                   const char *expected)
{
    csm_arg_str_t out = {NULL, 0};
    TEST_OK(csm_arg_convert_data_to_api_string_arguments(value, NULL, &out));
    TEST_STR_EQ(view_of_str(&out), expected);
    csm_arg_str_free(&out);
}

static void test_type_inference(void)
{
    csm_arg_value_t *proto;
    csm_arg_value_t *out = NULL;

    /* 解码：type == NULL 时由原型推导 */
    proto = mk_int(0);
    expect_decode_int("5", NULL, proto, 5);
    csm_arg_value_release(proto);

    proto = mk_bool(0);
    expect_decode_bool("On", NULL, proto, 1);
    csm_arg_value_release(proto);

    proto = mk_str("");
    expect_decode_string("abc", NULL, proto, "abc");
    csm_arg_value_release(proto);

    proto = mk_float(0.0);
    expect_decode_double_exact("1.5", NULL, proto, 1.5);
    expect_decode_double_exact("2.5", NULL, proto, 2.5);
    csm_arg_value_release(proto);

    proto = mk_complex(0.0, 0.0);
    expect_decode_complex_near("1.5 -2.5i", NULL, proto, 1.5, -2.5, 1e-12);
    csm_arg_value_release(proto);

    {
        static const int64_t values[] = {1, 2};
        static const int64_t proto_values[] = {9};
        proto = make_int_array(proto_values, 1);
        expect_decode_int_array("1,2", NULL, proto, values, 2);
        expect_decode_int_array("", NULL, proto, proto_values, 1);
        TEST_OK(do_decode("[]", NULL, proto, &out));
        TEST_CHECK_MSG(value_is_array_len(out, 0),
                       "[] with inferred array type should be empty");
        csm_arg_value_release(out);
        out = NULL;
        csm_arg_value_release(proto);
    }

    proto = cluster_ab_value(0, 0);
    expect_decode_cluster_ab("b:2", NULL, proto, 0, 2);
    expect_decode_cluster_ab("a:1;b:2", NULL, proto, 1, 2);
    expect_decode_cluster_ab("", NULL, proto, 0, 0);
    csm_arg_value_release(proto);

    proto = csm_arg_value_timestamp(100, 0);
    expect_decode_timestamp("2023-10-31T14:49:39Z", NULL, proto,
                            TS_SEC_20231031_144939, 0);
    expect_decode_timestamp_now("", NULL, proto);
    csm_arg_value_release(proto);

    /* type == NULL 且 prototype == NULL 时报错 */
    TEST_ERROR(csm_arg_convert_api_string_arguments_to_data(
        sv("5"), NULL, NULL, &out));
    if (out != NULL) {
        csm_arg_value_release(out);
        out = NULL;
    }

    /* 编码：type == NULL 时由值推导 */
    {
        static const int64_t values123[] = {1, 2, 3};
        static const int64_t values2d[] = {1, 2, 3, 4};
        static const uint8_t bytes[] = {0x26, 0x00};

        {
            csm_arg_value_t *value = mk_int(5);
            expect_encode_inferred(value, "5");
            csm_arg_value_release(value);
        }
        {
            csm_arg_value_t *value = mk_bool(1);
            expect_encode_inferred(value, "TRUE");
            csm_arg_value_release(value);
        }
        {
            csm_arg_value_t *value = mk_float(1.5);
            expect_encode_inferred(value, "1.5");
            csm_arg_value_release(value);
        }
        {
            csm_arg_value_t *value = mk_str("a,b;c");
            expect_encode_inferred(value, "a%2Cb%3Bc");
            csm_arg_value_release(value);
        }
        {
            csm_arg_value_t *value = mk_complex(1.5, -2.5);
            expect_encode_inferred(value, "1.5 -2.5i");
            csm_arg_value_release(value);
        }
        {
            csm_arg_value_t *value = csm_arg_value_timestamp(
                TS_SEC_20231031_144939, TS_FRAC_597MS);
            expect_encode_inferred(value, "2023-10-31T14:49:39.597Z");
            csm_arg_value_release(value);
        }
        {
            csm_arg_value_t *value = csm_arg_value_bytes(bytes, 2);
            expect_encode_inferred(value, "<HEXSTR>2600");
            csm_arg_value_release(value);
        }
        {
            csm_arg_value_t *value = make_int_array(values123, 3);
            expect_encode_inferred(value, "[1,2,3]");
            csm_arg_value_release(value);
        }
        {
            csm_arg_value_t *value = make_int_array_2d(values2d, 2, 2);
            expect_encode_inferred(value, "[1,2;3,4]");
            csm_arg_value_release(value);
        }
        {
            csm_arg_value_t *value = csm_arg_value_array();
            expect_encode_inferred(value, "[]");
            csm_arg_value_release(value);
        }
        {
            csm_arg_value_t *value = cluster_ab_value(1, 2);
            expect_encode_inferred(value, "{a:1;b:2}");
            csm_arg_value_release(value);
        }
    }
}

static void test_empty_string_prototype(void)
{
    static const char *const items4[] = {"Spring", "Summer", "Autumn", "Winter"};
    csm_arg_type_t *boolean_type = csm_arg_type_boolean();
    csm_arg_type_t *i32 = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    csm_arg_type_t *dbl = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
    csm_arg_type_t *cdb = csm_arg_type_numeric(CSM_ARG_TYPE_CDB);
    csm_arg_type_t *string_type = csm_arg_type_string();
    csm_arg_type_t *arr1 = csm_arg_type_array(i32, 1);
    csm_arg_type_t *cluster_type = cluster_ab_type();
    csm_arg_type_t *enum_type =
        make_enum_type(CSM_ARG_TYPE_ENUM_U8, items4, 4);
    csm_arg_type_t *timestamp_type = csm_arg_type_timestamp();
    csm_arg_type_t *variant_type = csm_arg_type_variant();
    csm_arg_value_t *proto;
    csm_arg_value_t *out = NULL;

    proto = mk_bool(1);
    expect_decode_bool("", boolean_type, proto, 1);
    csm_arg_value_release(proto);
    proto = mk_bool(0);
    expect_decode_bool("", boolean_type, proto, 0);
    csm_arg_value_release(proto);
    expect_decode_bool("", boolean_type, NULL, 0);

    proto = mk_int(7);
    expect_decode_int("", i32, proto, 7);
    csm_arg_value_release(proto);
    expect_decode_int("", i32, NULL, 0);

    proto = mk_float(2.5);
    expect_decode_double_exact("", dbl, proto, 2.5);
    csm_arg_value_release(proto);
    expect_decode_double_exact("", dbl, NULL, 0.0);

    proto = mk_complex(3.0, 4.0);
    expect_decode_complex_near("", cdb, proto, 3.0, 4.0, 1e-12);
    csm_arg_value_release(proto);
    expect_decode_complex_near("", cdb, NULL, 0.0, 0.0, 1e-12);

    {
        static const int64_t proto_values[] = {9};
        proto = make_int_array(proto_values, 1);
        expect_decode_int_array("", arr1, proto, proto_values, 1);
        TEST_OK(do_decode("[]", arr1, proto, &out));
        TEST_CHECK_MSG(value_is_array_len(out, 0),
                       "[] should not use array prototype");
        csm_arg_value_release(out);
        out = NULL;
        csm_arg_value_release(proto);
        out = NULL;
        TEST_OK(do_decode("", arr1, NULL, &out));
        TEST_CHECK_MSG(value_is_array_len(out, 0),
                       "empty string without prototype should give []");
        csm_arg_value_release(out);
        out = NULL;
    }

    proto = cluster_ab_value(7, 8);
    expect_decode_cluster_ab("", cluster_type, proto, 7, 8);
    csm_arg_value_release(proto);
    expect_decode_cluster_ab("", cluster_type, NULL, 0, 0);

    proto = mk_int(2);
    expect_decode_int("", enum_type, proto, 2);
    expect_decode_int("", enum_type, NULL, 0);
    csm_arg_value_release(proto);

    proto = csm_arg_value_timestamp(100, 0);
    expect_decode_timestamp_now("", timestamp_type, proto);
    expect_decode_timestamp_now("", timestamp_type, NULL);
    csm_arg_value_release(proto);

    proto = mk_str("proto");
    expect_decode_string("", string_type, proto, "");
    csm_arg_value_release(proto);

    {
        static const uint8_t bytes[] = {0x26, 0x00};
        proto = csm_arg_value_bytes(bytes, 2);
        expect_decode_bytes("", variant_type, proto, bytes, 2);
        csm_arg_value_release(proto);
    }

    csm_arg_type_release(boolean_type);
    csm_arg_type_release(i32);
    csm_arg_type_release(dbl);
    csm_arg_type_release(cdb);
    csm_arg_type_release(string_type);
    csm_arg_type_release(arr1);
    csm_arg_type_release(cluster_type);
    csm_arg_type_release(enum_type);
    csm_arg_type_release(timestamp_type);
    csm_arg_type_release(variant_type);
}

/* ------------------------------------------------------------------------- */
/* unsupported types and validation                                          */
/* ------------------------------------------------------------------------- */

static void test_unsupported_types(void)
{
    static const uint8_t unsupported_codes[] = {
        CSM_ARG_TYPE_EXT, CSM_ARG_TYPE_CXT, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E
    };
    static const char *const labels[] = {
        "EXT", "CXT", "0x19", "0x1A", "0x1B", "0x1C", "0x1D", "0x1E"
    };
    size_t i;

    for (i = 0;
         i < sizeof(unsupported_codes) / sizeof(unsupported_codes[0]); ++i) {
        csm_arg_type_t *type = csm_arg_type_numeric(unsupported_codes[i]);
        csm_arg_value_t *value;
        TEST_CHECK_MSG(type != NULL, "failed to build type %s", labels[i]);
        if (type == NULL) {
            continue;
        }
        value = mk_float(1.5);
        expect_encode_format_error(value, type);
        csm_arg_value_release(value);
        expect_decode_format_error("1.5", type, NULL);
        csm_arg_type_release(type);
    }

    {
        csm_arg_type_t *type = csm_arg_type_null();
        csm_arg_value_t *value = csm_arg_value_null();
        expect_encode_format_error(value, type);
        csm_arg_value_release(value);
        expect_decode_format_error("x", type, NULL);
        expect_decode_format_error("", type, NULL);
        csm_arg_type_release(type);
    }
}

static void test_encode_validation(void)
{
    csm_arg_type_t *dbl = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
    csm_arg_type_t *sgl = csm_arg_type_numeric(CSM_ARG_TYPE_SGL);
    csm_arg_type_t *i32 = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    csm_arg_type_t *csg = csm_arg_type_numeric(CSM_ARG_TYPE_CSG);
    static const char *const items[] = {"a", "b"};
    csm_arg_type_t *enum_type =
        make_enum_type(CSM_ARG_TYPE_ENUM_U8, items, 2);
    csm_arg_value_t *value;

    expect_encode_bool_format_error(1, dbl);
    expect_encode_bool_format_error(0, sgl);
    expect_encode_string_format_error("1.5", dbl);
    expect_encode_i64_value(2, dbl, "2");

    expect_encode_float_format_error(1.5, i32);
    expect_encode_string_format_error("5", i32);

    expect_encode_float_format_error(1.5, enum_type);
    expect_encode_string_format_error("1", enum_type);

    value = mk_str("1.5 -2.5i");
    expect_encode_format_error(value, csg);
    csm_arg_value_release(value);
    value = mk_str("x");
    expect_encode_format_error(value, dbl);
    csm_arg_value_release(value);

    csm_arg_type_release(dbl);
    csm_arg_type_release(sgl);
    csm_arg_type_release(i32);
    csm_arg_type_release(csg);
    csm_arg_type_release(enum_type);
}

static void test_decode_malformed_extra(void)
{
    csm_arg_type_t *i32 = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    csm_arg_type_t *dbl = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
    csm_arg_type_t *cdb = csm_arg_type_numeric(CSM_ARG_TYPE_CDB);
    csm_arg_type_t *boolean = csm_arg_type_boolean();
    csm_arg_type_t *timestamp = csm_arg_type_timestamp();
    static const char *const malformed_i32[] = {"0xZZ", "1+2", "D", "1.5"};
    size_t i;

    for (i = 0; i < sizeof(malformed_i32) / sizeof(malformed_i32[0]); ++i) {
        expect_decode_format_error(malformed_i32[i], i32, NULL);
    }
    expect_decode_format_error("nope", boolean, NULL);
    expect_decode_format_error("abc", dbl, NULL);
    expect_decode_format_error("1+2", cdb, NULL);
    expect_decode_format_error("2020-13-45T99:99:99", timestamp, NULL);

    csm_arg_type_release(i32);
    csm_arg_type_release(dbl);
    csm_arg_type_release(cdb);
    csm_arg_type_release(boolean);
    csm_arg_type_release(timestamp);
}

/* ------------------------------------------------------------------------- */
/* robustness: every type with bad values / malformed texts                  */
/* ------------------------------------------------------------------------- */

typedef struct robust_type_entry {
    const char *label;
    csm_arg_type_t *type;
} robust_type_entry_t;

static void robust_add_type(robust_type_entry_t *entries, size_t *count,
                            const char *label, csm_arg_type_t *type)
{
    TEST_CHECK_MSG(type != NULL, "failed to build type %s", label);
    if (type != NULL) {
        entries[*count].label = label;
        entries[*count].type = type;
        ++(*count);
    }
}

static size_t build_bad_values(csm_arg_value_t **values)
{
    size_t n = 0;

    values[n++] = csm_arg_value_null();
    values[n++] = mk_str("5");
    values[n++] = mk_int(5);
    values[n++] = mk_float(1.5);
    values[n++] = mk_int(-1);
    values[n++] = mk_float(1e300);
    {
        static const uint8_t byte_x[] = {'x'};
        values[n++] = csm_arg_value_bytes(byte_x, 1);
    }
    values[n++] = csm_arg_value_array();
    values[n++] = csm_arg_value_cluster();
    {
        csm_arg_value_t *cluster = csm_arg_value_cluster();
        cluster_add_int(cluster, "f0", 1);
        cluster_add_int(cluster, "f1", 2);
        values[n++] = cluster;
    }
    values[n++] = mk_bool(1);
    values[n++] = mk_str("");
    values[n++] = mk_str("abc");
    values[n++] = mk_float(-1e300);
    {
        static const int64_t vals[] = {1, 2};
        values[n++] = make_int_array(vals, 2);
    }
    {
        csm_arg_value_t *cluster = csm_arg_value_cluster();
        cluster_add_int(cluster, "x", 1);
        values[n++] = cluster;
    }
    values[n++] = mk_complex(1.0, 2.0);
    {
        static const int64_t one[] = {1};
        static const int64_t two[] = {2, 3};
        csm_arg_value_t *outer = csm_arg_value_array();
        array_add_owned(outer, make_int_array(one, 1));
        array_add_owned(outer, make_int_array(two, 2));
        values[n++] = outer;
    }
    values[n++] = csm_arg_value_uint(UINT64_MAX);
    values[n++] = mk_float(NAN);
    values[n++] = mk_float(INFINITY);
    {
        static const double ys[] = {1.0};
        csm_arg_value_t *cluster = csm_arg_value_cluster();
        cluster_add_float(cluster, "f0", 1.0);
        cluster_add_float(cluster, "f1", 2.0);
        cluster_add_owned(cluster, "f2", make_double_array(ys, 1));
        values[n++] = cluster;
    }
    return n;
}

static void test_robustness_all_types(void)
{
    static const char *const bad_texts[] = {
        "", "  ", "abc", "1.2.3", "1e",
        "99999999999999999999999999", "2020-13-45T99:99:99", "-", "+",
        "i", "---", "1,2,3", "TRUEish", "1+2", "0x10", "\t", "%25",
        "<HEXSTR>", "[1,2", "]", ";"
    };
    static const struct {
        const char *label;
        uint8_t code;
    } numeric_types[] = {
        {"i8", CSM_ARG_TYPE_I8}, {"i16", CSM_ARG_TYPE_I16},
        {"i32", CSM_ARG_TYPE_I32}, {"i64", CSM_ARG_TYPE_I64},
        {"u8", CSM_ARG_TYPE_U8}, {"u16", CSM_ARG_TYPE_U16},
        {"u32", CSM_ARG_TYPE_U32}, {"u64", CSM_ARG_TYPE_U64},
        {"sgl", CSM_ARG_TYPE_SGL}, {"dbl", CSM_ARG_TYPE_DBL},
        {"ext", CSM_ARG_TYPE_EXT}, {"csg", CSM_ARG_TYPE_CSG},
        {"cdb", CSM_ARG_TYPE_CDB}, {"cxt", CSM_ARG_TYPE_CXT},
    };
    static const char *const enum_items[] = {"a", "b"};
    robust_type_entry_t types[40];
    csm_arg_value_t *values[32];
    size_t type_count = 0;
    size_t value_count;
    size_t i;
    size_t j;

    for (i = 0; i < sizeof(numeric_types) / sizeof(numeric_types[0]); ++i) {
        robust_add_type(types, &type_count, numeric_types[i].label,
                        csm_arg_type_numeric(numeric_types[i].code));
    }
    robust_add_type(types, &type_count, "boolean", csm_arg_type_boolean());
    robust_add_type(types, &type_count, "refnum", csm_arg_type_refnum());
    robust_add_type(types, &type_count, "null", csm_arg_type_null());
    robust_add_type(types, &type_count, "enum_u8",
                    make_enum_type(CSM_ARG_TYPE_ENUM_U8, enum_items, 2));
    robust_add_type(types, &type_count, "enum_u16",
                    make_enum_type(CSM_ARG_TYPE_ENUM_U16, enum_items, 2));
    robust_add_type(types, &type_count, "enum_u32",
                    make_enum_type(CSM_ARG_TYPE_ENUM_U32, enum_items, 2));
    robust_add_type(types, &type_count, "enum_u64",
                    make_enum_type(CSM_ARG_TYPE_ENUM_U64, enum_items, 2));
    robust_add_type(types, &type_count, "string", csm_arg_type_string());
    robust_add_type(types, &type_count, "path", csm_arg_type_path());
    robust_add_type(types, &type_count, "picture", csm_arg_type_picture());

    {
        csm_arg_type_t *i32 = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
        robust_add_type(types, &type_count, "array_i32_1d",
                        csm_arg_type_array(i32, 1));
        robust_add_type(types, &type_count, "array_i32_2d",
                        csm_arg_type_array(i32, 2));
        csm_arg_type_release(i32);
    }
    {
        csm_arg_type_t *i32 = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
        csm_arg_field_t fields[1];
        csm_arg_type_t *cluster_type;
        csm_arg_type_t *array_cluster;
        fields[0].name = sv("x");
        fields[0].type = i32;
        cluster_type = csm_arg_type_cluster(fields, 1);
        array_cluster = csm_arg_type_array(cluster_type, 1);
        robust_add_type(types, &type_count, "array_cluster",
                        array_cluster);
        csm_arg_type_release(cluster_type);
        csm_arg_type_release(i32);
    }
    {
        csm_arg_type_t *i32 = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
        csm_arg_field_t fields[1];
        fields[0].name = sv("x");
        fields[0].type = i32;
        robust_add_type(types, &type_count, "cluster_x",
                        csm_arg_type_cluster(fields, 1));
        csm_arg_type_release(i32);
    }
    {
        csm_arg_type_t *i32 = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
        csm_arg_type_t *dbl = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
        csm_arg_field_t fields[2];
        fields[0].name = sv("x");
        fields[0].type = i32;
        fields[1].name = sv("y");
        fields[1].type = dbl;
        robust_add_type(types, &type_count, "cluster_xy",
                        csm_arg_type_cluster(fields, 2));
        csm_arg_type_release(i32);
        csm_arg_type_release(dbl);
    }
    {
        csm_arg_field_t dummy_field;
        dummy_field.name = sv("");
        dummy_field.type = NULL;
        robust_add_type(types, &type_count, "empty_cluster",
                        csm_arg_type_cluster(&dummy_field, 0));
    }
    robust_add_type(types, &type_count, "variant",
                    csm_arg_type_variant());
    robust_add_type(types, &type_count, "timestamp",
                    csm_arg_type_timestamp());
    {
        csm_arg_type_t *dbl = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
        robust_add_type(types, &type_count, "waveform",
                        csm_arg_type_waveform(dbl));
        csm_arg_type_release(dbl);
    }

    value_count = build_bad_values(values);

    for (i = 0; i < type_count; ++i) {
        for (j = 0; j < value_count; ++j) {
            csm_arg_str_t out = {NULL, 0};
            csm_arg_status_t status =
                csm_arg_convert_data_to_api_string_arguments(
                    values[j], types[i].type, &out);
            ++g_test_checks;
            if (status != CSM_ARG_OK && status != CSM_ARG_ERROR_FORMAT) {
                ++g_test_failures;
                fprintf(stderr,
                        "%s:%d: encode type %s value #%lu returned %s\n",
                        __FILE__, __LINE__, types[i].label,
                        (unsigned long)j, csm_arg_status_name(status));
            }
            csm_arg_str_free(&out);
        }
        for (j = 0; j < sizeof(bad_texts) / sizeof(bad_texts[0]); ++j) {
            csm_arg_value_t *out = NULL;
            csm_arg_status_t status =
                csm_arg_convert_api_string_arguments_to_data(
                    sv(bad_texts[j]), types[i].type, NULL, &out);
            ++g_test_checks;
            if (status != CSM_ARG_OK && status != CSM_ARG_ERROR_FORMAT) {
                ++g_test_failures;
                fprintf(stderr,
                        "%s:%d: decode type %s text #%lu returned %s\n",
                        __FILE__, __LINE__, types[i].label,
                        (unsigned long)j, csm_arg_status_name(status));
            }
            if (status == CSM_ARG_OK && out != NULL) {
                csm_arg_value_release(out);
            }
        }
    }

    for (i = 0; i < value_count; ++i) {
        csm_arg_value_release(values[i]);
    }
    for (i = 0; i < type_count; ++i) {
        csm_arg_type_release(types[i].type);
    }
}

int main(void)
{
#if defined(_WIN32) && defined(_MSC_VER)
    _putenv_s("TZ", "CST-8");
    _tzset();
#elif defined(_WIN32)
    _putenv("TZ=CST-8");
    _tzset();
#else
    setenv("TZ", "CST-8", 1);
    tzset();
#endif

    test_boolean();
    test_integer_formats();
    test_integer_ranges();
    test_float_encode();
    test_float_decode();
    test_float_sgl();
    test_complex();
    test_string_types();
    test_timestamp();
    test_enum_basic();
    test_enum_matching();
    test_enum_match_blobs();
    test_array_basic();
    test_array_validation();
    test_array_elements();
    test_cluster_basic();
    test_cluster_nested_and_modes();
    test_cluster_arrays();
    test_cluster_errors();
    test_error_cluster();
    test_waveform();
    test_variant_fallback();
    test_type_inference();
    test_empty_string_prototype();
    test_unsupported_types();
    test_encode_validation();
    test_decode_malformed_extra();
    test_robustness_all_types();

    return TEST_SUMMARY();
}
