#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "test_util.h"
#include "labview_case_builders.h"

#include "samples/errstr_samples.h"
#include "samples/safestr_samples.h"
#include "samples/type_cases.h"
#include "samples/variant_samples.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#include <stdlib.h>
#endif

/* ---- Small helpers ---- */

static csm_arg_str_view_t view_of_str(const csm_arg_str_t *str)
{
    return csm_arg_str_view_of(str->data, str->len);
}

static int starts_with_text(const char *text, const char *prefix)
{
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

static int starts_with_ci(const char *text, const char *prefix)
{
    size_t length = strlen(prefix);
    size_t index;
    for (index = 0; index < length; ++index) {
        int left = (unsigned char)text[index];
        int right = (unsigned char)prefix[index];
        if (left >= 'a' && left <= 'z') {
            left -= 'a' - 'A';
        }
        if (right >= 'a' && right <= 'z') {
            right -= 'a' - 'A';
        }
        if (left != right) {
            return 0;
        }
    }
    return 1;
}

static const lv_api_string_encode_sample_t *find_api_encode(const char *key)
{
    size_t index;
    for (index = 0; index < LV_API_ENCODE_COUNT; ++index) {
        if (strcmp(LV_API_ENCODE[index].key, key) == 0) {
            return &LV_API_ENCODE[index];
        }
    }
    return NULL;
}

static const lv_api_string_blob_sample_t *find_api_blob(
    const lv_api_string_blob_sample_t *table, size_t count, const char *key)
{
    size_t index;
    for (index = 0; index < count; ++index) {
        if (strcmp(table[index].key, key) == 0) {
            return &table[index];
        }
    }
    return NULL;
}

static const lv_api_case_t *find_api_case(const char *key)
{
    size_t index;
    for (index = 0; index < LV_API_CASE_COUNT; ++index) {
        if (strcmp(LV_API_CASES[index].key, key) == 0) {
            return &LV_API_CASES[index];
        }
    }
    return NULL;
}

static int has_divergence(const lv_divergence_t *table, size_t count, const char *key)
{
    size_t index;
    for (index = 0; index < count; ++index) {
        if (strcmp(table[index].key, key) == 0) {
            return 1;
        }
    }
    return 0;
}

static int has_key(const char *const *keys, size_t count, const char *key)
{
    size_t index;
    for (index = 0; index < count; ++index) {
        if (strcmp(keys[index], key) == 0) {
            return 1;
        }
    }
    return 0;
}

static char *concat_hexstr(const char *hex)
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

/* ---- Variant samples ---- */

static void test_variant_interop_samples(void)
{
    size_t index;
    for (index = 0; index < LV_VARIANT_SAMPLE_COUNT; ++index) {
        const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[index];
        csm_arg_type_t *type = lv_sample_type(sample->key);
        csm_arg_value_t *value = lv_sample_value(sample->key);
        csm_arg_bytes_t blob = {NULL, 0};
        csm_arg_bytes_t td = {NULL, 0};
        csm_arg_bytes_t data = {NULL, 0};
        uint8_t raw[2048];
        size_t raw_len = lv_hex_decode(sample->blob_hex, raw, sizeof(raw));
        csm_arg_parsed_variant_t parsed;
        csm_arg_value_t *decoded = NULL;
        csm_arg_type_t *decoded_type = NULL;
        csm_arg_decoded_attribute_t *attributes = NULL;
        size_t attribute_count = 0;
        size_t blob_size = 0;

        TEST_CHECK_MSG(type != NULL && value != NULL, "sample %s build", sample->key);
        TEST_CHECK(raw_len != SIZE_MAX);
        if (type == NULL || value == NULL || raw_len == SIZE_MAX) {
            csm_arg_value_release(value);
            csm_arg_type_release(type);
            continue;
        }
        TEST_OK(csm_arg_build_blob(value, type, NULL, 0, &blob));
        TEST_BYTES_HEX_EQ(blob.data, blob.len, sample->blob_hex);
        TEST_OK(csm_arg_build_td(type, &td));
        TEST_BYTES_HEX_EQ(td.data, td.len, sample->td_hex);
        TEST_OK(csm_arg_encode_data(type, value, &data));
        TEST_BYTES_HEX_EQ(data.data, data.len, sample->data_hex);

        memset(&parsed, 0, sizeof(parsed));
        TEST_OK(csm_arg_parse_blob(raw, raw_len, 0, &parsed));
        TEST_BYTES_HEX_EQ(parsed.data.data, parsed.data.len, sample->data_hex);
        TEST_U64_EQ(parsed.size, raw_len);
        csm_arg_parsed_variant_free(&parsed);

        TEST_OK(csm_arg_blob_size(raw, raw_len, 0, &blob_size));
        TEST_U64_EQ(blob_size, raw_len);

        TEST_OK(csm_arg_decode_blob(raw, raw_len, 0, &decoded, &decoded_type,
                                    &attributes, &attribute_count));
        TEST_CHECK_MSG(decoded != NULL && lv_value_equal(decoded, value),
                       "sample %s decoded value", sample->key);
        TEST_CHECK_MSG(decoded_type != NULL &&
                           lv_type_matches_code_and_name(decoded_type, type),
                       "sample %s decoded type", sample->key);
        TEST_U64_EQ(attribute_count, 0);
        if (decoded != NULL && decoded_type != NULL) {
            csm_arg_bytes_t rebuilt = {NULL, 0};
            TEST_OK(csm_arg_build_blob(decoded, decoded_type, NULL, 0, &rebuilt));
            TEST_BYTES_HEX_EQ(rebuilt.data, rebuilt.len, sample->blob_hex);
            csm_arg_bytes_free(&rebuilt);
        }
        if (decoded != NULL) {
            csm_arg_value_release(decoded);
        }
        if (decoded_type != NULL) {
            csm_arg_type_release(decoded_type);
        }
        if (attributes != NULL) {
            csm_arg_decoded_attributes_free(attributes, attribute_count);
        }
        csm_arg_bytes_free(&data);
        csm_arg_bytes_free(&td);
        csm_arg_bytes_free(&blob);
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }
}

/* ---- SAFESTR samples ---- */

static void test_safestr_interop_samples(void)
{
    size_t index;
    for (index = 0; index < LV_SAFESTR_MAKE_CASE_COUNT; ++index) {
        const lv_safestr_make_case_t *item = &LV_SAFESTR_MAKE_CASES[index];
        csm_arg_str_t out = {NULL, 0};
        TEST_OK(csm_arg_make_string_arguments_safe(csm_arg_str_view_cstr(item->text),
                                                   item->ignore, &out));
        TEST_CHECK_MSG(lv_view_eq(view_of_str(&out), item->expected),
                       "make safe mismatch for \"%s\" ignore=%d", item->text,
                       item->ignore);
        csm_arg_str_free(&out);
    }
    for (index = 0; index < LV_SAFESTR_REVERT_CASE_COUNT; ++index) {
        const lv_safestr_revert_case_t *item = &LV_SAFESTR_REVERT_CASES[index];
        csm_arg_str_t out = {NULL, 0};
        TEST_OK(csm_arg_revert_arguments_safe_string(csm_arg_str_view_cstr(item->text),
                                                     item->force, &out));
        TEST_CHECK_MSG(lv_view_eq(view_of_str(&out), item->expected),
                       "revert mismatch for \"%s\" force=%d", item->text,
                       item->force);
        csm_arg_str_free(&out);
    }
    for (index = 0; index < LV_SAFESTR_REVERT_BYTES_COUNT; ++index) {
        const lv_safestr_revert_bytes_case_t *item = &LV_SAFESTR_REVERT_BYTES[index];
        csm_arg_str_t out = {NULL, 0};
        TEST_OK(csm_arg_revert_arguments_safe_string(csm_arg_str_view_cstr(item->text),
                                                     0, &out));
        TEST_CHECK_MSG(lv_view_eq(view_of_str(&out), item->expected),
                       "revert bytes mismatch for \"%s\"", item->text);
        csm_arg_str_free(&out);
    }
    for (index = 0; index < LV_SAFESTR_ROUNDTRIP_COUNT; ++index) {
        const lv_safestr_roundtrip_case_t *item = &LV_SAFESTR_ROUNDTRIP[index];
        csm_arg_str_t written = {NULL, 0};
        csm_arg_str_t origin = {NULL, 0};
        TEST_OK(csm_arg_make_string_arguments_safe(csm_arg_str_view_cstr(item->text),
                                                   item->ignore, &written));
        TEST_CHECK_MSG(lv_view_eq(view_of_str(&written), item->written),
                       "safe mismatch for \"%s\"", item->text);
        TEST_OK(csm_arg_revert_arguments_safe_string(view_of_str(&written), 1, &origin));
        TEST_CHECK_MSG(lv_view_eq(view_of_str(&origin), item->origin),
                       "origin mismatch for \"%s\"", item->text);
        if (!starts_with_ci(item->text, "<SAFESTR>")) {
            TEST_CHECK_MSG(lv_view_eq(view_of_str(&origin), item->text),
                           "origin should equal input for \"%s\"", item->text);
        }
        csm_arg_str_free(&origin);
        csm_arg_str_free(&written);
    }
    for (index = 0; index < LV_ARGUMENT_TYPE_COUNT; ++index) {
        const lv_argument_type_case_t *item = &LV_ARGUMENT_TYPES[index];
        csm_arg_str_t marker = {NULL, 0};
        TEST_OK(csm_arg_argument_type(csm_arg_str_view_cstr(item->argument), &marker));
        TEST_CHECK_MSG(lv_view_eq(view_of_str(&marker), item->expected),
                       "argument type mismatch for \"%s\"", item->argument);
        csm_arg_str_free(&marker);
    }
}

/* ---- ERRSTR samples ---- */

static void test_errstr_interop_samples(void)
{
    size_t index;
    for (index = 0; index < LV_ERROR_TO_ARGUMENT_COUNT; ++index) {
        const lv_error_to_argument_case_t *item = &LV_ERROR_TO_ARGUMENT[index];
        csm_arg_str_t out = {NULL, 0};
        TEST_OK(csm_arg_convert_error_to_argument(item->status, item->code,
                                                  csm_arg_str_view_cstr(item->source),
                                                  &out));
        TEST_CHECK_MSG(lv_view_eq(view_of_str(&out), item->expected),
                       "error->argument mismatch for (%d,%lld,\"%s\")",
                       item->status, (long long)item->code, item->source);
        csm_arg_str_free(&out);
    }
    for (index = 0; index < LV_ARGUMENT_TO_ERROR_COUNT; ++index) {
        const lv_argument_to_error_case_t *item = &LV_ARGUMENT_TO_ERROR[index];
        csm_arg_error_t error;
        memset(&error, 0, sizeof(error));
        TEST_OK(csm_arg_convert_argument_to_error(csm_arg_str_view_cstr(item->argument),
                                                  &error));
        TEST_CHECK_MSG((error.status != 0) == (item->status != 0) &&
                           error.code == item->code &&
                           lv_view_eq(csm_arg_str_view_of(error.source.data,
                                                          error.source.len),
                                      item->source),
                       "argument->error mismatch for \"%s\"", item->argument);
        csm_arg_error_free(&error);
    }
    for (index = 0; index < LV_ARGUMENT_TO_ERROR_BYTES_COUNT; ++index) {
        const lv_argument_to_error_case_t *item = &LV_ARGUMENT_TO_ERROR_BYTES[index];
        csm_arg_error_t error;
        memset(&error, 0, sizeof(error));
        TEST_OK(csm_arg_convert_argument_to_error(csm_arg_str_view_cstr(item->argument),
                                                  &error));
        TEST_CHECK_MSG((error.status != 0) == (item->status != 0) &&
                           error.code == item->code &&
                           lv_view_eq(csm_arg_str_view_of(error.source.data,
                                                          error.source.len),
                                      item->source),
                       "argument->error bytes mismatch for \"%s\"", item->argument);
        csm_arg_error_free(&error);
    }
    for (index = 0; index < LV_ARGUMENT_ERROR_ROUNDTRIP_COUNT; ++index) {
        const lv_argument_error_roundtrip_case_t *item = &LV_ARGUMENT_ERROR_ROUNDTRIP[index];
        csm_arg_str_t written = {NULL, 0};
        csm_arg_error_t decoded;
        memset(&decoded, 0, sizeof(decoded));
        TEST_OK(csm_arg_convert_error_to_argument(item->status, (int64_t)item->code,
                                                  csm_arg_str_view_cstr(item->source),
                                                  &written));
        TEST_CHECK_MSG(lv_view_eq(view_of_str(&written), item->written),
                       "error argument mismatch for (%d,%d,\"%s\")",
                       item->status, item->code, item->source);
        TEST_OK(csm_arg_convert_argument_to_error(view_of_str(&written), &decoded));
        TEST_CHECK_MSG((decoded.status != 0) == (item->decoded_status != 0) &&
                           decoded.code == item->decoded_code &&
                           lv_view_eq(csm_arg_str_view_of(decoded.source.data,
                                                          decoded.source.len),
                                      item->decoded_source),
                       "error decode mismatch for \"%s\"", item->written);
        if (item->code != 0) {
            TEST_CHECK_MSG((decoded.status != 0) == (item->status != 0) &&
                               decoded.code == item->code &&
                               lv_view_eq(csm_arg_str_view_of(decoded.source.data,
                                                              decoded.source.len),
                                          item->source),
                           "round trip mismatch for \"%s\"", item->written);
        }
        csm_arg_error_free(&decoded);
        csm_arg_str_free(&written);
    }
}

static void test_errorstr_extra_rules(void)
{
    static const int64_t out_of_range[] = {-2147483649LL, 2147483648LL, (int64_t)1 << 40};
    static const char *const sources[] = {"  lead", "\nlead", "\ttab", "tail  ", ""};
    static const char *const trimmed[] = {"lead", "lead", "tab", "tail", ""};
    size_t index;

    for (index = 0; index < sizeof(out_of_range) / sizeof(out_of_range[0]); ++index) {
        csm_arg_str_t out = {NULL, 0};
        TEST_FORMAT_ERROR(csm_arg_convert_error_to_argument(
            1, out_of_range[index], csm_arg_str_view_cstr("x"), &out));
        csm_arg_str_free(&out);
    }
    for (index = 0; index < sizeof(sources) / sizeof(sources[0]); ++index) {
        csm_arg_str_t encoded = {NULL, 0};
        csm_arg_error_t decoded;
        memset(&decoded, 0, sizeof(decoded));
        TEST_OK(csm_arg_convert_error_to_argument(1, -11,
                                                  csm_arg_str_view_cstr(sources[index]),
                                                  &encoded));
        TEST_OK(csm_arg_convert_argument_to_error(view_of_str(&encoded), &decoded));
        TEST_CHECK((decoded.status != 0) && decoded.code == -11 &&
                   lv_view_eq(csm_arg_str_view_of(decoded.source.data,
                                                  decoded.source.len),
                              trimmed[index]));
        csm_arg_error_free(&decoded);
        csm_arg_str_free(&encoded);
    }
    {
        csm_arg_str_t encoded = {NULL, 0};
        TEST_OK(csm_arg_convert_error_to_argument(1, 1, csm_arg_str_view_cstr("  pad  "),
                                                  &encoded));
        TEST_CHECK(lv_view_eq(view_of_str(&encoded), "<ErrStr>[Error: 1]  pad  "));
        csm_arg_str_free(&encoded);
    }
}

/* ---- HEXSTR samples ---- */

static void check_hexstr_local_round_trip(const char *key, const csm_arg_type_t *type,
                                          const csm_arg_value_t *value)
{
    csm_arg_str_t encoded = {NULL, 0};
    csm_arg_hexstr_result_t decoded;
    TEST_OK(csm_arg_convert_data_to_hexstr(value, type, NULL, 0, &encoded));
    TEST_CHECK_MSG(encoded.len >= 8 &&
                       memcmp(encoded.data, "<HEXSTR>", 8) == 0,
                   "HEXSTR marker missing for %s", key);
    memset(&decoded, 0, sizeof(decoded));
    TEST_OK(csm_arg_convert_hexstr_to_data(view_of_str(&encoded), 1, &decoded));
    TEST_CHECK_MSG(decoded.value != NULL && lv_value_equal(decoded.value, value),
                   "local HEXSTR round trip value mismatch for %s", key);
    TEST_CHECK_MSG(decoded.type != NULL && csm_arg_type_equal(decoded.type, type),
                   "local HEXSTR round trip type mismatch for %s", key);
    TEST_U64_EQ(decoded.attribute_count, 0);
    csm_arg_hexstr_result_free(&decoded);
    csm_arg_str_free(&encoded);
}

static void test_hexstr_interop_samples(void)
{
    size_t index;
    TEST_U64_EQ(LV_HEXSTR_ENCODE_COUNT, LV_TYPE_CASE_EXPRESSIBLE_COUNT);
    TEST_U64_EQ(LV_HEXSTR_DECODE_COUNT, LV_TYPE_CASE_COUNT);

    /* LabVIEW produced HEXSTR -> our decoder. */
    for (index = 0; index < LV_HEXSTR_ENCODE_COUNT; ++index) {
        const lv_hexstr_encode_sample_t *sample = &LV_HEXSTR_ENCODE[index];
        csm_arg_type_t *type = lv_type(sample->key);
        csm_arg_value_t *value = lv_value(sample->key);
        TEST_CHECK_MSG(type != NULL && value != NULL, "encode sample %s", sample->key);
        if (type != NULL && value != NULL) {
            if (strcmp(sample->key, "enum_u64") == 0) {
                /* LabVIEW's variant does not support uint64 enums; its sample
                 * degenerates to U64. This library keeps the enum. */
                check_hexstr_local_round_trip(sample->key, type, value);
            } else {
                csm_arg_str_t encoded = {NULL, 0};
                TEST_OK(csm_arg_convert_data_to_hexstr(value, type, NULL, 0, &encoded));
                TEST_CHECK_MSG(lv_view_eq(view_of_str(&encoded), sample->encoded),
                               "HEXSTR encode mismatch for %s", sample->key);
                csm_arg_str_free(&encoded);
                {
                    csm_arg_hexstr_result_t decoded;
                    memset(&decoded, 0, sizeof(decoded));
                    TEST_OK(csm_arg_convert_hexstr_to_data(
                        csm_arg_str_view_cstr(sample->encoded), 1, &decoded));
                    TEST_CHECK_MSG(decoded.value != NULL &&
                                       lv_value_equal(decoded.value, value),
                                   "HEXSTR decode mismatch for %s", sample->key);
                    TEST_CHECK_MSG(decoded.type != NULL &&
                                       lv_type_matches_code_and_name(decoded.type, type),
                                   "HEXSTR decode type mismatch for %s", sample->key);
                    csm_arg_hexstr_result_free(&decoded);
                }
            }
        }
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }

    /* Our encoder -> LabVIEW decode samples. */
    for (index = 0; index < LV_HEXSTR_DECODE_COUNT; ++index) {
        const lv_hexstr_decode_sample_t *sample = &LV_HEXSTR_DECODE[index];
        csm_arg_type_t *type = lv_type(sample->key);
        csm_arg_value_t *value = lv_value(sample->key);
        TEST_CHECK_MSG(type != NULL && value != NULL, "decode sample %s", sample->key);
        if (type != NULL && value != NULL) {
            if (strcmp(sample->key, "refnum") == 0 ||
                strcmp(sample->key, "enum_u64") == 0) {
                TEST_CHECK_MSG(sample->error_status != 0 &&
                                   starts_with_text(sample->error_source, "SubVI"),
                               "expected LabVIEW SubVI error for %s", sample->key);
                check_hexstr_local_round_trip(sample->key, type, value);
            } else {
                csm_arg_str_t encoded = {NULL, 0};
                char *expected = concat_hexstr(sample->blob_hex);
                TEST_CHECK_MSG(sample->error_status == 0, "unexpected sample error for %s",
                               sample->key);
                TEST_CHECK(expected != NULL);
                TEST_OK(csm_arg_convert_data_to_hexstr(value, type, NULL, 0, &encoded));
                if (expected != NULL) {
                    TEST_CHECK_MSG(lv_view_eq(view_of_str(&encoded), expected),
                                   "HEXSTR decode sample encode mismatch for %s",
                                   sample->key);
                    free(expected);
                }
                csm_arg_str_free(&encoded);
                {
                    csm_arg_hexstr_result_t decoded;
                    char *argument = concat_hexstr(sample->blob_hex);
                    TEST_CHECK(argument != NULL);
                    if (argument != NULL) {
                        memset(&decoded, 0, sizeof(decoded));
                        TEST_OK(csm_arg_convert_hexstr_to_data(
                            csm_arg_str_view_cstr(argument), 1, &decoded));
                        TEST_CHECK_MSG(decoded.value != NULL &&
                                           lv_value_equal(decoded.value, value),
                                       "HEXSTR decode sample value mismatch for %s",
                                       sample->key);
                        TEST_CHECK_MSG(decoded.type != NULL &&
                                           lv_type_matches_code_and_name(decoded.type, type),
                                       "HEXSTR decode sample type mismatch for %s",
                                       sample->key);
                        csm_arg_hexstr_result_free(&decoded);
                        free(argument);
                    }
                }
            }
        }
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }

    /* CSM - Convert Data to HexStr codec samples (named types). */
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
        if (named != NULL && value != NULL) {
            TEST_OK(csm_arg_convert_data_to_hexstr(value, named, NULL, 0, &encoded));
            TEST_CHECK_MSG(lv_view_eq(view_of_str(&encoded), item->expected),
                           "codec HEXSTR mismatch for %s", item->label);
            memset(&decoded, 0, sizeof(decoded));
            TEST_OK(csm_arg_convert_hexstr_to_data(csm_arg_str_view_cstr(item->expected),
                                                   0, &decoded));
            TEST_CHECK(decoded.value != NULL && lv_value_equal(decoded.value, value));
            csm_arg_hexstr_result_free(&decoded);
            csm_arg_str_free(&encoded);
        }
        csm_arg_type_release(named);
        csm_arg_value_release(value);
    }

    /* All 24 LabVIEW variant samples decoded through HEXSTR. */
    for (index = 0; index < LV_VARIANT_SAMPLE_COUNT; ++index) {
        const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[index];
        csm_arg_type_t *type = lv_sample_type(sample->key);
        csm_arg_value_t *value = lv_sample_value(sample->key);
        char *argument = concat_hexstr(sample->blob_hex);
        csm_arg_hexstr_result_t result;
        TEST_CHECK(type != NULL && value != NULL && argument != NULL);
        if (argument != NULL) {
            memset(&result, 0, sizeof(result));
            TEST_OK(csm_arg_convert_hexstr_to_data(csm_arg_str_view_cstr(argument),
                                                   1, &result));
            TEST_CHECK_MSG(result.value != NULL &&
                               lv_value_equal(result.value, value),
                           "variant sample HEXSTR value mismatch for %s", sample->key);
            TEST_CHECK_MSG(result.type != NULL && type != NULL &&
                               lv_type_matches_code_and_name(result.type, type),
                           "variant sample HEXSTR type mismatch for %s", sample->key);
            TEST_U64_EQ(result.attribute_count, 0);
            csm_arg_hexstr_result_free(&result);
            free(argument);
        }
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }
}

