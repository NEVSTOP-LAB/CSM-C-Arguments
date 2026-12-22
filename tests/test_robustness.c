#include "test_util.h"
#include "labview_case_builders.h"

#include "samples/type_cases.h"
#include "samples/variant_samples.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static int status_ok_or_format(csm_arg_status_t status)
{
    return status == CSM_ARG_OK || status == CSM_ARG_ERROR_FORMAT;
}

static csm_arg_type_t *robustness_types[64];
static size_t robustness_type_count = 0;

static void robustness_add_type(csm_arg_type_t *type)
{
    TEST_CHECK(type != NULL);
    if (type == NULL) {
        return;
    }
    if (robustness_type_count < sizeof(robustness_types) /
                                    sizeof(robustness_types[0])) {
        robustness_types[robustness_type_count++] = type;
    } else {
        csm_arg_type_release(type);
    }
}

static void build_robustness_types(void)
{
    static const char *const enum_items[] = {"a", "b"};
    uint8_t code;
    robustness_type_count = 0;
    for (code = 0x01; code <= 0x0E; ++code) {
        robustness_add_type(csm_arg_type_numeric(code));
    }
    robustness_add_type(csm_arg_type_boolean());
    robustness_add_type(csm_arg_type_refnum());
    robustness_add_type(csm_arg_type_null());
    for (code = CSM_ARG_TYPE_ENUM_U8; code <= CSM_ARG_TYPE_ENUM_U64; ++code) {
        robustness_add_type(lv_enum_type(code, enum_items, 2));
    }
    robustness_add_type(csm_arg_type_string());
    robustness_add_type(csm_arg_type_path());
    robustness_add_type(csm_arg_type_picture());
    robustness_add_type(lv_array_type(csm_arg_type_numeric(CSM_ARG_TYPE_I32), 1));
    robustness_add_type(lv_array_type(csm_arg_type_numeric(CSM_ARG_TYPE_I32), 2));
    robustness_add_type(lv_array_type(
        lv_cluster_type1("x", csm_arg_type_numeric(CSM_ARG_TYPE_I32)), 1));
    robustness_add_type(lv_cluster_type1("x", csm_arg_type_numeric(CSM_ARG_TYPE_I32)));
    robustness_add_type(lv_cluster_type2("x", csm_arg_type_numeric(CSM_ARG_TYPE_I32),
                                         "y", csm_arg_type_numeric(CSM_ARG_TYPE_DBL)));
    robustness_add_type(csm_arg_type_cluster(NULL, 0));
    robustness_add_type(csm_arg_type_variant());
    robustness_add_type(csm_arg_type_timestamp());
    robustness_add_type(lv_type("waveform"));
}

static void release_robustness_types(void)
{
    size_t index;
    for (index = 0; index < robustness_type_count; ++index) {
        csm_arg_type_release(robustness_types[index]);
        robustness_types[index] = NULL;
    }
    robustness_type_count = 0;
}

static void build_bad_values(csm_arg_value_t **values, size_t *count)
{
    static const uint8_t byte_x[] = {0x78};
    size_t position = 0;
    static const int64_t pair[] = {2, 3};

    values[position++] = csm_arg_value_null();
    values[position++] = csm_arg_value_bool(1);
    values[position++] = csm_arg_value_int(5);
    values[position++] = csm_arg_value_int(-1);
    values[position++] = csm_arg_value_int(256);
    values[position++] = csm_arg_value_uint(UINT64_MAX);
    values[position++] = csm_arg_value_float(1.5);
    values[position++] = csm_arg_value_float(1e300);
    values[position++] = csm_arg_value_float(-1e300);
    values[position++] = csm_arg_value_float(NAN);
    values[position++] = csm_arg_value_float(INFINITY);
    values[position++] = csm_arg_value_complex(1.0, 2.0);
    values[position++] = csm_arg_value_string("5", 1);
    values[position++] = csm_arg_value_string("abc", 3);
    values[position++] = csm_arg_value_string("", 0);
    values[position++] = csm_arg_value_bytes(byte_x, 1);
    values[position++] = csm_arg_value_array();
    {
        static const int64_t items[] = {1, 2};
        values[position++] = lv_array_i64(items, 2);
    }
    {
        csm_arg_value_t *outer = csm_arg_value_array();
        TEST_CHECK(outer != NULL);
        TEST_CHECK(lv_array_push(outer, csm_arg_value_int(1)));
        TEST_CHECK(lv_array_push(outer, lv_array_i64(pair, 2)));
        values[position++] = outer;
    }
    values[position++] = csm_arg_value_cluster();
    values[position++] = lv_cluster1("x", csm_arg_value_int(1));
    values[position++] = lv_cluster2("x", csm_arg_value_int(1),
                                     "y", csm_arg_value_int(2));
    values[position++] = csm_arg_value_timestamp(1, 0);
    *count = position;
}

