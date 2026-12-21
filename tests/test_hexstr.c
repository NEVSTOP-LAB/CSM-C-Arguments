#include "test_util.h"
#include "labview_case_builders.h"

#include "samples/type_cases.h"
#include "samples/variant_samples.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static int key_is_labview_unsupported(const char *key){
    return strcmp(key, "refnum") == 0 || strcmp(key, "enum_u64") == 0;
}

static char *make_hexstr_argument(const char *hex)
{
    size_t length = strlen(hex);
    char *text = (char *)malloc(length + 9);
    if (text == NULL) {
        return NULL;
    }
    memcpy(text, "<HEXSTR>", 8);
    memcpy(text + 8, hex, length + 1);
    return text;
}

static int starts_with(const char *text, const char *prefix)
{
    size_t prefix_len = strlen(prefix);
    return strncmp(text, prefix, prefix_len) == 0;
}

static const lv_hexstr_encode_sample_t *find_encode_sample(const char *key)
{
    size_t index;
    for (index = 0; index < LV_HEXSTR_ENCODE_COUNT; ++index) {
        if (strcmp(LV_HEXSTR_ENCODE[index].key, key) == 0) {
            return &LV_HEXSTR_ENCODE[index];
        }
    }
    return NULL;
}

static const lv_hexstr_decode_sample_t *find_decode_sample(const char *key)
{
    size_t index;
    for (index = 0; index < LV_HEXSTR_DECODE_COUNT; ++index) {
        if (strcmp(LV_HEXSTR_DECODE[index].key, key) == 0) {
            return &LV_HEXSTR_DECODE[index];
        }
    }
    return NULL;
}

static void test_samples_cover_every_type_in_the_table(void)
{
    size_t index;
    TEST_U64_EQ(LV_HEXSTR_ENCODE_COUNT, LV_TYPE_CASE_EXPRESSIBLE_COUNT);
    TEST_U64_EQ(LV_HEXSTR_DECODE_COUNT, LV_TYPE_CASE_COUNT);
    for (index = 0; index < LV_TYPE_CASE_EXPRESSIBLE_COUNT; ++index) {
        TEST_CHECK_MSG(find_encode_sample(LV_TYPE_CASE_EXPRESSIBLE_KEYS[index]) != NULL,
                       "missing ENCODE sample for %s",
                       LV_TYPE_CASE_EXPRESSIBLE_KEYS[index]);
    }
    for (index = 0; index < LV_TYPE_CASE_COUNT; ++index) {
        TEST_CHECK_MSG(find_decode_sample(LV_TYPE_CASE_KEYS[index]) != NULL,
                       "missing DECODE sample for %s", LV_TYPE_CASE_KEYS[index]);
    }
}

static void test_encode_matches_labview_for_every_type(void)
{
    size_t index;
    for (index = 0; index < LV_TYPE_CASE_EXPRESSIBLE_COUNT; ++index) {
        const char *key = LV_TYPE_CASE_EXPRESSIBLE_KEYS[index];
        const lv_hexstr_encode_sample_t *sample = find_encode_sample(key);
        csm_arg_type_t *type;
        csm_arg_value_t *value;
        csm_arg_str_t encoded = {NULL, 0};
        TEST_CHECK(sample != NULL);
        if (sample == NULL) {
            continue;
        }
        if (key_is_labview_unsupported(key)) {
            continue;
        }
        type = lv_type(key);
        value = lv_value(key);
        TEST_CHECK_MSG(type != NULL && value != NULL, "build %s", key);
        if (type != NULL && value != NULL) {
            TEST_OK(csm_arg_convert_data_to_hexstr(value, type, NULL, 0, &encoded));
            TEST_CHECK_MSG(lv_view_eq(csm_arg_str_view_of(encoded.data, encoded.len),
                                      sample->encoded),
                           "HEXSTR encode mismatch for %s", key);
            csm_arg_str_free(&encoded);
        }
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }
}

