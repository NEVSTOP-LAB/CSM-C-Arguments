#include "test_util.h"
#include "labview_case_builders.h"

#include "samples/type_cases.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum other_id {
    OTHER_NULL = 0,
    OTHER_BOOLEAN,
    OTHER_STRING,
    OTHER_PATH,
    OTHER_PICTURE,
    OTHER_REFNUM,
    OTHER_ENUM_U8,
    OTHER_ENUM_U16,
    OTHER_ENUM_U32,
    OTHER_ENUM_U64,
    OTHER_TIMESTAMP,
    OTHER_ARRAY,
    OTHER_ARRAY2D,
    OTHER_ARRAY3D,
    OTHER_ARRAY_STRING,
    OTHER_ARRAY_CLUSTER,
    OTHER_CLUSTER,
    OTHER_NESTED_CLUSTER,
    OTHER_ERROR,
    OTHER_VARIANT,
    OTHER_WAVEFORM,
    OTHER_COUNT
};

static const char *const NUMERIC_KEYS[] = {
    "i8", "i16", "i32", "i64", "u8", "u16", "u32", "u64", "sgl", "dbl", "csg", "cdb"
};

static csm_arg_str_view_t view_of_str(const csm_arg_str_t *str)
{
    return csm_arg_str_view_of(str->data, str->len);
}

static csm_arg_value_t *make_numeric_value(const char *key, int second)
{
    if (strcmp(key, "i8") == 0) return csm_arg_value_int(second ? 127 : -1);
    if (strcmp(key, "i16") == 0) return csm_arg_value_int(second ? -32768 : 258);
    if (strcmp(key, "i32") == 0) {
        return csm_arg_value_int(second ? -2147483647LL - 1LL : 1);
    }
    if (strcmp(key, "i64") == 0) {
        return csm_arg_value_int(second ? (int64_t)(-9223372036854775807LL - 1LL) : 1);
    }
    if (strcmp(key, "u8") == 0) return csm_arg_value_int(second ? 255 : 7);
    if (strcmp(key, "u16") == 0) return csm_arg_value_int(second ? 65535 : 258);
    if (strcmp(key, "u32") == 0) return csm_arg_value_int(second ? 4294967295LL : 1);
    if (strcmp(key, "u64") == 0) {
        return second ? csm_arg_value_uint(UINT64_MAX) : csm_arg_value_int(1);
    }
    if (strcmp(key, "sgl") == 0 || strcmp(key, "dbl") == 0) {
        return csm_arg_value_float(second ? -2.25 : 1.5);
    }
    if (strcmp(key, "csg") == 0 || strcmp(key, "cdb") == 0) {
        return second ? csm_arg_value_complex(0.0, 1.0)
                      : csm_arg_value_complex(1.5, -2.5);
    }
    return NULL;
}

static csm_arg_type_t *make_other_type(int id)
{
    static const char *const alpha_beta[] = {"alpha", "beta"};
    switch (id) {
    case OTHER_NULL: return csm_arg_type_null();
    case OTHER_BOOLEAN: return csm_arg_type_boolean();
    case OTHER_STRING: return csm_arg_type_string();
    case OTHER_PATH: return csm_arg_type_path();
    case OTHER_PICTURE: return csm_arg_type_picture();
    case OTHER_REFNUM: return csm_arg_type_refnum();
    case OTHER_ENUM_U8:
        return lv_enum_type(CSM_ARG_TYPE_ENUM_U8, alpha_beta, 2);
    case OTHER_ENUM_U16: return lv_type("enum_u16");
    case OTHER_ENUM_U32: return lv_type("enum_u32");
    case OTHER_ENUM_U64: return lv_type("enum_u64");
    case OTHER_TIMESTAMP: return csm_arg_type_timestamp();
    case OTHER_ARRAY: return lv_type("array_i32");
    case OTHER_ARRAY2D: return lv_type("array_dbl_2d");
    case OTHER_ARRAY3D: return lv_type("array_u8_3d");
    case OTHER_ARRAY_STRING: return lv_type("array_string");
    case OTHER_ARRAY_CLUSTER: return lv_type("array_cluster");
    case OTHER_CLUSTER: return lv_type("cluster");
    case OTHER_NESTED_CLUSTER: return lv_type("cluster_nested");
    case OTHER_ERROR: return lv_type("error");
    case OTHER_VARIANT: return csm_arg_type_variant();
    case OTHER_WAVEFORM: return lv_type("waveform");
    default: return NULL;
    }
}