/* ---- API String samples ---- */

static const lv_api_string_blob_sample_t *find_api_formats(const char *key)
{
    return find_api_blob(LV_API_FORMATS, LV_API_FORMATS_COUNT, key);
}

static const lv_api_string_blob_sample_t *find_api_roundtrip(const char *key)
{
    return find_api_blob(LV_API_ROUNDTRIP, LV_API_ROUNDTRIP_COUNT, key);
}

/* Unwraps a LabVIEW value: timestamps stay timestamps; bytes are decoded as a
 * nested variant blob; arrays/clusters are unwrapped recursively. */
static csm_arg_value_t *lv_unwrap_value(const csm_arg_value_t *value)
{
    csm_arg_value_kind_t kind;
    if (value == NULL) {
        return NULL;
    }
    kind = csm_arg_value_kind(value);
    if (kind == CSM_ARG_VALUE_BYTES) {
        csm_arg_bytes_view_t bytes = csm_arg_value_bytes_get(value);
        csm_arg_value_t *inner = NULL;
        csm_arg_type_t *inner_type = NULL;
        csm_arg_decoded_attribute_t *attributes = NULL;
        size_t attribute_count = 0;
        csm_arg_value_t *unwrapped = NULL;
        csm_arg_status_t status = csm_arg_decode_blob(bytes.data, bytes.len, 0,
                                                      &inner, &inner_type,
                                                      &attributes, &attribute_count);
        if (status == CSM_ARG_OK) {
            unwrapped = lv_unwrap_value(inner);
        }
        if (inner != NULL) {
            csm_arg_value_release(inner);
        }
        if (inner_type != NULL) {
            csm_arg_type_release(inner_type);
        }
        if (attributes != NULL) {
            csm_arg_decoded_attributes_free(attributes, attribute_count);
        }
        return unwrapped;
    }
    if (kind == CSM_ARG_VALUE_ARRAY) {
        size_t count = csm_arg_value_array_count(value);
        size_t index;
        csm_arg_value_t *array = csm_arg_value_array();
        if (array == NULL) {
            return NULL;
        }
        for (index = 0; index < count; ++index) {
            csm_arg_value_t *child = lv_unwrap_value(csm_arg_value_array_at(value, index));
            csm_arg_status_t status;
            if (child == NULL) {
                csm_arg_value_release(array);
                return NULL;
            }
            status = csm_arg_value_array_append(array, child);
            csm_arg_value_release(child);
            if (status != CSM_ARG_OK) {
                csm_arg_value_release(array);
                return NULL;
            }
        }
        return array;
    }
    if (kind == CSM_ARG_VALUE_CLUSTER) {
        size_t count = csm_arg_value_cluster_count(value);
        size_t index;
        csm_arg_value_t *cluster = csm_arg_value_cluster();
        if (cluster == NULL) {
            return NULL;
        }
        for (index = 0; index < count; ++index) {
            csm_arg_str_view_t name = csm_arg_value_cluster_field_name(value, index);
            csm_arg_value_t *child = lv_unwrap_value(csm_arg_value_cluster_at(value, index));
            csm_arg_status_t status;
            if (child == NULL) {
                csm_arg_value_release(cluster);
                return NULL;
            }
            status = csm_arg_value_cluster_append(cluster, name, child);
            csm_arg_value_release(child);
            if (status != CSM_ARG_OK) {
                csm_arg_value_release(cluster);
                return NULL;
            }
        }
        return cluster;
    }
    return csm_arg_value_copy(value);
}