static const char *const BAD_TEXTS[] = {
    "", "  ", "abc", "1.2.3", "1e", "99999999999999999999999999",
    "2020-13-45T99:99:59", "-", "+", "i", "---", "1,2,3", "TRUEish", "1+2",
    "0x10", "\t", "%25", "<HEXSTR>", "[1,2", "]", ";"
};

static void test_bad_values_never_escape_format(void)
{
    csm_arg_value_t *values[32];
    size_t value_count = 0;
    size_t type_index;
    size_t value_index;

    build_bad_values(values, &value_count);
    for (type_index = 0; type_index < robustness_type_count; ++type_index) {
        csm_arg_type_t *type = robustness_types[type_index];
        for (value_index = 0; value_index < value_count; ++value_index) {
            csm_arg_value_t *value = values[value_index];
            csm_arg_bytes_t data = {NULL, 0};
            csm_arg_str_t hexstr = {NULL, 0};
            csm_arg_str_t text = {NULL, 0};
            csm_arg_status_t status;

            status = csm_arg_encode_data(type, value, &data);
            TEST_CHECK_MSG(status_ok_or_format(status),
                           "encode_data type=%zu value=%zu status=%s",
                           type_index, value_index, csm_arg_status_name(status));
            csm_arg_bytes_free(&data);

            status = csm_arg_convert_data_to_hexstr(value, type, NULL, 0, &hexstr);
            TEST_CHECK_MSG(status_ok_or_format(status),
                           "convert_data_to_hexstr type=%zu value=%zu status=%s",
                           type_index, value_index, csm_arg_status_name(status));
            csm_arg_str_free(&hexstr);

            status = csm_arg_convert_data_to_api_string_arguments(value, type, &text);
            TEST_CHECK_MSG(status_ok_or_format(status),
                           "api_string encode type=%zu value=%zu status=%s",
                           type_index, value_index, csm_arg_status_name(status));
            csm_arg_str_free(&text);
        }
    }
    for (value_index = 0; value_index < value_count; ++value_index) {
        csm_arg_value_release(values[value_index]);
    }
}

static void test_bad_texts_never_escape_format(void)
{
    size_t type_index;
    size_t text_index;
    for (type_index = 0; type_index < robustness_type_count; ++type_index) {
        csm_arg_type_t *type = robustness_types[type_index];
        for (text_index = 0; text_index < sizeof(BAD_TEXTS) / sizeof(BAD_TEXTS[0]);
             ++text_index) {
            csm_arg_value_t *value = NULL;
            csm_arg_status_t status = csm_arg_convert_api_string_arguments_to_data(
                csm_arg_str_view_cstr(BAD_TEXTS[text_index]), type, NULL, &value);
            TEST_CHECK_MSG(status_ok_or_format(status),
                           "api_string decode type=%zu text=%zu status=%s",
                           type_index, text_index, csm_arg_status_name(status));
            csm_arg_value_release(value);
        }
    }
}

/* Exercises parse_blob, decode_blob, blob_size and parse_td; each call must
 * either succeed or return CSM_ARG_ERROR_FORMAT, and must not crash. */