static csm_arg_value_t *make_other_value(int id)
{
    csm_arg_bytes_view_t empty = csm_arg_empty_variant_blob();
    static const double waveform_y[] = {1.0};
    switch (id) {
    case OTHER_NULL: return csm_arg_value_null();
    case OTHER_BOOLEAN: return csm_arg_value_bool(1);
    case OTHER_STRING: return csm_arg_value_string("a,b;c", 5);
    case OTHER_PATH: {
        const char *path = "C:\\temp\\a.txt";
        return csm_arg_value_string(path, strlen(path));
    }
    case OTHER_PICTURE: return csm_arg_value_string("AB", 2);
    case OTHER_REFNUM: return csm_arg_value_int(3);
    case OTHER_ENUM_U8:
    case OTHER_ENUM_U16:
    case OTHER_ENUM_U32:
    case OTHER_ENUM_U64: return csm_arg_value_int(1);
    case OTHER_TIMESTAMP:
        return csm_arg_value_timestamp(1, (uint64_t)1 << 63);
    case OTHER_ARRAY: return lv_value("array_i32");
    case OTHER_ARRAY2D: return lv_value("array_dbl_2d");
    case OTHER_ARRAY3D: return lv_value("array_u8_3d");
    case OTHER_ARRAY_STRING: return lv_value("array_string");
    case OTHER_ARRAY_CLUSTER: return lv_value("array_cluster");
    case OTHER_CLUSTER: return lv_value("cluster");
    case OTHER_NESTED_CLUSTER: return lv_value("cluster_nested");
    case OTHER_ERROR: return lv_value("error");
    case OTHER_VARIANT:
        return csm_arg_value_bytes(empty.data, empty.len);
    case OTHER_WAVEFORM:
        return lv_make_waveform(1, 0, 0.5, waveform_y, 1, 0, 0, "",
                                empty.data, empty.len);
    default: return NULL;
    }
}

static int other_has_api_string(int id)
{
    return id != OTHER_NULL && id != OTHER_REFNUM && id != OTHER_ARRAY3D &&
           id != OTHER_VARIANT && id != OTHER_WAVEFORM;
}

static uint64_t coverage_rounded_microseconds(uint64_t fraction)
{
    uint64_t high = fraction >> 32;
    uint64_t low = fraction & 0xFFFFFFFFULL;
    uint64_t term = high * 1000000ULL + ((low * 1000000ULL) >> 32);
    return (term + (1ULL << 31)) >> 32;
}

static int coverage_timestamp_equal(const csm_arg_value_t *left,
                                    const csm_arg_value_t *right)
{
    const csm_arg_timestamp_t *a = csm_arg_value_timestamp_get(left);
    const csm_arg_timestamp_t *b = csm_arg_value_timestamp_get(right);
    int64_t seconds_a;
    int64_t seconds_b;
    uint64_t micros_a;
    uint64_t micros_b;
    if (a == NULL || b == NULL) {
        return 0;
    }
    seconds_a = a->seconds;
    seconds_b = b->seconds;
    micros_a = coverage_rounded_microseconds(a->fraction);
    micros_b = coverage_rounded_microseconds(b->fraction);
    if (micros_a >= 1000000ULL) {
        seconds_a += 1;
        micros_a -= 1000000ULL;
    }
    if (micros_b >= 1000000ULL) {
        seconds_b += 1;
        micros_b -= 1000000ULL;
    }
    return seconds_a == seconds_b && micros_a == micros_b;
}

/* Mirrors Python `==` for the round-trip checks: cluster field names are not
 * compared (Python uses tuples), integers compare exactly. */