static int value_is_sequence(const csm_arg_value_t *value)
{
    csm_arg_value_kind_t kind = csm_arg_value_kind(value);
    return kind == CSM_ARG_VALUE_ARRAY || kind == CSM_ARG_VALUE_CLUSTER;
}

static size_t sequence_count(const csm_arg_value_t *value)
{
    return csm_arg_value_kind(value) == CSM_ARG_VALUE_ARRAY
               ? csm_arg_value_array_count(value)
               : csm_arg_value_cluster_count(value);
}

static const csm_arg_value_t *sequence_at(const csm_arg_value_t *value, size_t index)
{
    return csm_arg_value_kind(value) == CSM_ARG_VALUE_ARRAY
               ? csm_arg_value_array_at(value, index)
               : csm_arg_value_cluster_at(value, index);
}

static uint64_t wrapped_integer(const csm_arg_value_t *value)
{
    if (csm_arg_value_is_unsigned(value)) {
        return csm_arg_value_uint64(value);
    }
    return (uint64_t)csm_arg_value_int64(value);
}

static int float_close(double left, double right)
{
    double scale;
    if (isnan(left) || isnan(right)) {
        return isnan(left) && isnan(right);
    }
    if (!isfinite(left) || !isfinite(right)) {
        return left == right;
    }
    if (left == right) {
        return 1;
    }
    scale = fmax(fabs(left), fabs(right));
    return fabs(left - right) <= 1e-9 * scale;
}