/* Decodes a blob (with marker) and checks the decoded value/type. */
static void check_decode_blob(const char *key, const char *blob_hex,
                              const csm_arg_type_t *expected_type,
                              const csm_arg_value_t *expected_value)
{
    char *argument_text = make_hexstr_argument(blob_hex);
    csm_arg_hexstr_result_t result;
    TEST_CHECK(argument_text != NULL);
    if (argument_text == NULL) {
        return;
    }
    memset(&result, 0, sizeof(result));
    TEST_OK(csm_arg_convert_hexstr_to_data(csm_arg_str_view_cstr(argument_text), 1, &result));
    TEST_CHECK_MSG(result.value != NULL && lv_value_equal(result.value, expected_value),
                   "decoded value mismatch for %s", key);
    TEST_CHECK_MSG(result.type != NULL && expected_type != NULL &&
                       lv_type_matches_code_and_name(result.type, expected_type),
                   "decoded type mismatch for %s", key);
    TEST_U64_EQ(result.attribute_count, 0);
    csm_arg_hexstr_result_free(&result);
    free(argument_text);
}

static void test_decode_matches_labview_for_every_type(void)
{
    size_t index;
    for (index = 0; index < LV_HEXSTR_DECODE_COUNT; ++index) {
        const lv_hexstr_decode_sample_t *sample = &LV_HEXSTR_DECODE[index];
        const char *key = sample->key;
        csm_arg_type_t *type = lv_type(key);
        csm_arg_value_t *value = lv_value(key);
        TEST_CHECK_MSG(type != NULL && value != NULL, "build %s", key);
        if (type != NULL && value != NULL) {
            if (key_is_labview_unsupported(key)) {
                /* LabVIEW rejects these types; the empirical sample records that
                 * error and carries a placeholder Null blob. Python still
                 * round-trips locally, so verify our encoder/decoder do too. */
                csm_arg_str_t encoded = {NULL, 0};
                csm_arg_hexstr_result_t decoded;
                TEST_CHECK_MSG(sample->error_status != 0 &&
                                   starts_with(sample->error_source, "SubVI"),
                               "expected recorded LabVIEW error for %s", key);
                TEST_OK(csm_arg_convert_data_to_hexstr(value, type, NULL, 0, &encoded));
                TEST_CHECK(encoded.len > 8 &&
                           memcmp(encoded.data, "<HEXSTR>", 8) == 0);
                TEST_CHECK(!lv_view_eq(csm_arg_str_view_of(encoded.data, encoded.len),
                                       ""));
                memset(&decoded, 0, sizeof(decoded));
                TEST_OK(csm_arg_convert_hexstr_to_data(
                    csm_arg_str_view_of(encoded.data, encoded.len), 1, &decoded));
                TEST_CHECK(decoded.value != NULL &&
                           lv_value_equal(decoded.value, value));
                TEST_CHECK(decoded.type != NULL &&
                           csm_arg_type_code(decoded.type) == csm_arg_type_code(type));
                TEST_CHECK(decoded.type != NULL &&
                           csm_arg_type_name(decoded.type).len ==
                               csm_arg_type_name(type).len &&
                           (csm_arg_type_name(type).len == 0 ||
                            memcmp(csm_arg_type_name(decoded.type).data,
                                   csm_arg_type_name(type).data,
                                   csm_arg_type_name(type).len) == 0));
                csm_arg_hexstr_result_free(&decoded);
                csm_arg_str_free(&encoded);
            } else {
                csm_arg_str_t encoded = {NULL, 0};
                csm_arg_hexstr_result_t decoded_without_type;
                char *expected = make_hexstr_argument(sample->blob_hex);
                TEST_CHECK(sample->error_status == 0);
                TEST_CHECK(expected != NULL);
                if (expected != NULL) {
                    TEST_OK(csm_arg_convert_data_to_hexstr(value, type, NULL, 0, &encoded));
                    TEST_CHECK_MSG(lv_view_eq(
                                       csm_arg_str_view_of(encoded.data, encoded.len),
                                       expected),
                                   "HEXSTR encode mismatch for %s", key);
                    csm_arg_str_free(&encoded);
                    free(expected);
                }
                check_decode_blob(key, sample->blob_hex, type, value);
                memset(&decoded_without_type, 0, sizeof(decoded_without_type));
                {
                    char *argument = make_hexstr_argument(sample->blob_hex);
                    TEST_CHECK(argument != NULL);
                    if (argument != NULL) {
                        TEST_OK(csm_arg_convert_hexstr_to_data(
                            csm_arg_str_view_cstr(argument), 0, &decoded_without_type));
                        TEST_CHECK(decoded_without_type.value != NULL &&
                                   lv_value_equal(decoded_without_type.value, value));
                        TEST_CHECK(decoded_without_type.type == NULL);
                        TEST_CHECK(decoded_without_type.attributes == NULL);
                        csm_arg_hexstr_result_free(&decoded_without_type);
                        free(argument);
                    }
                }
            }
        }
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }
}