static void exercise_blob_decoders(const uint8_t *data, size_t len, size_t case_id)
{
    csm_arg_parsed_variant_t parsed;
    csm_arg_value_t *value = NULL;
    csm_arg_type_t *type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;
    size_t blob_size = 0;
    size_t next_offset = 0;
    csm_arg_status_t status;

    memset(&parsed, 0, sizeof(parsed));
    status = csm_arg_parse_blob(data, len, 0, &parsed);
    TEST_CHECK_MSG(status_ok_or_format(status),
                   "parse_blob case=%zu len=%zu status=%s",
                   case_id, len, csm_arg_status_name(status));
    csm_arg_parsed_variant_free(&parsed);

    status = csm_arg_decode_blob(data, len, 0, &value, &type,
                                 &attributes, &attribute_count);
    TEST_CHECK_MSG(status_ok_or_format(status),
                   "decode_blob case=%zu len=%zu status=%s",
                   case_id, len, csm_arg_status_name(status));
    if (value != NULL) {
        csm_arg_value_release(value);
    }
    if (type != NULL) {
        csm_arg_type_release(type);
    }
    if (attributes != NULL) {
        csm_arg_decoded_attributes_free(attributes, attribute_count);
    }

    status = csm_arg_blob_size(data, len, 0, &blob_size);
    TEST_CHECK_MSG(status_ok_or_format(status),
                   "blob_size case=%zu len=%zu status=%s",
                   case_id, len, csm_arg_status_name(status));

    type = NULL;
    status = csm_arg_parse_td(data, len, 0, &type, &next_offset);
    TEST_CHECK_MSG(status_ok_or_format(status),
                   "parse_td case=%zu len=%zu status=%s",
                   case_id, len, csm_arg_status_name(status));
    if (type != NULL) {
        csm_arg_type_release(type);
    }
}

static void test_truncated_and_mutated_blobs_are_rejected_cleanly(void)
{
    static const uint8_t masks[] = {0x01, 0x80, 0xFF};
    uint8_t raw[1024];
    uint8_t mutated[1024];
    size_t sample_index;
    size_t case_id = 0;

    for (sample_index = 0; sample_index < LV_VARIANT_SAMPLE_COUNT; ++sample_index) {
        const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[sample_index];
        size_t raw_len = lv_hex_decode(sample->blob_hex, raw, sizeof(raw));
        size_t cut;
        size_t index;
        size_t mask_index;
        TEST_CHECK_MSG(raw_len != SIZE_MAX, "sample hex %s", sample->key);
        if (raw_len == SIZE_MAX) {
            continue;
        }
        for (cut = 0; cut <= raw_len; ++cut) {
            exercise_blob_decoders(raw, cut, case_id++);
        }
        for (index = 0; index < raw_len; ++index) {
            for (mask_index = 0; mask_index < 3; ++mask_index) {
                memcpy(mutated, raw, raw_len);
                mutated[index] ^= masks[mask_index];
                exercise_blob_decoders(mutated, raw_len, case_id++);
            }
        }
    }
}

static void test_truncated_data_area_is_rejected_cleanly(void)
{
    uint8_t data[1024];
    size_t sample_index;
    for (sample_index = 0; sample_index < LV_VARIANT_SAMPLE_COUNT; ++sample_index) {
        const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[sample_index];
        csm_arg_type_t *type = lv_sample_type(sample->key);
        size_t data_len = lv_hex_decode(sample->data_hex, data, sizeof(data));
        size_t cut;
        TEST_CHECK(type != NULL && data_len != SIZE_MAX);
        if (type == NULL || data_len == SIZE_MAX) {
            csm_arg_type_release(type);
            continue;
        }
        for (cut = 0; cut <= data_len; ++cut) {
            csm_arg_value_t *value = NULL;
            size_t next_offset = 0;
            csm_arg_status_t status = csm_arg_decode_data(type, data, cut, 0,
                                                          &value, &next_offset);
            TEST_CHECK_MSG(status_ok_or_format(status),
                           "decode_data truncation %s cut=%zu status=%s",
                           sample->key, cut, csm_arg_status_name(status));
            if (value != NULL) {
                csm_arg_value_release(value);
            }
        }
        csm_arg_type_release(type);
    }
}

static void test_truncated_type_descriptor_is_rejected_cleanly(void)
{
    uint8_t data[1024];
    size_t sample_index;
    for (sample_index = 0; sample_index < LV_VARIANT_SAMPLE_COUNT; ++sample_index) {
        const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[sample_index];
        size_t data_len = lv_hex_decode(sample->td_hex, data, sizeof(data));
        size_t cut;
        TEST_CHECK(data_len != SIZE_MAX);
        if (data_len == SIZE_MAX) {
            continue;
        }
        for (cut = 0; cut <= data_len; ++cut) {
            csm_arg_type_t *type = NULL;
            size_t next_offset = 0;
            csm_arg_status_t status = csm_arg_parse_td(data, cut, 0, &type,
                                                       &next_offset);
            TEST_CHECK_MSG(status_ok_or_format(status),
                           "parse_td truncation %s cut=%zu status=%s",
                           sample->key, cut, csm_arg_status_name(status));
            if (type != NULL) {
                csm_arg_type_release(type);
            }
        }
    }
}