/* micro = (fraction * 1000000 + 2**63) // 2**64 */
static uint64_t rounded_microseconds(uint64_t fraction)
{
    uint64_t high = fraction >> 32;
    uint64_t low = fraction & 0xFFFFFFFFULL;
    uint64_t term = high * 1000000ULL + ((low * 1000000ULL) >> 32);
    return (term + (1ULL << 31)) >> 32;
}

static int same_timestamp(const csm_arg_value_t *left, const csm_arg_value_t *right)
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
    micros_a = rounded_microseconds(a->fraction);
    micros_b = rounded_microseconds(b->fraction);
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

/* Compares a LabVIEW-decoded value with a locally produced value. */
static int same_value(const csm_arg_value_t *labview_value,
                      const csm_arg_value_t *local_value)
{
    csm_arg_value_kind_t left_kind;
    csm_arg_value_kind_t right_kind;
    if (labview_value == NULL || local_value == NULL) {
        return labview_value == local_value;
    }
    left_kind = csm_arg_value_kind(labview_value);
    right_kind = csm_arg_value_kind(local_value);
    if (left_kind == CSM_ARG_VALUE_BOOL || right_kind == CSM_ARG_VALUE_BOOL) {
        return left_kind == CSM_ARG_VALUE_BOOL && right_kind == CSM_ARG_VALUE_BOOL &&
               csm_arg_value_bool_get(labview_value) ==
                   csm_arg_value_bool_get(local_value);
    }
    if (left_kind == CSM_ARG_VALUE_INT && right_kind == CSM_ARG_VALUE_INT) {
        return wrapped_integer(labview_value) == wrapped_integer(local_value);
    }
    if (left_kind == CSM_ARG_VALUE_FLOAT && right_kind == CSM_ARG_VALUE_FLOAT) {
        return float_close(csm_arg_value_double(labview_value),
                           csm_arg_value_double(local_value));
    }
    if (left_kind == CSM_ARG_VALUE_TIMESTAMP &&
        right_kind == CSM_ARG_VALUE_TIMESTAMP) {
        return same_timestamp(labview_value, local_value);
    }
    if (left_kind == CSM_ARG_VALUE_STRING && right_kind == CSM_ARG_VALUE_STRING) {
        csm_arg_str_view_t a = csm_arg_value_string_get(labview_value);
        csm_arg_str_view_t b = csm_arg_value_string_get(local_value);
        return a.len == b.len && (a.len == 0 || memcmp(a.data, b.data, a.len) == 0);
    }
    if (left_kind == CSM_ARG_VALUE_NULL && right_kind == CSM_ARG_VALUE_NULL) {
        return 1;
    }
    if (value_is_sequence(labview_value) || value_is_sequence(local_value)) {
        size_t count;
        size_t index;
        if (!value_is_sequence(labview_value) || !value_is_sequence(local_value)) {
            return 0;
        }
        count = sequence_count(labview_value);
        if (count != sequence_count(local_value)) {
            return 0;
        }
        for (index = 0; index < count; ++index) {
            if (!same_value(sequence_at(labview_value, index),
                            sequence_at(local_value, index))) {
                return 0;
            }
        }
        return 1;
    }
    /* Fallback: plain equality for the remaining matching scalar kinds. */
    if (left_kind != right_kind) {
        if ((left_kind == CSM_ARG_VALUE_FLOAT && right_kind == CSM_ARG_VALUE_INT) ||
            (left_kind == CSM_ARG_VALUE_INT && right_kind == CSM_ARG_VALUE_FLOAT)) {
            const csm_arg_value_t *float_value =
                left_kind == CSM_ARG_VALUE_FLOAT ? labview_value : local_value;
            const csm_arg_value_t *int_value =
                left_kind == CSM_ARG_VALUE_INT ? labview_value : local_value;
            if (csm_arg_value_is_unsigned(int_value)) {
                return (double)csm_arg_value_uint64(int_value) ==
                       csm_arg_value_double(float_value);
            }
            return (double)csm_arg_value_int64(int_value) ==
                   csm_arg_value_double(float_value);
        }
        return 0;
    }
    return lv_value_equal(labview_value, local_value);
}