static void test_encode_matches_labview_codec_cases(void)
{
    size_t index;
    for (index = 0; index < LV_DATA_TO_HEXSTR_CASE_COUNT; ++index) {
        const lv_data_to_hexstr_case_t *item = &LV_DATA_TO_HEXSTR_CASES[index];
        csm_arg_type_t *base = lv_type(item->type_key);
        csm_arg_type_t *named = base != NULL
                                    ? csm_arg_type_named(base,
                                                         csm_arg_str_view_cstr(item->label))
                                    : NULL;
        csm_arg_value_t *value = lv_value(item->type_key);
        csm_arg_str_t encoded = {NULL, 0};
        csm_arg_hexstr_result_t decoded;
        TEST_CHECK(base != NULL && named != NULL && value != NULL);
        csm_arg_type_release(base);
        if (named != NULL) {
            TEST_CHECK(lv_view_eq(csm_arg_type_name(named), item->label));
        }
        if (named != NULL && value != NULL) {
            TEST_OK(csm_arg_convert_data_to_hexstr(value, named, NULL, 0, &encoded));
            TEST_CHECK_MSG(lv_view_eq(csm_arg_str_view_of(encoded.data, encoded.len),
                                      item->expected),
                           "codec sample mismatch: %s/%s", item->type_key, item->label);
            csm_arg_str_free(&encoded);
            memset(&decoded, 0, sizeof(decoded));
            TEST_OK(csm_arg_convert_hexstr_to_data(csm_arg_str_view_cstr(item->expected),
                                                   0, &decoded));
            TEST_CHECK(decoded.value != NULL && lv_value_equal(decoded.value, value));
            csm_arg_hexstr_result_free(&decoded);
        }
        csm_arg_type_release(named);
        csm_arg_value_release(value);
    }
}

static void test_decode_every_labview_sample(void)
{
    size_t index;
    for (index = 0; index < LV_VARIANT_SAMPLE_COUNT; ++index) {
        const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[index];
        csm_arg_type_t *type = lv_sample_type(sample->key);
        csm_arg_value_t *value = lv_sample_value(sample->key);
        csm_arg_hexstr_result_t result;
        char *argument = make_hexstr_argument(sample->blob_hex);
        TEST_CHECK(type != NULL && value != NULL && argument != NULL);
        if (argument != NULL) {
            memset(&result, 0, sizeof(result));
            TEST_OK(csm_arg_convert_hexstr_to_data(csm_arg_str_view_cstr(argument),
                                                   1, &result));
            TEST_CHECK_MSG(result.value != NULL &&
                               lv_value_equal(result.value, value),
                           "sample %s decoded value", sample->key);
            TEST_CHECK(result.type != NULL && type != NULL &&
                       lv_type_matches_code_and_name(result.type, type));
            TEST_U64_EQ(result.attribute_count, 0);
            csm_arg_hexstr_result_free(&result);
            free(argument);
        }
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }
}