static uint32_t rng_state = 20260101u;

static uint32_t rng_next(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state;
}

static void test_random_and_oversized_counters_are_rejected_cleanly(void)
{
    uint8_t buffer[160];
    size_t case_id = 0;
    size_t index;
    size_t length;
    static const uint8_t fillers[][4] = {
        {0xFF, 0xFF, 0xFF, 0xFF},
        {0x7F, 0xFF, 0xFF, 0xFF},
        {0x80, 0x00, 0x00, 0x00}
    };

    rng_state = 20260101u;
    for (index = 0; index < 2000; ++index) {
        length = (size_t)(rng_next() % 65u);
        for (size_t position = 0; position < length; ++position) {
            buffer[position] = (uint8_t)(rng_next() & 0xFFu);
        }
        exercise_blob_decoders(buffer, length, case_id++);
    }
    for (index = 0; index < 2000; ++index) {
        length = 4u + (size_t)(rng_next() % 93u);
        buffer[0] = 0x26; buffer[1] = 0x00; buffer[2] = 0x80; buffer[3] = 0x00;
        for (size_t position = 4; position < length; ++position) {
            buffer[position] = (uint8_t)(rng_next() & 0xFFu);
        }
        exercise_blob_decoders(buffer, length, case_id++);
    }
    for (size_t filler_index = 0;
         filler_index < sizeof(fillers) / sizeof(fillers[0]); ++filler_index) {
        for (int prefix = 0; prefix < 2; ++prefix) {
            for (size_t count = 1; count <= 4; ++count) {
                size_t position = 0;
                if (prefix) {
                    buffer[position++] = 0x26;
                    buffer[position++] = 0x00;
                    buffer[position++] = 0x80;
                    buffer[position++] = 0x00;
                }
                for (size_t copy = 0; copy < count; ++copy) {
                    memcpy(buffer + position, fillers[filler_index], 4);
                    position += 4;
                }
                memset(buffer + position, 0, 16);
                position += 16;
                exercise_blob_decoders(buffer, position, case_id++);
            }
        }
    }
}

static void test_oversized_declared_count_does_not_allocate(void)
{
    csm_arg_type_t *type = lv_array_type(csm_arg_type_numeric(CSM_ARG_TYPE_I32), 1);
    uint8_t raw[20];
    csm_arg_value_t *value = NULL;
    size_t next_offset = 0;
    memset(raw, 0, sizeof(raw));
    raw[0] = 0x7F; raw[1] = 0xFF; raw[2] = 0xFF; raw[3] = 0xFF;
    TEST_FORMAT_ERROR(csm_arg_decode_data(type, raw, sizeof(raw), 0,
                                          &value, &next_offset));
    TEST_CHECK(value == NULL);
    csm_arg_value_release(value);
    csm_arg_type_release(type);
}

static void expect_encode_format(const csm_arg_type_t *type, csm_arg_value_t *value,
                                 const char *label)
{
    csm_arg_bytes_t data = {NULL, 0};
    csm_arg_status_t status = csm_arg_encode_data(type, value, &data);
    TEST_CHECK_MSG(status == CSM_ARG_ERROR_FORMAT,
                   "%s: expected FORMAT, got %s", label, csm_arg_status_name(status));
    csm_arg_bytes_free(&data);
    csm_arg_value_release(value);
}