static int coverage_value_equal(const csm_arg_value_t *left,
                                const csm_arg_value_t *right)
{
    csm_arg_value_kind_t kind;
    if (left == NULL || right == NULL) {
        return left == right;
    }
    kind = csm_arg_value_kind(left);
    if (kind != csm_arg_value_kind(right)) {
        return 0;
    }
    switch (kind) {
    case CSM_ARG_VALUE_NULL:
        return 1;
    case CSM_ARG_VALUE_BOOL:
        return csm_arg_value_bool_get(left) == csm_arg_value_bool_get(right);
    case CSM_ARG_VALUE_INT: {
        int left_unsigned = csm_arg_value_is_unsigned(left);
        int right_unsigned = csm_arg_value_is_unsigned(right);
        if (left_unsigned || right_unsigned) {
            if ((!left_unsigned && csm_arg_value_int64(left) < 0) ||
                (!right_unsigned && csm_arg_value_int64(right) < 0)) {
                return 0;
            }
            return (left_unsigned ? csm_arg_value_uint64(left)
                                  : (uint64_t)csm_arg_value_int64(left)) ==
                   (right_unsigned ? csm_arg_value_uint64(right)
                                   : (uint64_t)csm_arg_value_int64(right));
        }
        return csm_arg_value_int64(left) == csm_arg_value_int64(right);
    }
    case CSM_ARG_VALUE_FLOAT: {
        double a = csm_arg_value_double(left);
        double b = csm_arg_value_double(right);
        return (isnan(a) && isnan(b)) || a == b;
    }
    case CSM_ARG_VALUE_COMPLEX: {
        double ar, ai, br, bi;
        csm_arg_value_complex_parts(left, &ar, &ai);
        csm_arg_value_complex_parts(right, &br, &bi);
        return ar == br && ai == bi;
    }
    case CSM_ARG_VALUE_STRING: {
        csm_arg_str_view_t a = csm_arg_value_string_get(left);
        csm_arg_str_view_t b = csm_arg_value_string_get(right);
        return a.len == b.len && (a.len == 0 || memcmp(a.data, b.data, a.len) == 0);
    }
    case CSM_ARG_VALUE_BYTES:
        return lv_bytes_view_eq(csm_arg_value_bytes_get(left),
                                csm_arg_value_bytes_get(right));
    case CSM_ARG_VALUE_ARRAY: {
        size_t count = csm_arg_value_array_count(left);
        size_t index;
        if (count != csm_arg_value_array_count(right)) {
            return 0;
        }
        for (index = 0; index < count; ++index) {
            if (!coverage_value_equal(csm_arg_value_array_at(left, index),
                                      csm_arg_value_array_at(right, index))) {
                return 0;
            }
        }
        return 1;
    }
    case CSM_ARG_VALUE_CLUSTER: {
        size_t count = csm_arg_value_cluster_count(left);
        size_t index;
        if (count != csm_arg_value_cluster_count(right)) {
            return 0;
        }
        for (index = 0; index < count; ++index) {
            if (!coverage_value_equal(csm_arg_value_cluster_at(left, index),
                                      csm_arg_value_cluster_at(right, index))) {
                return 0;
            }
        }
        return 1;
    }
    case CSM_ARG_VALUE_TIMESTAMP:
        return coverage_timestamp_equal(left, right);
    case CSM_ARG_VALUE_WAVEFORM:
        return lv_value_equal(left, right);
    default:
        return 0;
    }
}

/* ---- Numeric samples ---- */

static void test_numeric_variant_round_trip(void)
{
    size_t key_index;
    for (key_index = 0; key_index < sizeof(NUMERIC_KEYS) / sizeof(NUMERIC_KEYS[0]);
         ++key_index) {
        const char *key = NUMERIC_KEYS[key_index];
        csm_arg_type_t *type = lv_type(key);
        TEST_CHECK_MSG(type != NULL, "numeric type %s", key);
        if (type == NULL) {
            continue;
        }
        for (int second = 0; second < 2; ++second) {
            csm_arg_value_t *value = make_numeric_value(key, second);
            csm_arg_str_t encoded = {NULL, 0};
            csm_arg_hexstr_result_t decoded;
            TEST_CHECK(value != NULL);
            TEST_OK(csm_arg_convert_data_to_hexstr(value, type, NULL, 0, &encoded));
            memset(&decoded, 0, sizeof(decoded));
            TEST_OK(csm_arg_convert_hexstr_to_data(view_of_str(&encoded), 1, &decoded));
            TEST_CHECK_MSG(decoded.value != NULL &&
                               coverage_value_equal(decoded.value, value),
                           "numeric HEXSTR value %s second=%d", key, second);
            TEST_CHECK_MSG(decoded.type != NULL &&
                               csm_arg_type_code(decoded.type) == csm_arg_type_code(type),
                           "numeric HEXSTR type %s", key);
            csm_arg_hexstr_result_free(&decoded);
            csm_arg_str_free(&encoded);
            csm_arg_value_release(value);
        }
        csm_arg_type_release(type);
    }
}