static void test_marker_and_error_paths(void)
{
    csm_arg_type_t *i32 = lv_type("i32");
    csm_arg_value_t *one = csm_arg_value_int(1);
    csm_arg_str_t encoded = {NULL, 0};
    csm_arg_str_t marker = {NULL, 0};
    csm_arg_str_view_t body;
    csm_arg_hexstr_result_t result;
    const char *argument =
        "<HEXSTR>26008000000000010005000300000100000000000100000000";
    csm_arg_str_view_t argument_view = csm_arg_str_view_cstr(argument);

    TEST_OK(csm_arg_convert_data_to_hexstr(one, i32, NULL, 0, &encoded));
    TEST_OK(csm_arg_argument_type(csm_arg_str_view_of(encoded.data, encoded.len),
                                  &marker));
    TEST_STR_EQ(csm_arg_str_view_of(marker.data, marker.len), "HEXSTR");
    csm_arg_str_free(&marker);
    csm_arg_str_free(&encoded);

    TEST_OK(csm_arg_split_argument_type(argument_view, &marker, &body));
    TEST_STR_EQ(csm_arg_str_view_of(marker.data, marker.len), "HEXSTR");
    TEST_STR_EQ(body, "26008000000000010005000300000100000000000100000000");
    csm_arg_str_free(&marker);

    /* With marker and without marker both decode. */
    memset(&result, 0, sizeof(result));
    TEST_OK(csm_arg_convert_hexstr_to_data(argument_view, 0, &result));
    TEST_CHECK(result.value != NULL && lv_value_equal(result.value, one));
    csm_arg_hexstr_result_free(&result);

    memset(&result, 0, sizeof(result));
    TEST_OK(csm_arg_convert_hexstr_to_data(csm_arg_str_view_cstr(argument + 8), 0, &result));
    TEST_CHECK(result.value != NULL && lv_value_equal(result.value, one));
    csm_arg_hexstr_result_free(&result);

    /* Lowercase hex digits are accepted when decoding. */
    memset(&result, 0, sizeof(result));
    TEST_OK(csm_arg_convert_hexstr_to_data(
        csm_arg_str_view_cstr("<hexstr>26008000000000010005000300000100000000000100000000"),
        0, &result));
    TEST_CHECK(result.value != NULL && lv_value_equal(result.value, one));
    csm_arg_hexstr_result_free(&result);

    memset(&result, 0, sizeof(result));
    TEST_FORMAT_ERROR(csm_arg_convert_hexstr_to_data(csm_arg_str_view_cstr("<HEXSTR>ZZZZ"),
                                                     0, &result));
    csm_arg_hexstr_result_free(&result);

    memset(&result, 0, sizeof(result));
    TEST_FORMAT_ERROR(csm_arg_convert_hexstr_to_data(csm_arg_str_view_cstr("<HEXSTR>"),
                                                     0, &result));
    csm_arg_hexstr_result_free(&result);

    memset(&result, 0, sizeof(result));
    TEST_FORMAT_ERROR(csm_arg_convert_hexstr_to_data(
        csm_arg_str_view_cstr("<HEXSTR>0011223344"), 0, &result));
    csm_arg_hexstr_result_free(&result);

    memset(&result, 0, sizeof(result));
    TEST_FORMAT_ERROR(csm_arg_convert_hexstr_to_data(
        csm_arg_str_view_cstr("<SafeStr>2600800026008000260080002600800026008000"),
        0, &result));
    csm_arg_hexstr_result_free(&result);

    csm_arg_value_release(one);
    csm_arg_type_release(i32);
}

static void test_null_empty_view_is_rejected(void)
{
    csm_arg_hexstr_result_t result;

    memset(&result, 0, sizeof(result));
    TEST_FORMAT_ERROR(csm_arg_convert_hexstr_to_data(
        csm_arg_str_view_of(NULL, 0), 0, &result));
    csm_arg_hexstr_result_free(&result);
}