static void test_bad_scalar_value_is_reported_as_argument_error(void)
{
    csm_arg_type_t *i32 = lv_type("i32");
    csm_arg_type_t *u8 = lv_type("u8");
    csm_arg_type_t *i8 = lv_type("i8");
    csm_arg_type_t *dbl = lv_type("dbl");
    expect_encode_format(i32, csm_arg_value_float(1.5), "i32<-1.5");
    expect_encode_format(i32, csm_arg_value_string("5", 1), "i32<-\"5\"");
    expect_encode_format(i32, csm_arg_value_null(), "i32<-None");
    expect_encode_format(u8, csm_arg_value_int(256), "u8<-256");
    expect_encode_format(u8, csm_arg_value_int(-1), "u8<--1");
    expect_encode_format(i8, csm_arg_value_int(128), "i8<-128");
    expect_encode_format(i8, csm_arg_value_int(-129), "i8<--129");
    expect_encode_format(dbl, csm_arg_value_null(), "dbl<-None");
    expect_encode_format(dbl, csm_arg_value_string("abc", 3), "dbl<-\"abc\"");
    csm_arg_type_release(dbl);
    csm_arg_type_release(i8);
    csm_arg_type_release(u8);
    csm_arg_type_release(i32);
}

static void test_bad_timestamp_value_is_reported_as_argument_error(void)
{
    csm_arg_type_t *timestamp = lv_type("timestamp");
    expect_encode_format(timestamp, csm_arg_value_float(NAN), "timestamp<-NaN");
    expect_encode_format(timestamp, csm_arg_value_float(1e300), "timestamp<-1e300");
    /* Outside the int64 seconds range. */
    expect_encode_format(timestamp, csm_arg_value_float(-1e300), "timestamp<--1e300");
    expect_encode_format(timestamp, csm_arg_value_float(INFINITY), "timestamp<-inf");
    expect_encode_format(timestamp, csm_arg_value_float(-INFINITY), "timestamp<--inf");
    csm_arg_type_release(timestamp);
}

static void test_single_precision_value_is_narrowed_not_rejected(void)
{
    csm_arg_type_t *sgl = lv_type("sgl");
    struct {
        double input;
        double reference;
        const char *expected_hex;
    } cases[] = {
        {1e300, INFINITY, "7F800000"},
        {-1e300, -INFINITY, "FF800000"}
    };
    size_t index;
    for (index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        csm_arg_value_t *value = csm_arg_value_float(cases[index].input);
        csm_arg_value_t *reference = csm_arg_value_float(cases[index].reference);
        csm_arg_bytes_t data = {NULL, 0};
        csm_arg_bytes_t ref_data = {NULL, 0};
        TEST_OK(csm_arg_encode_data(sgl, value, &data));
        TEST_OK(csm_arg_encode_data(sgl, reference, &ref_data));
        TEST_BYTES_HEX_EQ(data.data, data.len, cases[index].expected_hex);
        TEST_CHECK(data.len == ref_data.len &&
                   (data.len == 0 || memcmp(data.data, ref_data.data, data.len) == 0));
        csm_arg_bytes_free(&ref_data);
        csm_arg_bytes_free(&data);
        csm_arg_value_release(reference);
        csm_arg_value_release(value);
    }
    csm_arg_type_release(sgl);
}

static void test_cluster_arity_mismatch_is_reported(void)
{
    csm_arg_type_t *base = lv_cluster_type2(
        "x", csm_arg_type_numeric(CSM_ARG_TYPE_I32),
        "y", csm_arg_type_numeric(CSM_ARG_TYPE_I32));
    csm_arg_type_t *type = lv_named(base, "Pt");
    csm_arg_value_t *three;
    const char *names3[3];
    csm_arg_value_t *items3[3];
    names3[0] = "x"; names3[1] = "y"; names3[2] = "z";
    items3[0] = csm_arg_value_int(1);
    items3[1] = csm_arg_value_int(2);
    items3[2] = csm_arg_value_int(3);
    three = lv_cluster_from(names3, items3, 3);

    expect_encode_format(type, csm_arg_value_null(), "arity null");
    expect_encode_format(type, csm_arg_value_cluster(), "arity empty cluster");
    expect_encode_format(type, lv_cluster1("x", csm_arg_value_int(1)), "arity one field");
    expect_encode_format(type, csm_arg_value_copy(three), "arity three fields");
    expect_encode_format(type, csm_arg_value_int(5), "arity int");
    expect_encode_format(type, lv_cluster1("x", csm_arg_value_int(1)), "arity dict");
    expect_encode_format(type, csm_arg_value_copy(three), "arity extra dict field");
    csm_arg_value_release(three);
    csm_arg_type_release(type);
}