/* Decodes a hex-encoded LabVIEW variant blob and unwraps it. */
static csm_arg_value_t *decode_labview_blob_hex(const char *blob_hex)
{
    csm_arg_hexstr_result_t result;
    csm_arg_value_t *unwrapped = NULL;
    memset(&result, 0, sizeof(result));
    if (csm_arg_convert_hexstr_to_data(csm_arg_str_view_cstr(blob_hex), 0,
                                       &result) == CSM_ARG_OK) {
        unwrapped = lv_unwrap_value(result.value);
    }
    csm_arg_hexstr_result_free(&result);
    return unwrapped;
}

static void test_api_samples_coverage(void)
{
    size_t index;
    TEST_U64_EQ(LV_API_ENCODE_COUNT, LV_TYPE_CASE_EXPRESSIBLE_COUNT);
    TEST_U64_EQ(LV_API_FORMATS_COUNT, LV_API_CASE_COUNT);
    TEST_U64_EQ(LV_API_ROUNDTRIP_COUNT,
                LV_TYPE_CASE_EXPRESSIBLE_COUNT - LV_API_NO_ROUNDTRIP_COUNT);
    for (index = 0; index < LV_TYPE_CASE_EXPRESSIBLE_COUNT; ++index) {
        const char *key = LV_TYPE_CASE_EXPRESSIBLE_KEYS[index];
        TEST_CHECK_MSG(find_api_encode(key) != NULL, "API ENCODE missing %s", key);
        if (has_key(LV_API_NO_ROUNDTRIP, LV_API_NO_ROUNDTRIP_COUNT, key)) {
            TEST_CHECK_MSG(find_api_roundtrip(key) == NULL,
                           "NO_ROUNDTRIP key has a sample: %s", key);
        } else {
            TEST_CHECK_MSG(find_api_roundtrip(key) != NULL,
                           "API ROUNDTRIP missing %s", key);
        }
    }
    for (index = 0; index < LV_API_NO_ROUNDTRIP_COUNT; ++index) {
        TEST_CHECK(has_key(LV_TYPE_CASE_EXPRESSIBLE_KEYS, LV_TYPE_CASE_EXPRESSIBLE_COUNT,
                           LV_API_NO_ROUNDTRIP[index]));
    }
    for (index = 0; index < LV_API_CASE_COUNT; ++index) {
        TEST_CHECK_MSG(find_api_formats(LV_API_CASES[index].key) != NULL,
                       "API FORMATS missing %s", LV_API_CASES[index].key);
    }
    for (index = 0; index < LV_API_TIMING_CASE_COUNT; ++index) {
        TEST_CHECK(find_api_case(LV_API_TIMING_CASES[index]) != NULL);
    }
    TEST_CHECK(has_divergence(LV_API_ENCODE_DIVERGENCES,
                              LV_API_ENCODE_DIVERGENCES_COUNT, "timestamp"));
    for (index = 0; index < LV_API_ENCODE_DIVERGENCES_COUNT; ++index) {
        TEST_CHECK_MSG(find_api_encode(LV_API_ENCODE_DIVERGENCES[index].key) != NULL,
                       "ENCODE divergence key missing: %s",
                       LV_API_ENCODE_DIVERGENCES[index].key);
        TEST_CHECK(LV_API_ENCODE_DIVERGENCES[index].reason[0] != '\0');
    }
    for (index = 0; index < LV_API_FORMAT_DIVERGENCES_COUNT; ++index) {
        TEST_CHECK_MSG(find_api_formats(LV_API_FORMAT_DIVERGENCES[index].key) != NULL,
                       "FORMAT divergence key missing: %s",
                       LV_API_FORMAT_DIVERGENCES[index].key);
        TEST_CHECK(LV_API_FORMAT_DIVERGENCES[index].reason[0] != '\0');
    }
    for (index = 0; index < LV_API_ROUNDTRIP_DIVERGENCES_COUNT; ++index) {
        TEST_CHECK_MSG(find_api_roundtrip(LV_API_ROUNDTRIP_DIVERGENCES[index].key) != NULL,
                       "ROUNDTRIP divergence key missing: %s",
                       LV_API_ROUNDTRIP_DIVERGENCES[index].key);
        TEST_CHECK(LV_API_ROUNDTRIP_DIVERGENCES[index].reason[0] != '\0');
    }
}