static void test_numeric_api_string_round_trip(void)
{
    size_t key_index;
    for (key_index = 0; key_index < sizeof(NUMERIC_KEYS) / sizeof(NUMERIC_KEYS[0]);
         ++key_index) {
        const char *key = NUMERIC_KEYS[key_index];
        csm_arg_type_t *type = lv_type(key);
        TEST_CHECK_MSG(type != NULL, "numeric type %s", key);
        if (type == NULL) {
            continue;
        }
        for (int second = 0; second < 2; ++second) {
            csm_arg_value_t *value = make_numeric_value(key, second);
            csm_arg_str_t text = {NULL, 0};
            csm_arg_value_t *decoded = NULL;
            TEST_CHECK(value != NULL);
            TEST_OK(csm_arg_convert_data_to_api_string_arguments(value, type, &text));
            TEST_OK(csm_arg_convert_api_string_arguments_to_data(
                view_of_str(&text), type, NULL, &decoded));
            TEST_CHECK_MSG(decoded != NULL && coverage_value_equal(decoded, value),
                           "numeric API String value %s second=%d text=\"%.*s\"",
                           key, second, (int)text.len, text.data ? text.data : "");
            csm_arg_value_release(decoded);
            csm_arg_str_free(&text);
            csm_arg_value_release(value);
        }
        csm_arg_type_release(type);
    }
}

/* ---- Other types ---- */

static void test_other_variant_round_trip(void)
{
    int id;
    for (id = 0; id < OTHER_COUNT; ++id) {
        csm_arg_type_t *type = make_other_type(id);
        csm_arg_value_t *value = make_other_value(id);
        csm_arg_str_t encoded = {NULL, 0};
        csm_arg_hexstr_result_t result;
        TEST_CHECK_MSG(type != NULL && value != NULL, "other type id=%d", id);
        if (type != NULL && value != NULL) {
            memset(&result, 0, sizeof(result));
            TEST_OK(csm_arg_convert_data_to_hexstr(value, type, NULL, 0, &encoded));
            TEST_OK(csm_arg_convert_hexstr_to_data(view_of_str(&encoded), 0, &result));
            TEST_CHECK_MSG(result.value != NULL &&
                               coverage_value_equal(result.value, value),
                           "other HEXSTR round trip id=%d", id);
            TEST_CHECK(result.type == NULL);
            csm_arg_hexstr_result_free(&result);
            csm_arg_str_free(&encoded);
        }
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }
}

static void test_other_api_string_round_trip(void)
{
    int id;
    for (id = 0; id < OTHER_COUNT; ++id) {
        csm_arg_type_t *type;
        csm_arg_value_t *value;
        csm_arg_str_t text = {NULL, 0};
        csm_arg_value_t *decoded = NULL;
        if (!other_has_api_string(id)) {
            continue;
        }
        type = make_other_type(id);
        value = make_other_value(id);
        TEST_CHECK_MSG(type != NULL && value != NULL, "other API type id=%d", id);
        if (type != NULL && value != NULL) {
            TEST_OK(csm_arg_convert_data_to_api_string_arguments(value, type, &text));
            TEST_OK(csm_arg_convert_api_string_arguments_to_data(
                view_of_str(&text), type, value, &decoded));
            TEST_CHECK_MSG(decoded != NULL && coverage_value_equal(decoded, value),
                           "other API String round trip id=%d text=\"%.*s\"",
                           id, (int)text.len, text.data ? text.data : "");
            csm_arg_value_release(decoded);
            csm_arg_str_free(&text);
        }
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }
}