static void test_waveform_round_trip(void)
{
    static const double y[] = {1.0, 2.0};
    csm_arg_bytes_view_t empty = csm_arg_empty_variant_blob();
    csm_arg_type_t *waveform_type = lv_type("waveform");
    csm_arg_value_t *original = lv_make_waveform(10, 0, 0.5, y, 2,
                                                 1, -5, "bad", empty.data, empty.len);
    csm_arg_str_t encoded = {NULL, 0};
    csm_arg_hexstr_result_t decoded;
    const csm_arg_waveform_t *waveform;
    TEST_CHECK(waveform_type != NULL && original != NULL);
    TEST_OK(csm_arg_convert_data_to_hexstr(original, waveform_type, NULL, 0, &encoded));
    memset(&decoded, 0, sizeof(decoded));
    TEST_OK(csm_arg_convert_hexstr_to_data(csm_arg_str_view_of(encoded.data, encoded.len),
                                           0, &decoded));
    TEST_CHECK(decoded.value != NULL &&
               csm_arg_value_kind(decoded.value) == CSM_ARG_VALUE_WAVEFORM);
    if (decoded.value != NULL) {
        TEST_CHECK(lv_value_equal(decoded.value, original));
        waveform = csm_arg_value_waveform_get(decoded.value);
        TEST_CHECK(waveform != NULL);
        if (waveform != NULL) {
            TEST_U64_EQ((uint64_t)waveform->t0.seconds, 10);
            TEST_DOUBLE_EQ(waveform->dt, 0.5);
            TEST_U64_EQ(csm_arg_value_array_count(waveform->samples), 2);
            TEST_INT_EQ(waveform->error.status, 1);
            TEST_INT_EQ(waveform->error.code, -5);
            TEST_STR_EQ(csm_arg_str_view_of(waveform->error.source.data,
                                            waveform->error.source.len), "bad");
        }
    }
    csm_arg_hexstr_result_free(&decoded);
    csm_arg_str_free(&encoded);
    csm_arg_value_release(original);
    csm_arg_type_release(waveform_type);
}

static void test_attributes_round_trip(void)
{
    csm_arg_type_t *type = lv_type("i32");
    csm_arg_value_t *value = csm_arg_value_int(1);
    csm_arg_value_t *attribute_value = csm_arg_value_int(7);
    csm_arg_bytes_t attribute_blob = {NULL, 0};
    csm_arg_variant_attribute_view_t attribute;
    csm_arg_str_t encoded = {NULL, 0};
    csm_arg_hexstr_result_t decoded;

    TEST_OK(csm_arg_build_blob(attribute_value, type, NULL, 0, &attribute_blob));
    csm_arg_value_release(attribute_value);
    attribute.name = csm_arg_str_view_cstr("at");
    attribute.blob.data = attribute_blob.data;
    attribute.blob.len = attribute_blob.len;

    TEST_OK(csm_arg_convert_data_to_hexstr(value, type, &attribute, 1, &encoded));
    memset(&decoded, 0, sizeof(decoded));
    TEST_OK(csm_arg_convert_hexstr_to_data(csm_arg_str_view_of(encoded.data, encoded.len),
                                           1, &decoded));
    TEST_CHECK(decoded.value != NULL && lv_value_equal(decoded.value, value));
    TEST_CHECK(decoded.type != NULL &&
               csm_arg_type_code(decoded.type) == CSM_ARG_TYPE_I32);
    TEST_U64_EQ(decoded.attribute_count, 1);
    if (decoded.attribute_count == 1 && decoded.attributes != NULL) {
        csm_arg_str_view_t name = csm_arg_str_view_of(decoded.attributes[0].name.data,
                                                       decoded.attributes[0].name.len);
        TEST_STR_EQ(name, "at");
        TEST_CHECK(decoded.attributes[0].value != NULL &&
                   csm_arg_value_kind(decoded.attributes[0].value) == CSM_ARG_VALUE_INT &&
                   csm_arg_value_int64(decoded.attributes[0].value) == 7);
        TEST_CHECK(decoded.attributes[0].type != NULL &&
                   csm_arg_type_code(decoded.attributes[0].type) == CSM_ARG_TYPE_I32);
    }
    csm_arg_hexstr_result_free(&decoded);

    /* with_type == 0 drops the attributes but still decodes the value. */
    memset(&decoded, 0, sizeof(decoded));
    TEST_OK(csm_arg_convert_hexstr_to_data(csm_arg_str_view_of(encoded.data, encoded.len),
                                           0, &decoded));
    TEST_CHECK(decoded.value != NULL && lv_value_equal(decoded.value, value));
    TEST_CHECK(decoded.type == NULL && decoded.attributes == NULL);
    TEST_U64_EQ(decoded.attribute_count, 0);
    csm_arg_hexstr_result_free(&decoded);

    csm_arg_str_free(&encoded);
    csm_arg_bytes_free(&attribute_blob);
    csm_arg_value_release(value);
    csm_arg_type_release(type);
}