static void test_api_encode_matches_labview(void)
{
    size_t index;
    for (index = 0; index < LV_API_ENCODE_COUNT; ++index) {
        const lv_api_string_encode_sample_t *sample = &LV_API_ENCODE[index];
        const char *key = sample->key;
        csm_arg_type_t *type = lv_type(key);
        csm_arg_value_t *value = lv_value(key);
        csm_arg_str_t text = {NULL, 0};
        TEST_CHECK_MSG(type != NULL && value != NULL, "API encode build %s", key);
        if (type != NULL && value != NULL) {
            if (has_divergence(LV_API_ENCODE_DIVERGENCES,
                               LV_API_ENCODE_DIVERGENCES_COUNT, key)) {
                if (strcmp(key, "timestamp") == 0) {
                    TEST_OK(csm_arg_convert_data_to_api_string_arguments(value, type, &text));
                    TEST_CHECK(lv_view_eq(view_of_str(&text),
                                          "1904-01-01T00:00:00.000Z"));
                    csm_arg_str_free(&text);
                } else if (strcmp(key, "enum_u64") == 0) {
                    TEST_OK(csm_arg_convert_data_to_api_string_arguments(value, type, &text));
                    TEST_CHECK(lv_view_eq(view_of_str(&text), "beta"));
                    csm_arg_str_free(&text);
                } else if (strcmp(key, "array_empty") == 0) {
                    TEST_OK(csm_arg_convert_data_to_api_string_arguments(value, type, &text));
                    TEST_CHECK(lv_view_eq(view_of_str(&text), "[]"));
                    csm_arg_str_free(&text);
                } else if (strcmp(key, "array_u8_3d") == 0) {
                    TEST_CHECK(sample->error_status != 0);
                    TEST_FORMAT_ERROR(csm_arg_convert_data_to_api_string_arguments(
                        value, type, &text));
                    csm_arg_str_free(&text);
                }
            } else {
                TEST_CHECK_MSG(sample->error_status == 0,
                               "unexpected sample error for %s", key);
                TEST_OK(csm_arg_convert_data_to_api_string_arguments(value, type, &text));
                TEST_CHECK_MSG(lv_view_eq(view_of_str(&text), sample->text),
                               "API encode mismatch for %s", key);
                csm_arg_str_free(&text);
            }
        }
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }
}

static void test_api_float_encode_cases(void)
{
    csm_arg_type_t *dbl = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
    size_t index;
    TEST_CHECK(dbl != NULL);
    for (index = 0; index < LV_FLOAT_ENCODE_CASE_COUNT; ++index) {
        const lv_float_encode_case_t *item = &LV_FLOAT_ENCODE_CASES[index];
        csm_arg_value_t *value = csm_arg_value_float(item->value);
        csm_arg_str_t text = {NULL, 0};
        TEST_OK(csm_arg_convert_data_to_api_string_arguments(value, dbl, &text));
        TEST_CHECK_MSG(lv_view_eq(view_of_str(&text), item->expected),
                       "float encode %.17g -> \"%.*s\", expected \"%s\"",
                       item->value, (int)text.len, text.data ? text.data : "",
                       item->expected);
        csm_arg_str_free(&text);
        csm_arg_value_release(value);
    }
    csm_arg_type_release(dbl);
}

static void test_api_encode_cases(void)
{
    size_t index;
    for (index = 0; index < LV_API_ENCODE_CASE_COUNT; ++index) {
        const lv_api_encode_case_t *item = &LV_API_ENCODE_CASES[index];
        csm_arg_type_t *type = lv_type(item->type_key);
        csm_arg_value_t *value = lv_value(item->value_key);
        csm_arg_str_t text = {NULL, 0};
        csm_arg_value_t *decoded = NULL;
        TEST_CHECK_MSG(type != NULL && value != NULL, "encode case build %s",
                       item->value_key);
        if (type != NULL && value != NULL) {
            TEST_OK(csm_arg_convert_data_to_api_string_arguments(value, type, &text));
            TEST_CHECK_MSG(lv_view_eq(view_of_str(&text), item->expected),
                           "encode case %s -> \"%.*s\", expected \"%s\"", item->value_key,
                           (int)text.len, text.data ? text.data : "", item->expected);
            /* The measured text decodes back to the original value. */
            TEST_OK(csm_arg_convert_api_string_arguments_to_data(
                csm_arg_str_view_cstr(item->expected), type, value, &decoded));
            TEST_CHECK_MSG(decoded != NULL && lv_value_equal(decoded, value),
                           "encode case round trip %s", item->value_key);
            csm_arg_value_release(decoded);
            csm_arg_str_free(&text);
        }
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }
}

static void test_api_documented_formats_match_labview(void)
{
    size_t index;
    for (index = 0; index < LV_API_CASE_COUNT; ++index) {
        const lv_api_case_t *item = &LV_API_CASES[index];
        csm_arg_type_t *type;
        csm_arg_value_t *prototype;
        csm_arg_value_t *decoded = NULL;
        const lv_api_string_blob_sample_t *sample;
        csm_arg_value_t *labview_value;
        int equal;

        if (has_key(LV_API_TIMING_CASES, LV_API_TIMING_CASE_COUNT, item->key) ||
            has_divergence(LV_API_FORMAT_DIVERGENCES,
                           LV_API_FORMAT_DIVERGENCES_COUNT, item->key)) {
            continue;
        }
        type = lv_type(item->type_key);
        prototype = item->proto_key[0] != '\0' ? lv_value(item->proto_key) : NULL;
        TEST_CHECK_MSG(type != NULL, "format case type %s (%s)", item->key,
                       item->type_key);
        TEST_CHECK_MSG(item->proto_key[0] == '\0' || prototype != NULL,
                       "format case prototype %s (%s)", item->key, item->proto_key);
        sample = find_api_formats(item->key);
        TEST_CHECK_MSG(sample != NULL, "format sample %s", item->key);
        if (type == NULL || sample == NULL ||
            (item->proto_key[0] != '\0' && prototype == NULL)) {
            csm_arg_value_release(prototype);
            csm_arg_type_release(type);
            continue;
        }
        TEST_CHECK_MSG(sample->error_status == 0,
                       "unexpected LabVIEW error for format %s", item->key);
        TEST_OK(csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr(item->text), type, prototype, &decoded));
        labview_value = decode_labview_blob_hex(sample->blob_hex);
        equal = labview_value != NULL && decoded != NULL &&
                same_value(labview_value, decoded);
        TEST_CHECK_MSG(equal, "format mismatch for %s (text=\"%s\")",
                       item->key, item->text);
        csm_arg_value_release(labview_value);
        csm_arg_value_release(decoded);
        csm_arg_value_release(prototype);
        csm_arg_type_release(type);
    }
}