static void test_refnum_api_string_is_text(void)
{
    csm_arg_type_t *type = csm_arg_type_refnum();
    csm_arg_value_t *value = csm_arg_value_string("VISA::INSTR", 11);
    csm_arg_str_t text = {NULL, 0};
    csm_arg_value_t *decoded = NULL;
    TEST_OK(csm_arg_convert_data_to_api_string_arguments(value, type, &text));
    TEST_CHECK(lv_view_eq(view_of_str(&text), "VISA::INSTR"));
    TEST_OK(csm_arg_convert_api_string_arguments_to_data(
        csm_arg_str_view_cstr("VISA::INSTR"), type, NULL, &decoded));
    TEST_CHECK(decoded != NULL &&
               csm_arg_value_kind(decoded) == CSM_ARG_VALUE_STRING &&
               lv_view_eq(csm_arg_value_string_get(decoded), "VISA::INSTR"));
    csm_arg_value_release(decoded);
    csm_arg_str_free(&text);
    csm_arg_value_release(value);
    csm_arg_type_release(type);
}

static void test_waveform_api_string_round_trip(void)
{
    static const double y[] = {1.0, 2.0};
    csm_arg_bytes_view_t empty = csm_arg_empty_variant_blob();
    csm_arg_type_t *type = lv_type("waveform");
    csm_arg_value_t *original = lv_make_waveform(10, 0, 0.25, y, 2,
                                                 0, 0, "", empty.data, empty.len);
    csm_arg_str_t text = {NULL, 0};
    csm_arg_value_t *decoded = NULL;
    const csm_arg_waveform_t *waveform;
    TEST_CHECK(type != NULL && original != NULL);
    TEST_OK(csm_arg_convert_data_to_api_string_arguments(original, type, &text));
    TEST_OK(csm_arg_convert_api_string_arguments_to_data(
        view_of_str(&text), type, original, &decoded));
    TEST_CHECK(decoded != NULL &&
               csm_arg_value_kind(decoded) == CSM_ARG_VALUE_WAVEFORM);
    if (decoded != NULL) {
        waveform = csm_arg_value_waveform_get(decoded);
        TEST_CHECK(waveform != NULL);
        if (waveform != NULL) {
            TEST_DOUBLE_EQ(waveform->dt, 0.25);
            TEST_U64_EQ(csm_arg_value_array_count(waveform->samples), 2);
            if (csm_arg_value_array_count(waveform->samples) == 2) {
                TEST_DOUBLE_EQ(csm_arg_value_double(csm_arg_value_array_at(waveform->samples, 0)), 1.0);
                TEST_DOUBLE_EQ(csm_arg_value_double(csm_arg_value_array_at(waveform->samples, 1)), 2.0);
            }
            TEST_CHECK(waveform->error.status == 0 && waveform->error.code == 0);
        }
    }
    csm_arg_value_release(decoded);
    csm_arg_str_free(&text);
    csm_arg_value_release(original);
    csm_arg_type_release(type);
}

/* ---- Supported type-code inventory ---- */

static void test_supported_type_codes_are_explicit(void)
{
    static const uint8_t expected_codes[] = {
        CSM_ARG_TYPE_NULL,
        CSM_ARG_TYPE_I8, CSM_ARG_TYPE_I16, CSM_ARG_TYPE_I32, CSM_ARG_TYPE_I64,
        CSM_ARG_TYPE_U8, CSM_ARG_TYPE_U16, CSM_ARG_TYPE_U32, CSM_ARG_TYPE_U64,
        CSM_ARG_TYPE_SGL, CSM_ARG_TYPE_DBL, CSM_ARG_TYPE_CSG, CSM_ARG_TYPE_CDB,
        CSM_ARG_TYPE_ENUM_U8, CSM_ARG_TYPE_ENUM_U16,
        CSM_ARG_TYPE_ENUM_U32, CSM_ARG_TYPE_ENUM_U64,
        CSM_ARG_TYPE_BOOLEAN, CSM_ARG_TYPE_STRING, CSM_ARG_TYPE_PATH,
        CSM_ARG_TYPE_PICTURE, CSM_ARG_TYPE_ARRAY, CSM_ARG_TYPE_CLUSTER,
        CSM_ARG_TYPE_VARIANT, CSM_ARG_TYPE_WAVEFORM, CSM_ARG_TYPE_REFNUM
    };
    uint8_t seen[256];
    size_t index;
    int id;
    memset(seen, 0, sizeof(seen));
    for (index = 0; index < sizeof(NUMERIC_KEYS) / sizeof(NUMERIC_KEYS[0]); ++index) {
        csm_arg_type_t *type = lv_type(NUMERIC_KEYS[index]);
        TEST_CHECK(type != NULL);
        if (type != NULL) {
            seen[csm_arg_type_code(type)] = 1;
        }
        csm_arg_type_release(type);
    }
    for (id = 0; id < OTHER_COUNT; ++id) {
        csm_arg_type_t *type = make_other_type(id);
        TEST_CHECK(type != NULL);
        if (type != NULL) {
            seen[csm_arg_type_code(type)] = 1;
        }
        csm_arg_type_release(type);
    }
    for (index = 0; index < sizeof(expected_codes) / sizeof(expected_codes[0]); ++index) {
        TEST_CHECK_MSG(seen[expected_codes[index]] == 1,
                       "missing supported type code 0x%02X", expected_codes[index]);
        seen[expected_codes[index]] = 0;
    }
    for (index = 0; index < sizeof(seen); ++index) {
        TEST_CHECK_MSG(seen[index] == 0, "unexpected type code 0x%02X", (unsigned)index);
    }
}