static void test_unsupported_type_code_is_reported(void)
{
    static const uint8_t codes[] = {0x0B, 0x0E, 0x19};
    uint8_t raw[32];
    size_t index;
    memset(raw, 0, sizeof(raw));
    for (index = 0; index < sizeof(codes) / sizeof(codes[0]); ++index) {
        csm_arg_type_t *type = csm_arg_type_numeric(codes[index]);
        csm_arg_value_t *value = NULL;
        csm_arg_bytes_t data = {NULL, 0};
        size_t next_offset = 0;
        TEST_CHECK_MSG(type != NULL, "numeric type 0x%02X", codes[index]);
        if (type == NULL) {
            continue;
        }
        {
            csm_arg_value_t *zero = csm_arg_value_int(0);
            TEST_FORMAT_ERROR(csm_arg_encode_data(type, zero, &data));
            csm_arg_value_release(zero);
        }
        csm_arg_bytes_free(&data);
        TEST_FORMAT_ERROR(csm_arg_decode_data(type, raw, sizeof(raw), 0,
                                              &value, &next_offset));
        TEST_CHECK(value == NULL);
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }
}

static void test_malformed_variant_bytes_are_rejected(void)
{
    static const uint8_t bad1[] = {0x00};
    static const uint8_t bad2[] = {0xDE, 0xAD, 0xBE, 0xEF};
    static const uint8_t bad3[] = {0x26, 0x00, 0x80, 0x00};
    static const uint8_t bad4[] = {0x26, 0x00, 0x80, 0x00, 0, 0, 0, 0, 0, 0, 0, 0};
    static const uint8_t zero_byte[] = {0x00};
    const uint8_t *bad_data[] = {bad1, bad2, bad3, bad4};
    const size_t bad_lens[] = {sizeof(bad1), sizeof(bad2), sizeof(bad3), sizeof(bad4)};
    csm_arg_type_t *variant = csm_arg_type_variant();
    size_t index;

    for (index = 0; index < 4; ++index) {
        csm_arg_value_t *value = csm_arg_value_bytes(bad_data[index], bad_lens[index]);
        csm_arg_bytes_t data = {NULL, 0};
        csm_arg_bytes_t blob = {NULL, 0};
        TEST_FORMAT_ERROR(csm_arg_encode_data(variant, value, &data));
        csm_arg_bytes_free(&data);
        TEST_FORMAT_ERROR(csm_arg_build_blob(value, variant, NULL, 0, &blob));
        csm_arg_bytes_free(&blob);
        csm_arg_value_release(value);
    }

    /* Empty bytes, null and the 20-byte empty variant blob are equivalent values. */
    {
        csm_arg_value_t *empty_bytes = csm_arg_value_bytes(zero_byte, 0);
        csm_arg_value_t *null_value = csm_arg_value_null();
        csm_arg_bytes_view_t empty_blob = csm_arg_empty_variant_blob();
        csm_arg_value_t *blob_value = csm_arg_value_bytes(empty_blob.data, empty_blob.len);
        csm_arg_bytes_t data_empty = {NULL, 0};
        csm_arg_bytes_t data_null = {NULL, 0};
        csm_arg_bytes_t data_blob = {NULL, 0};
        TEST_OK(csm_arg_encode_data(variant, empty_bytes, &data_empty));
        TEST_OK(csm_arg_encode_data(variant, null_value, &data_null));
        TEST_OK(csm_arg_encode_data(variant, blob_value, &data_blob));
        TEST_BYTES_HEX_EQ(data_empty.data, data_empty.len, "2600800000000001000400000001000000000000");
        TEST_BYTES_HEX_EQ(data_null.data, data_null.len, "2600800000000001000400000001000000000000");
        TEST_CHECK(data_empty.len == data_blob.len &&
                   (data_empty.len == 0 ||
                    memcmp(data_empty.data, data_blob.data, data_empty.len) == 0));
        csm_arg_bytes_free(&data_empty);
        csm_arg_bytes_free(&data_null);
        csm_arg_bytes_free(&data_blob);
        csm_arg_value_release(blob_value);
        csm_arg_value_release(null_value);
        csm_arg_value_release(empty_bytes);
    }
    csm_arg_type_release(variant);
}