static void test_api_roundtrip_matches_labview(void)
{
    size_t index;
    for (index = 0; index < LV_TYPE_CASE_EXPRESSIBLE_COUNT; ++index) {
        const char *key = LV_TYPE_CASE_EXPRESSIBLE_KEYS[index];
        csm_arg_type_t *type = lv_type(key);
        csm_arg_value_t *value = lv_value(key);
        csm_arg_str_t text = {NULL, 0};
        TEST_CHECK_MSG(type != NULL && value != NULL, "roundtrip build %s", key);
        if (type == NULL || value == NULL) {
            csm_arg_value_release(value);
            csm_arg_type_release(type);
            continue;
        }
        if (has_key(LV_API_NO_ROUNDTRIP, LV_API_NO_ROUNDTRIP_COUNT, key)) {
            TEST_FORMAT_ERROR(csm_arg_convert_data_to_api_string_arguments(
                value, type, &text));
            csm_arg_str_free(&text);
            csm_arg_value_release(value);
            csm_arg_type_release(type);
            continue;
        }
        if (has_divergence(LV_API_ROUNDTRIP_DIVERGENCES,
                           LV_API_ROUNDTRIP_DIVERGENCES_COUNT, key)) {
            csm_arg_value_release(value);
            csm_arg_type_release(type);
            continue;
        }
        {
            const lv_api_string_blob_sample_t *sample = find_api_roundtrip(key);
            csm_arg_value_t *expected = NULL;
            csm_arg_value_t *labview_value;
            int equal;
            TEST_CHECK_MSG(sample != NULL, "missing roundtrip sample %s", key);
            if (sample == NULL) {
                csm_arg_value_release(value);
                csm_arg_type_release(type);
                continue;
            }
            TEST_CHECK_MSG(sample->error_status == 0,
                           "unexpected LabVIEW error for roundtrip %s", key);
            TEST_OK(csm_arg_convert_data_to_api_string_arguments(value, type, &text));
            TEST_OK(csm_arg_convert_api_string_arguments_to_data(
                view_of_str(&text), type, value, &expected));
            labview_value = decode_labview_blob_hex(sample->blob_hex);
            equal = labview_value != NULL && expected != NULL &&
                    same_value(labview_value, expected);
            TEST_CHECK_MSG(equal, "roundtrip mismatch for %s", key);
            csm_arg_value_release(labview_value);
            csm_arg_value_release(expected);
            csm_arg_str_free(&text);
        }
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }
}

static void test_api_enum_matching(void)
{
    csm_arg_type_t *enum_type = lv_enum_type(CSM_ARG_TYPE_ENUM_U8,
                                             LV_ENUM_MATCH_ITEMS,
                                             LV_ENUM_MATCH_ITEM_COUNT);
    size_t index;
    TEST_CHECK(enum_type != NULL);
    if (enum_type == NULL) {
        return;
    }
    TEST_U64_EQ(csm_arg_type_enum_item_count(enum_type), LV_ENUM_MATCH_ITEM_COUNT);
    for (index = 0; index < csm_arg_type_enum_item_count(enum_type) &&
                    index < LV_ENUM_MATCH_ITEM_COUNT; ++index) {
        TEST_CHECK(lv_view_eq(csm_arg_type_enum_item(enum_type, index),
                              LV_ENUM_MATCH_ITEMS[index]));
    }

    for (index = 0; index < LV_ENUM_MATCH_CASE_COUNT; ++index) {
        const lv_enum_match_case_t *item = &LV_ENUM_MATCH_CASES[index];
        const lv_enum_match_blob_t *blob_item = &LV_ENUM_MATCH_BLOBS[index];
        csm_arg_hexstr_result_t result;
        csm_arg_value_t *decoded = NULL;
        TEST_CHECK(strcmp(item->text, blob_item->text) == 0);
        memset(&result, 0, sizeof(result));
        TEST_OK(csm_arg_convert_hexstr_to_data(csm_arg_str_view_cstr(blob_item->blob_hex),
                                               1, &result));
        TEST_CHECK_MSG(result.value != NULL &&
                           csm_arg_value_kind(result.value) == CSM_ARG_VALUE_INT &&
                           csm_arg_value_int64(result.value) == item->index,
                       "measured enum blob index for \"%s\"", item->text);
        TEST_CHECK_MSG(result.type != NULL &&
                           csm_arg_type_code(result.type) == CSM_ARG_TYPE_ENUM_U8,
                       "measured enum blob type for \"%s\"", item->text);
        if (result.type != NULL) {
            size_t field;
            TEST_U64_EQ(csm_arg_type_enum_item_count(result.type),
                        LV_ENUM_MATCH_ITEM_COUNT);
            for (field = 0; field < LV_ENUM_MATCH_ITEM_COUNT &&
                            field < csm_arg_type_enum_item_count(result.type); ++field) {
                TEST_CHECK(lv_view_eq(csm_arg_type_enum_item(result.type, field),
                                      LV_ENUM_MATCH_ITEMS[field]));
            }
        }
        csm_arg_hexstr_result_free(&result);

        TEST_OK(csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr(item->text), enum_type, NULL, &decoded));
        TEST_CHECK_MSG(decoded != NULL &&
                           csm_arg_value_kind(decoded) == CSM_ARG_VALUE_INT &&
                           csm_arg_value_int64(decoded) == item->index,
                       "enum match for \"%s\"", item->text);
        csm_arg_value_release(decoded);
    }

    /* Case-insensitive literal match and invalid-regex fallback to substring. */
    {
        static const char *const autumn_items[] = {"A[B]", "Autumn"};
        csm_arg_type_t *two = lv_enum_type(CSM_ARG_TYPE_ENUM_U8, autumn_items, 2);
        csm_arg_value_t *value = NULL;
        TEST_OK(csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr("autumn"), two, NULL, &value));
        TEST_CHECK(value != NULL && csm_arg_value_kind(value) == CSM_ARG_VALUE_INT &&
                   csm_arg_value_int64(value) == 1);
        csm_arg_value_release(value);
        csm_arg_type_release(two);
    }
    {
        static const char *const regex_items[] = {"AXB", "C++"};
        csm_arg_type_t *two = lv_enum_type(CSM_ARG_TYPE_ENUM_U8, regex_items, 2);
        csm_arg_value_t *value = NULL;
        TEST_OK(csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr("C++"), two, NULL, &value));
        TEST_CHECK(value != NULL && csm_arg_value_int64(value) == 1);
        csm_arg_value_release(value);
        csm_arg_type_release(two);
    }
    {
        static const char *const unclosed_items[] = {"x(unclosedy"};
        csm_arg_type_t *one = lv_enum_type(CSM_ARG_TYPE_ENUM_U8, unclosed_items, 1);
        csm_arg_value_t *value = NULL;
        TEST_OK(csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr("(unclosed"), one, NULL, &value));
        TEST_CHECK(value != NULL && csm_arg_value_int64(value) == 0);
        csm_arg_value_release(value);
        csm_arg_type_release(one);
    }
    {
        csm_arg_value_t *value = NULL;
        TEST_FORMAT_ERROR(csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr("zzz"), enum_type, NULL, &value));
        TEST_CHECK(value == NULL);
        TEST_FORMAT_ERROR(csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr("a&&b"), enum_type, NULL, &value));
        TEST_CHECK(value == NULL);
    }
    csm_arg_type_release(enum_type);
}