static void test_unsupported_types_still_round_trip_locally(void)
{
    struct {
        const char *key;
        const char *expected;
    } cases[] = {
        {"refnum",
         "<HEXSTR>260080000000000100040070000100000000000300000000"},
        {"enum_u64",
         "<HEXSTR>260080000000000100130018000205616C7068610462657461"
         "000000010000000000000000000100000000"}
    };
    size_t index;
    for (index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        csm_arg_type_t *type = lv_type(cases[index].key);
        csm_arg_value_t *value = lv_value(cases[index].key);
        csm_arg_str_t encoded = {NULL, 0};
        csm_arg_hexstr_result_t decoded;
        TEST_CHECK(type != NULL && value != NULL);
        TEST_OK(csm_arg_convert_data_to_hexstr(value, type, NULL, 0, &encoded));
        TEST_CHECK_MSG(lv_view_eq(csm_arg_str_view_of(encoded.data, encoded.len),
                                  cases[index].expected),
                       "local encoding differs from Python for %s", cases[index].key);
        memset(&decoded, 0, sizeof(decoded));
        TEST_OK(csm_arg_convert_hexstr_to_data(csm_arg_str_view_of(encoded.data, encoded.len),
                                               1, &decoded));
        TEST_CHECK(decoded.value != NULL && lv_value_equal(decoded.value, value));
        TEST_CHECK(decoded.type != NULL &&
                   csm_arg_type_code(decoded.type) == csm_arg_type_code(type));
        csm_arg_hexstr_result_free(&decoded);
        csm_arg_str_free(&encoded);
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }
}

static void test_unsupported_types_rejected(void)
{
    static const uint8_t codes[] = {0x0B, 0x0E, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E};
    size_t index;
    csm_arg_value_t *value = csm_arg_value_float(1.5);
    for (index = 0; index < sizeof(codes) / sizeof(codes[0]); ++index) {
        csm_arg_type_t *type = csm_arg_type_numeric(codes[index]);
        csm_arg_str_t encoded = {NULL, 0};
        csm_arg_bytes_t blob = {NULL, 0};
        TEST_CHECK_MSG(type != NULL, "numeric type 0x%02X", codes[index]);
        if (type != NULL) {
            TEST_FORMAT_ERROR(csm_arg_convert_data_to_hexstr(value, type, NULL, 0, &encoded));
            csm_arg_str_free(&encoded);
            TEST_FORMAT_ERROR(csm_arg_build_blob(value, type, NULL, 0, &blob));
            csm_arg_bytes_free(&blob);
        }
        csm_arg_type_release(type);
    }
    csm_arg_value_release(value);
}

int main(void)
{
    test_samples_cover_every_type_in_the_table();
    test_encode_matches_labview_for_every_type();
    test_decode_matches_labview_for_every_type();
    test_encode_matches_labview_codec_cases();
    test_decode_every_labview_sample();
    test_marker_and_error_paths();
    test_null_empty_view_is_rejected();
    test_waveform_round_trip();
    test_attributes_round_trip();
    test_unsupported_types_still_round_trip_locally();
    test_unsupported_types_rejected();
    return TEST_SUMMARY();
}