/* ---- Unsupported types and value ranges ---- */

static void test_unsupported_types_raise(void)
{
    static const uint8_t codes[] = {0x0B, 0x0E, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E};
    size_t index;
    csm_arg_value_t *value = csm_arg_value_float(1.5);
    for (index = 0; index < sizeof(codes) / sizeof(codes[0]); ++index) {
        csm_arg_type_t *type = csm_arg_type_numeric(codes[index]);
        csm_arg_str_t hexstr = {NULL, 0};
        csm_arg_str_t text = {NULL, 0};
        csm_arg_bytes_t blob = {NULL, 0};
        csm_arg_value_t *decoded = NULL;
        TEST_CHECK_MSG(type != NULL, "numeric type 0x%02X", codes[index]);
        if (type != NULL) {
            TEST_FORMAT_ERROR(csm_arg_convert_data_to_hexstr(value, type, NULL, 0, &hexstr));
            TEST_FORMAT_ERROR(csm_arg_convert_data_to_api_string_arguments(value, type, &text));
            TEST_FORMAT_ERROR(csm_arg_build_blob(value, type, NULL, 0, &blob));
            TEST_FORMAT_ERROR(csm_arg_convert_api_string_arguments_to_data(
                csm_arg_str_view_cstr("1.5"), type, NULL, &decoded));
            TEST_CHECK(decoded == NULL);
        }
        csm_arg_str_free(&hexstr);
        csm_arg_str_free(&text);
        csm_arg_bytes_free(&blob);
        csm_arg_value_release(decoded);
        csm_arg_type_release(type);
    }
    csm_arg_value_release(value);
}

static void test_unsupported_numeric_overflow_rejected(void)
{
    csm_arg_type_t *u8 = lv_type("u8");
    csm_arg_value_t *too_big = csm_arg_value_int(256);
    csm_arg_str_t hexstr = {NULL, 0};
    csm_arg_str_t text = {NULL, 0};
    TEST_FORMAT_ERROR(csm_arg_convert_data_to_hexstr(too_big, u8, NULL, 0, &hexstr));
    TEST_FORMAT_ERROR(csm_arg_convert_data_to_api_string_arguments(too_big, u8, &text));
    csm_arg_str_free(&hexstr);
    csm_arg_str_free(&text);
    csm_arg_value_release(too_big);
    csm_arg_type_release(u8);
}

/* ---- Float special values and fallback formatting ---- */

static void test_float_special_values_round_trip(void)
{
    csm_arg_type_t *dbl = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
    double values[3];
    size_t index;
    values[0] = INFINITY;
    values[1] = -INFINITY;
    values[2] = NAN;
    for (index = 0; index < 3; ++index) {
        csm_arg_value_t *value = csm_arg_value_float(values[index]);
        csm_arg_str_t text = {NULL, 0};
        csm_arg_value_t *decoded = NULL;
        TEST_OK(csm_arg_convert_data_to_api_string_arguments(value, dbl, &text));
        TEST_OK(csm_arg_convert_api_string_arguments_to_data(
            view_of_str(&text), dbl, NULL, &decoded));
        TEST_CHECK(decoded != NULL && csm_arg_value_kind(decoded) == CSM_ARG_VALUE_FLOAT);
        if (decoded != NULL) {
            double result = csm_arg_value_double(decoded);
            if (isnan(values[index])) {
                TEST_CHECK(isnan(result));
            } else {
                TEST_CHECK(isinf(result) && ((result > 0) == (values[index] > 0)));
            }
        }
        csm_arg_value_release(decoded);
        csm_arg_str_free(&text);
        csm_arg_value_release(value);
    }
    csm_arg_type_release(dbl);
}