static void test_waveform_attributes_validation(void)
{
    static const double y[] = {1.0};
    static const uint8_t bad_attributes[] = {0xDE, 0xAD, 0xBE, 0xEF};
    csm_arg_bytes_view_t empty = csm_arg_empty_variant_blob();
    csm_arg_type_t *type = lv_type("waveform");
    csm_arg_value_t *malformed = lv_make_waveform(0, 0, 0.1, y, 1,
                                                  0, 0, "",
                                                  bad_attributes, sizeof(bad_attributes));
    csm_arg_bytes_t data = {NULL, 0};
    csm_arg_bytes_t blob = {NULL, 0};
    TEST_FORMAT_ERROR(csm_arg_encode_data(type, malformed, &data));
    csm_arg_bytes_free(&data);
    TEST_FORMAT_ERROR(csm_arg_build_blob(malformed, type, NULL, 0, &blob));
    csm_arg_bytes_free(&blob);
    csm_arg_value_release(malformed);

    {
        static const double two[] = {1.0, 2.0};
        csm_arg_value_t *value = lv_make_waveform(0, 0, 0.1, two, 2,
                                                  0, 0, "",
                                                  empty.data, empty.len);
        csm_arg_value_t *decoded = NULL;
        size_t next_offset = 0;
        const csm_arg_waveform_t *waveform;
        TEST_OK(csm_arg_encode_data(type, value, &data));
        TEST_OK(csm_arg_decode_data(type, data.data, data.len, 0, &decoded, &next_offset));
        TEST_U64_EQ(next_offset, data.len);
        TEST_CHECK(decoded != NULL && lv_value_equal(decoded, value));
        if (decoded != NULL) {
            waveform = csm_arg_value_waveform_get(decoded);
            TEST_CHECK(waveform != NULL);
            if (waveform != NULL) {
                TEST_CHECK(lv_bytes_hex_eq(waveform->attributes.data,
                                           waveform->attributes.len,
                                           "2600800000000001000400000001000000000000"));
            }
        }
        csm_arg_value_release(decoded);
        csm_arg_bytes_free(&data);
        csm_arg_value_release(value);
    }
    csm_arg_type_release(type);
}

static void test_encoder_never_produces_unreadable_data(void)
{
    size_t index;
    for (index = 0; index < LV_VARIANT_SAMPLE_COUNT; ++index) {
        const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[index];
        csm_arg_type_t *type = lv_sample_type(sample->key);
        csm_arg_value_t *value = lv_sample_value(sample->key);
        csm_arg_bytes_t data = {NULL, 0};
        csm_arg_bytes_t reencoded = {NULL, 0};
        csm_arg_value_t *decoded = NULL;
        size_t next_offset = 0;
        TEST_CHECK_MSG(type != NULL && value != NULL, "sample %s build", sample->key);
        if (type != NULL && value != NULL) {
            TEST_OK(csm_arg_encode_data(type, value, &data));
            TEST_BYTES_HEX_EQ(data.data, data.len, sample->data_hex);
            TEST_OK(csm_arg_decode_data(type, data.data, data.len, 0,
                                        &decoded, &next_offset));
            TEST_U64_EQ(next_offset, data.len);
            if (decoded != NULL) {
                TEST_OK(csm_arg_encode_data(type, decoded, &reencoded));
                TEST_BYTES_HEX_EQ(reencoded.data, reencoded.len, sample->data_hex);
            }
        }
        csm_arg_bytes_free(&reencoded);
        csm_arg_bytes_free(&data);
        csm_arg_value_release(decoded);
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }
}

int main(void)
{
    build_robustness_types();
    test_bad_values_never_escape_format();
    test_bad_texts_never_escape_format();
    test_truncated_and_mutated_blobs_are_rejected_cleanly();
    test_truncated_data_area_is_rejected_cleanly();
    test_truncated_type_descriptor_is_rejected_cleanly();
    test_random_and_oversized_counters_are_rejected_cleanly();
    test_oversized_declared_count_does_not_allocate();
    test_bad_scalar_value_is_reported_as_argument_error();
    test_bad_timestamp_value_is_reported_as_argument_error();
    test_single_precision_value_is_narrowed_not_rejected();
    test_cluster_arity_mismatch_is_reported();
    test_unsupported_type_code_is_reported();
    test_malformed_variant_bytes_are_rejected();
    test_waveform_attributes_validation();
    test_encoder_never_produces_unreadable_data();
    release_robustness_types();
    return TEST_SUMMARY();
}