/* ---- Corrupted samples ---- */

static char *append_text(const char *text, const char *suffix)
{
    size_t length = strlen(text);
    size_t suffix_length = strlen(suffix);
    char *joined = (char *)malloc(length + suffix_length + 1);
    if (joined == NULL) {
        return NULL;
    }
    memcpy(joined, text, length);
    memcpy(joined + length, suffix, suffix_length + 1);
    return joined;
}

/* Copies a hex string with its last byte XORed with 0xFF. */
static char *corrupt_last_byte_hex(const char *hex)
{
    static const char digits[] = "0123456789ABCDEF";
    size_t length = strlen(hex);
    char *copy;
    unsigned long last;
    if (length < 2) {
        return NULL;
    }
    copy = append_text(hex, "");
    if (copy == NULL) {
        return NULL;
    }
    last = strtoul(copy + length - 2, NULL, 16) ^ 0xFFUL;
    copy[length - 2] = digits[(last >> 4) & 0xF];
    copy[length - 1] = digits[last & 0xF];
    return copy;
}

static const char *find_hexstr_encoded(const char *key)
{
    size_t index;
    for (index = 0; index < LV_HEXSTR_ENCODE_COUNT; ++index) {
        if (strcmp(LV_HEXSTR_ENCODE[index].key, key) == 0) {
            return LV_HEXSTR_ENCODE[index].encoded;
        }
    }
    return NULL;
}

static const char *find_hexstr_decode_blob(const char *key)
{
    size_t index;
    for (index = 0; index < LV_HEXSTR_DECODE_COUNT; ++index) {
        if (strcmp(LV_HEXSTR_DECODE[index].key, key) == 0) {
            return LV_HEXSTR_DECODE[index].blob_hex;
        }
    }
    return NULL;
}

/* A modified LabVIEW text or blob no longer decodes to the declared value. */
static void test_corrupted_samples_are_detected(void)
{
    csm_arg_type_t *i32 = lv_type("i32");
    csm_arg_value_t *one = lv_value("i32");
    TEST_CHECK(i32 != NULL && one != NULL);

    /* SAFESTR: LabVIEW encoded text plus a trailing "x". */
    {
        const lv_safestr_make_case_t *item = &LV_SAFESTR_MAKE_CASES[2];
        char *corrupted = append_text(item->expected, "x");
        csm_arg_str_t origin = {NULL, 0};
        TEST_CHECK(strcmp(item->text, "a,b;c") == 0 && corrupted != NULL);
        if (corrupted != NULL) {
            TEST_OK(csm_arg_revert_arguments_safe_string(
                csm_arg_str_view_cstr(corrupted), 0, &origin));
            TEST_CHECK(!lv_view_eq(view_of_str(&origin), item->text));
            csm_arg_str_free(&origin);
            free(corrupted);
        }
    }

    /* ERRSTR: LabVIEW encoded text plus a trailing "x". */
    {
        const lv_argument_error_roundtrip_case_t *item = &LV_ARGUMENT_ERROR_ROUNDTRIP[0];
        char *corrupted = append_text(item->written, "x");
        csm_arg_error_t decoded;
        memset(&decoded, 0, sizeof(decoded));
        TEST_CHECK(corrupted != NULL);
        if (corrupted != NULL) {
            TEST_OK(csm_arg_convert_argument_to_error(csm_arg_str_view_cstr(corrupted),
                                                      &decoded));
            TEST_CHECK((decoded.status != 0) != (item->decoded_status != 0) ||
                       decoded.code != item->decoded_code ||
                       !lv_view_eq(csm_arg_str_view_of(decoded.source.data,
                                                       decoded.source.len),
                                   item->decoded_source));
            csm_arg_error_free(&decoded);
            free(corrupted);
        }
    }

    /* HEXSTR: LabVIEW encoded text plus a trailing "x". */
    {
        const char *encoded = find_hexstr_encoded("i32");
        char *corrupted = encoded != NULL ? append_text(encoded, "x") : NULL;
        csm_arg_hexstr_result_t result;
        TEST_CHECK(corrupted != NULL);
        if (corrupted != NULL && one != NULL) {
            memset(&result, 0, sizeof(result));
            if (csm_arg_convert_hexstr_to_data(csm_arg_str_view_cstr(corrupted), 1,
                                               &result) == CSM_ARG_OK) {
                TEST_CHECK(result.value == NULL || !lv_value_equal(result.value, one));
            }
            csm_arg_hexstr_result_free(&result);
        }
        free(corrupted);
    }

    /* API String: LabVIEW encoded text plus a trailing "x". */
    {
        const lv_api_string_encode_sample_t *sample = find_api_encode("i32");
        char *corrupted = sample != NULL ? append_text(sample->text, "x") : NULL;
        csm_arg_value_t *decoded = NULL;
        TEST_CHECK(corrupted != NULL);
        if (corrupted != NULL && i32 != NULL && one != NULL) {
            if (csm_arg_convert_api_string_arguments_to_data(
                    csm_arg_str_view_cstr(corrupted), i32, NULL, &decoded) == CSM_ARG_OK) {
                TEST_CHECK(decoded == NULL || !lv_value_equal(decoded, one));
            }
            csm_arg_value_release(decoded);
        }
        free(corrupted);
    }

    /* HEXSTR: LabVIEW decoded blob with its last byte flipped. */
    {
        const char *blob_hex = find_hexstr_decode_blob("i32");
        char *corrupted = blob_hex != NULL ? corrupt_last_byte_hex(blob_hex) : NULL;
        csm_arg_value_t *decoded = corrupted != NULL ? decode_labview_blob_hex(corrupted)
                                                     : NULL;
        TEST_CHECK(corrupted != NULL);
        TEST_CHECK(!same_value(decoded, one));
        csm_arg_value_release(decoded);
        free(corrupted);
    }

    /* API String: LabVIEW decoded blob with its last byte flipped. */
    {
        const lv_api_string_blob_sample_t *sample = find_api_roundtrip("i32");
        char *corrupted = sample != NULL ? corrupt_last_byte_hex(sample->blob_hex) : NULL;
        csm_arg_value_t *decoded = corrupted != NULL ? decode_labview_blob_hex(corrupted)
                                                     : NULL;
        TEST_CHECK(corrupted != NULL);
        TEST_CHECK(!same_value(decoded, one));
        csm_arg_value_release(decoded);
        free(corrupted);
    }

    csm_arg_value_release(one);
    csm_arg_type_release(i32);
}

int main(void)
{
#if defined(_WIN32)
    _putenv_s("TZ", "CST-8");
    _tzset();
#else
    setenv("TZ", "CST-8", 1);
    tzset();
#endif
    test_variant_interop_samples();
    test_safestr_interop_samples();
    test_errstr_interop_samples();
    test_errorstr_extra_rules();
    test_hexstr_interop_samples();
    test_api_samples_coverage();
    test_api_encode_matches_labview();
    test_api_float_encode_cases();
    test_api_encode_cases();
    test_api_documented_formats_match_labview();
    test_api_roundtrip_matches_labview();
    test_api_enum_matching();
    test_corrupted_samples_are_detected();
    return TEST_SUMMARY();
}