static void test_float_range_round_trip(void)
{
    static const double values[] = {
        1e-40, 1e-300, 1e300, 1e27, -1e-40, 5e-324,
        1.23456789e300, -1.23456789e300, 1.2345678901234567e-300,
        1.7976931348623157e308, 1e-24, 100.0, 1e24
    };
    csm_arg_type_t *dbl = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
    size_t index;
    for (index = 0; index < sizeof(values) / sizeof(values[0]); ++index) {
        csm_arg_value_t *value = csm_arg_value_float(values[index]);
        csm_arg_str_t text = {NULL, 0};
        csm_arg_value_t *decoded = NULL;
        TEST_OK(csm_arg_convert_data_to_api_string_arguments(value, dbl, &text));
        TEST_OK(csm_arg_convert_api_string_arguments_to_data(
            view_of_str(&text), dbl, NULL, &decoded));
        TEST_CHECK_MSG(decoded != NULL &&
                           csm_arg_value_kind(decoded) == CSM_ARG_VALUE_FLOAT &&
                           csm_arg_value_double(decoded) == values[index],
                       "float range %.17g text=\"%.*s\"", values[index],
                       (int)text.len, text.data ? text.data : "");
        csm_arg_value_release(decoded);
        csm_arg_str_free(&text);
        csm_arg_value_release(value);
    }
    /* Specific engineering forms expected by the reference samples. */
    {
        static const struct {
            double value;
            const char *expected;
        } forms[] = {
            {1e-24, "1y"}, {100.0, "100"}, {0.1, "100m"}, {1e24, "1Y"},
            {1.23456789, "1.234568"}
        };
        for (index = 0; index < sizeof(forms) / sizeof(forms[0]); ++index) {
            csm_arg_value_t *value = csm_arg_value_float(forms[index].value);
            csm_arg_str_t text = {NULL, 0};
            TEST_OK(csm_arg_convert_data_to_api_string_arguments(value, dbl, &text));
            TEST_CHECK_MSG(lv_view_eq(view_of_str(&text), forms[index].expected),
                           "float form %.17g -> \"%.*s\", expected \"%s\"",
                           forms[index].value, (int)text.len,
                           text.data ? text.data : "", forms[index].expected);
            csm_arg_str_free(&text);
            csm_arg_value_release(value);
        }
    }
    /* Neighbouring large doubles must not collapse to the same text. */
    {
        csm_arg_value_t *first = csm_arg_value_float(1.23456789e300);
        csm_arg_value_t *second = csm_arg_value_float(1.23456780e300);
        csm_arg_str_t text_first = {NULL, 0};
        csm_arg_str_t text_second = {NULL, 0};
        TEST_OK(csm_arg_convert_data_to_api_string_arguments(first, dbl, &text_first));
        TEST_OK(csm_arg_convert_data_to_api_string_arguments(second, dbl, &text_second));
        TEST_CHECK(!(text_first.len == text_second.len &&
                     memcmp(text_first.data, text_second.data, text_first.len) == 0));
        csm_arg_str_free(&text_first);
        csm_arg_str_free(&text_second);
        csm_arg_value_release(first);
        csm_arg_value_release(second);
    }
    {
        static const double tiny = 1e-40;
        csm_arg_value_t *value = csm_arg_value_float(tiny);
        csm_arg_str_t encoded = {NULL, 0};
        csm_arg_hexstr_result_t result;
        memset(&result, 0, sizeof(result));
        TEST_OK(csm_arg_convert_data_to_hexstr(value, dbl, NULL, 0, &encoded));
        TEST_OK(csm_arg_convert_hexstr_to_data(view_of_str(&encoded), 0, &result));
        TEST_CHECK(result.value != NULL &&
                   csm_arg_value_kind(result.value) == CSM_ARG_VALUE_FLOAT &&
                   csm_arg_value_double(result.value) == tiny);
        csm_arg_hexstr_result_free(&result);
        csm_arg_str_free(&encoded);
        csm_arg_value_release(value);
    }
    csm_arg_type_release(dbl);
}

/* ---- Invalid texts and empty multidimensional arrays ---- */

static void test_api_string_rejects_bad_text(void)
{
    csm_arg_type_t *i32 = lv_type("i32");
    csm_arg_type_t *boolean = lv_type("bool");
    static const char *const enum_items[] = {"a", "b"};
    csm_arg_type_t *enum_type = lv_enum_type(CSM_ARG_TYPE_ENUM_U8, enum_items, 2);
    csm_arg_value_t *decoded = NULL;
    TEST_FORMAT_ERROR(csm_arg_convert_api_string_arguments_to_data(
        csm_arg_str_view_cstr("0xZZ"), i32, NULL, &decoded));
    TEST_CHECK(decoded == NULL);
    TEST_FORMAT_ERROR(csm_arg_convert_api_string_arguments_to_data(
        csm_arg_str_view_cstr("abc"), boolean, NULL, &decoded));
    TEST_CHECK(decoded == NULL);
    TEST_FORMAT_ERROR(csm_arg_convert_api_string_arguments_to_data(
        csm_arg_str_view_cstr("x"), enum_type, NULL, &decoded));
    TEST_CHECK(decoded == NULL);
    csm_arg_value_release(decoded);
    csm_arg_type_release(enum_type);
    csm_arg_type_release(boolean);
    csm_arg_type_release(i32);
}

static void test_empty_multidimensional_array_round_trip(void)
{
    const char *keys[] = {"array_i32", "api:array_i32_2d"};
    size_t index;
    for (index = 0; index < 2; ++index) {
        csm_arg_type_t *type = lv_type(keys[index]);
        csm_arg_value_t *empty = csm_arg_value_array();
        csm_arg_value_t *decoded = NULL;
        csm_arg_str_t text = {NULL, 0};
        TEST_OK(csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr("[]"), type, NULL, &decoded));
        TEST_CHECK(decoded != NULL &&
                   csm_arg_value_kind(decoded) == CSM_ARG_VALUE_ARRAY &&
                   csm_arg_value_array_count(decoded) == 0);
        TEST_OK(csm_arg_convert_data_to_api_string_arguments(empty, type, &text));
        TEST_CHECK(lv_view_eq(view_of_str(&text), "[]"));
        csm_arg_str_free(&text);
        csm_arg_value_release(decoded);
        csm_arg_value_release(empty);
        csm_arg_type_release(type);
    }
}

static void test_integer_decode_does_not_range_check(void)
{
    struct {
        const char *key;
        const char *text;
        int64_t expected;
    } cases[] = {
        {"u8", "256", 256}, {"u8", "-1", -1},
        {"i8", "128", 128}, {"u16", "65536", 65536}
    };
    size_t index;
    for (index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        csm_arg_type_t *type = lv_type(cases[index].key);
        csm_arg_value_t *decoded = NULL;
        TEST_OK(csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr(cases[index].text), type, NULL, &decoded));
        TEST_CHECK_MSG(decoded != NULL &&
                           csm_arg_value_kind(decoded) == CSM_ARG_VALUE_INT &&
                           csm_arg_value_int64(decoded) == cases[index].expected,
                       "integer decode %s \"%s\"", cases[index].key, cases[index].text);
        csm_arg_value_release(decoded);
        csm_arg_type_release(type);
    }
}

int main(void)
{
    test_numeric_variant_round_trip();
    test_numeric_api_string_round_trip();
    test_other_variant_round_trip();
    test_other_api_string_round_trip();
    test_refnum_api_string_is_text();
    test_waveform_api_string_round_trip();
    test_supported_type_codes_are_explicit();
    test_unsupported_types_raise();
    test_unsupported_numeric_overflow_rejected();
    test_float_special_values_round_trip();
    test_float_range_round_trip();
    test_api_string_rejects_bad_text();
    test_empty_multidimensional_array_round_trip();
    test_integer_decode_does_not_range_check();
    return TEST_SUMMARY();
}
