#include "test_util.h"
#include "labview_case_builders.h"

#include "samples/type_cases.h"
#include "samples/variant_samples.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define LV_BLOB_BUFFER 2048
#define LV_HEX_BUFFER 4096

static void free_decoded(csm_arg_value_t *value, csm_arg_type_t *type,
                         csm_arg_decoded_attribute_t *attributes, size_t attribute_count)
{
    if (value != NULL) {
        csm_arg_value_release(value);
    }
    if (type != NULL) {
        csm_arg_type_release(type);
    }
    if (attributes != NULL) {
        csm_arg_decoded_attributes_free(attributes, attribute_count);
    }
}

static size_t decode_sample_hex(const char *hex, uint8_t *out, size_t capacity)
{
    size_t len = lv_hex_decode(hex, out, capacity);
    TEST_CHECK_MSG(len != SIZE_MAX, "invalid hex constant: %s", hex);
    return len == SIZE_MAX ? 0 : len;
}

/* Builds nested integer arrays of the given shape (each row `width` long). */
static csm_arg_value_t *make_shape_value(size_t depth, const size_t *dims,
                                         int64_t *counter)
{
    csm_arg_value_t *array = csm_arg_value_array();
    size_t index;
    if (array == NULL) {
        return NULL;
    }
    for (index = 0; index < dims[0]; ++index) {
        csm_arg_value_t *child;
        if (depth == 1) {
            child = csm_arg_value_int((*counter)++);
        } else {
            child = make_shape_value(depth - 1, dims + 1, counter);
        }
        if (child == NULL || !lv_array_push(array, child)) {
            csm_arg_value_release(child);
            csm_arg_value_release(array);
            return NULL;
        }
    }
    return array;
}

static csm_arg_value_t *make_ragged_matrix(void)
{
    static const int64_t row0[] = {1, 2};
    static const int64_t row1[] = {3};
    csm_arg_value_t *outer = csm_arg_value_array();
    if (outer == NULL) {
        return NULL;
    }
    if (!lv_array_push(outer, lv_array_i64(row0, 2)) ||
        !lv_array_push(outer, lv_array_i64(row1, 1))) {
        csm_arg_value_release(outer);
        return NULL;
    }
    return outer;
}

static void check_inferred_shape(const csm_arg_value_t *value, uint8_t code,
                                 uint16_t ndims, uint8_t element_code)
{
    csm_arg_type_t *type = NULL;
    TEST_OK(csm_arg_type_infer(value, &type));
    if (type != NULL) {
        TEST_U64_EQ(csm_arg_type_code(type), code);
        if (code == CSM_ARG_TYPE_ARRAY) {
            const csm_arg_type_t *element = csm_arg_type_element(type);
            TEST_U64_EQ(csm_arg_type_ndims(type), ndims);
            TEST_CHECK(element != NULL);
            if (element != NULL) {
                TEST_U64_EQ(csm_arg_type_code(element), element_code);
            }
        }
        csm_arg_type_release(type);
    }
}

/* ---- 24 measured variant samples ---- */

static void test_blob_matches_labview(void)
{
    size_t index;
    for (index = 0; index < LV_VARIANT_SAMPLE_COUNT; ++index) {
        const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[index];
        csm_arg_type_t *type = lv_sample_type(sample->key);
        csm_arg_value_t *value = lv_sample_value(sample->key);
        csm_arg_bytes_t blob = {NULL, 0};
        csm_arg_bytes_t td = {NULL, 0};
        TEST_CHECK_MSG(type != NULL, "sample %s type", sample->key);
        TEST_CHECK_MSG(value != NULL, "sample %s value", sample->key);
        if (type != NULL && value != NULL) {
            TEST_OK(csm_arg_build_blob(value, type, NULL, 0, &blob));
            TEST_BYTES_HEX_EQ(blob.data, blob.len, sample->blob_hex);
            TEST_OK(csm_arg_build_td(type, &td));
            TEST_BYTES_HEX_EQ(td.data, td.len, sample->td_hex);
        }
        csm_arg_bytes_free(&blob);
        csm_arg_bytes_free(&td);
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }
}

static void test_type_descriptor_matches_labview(void)
{
    size_t index;
    for (index = 0; index < LV_VARIANT_SAMPLE_COUNT; ++index) {
        const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[index];
        csm_arg_type_t *type = lv_sample_type(sample->key);
        csm_arg_bytes_t td = {NULL, 0};
        TEST_CHECK_MSG(type != NULL, "sample %s type", sample->key);
        if (type != NULL) {
            TEST_OK(csm_arg_build_td(type, &td));
            TEST_BYTES_HEX_EQ(td.data, td.len, sample->td_hex);
        }
        csm_arg_bytes_free(&td);
        csm_arg_type_release(type);
    }
}

static void test_data_area_matches_labview(void)
{
    uint8_t raw[LV_BLOB_BUFFER];
    size_t index;
    for (index = 0; index < LV_VARIANT_SAMPLE_COUNT; ++index) {
        const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[index];
        size_t raw_len = decode_sample_hex(sample->blob_hex, raw, sizeof(raw));
        csm_arg_parsed_variant_t parsed;
        csm_arg_bytes_view_t payload;
        csm_arg_type_t *split_type = NULL;
        memset(&parsed, 0, sizeof(parsed));
        TEST_OK(csm_arg_parse_blob(raw, raw_len, 0, &parsed));
        TEST_CHECK_MSG(parsed.data.len != 0 || strcmp(sample->data_hex, "") == 0,
                       "sample %s data view", sample->key);
        TEST_BYTES_HEX_EQ(parsed.data.data, parsed.data.len, sample->data_hex);
        TEST_U64_EQ(parsed.size, raw_len);
        TEST_CHECK(parsed.data_offset + parsed.data.len <= raw_len);
        TEST_OK(csm_arg_split_blob(raw, raw_len, 0, &split_type, &payload));
        TEST_BYTES_HEX_EQ(payload.data, payload.len, sample->data_hex);
        csm_arg_type_release(split_type);
        csm_arg_parsed_variant_free(&parsed);
    }
}

static void test_decode_round_trip(void)
{
    uint8_t raw[LV_BLOB_BUFFER];
    size_t index;
    for (index = 0; index < LV_VARIANT_SAMPLE_COUNT; ++index) {
        const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[index];
        size_t raw_len = decode_sample_hex(sample->blob_hex, raw, sizeof(raw));
        csm_arg_value_t *value = NULL;
        csm_arg_type_t *type = NULL;
        csm_arg_decoded_attribute_t *attributes = NULL;
        size_t attribute_count = 0;
        TEST_OK(csm_arg_decode_blob(raw, raw_len, 0, &value, &type,
                                    &attributes, &attribute_count));
        TEST_U64_EQ(attribute_count, 0);
        TEST_CHECK_MSG(value != NULL, "sample %s decoded value", sample->key);
        TEST_CHECK_MSG(type != NULL, "sample %s decoded type", sample->key);
        if (value != NULL) {
            TEST_CHECK_MSG(lv_sample_value_matches(value, sample->key),
                           "sample %s value mismatch", sample->key);
        }
        if (type != NULL) {
            csm_arg_type_t *expected_type = lv_sample_type(sample->key);
            TEST_CHECK_MSG(expected_type != NULL, "sample %s expected type", sample->key);
            if (expected_type != NULL) {
                TEST_CHECK_MSG(lv_type_matches_code_and_name(type, expected_type),
                               "sample %s decoded type mismatch", sample->key);
            }
            csm_arg_type_release(expected_type);
        }
        free_decoded(value, type, attributes, attribute_count);
    }
}

static void test_encode_decode_round_trip(void)
{
    size_t index;
    for (index = 0; index < LV_VARIANT_SAMPLE_COUNT; ++index) {
        const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[index];
        csm_arg_type_t *type = lv_sample_type(sample->key);
        csm_arg_value_t *value = lv_sample_value(sample->key);
        csm_arg_bytes_t blob = {NULL, 0};
        csm_arg_bytes_t rebuilt = {NULL, 0};
        csm_arg_value_t *decoded = NULL;
        csm_arg_type_t *decoded_type = NULL;
        csm_arg_decoded_attribute_t *attributes = NULL;
        size_t attribute_count = 0;
        TEST_CHECK_MSG(type != NULL && value != NULL, "sample %s build", sample->key);
        if (type != NULL && value != NULL) {
            TEST_OK(csm_arg_build_blob(value, type, NULL, 0, &blob));
            TEST_BYTES_HEX_EQ(blob.data, blob.len, sample->blob_hex);
            TEST_OK(csm_arg_decode_blob(blob.data, blob.len, 0, &decoded,
                                        &decoded_type, &attributes, &attribute_count));
            if (decoded != NULL) {
                TEST_CHECK_MSG(lv_value_equal(decoded, value),
                               "sample %s encode/decode value", sample->key);
            }
            if (decoded != NULL && decoded_type != NULL) {
                TEST_OK(csm_arg_build_blob(decoded, decoded_type, NULL, 0, &rebuilt));
                TEST_CHECK_MSG(rebuilt.len == blob.len &&
                                   (blob.len == 0 ||
                                    memcmp(rebuilt.data, blob.data, blob.len) == 0),
                               "sample %s re-encoded blob differs", sample->key);
            }
            free_decoded(decoded, decoded_type, attributes, attribute_count);
        }
        csm_arg_bytes_free(&blob);
        csm_arg_bytes_free(&rebuilt);
        csm_arg_value_release(value);
        csm_arg_type_release(type);
    }
}

static void test_blob_size_matches_parse(void)
{
    uint8_t raw[LV_BLOB_BUFFER];
    size_t index;
    for (index = 0; index < LV_VARIANT_SAMPLE_COUNT; ++index) {
        const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[index];
        size_t raw_len = decode_sample_hex(sample->blob_hex, raw, sizeof(raw));
        csm_arg_parsed_variant_t parsed;
        size_t blob_size = 0;
        memset(&parsed, 0, sizeof(parsed));
        TEST_OK(csm_arg_parse_blob(raw, raw_len, 0, &parsed));
        TEST_OK(csm_arg_blob_size(raw, raw_len, 0, &blob_size));
        TEST_U64_EQ(blob_size, parsed.size);
        TEST_U64_EQ(blob_size, raw_len);
        csm_arg_parsed_variant_free(&parsed);
    }
}

/* ---- Codec features ---- */

static csm_arg_type_t *type_variant_named(const char *name)
{
    csm_arg_type_t *unnamed = csm_arg_type_variant();
    csm_arg_type_t *named = csm_arg_type_named(unnamed, csm_arg_str_view_cstr(name));
    csm_arg_type_release(unnamed);
    return named;
}

static void test_nested_variant_round_trip(void)
{
    csm_arg_type_t *inner_type = lv_type("i32");
    csm_arg_type_t *named_inner = csm_arg_type_named(inner_type,
                                                      csm_arg_str_view_cstr("inner"));
    csm_arg_value_t *inner_value = csm_arg_value_int(1);
    csm_arg_bytes_t inner_blob = {NULL, 0};
    csm_arg_type_t *outer_type = type_variant_named("v");
    csm_arg_value_t *outer_value = NULL;
    csm_arg_bytes_t outer_blob = {NULL, 0};
    csm_arg_bytes_t rebuilt = {NULL, 0};
    csm_arg_value_t *decoded = NULL;
    csm_arg_type_t *decoded_type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;

    csm_arg_type_release(inner_type);
    TEST_CHECK(named_inner != NULL);
    TEST_OK(csm_arg_build_blob(inner_value, named_inner, NULL, 0, &inner_blob));
    csm_arg_value_release(inner_value);

    TEST_CHECK(outer_type != NULL);
    outer_value = csm_arg_value_bytes(inner_blob.data, inner_blob.len);
    TEST_CHECK(outer_value != NULL);
    TEST_OK(csm_arg_build_blob(outer_value, outer_type, NULL, 0, &outer_blob));
    TEST_OK(csm_arg_decode_blob(outer_blob.data, outer_blob.len, 0, &decoded,
                                &decoded_type, &attributes, &attribute_count));
    TEST_U64_EQ(attribute_count, 0);
    TEST_CHECK(decoded != NULL && csm_arg_value_kind(decoded) == CSM_ARG_VALUE_BYTES);
    if (decoded != NULL) {
        csm_arg_bytes_view_t bytes = csm_arg_value_bytes_get(decoded);
        TEST_U64_EQ(bytes.len, inner_blob.len);
        TEST_CHECK(bytes.len == inner_blob.len &&
                   memcmp(bytes.data, inner_blob.data, inner_blob.len) == 0);
    }
    TEST_CHECK(decoded_type != NULL &&
               csm_arg_type_code(decoded_type) == CSM_ARG_TYPE_VARIANT);
    if (decoded_type != NULL) {
        csm_arg_str_view_t name = csm_arg_type_name(decoded_type);
        TEST_U64_EQ(name.len, 1);
        TEST_CHECK(name.len == 1 && name.data[0] == 'v');
        if (decoded != NULL) {
            TEST_OK(csm_arg_build_blob(decoded, decoded_type, NULL, 0, &rebuilt));
            TEST_CHECK(rebuilt.len == outer_blob.len &&
                       memcmp(rebuilt.data, outer_blob.data, outer_blob.len) == 0);
        }
    }
    free_decoded(decoded, decoded_type, attributes, attribute_count);
    csm_arg_bytes_free(&rebuilt);
    csm_arg_bytes_free(&outer_blob);
    csm_arg_value_release(outer_value);
    csm_arg_type_release(outer_type);
    csm_arg_bytes_free(&inner_blob);
    csm_arg_type_release(named_inner);
}

static void test_attributes_round_trip(void)
{
    csm_arg_type_t *type = lv_type("i32");
    csm_arg_value_t *value = csm_arg_value_int(1);
    csm_arg_value_t *attribute_value = csm_arg_value_int(7);
    csm_arg_bytes_t attribute_blob = {NULL, 0};
    csm_arg_variant_attribute_view_t attribute;
    csm_arg_bytes_t blob = {NULL, 0};
    csm_arg_parsed_variant_t parsed;
    csm_arg_value_t *decoded = NULL;
    csm_arg_type_t *decoded_type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;

    TEST_OK(csm_arg_build_blob(attribute_value, type, NULL, 0, &attribute_blob));
    csm_arg_value_release(attribute_value);
    attribute.name = csm_arg_str_view_cstr("at");
    attribute.blob.data = attribute_blob.data;
    attribute.blob.len = attribute_blob.len;

    TEST_OK(csm_arg_build_blob(value, type, &attribute, 1, &blob));
    memset(&parsed, 0, sizeof(parsed));
    TEST_OK(csm_arg_parse_blob(blob.data, blob.len, 0, &parsed));
    TEST_U64_EQ(parsed.attribute_count, 1);
    if (parsed.attribute_count == 1) {
        TEST_CHECK(lv_view_eq(parsed.attributes[0].name, "at"));
        TEST_CHECK(lv_bytes_view_eq(parsed.attributes[0].blob, attribute.blob));
    }
    csm_arg_parsed_variant_free(&parsed);

    TEST_OK(csm_arg_decode_blob(blob.data, blob.len, 0, &decoded, &decoded_type,
                                &attributes, &attribute_count));
    TEST_U64_EQ(attribute_count, 1);
    TEST_CHECK(decoded != NULL && csm_arg_value_kind(decoded) == CSM_ARG_VALUE_INT &&
               csm_arg_value_int64(decoded) == 1);
    TEST_CHECK(decoded_type != NULL &&
               csm_arg_type_code(decoded_type) == CSM_ARG_TYPE_I32);
    if (attribute_count == 1 && attributes != NULL) {
        csm_arg_str_view_t name = csm_arg_str_view_of(attributes[0].name.data,
                                                       attributes[0].name.len);
        TEST_STR_EQ(name, "at");
        TEST_CHECK(attributes[0].value != NULL &&
                   csm_arg_value_kind(attributes[0].value) == CSM_ARG_VALUE_INT &&
                   csm_arg_value_int64(attributes[0].value) == 7);
        TEST_CHECK(attributes[0].type != NULL &&
                   csm_arg_type_code(attributes[0].type) == CSM_ARG_TYPE_I32);
    }
    free_decoded(decoded, decoded_type, attributes, attribute_count);
    csm_arg_bytes_free(&blob);
    csm_arg_bytes_free(&attribute_blob);
    csm_arg_value_release(value);
    csm_arg_type_release(type);
}

static void test_empty_variant(void)
{
    csm_arg_bytes_view_t empty = csm_arg_empty_variant_blob();
    csm_arg_type_t *type = csm_arg_type_null();
    csm_arg_bytes_t blob = {NULL, 0};
    csm_arg_value_t *null_value = csm_arg_value_null();
    csm_arg_value_t *decoded = NULL;
    csm_arg_type_t *decoded_type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;

    TEST_BYTES_HEX_EQ(empty.data, empty.len,
                      "2600800000000001000400000001000000000000");
    TEST_OK(csm_arg_build_blob(NULL, type, NULL, 0, &blob));
    TEST_BYTES_HEX_EQ(blob.data, blob.len, "2600800000000001000400000001000000000000");
    csm_arg_bytes_free(&blob);
    TEST_OK(csm_arg_build_blob(null_value, type, NULL, 0, &blob));
    TEST_BYTES_HEX_EQ(blob.data, blob.len, "2600800000000001000400000001000000000000");
    TEST_OK(csm_arg_decode_blob(blob.data, blob.len, 0, &decoded, &decoded_type,
                                &attributes, &attribute_count));
    TEST_CHECK(decoded != NULL && csm_arg_value_kind(decoded) == CSM_ARG_VALUE_NULL);
    TEST_CHECK(decoded_type != NULL &&
               csm_arg_type_code(decoded_type) == CSM_ARG_TYPE_NULL);
    TEST_U64_EQ(attribute_count, 0);
    free_decoded(decoded, decoded_type, attributes, attribute_count);
    csm_arg_bytes_free(&blob);
    csm_arg_value_release(null_value);
    csm_arg_type_release(type);
}

static void test_path_components_round_trip(void)
{
    csm_arg_str_list_t list;
    csm_arg_str_t path = {NULL, 0};
    memset(&list, 0, sizeof(list));
    TEST_OK(csm_arg_path_components(csm_arg_str_view_cstr("C:\\temp\\a.txt"), &list));
    TEST_U64_EQ(list.count, 3);
    if (list.count == 3) {
        TEST_STR_EQ(csm_arg_str_view_of(list.items[0].data, list.items[0].len), "C");
        TEST_STR_EQ(csm_arg_str_view_of(list.items[1].data, list.items[1].len), "temp");
        TEST_STR_EQ(csm_arg_str_view_of(list.items[2].data, list.items[2].len), "a.txt");
    }
    {
        csm_arg_str_view_t views[3];
        size_t index;
        for (index = 0; index < list.count && index < 3; ++index) {
            views[index] = csm_arg_str_view_of(list.items[index].data,
                                               list.items[index].len);
        }
        TEST_OK(csm_arg_components_to_path(views, list.count, &path));
    }
    TEST_STR_EQ(csm_arg_str_view_of(path.data, path.len), "C:\\temp\\a.txt");
    csm_arg_str_free(&path);
    csm_arg_str_list_free(&list);

    memset(&list, 0, sizeof(list));
    TEST_OK(csm_arg_path_components(csm_arg_str_view_cstr("/usr/local/bin"), &list));
    TEST_U64_EQ(list.count, 3);
    if (list.count == 3) {
        TEST_STR_EQ(csm_arg_str_view_of(list.items[0].data, list.items[0].len), "usr");
        TEST_STR_EQ(csm_arg_str_view_of(list.items[1].data, list.items[1].len), "local");
        TEST_STR_EQ(csm_arg_str_view_of(list.items[2].data, list.items[2].len), "bin");
    }
    {
        csm_arg_str_view_t views[3];
        size_t index;
        for (index = 0; index < list.count && index < 3; ++index) {
            views[index] = csm_arg_str_view_of(list.items[index].data,
                                               list.items[index].len);
        }
        TEST_OK(csm_arg_components_to_path(views, list.count, &path));
    }
    TEST_STR_EQ(csm_arg_str_view_of(path.data, path.len), "usr/local/bin");
    csm_arg_str_free(&path);
    csm_arg_str_list_free(&list);
}

static void test_timestamp_helpers(void)
{
    csm_arg_type_t *type = lv_type("timestamp");
    csm_arg_value_t *value = csm_arg_value_timestamp(1, (uint64_t)1 << 63);
    csm_arg_bytes_t data = {NULL, 0};
    csm_arg_value_t *decoded = NULL;
    size_t next_offset = 0;
    csm_arg_bytes_t blob = {NULL, 0};
    csm_arg_value_t *decoded_blob = NULL;
    csm_arg_type_t *decoded_type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;

    TEST_OK(csm_arg_encode_data(type, value, &data));
    TEST_BYTES_HEX_EQ(data.data, data.len, "00000000000000018000000000000000");
    TEST_OK(csm_arg_decode_data(type, data.data, data.len, 0, &decoded, &next_offset));
    TEST_U64_EQ(next_offset, 16);
    TEST_CHECK(decoded != NULL && lv_value_equal(decoded, value));
    csm_arg_value_release(decoded);
    csm_arg_bytes_free(&data);

    TEST_OK(csm_arg_build_blob(value, type, NULL, 0, &blob));
    TEST_OK(csm_arg_decode_blob(blob.data, blob.len, 0, &decoded_blob, &decoded_type,
                                &attributes, &attribute_count));
    TEST_CHECK(decoded_blob != NULL && lv_value_equal(decoded_blob, value));
    TEST_CHECK(decoded_type != NULL &&
               csm_arg_type_code(decoded_type) == CSM_ARG_TYPE_WAVEFORM &&
               csm_arg_type_subtype(decoded_type) == CSM_ARG_SUBTYPE_TIMESTAMP);
    free_decoded(decoded_blob, decoded_type, attributes, attribute_count);
    csm_arg_bytes_free(&blob);
    csm_arg_value_release(value);
    csm_arg_type_release(type);
}

static void test_infer_types(void)
{
    csm_arg_type_t *type = NULL;
    csm_arg_value_t *value;
    static const size_t dims2[] = {2, 2};
    int64_t counter = 1;

    value = csm_arg_value_bool(1);
    check_inferred_shape(value, CSM_ARG_TYPE_BOOLEAN, 0, 0);
    csm_arg_value_release(value);

    value = csm_arg_value_int(1);
    check_inferred_shape(value, CSM_ARG_TYPE_I32, 0, 0);
    csm_arg_value_release(value);

    value = csm_arg_value_float(1.0);
    check_inferred_shape(value, CSM_ARG_TYPE_DBL, 0, 0);
    csm_arg_value_release(value);

    value = csm_arg_value_string("a", 1);
    check_inferred_shape(value, CSM_ARG_TYPE_STRING, 0, 0);
    csm_arg_value_release(value);

    value = lv_value("array_i32");
    check_inferred_shape(value, CSM_ARG_TYPE_ARRAY, 1, CSM_ARG_TYPE_I32);
    csm_arg_value_release(value);

    value = make_shape_value(2, dims2, &counter);
    TEST_CHECK(value != NULL);
    check_inferred_shape(value, CSM_ARG_TYPE_ARRAY, 2, CSM_ARG_TYPE_I32);
    csm_arg_value_release(value);

    TEST_OK(csm_arg_type_infer(NULL, &type));
    TEST_CHECK(type != NULL &&
               csm_arg_type_code(type) == CSM_ARG_TYPE_NULL);
    csm_arg_type_release(type);
}

static void test_infer_nested_and_empty_arrays(void)
{
    size_t dims[4];
    int64_t counter;
    csm_arg_value_t *value;
    csm_arg_type_t *type;
    csm_arg_bytes_t blob = {NULL, 0};
    csm_arg_value_t *decoded = NULL;
    csm_arg_type_t *decoded_type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;

    dims[0] = 1; dims[1] = 1; dims[2] = 1;
    counter = 1;
    value = make_shape_value(3, dims, &counter);
    TEST_CHECK(value != NULL);
    check_inferred_shape(value, CSM_ARG_TYPE_ARRAY, 3, CSM_ARG_TYPE_I32);
    csm_arg_value_release(value);

    dims[0] = 1; dims[1] = 1; dims[2] = 1; dims[3] = 2;
    counter = 1;
    value = make_shape_value(4, dims, &counter);
    TEST_CHECK(value != NULL);
    check_inferred_shape(value, CSM_ARG_TYPE_ARRAY, 4, CSM_ARG_TYPE_I32);
    csm_arg_value_release(value);

    value = csm_arg_value_array();
    check_inferred_shape(value, CSM_ARG_TYPE_ARRAY, 1, CSM_ARG_TYPE_DBL);
    csm_arg_value_release(value);

    {
        csm_arg_value_t *two_empty = csm_arg_value_array();
        TEST_CHECK(two_empty != NULL);
        TEST_CHECK(lv_array_push(two_empty, csm_arg_value_array()));
        TEST_CHECK(lv_array_push(two_empty, csm_arg_value_array()));
        check_inferred_shape(two_empty, CSM_ARG_TYPE_ARRAY, 2, CSM_ARG_TYPE_DBL);
        csm_arg_value_release(two_empty);
    }

    /* Ragged values are rejected when inferring the type. */
    value = make_ragged_matrix();
    TEST_CHECK(value != NULL);
    type = NULL;
    TEST_FORMAT_ERROR(csm_arg_type_infer(value, &type));
    TEST_CHECK(type == NULL);
    csm_arg_value_release(value);

    /* An inferred 3D array round-trips through the blob codec. */
    value = lv_value("array_u8_3d");
    TEST_CHECK(value != NULL);
    TEST_OK(csm_arg_type_infer(value, &type));
    TEST_OK(csm_arg_build_blob(value, type, NULL, 0, &blob));
    TEST_OK(csm_arg_decode_blob(blob.data, blob.len, 0, &decoded, &decoded_type,
                                &attributes, &attribute_count));
    TEST_CHECK(decoded != NULL && lv_value_equal(decoded, value));
    TEST_CHECK(decoded_type != NULL && csm_arg_type_equal(decoded_type, type));
    free_decoded(decoded, decoded_type, attributes, attribute_count);
    csm_arg_bytes_free(&blob);
    csm_arg_type_release(type);
    csm_arg_value_release(value);
}

static void test_checked_array_shape(void)
{
    csm_arg_value_t *rect = lv_value("array_dbl_2d");
    csm_arg_value_t *ragged = make_ragged_matrix();
    csm_arg_value_t *flat = lv_value("array_i32");
    int64_t shape[2] = {-1, -1};
    csm_arg_type_t *two_d = lv_type("api:array_i32_2d");
    csm_arg_bytes_t blob = {NULL, 0};

    TEST_CHECK(rect != NULL && ragged != NULL && flat != NULL && two_d != NULL);
    TEST_OK(csm_arg_checked_array_shape(rect, 2, shape));
    TEST_INT_EQ(shape[0], 2);
    TEST_INT_EQ(shape[1], 2);
    TEST_FORMAT_ERROR(csm_arg_checked_array_shape(ragged, 2, shape));
    TEST_FORMAT_ERROR(csm_arg_checked_array_shape(flat, 2, shape));
    TEST_FORMAT_ERROR(csm_arg_build_blob(ragged, two_d, NULL, 0, &blob));
    TEST_FORMAT_ERROR(csm_arg_build_blob(flat, two_d, NULL, 0, &blob));
    csm_arg_bytes_free(&blob);

    /* A rectangular 2D value still encodes and decodes. */
    {
        static const int64_t row0[] = {1, 2};
        static const int64_t row1[] = {3, 4};
        csm_arg_value_t *rectangle = csm_arg_value_array();
        csm_arg_value_t *decoded = NULL;
        csm_arg_type_t *decoded_type = NULL;
        csm_arg_decoded_attribute_t *attributes = NULL;
        size_t attribute_count = 0;
        TEST_CHECK(rectangle != NULL);
        TEST_CHECK(lv_array_push(rectangle, lv_array_i64(row0, 2)));
        TEST_CHECK(lv_array_push(rectangle, lv_array_i64(row1, 2)));
        TEST_OK(csm_arg_build_blob(rectangle, two_d, NULL, 0, &blob));
        TEST_OK(csm_arg_decode_blob(blob.data, blob.len, 0, &decoded, &decoded_type,
                                    &attributes, &attribute_count));
        TEST_CHECK(decoded != NULL && lv_value_equal(decoded, rectangle));
        free_decoded(decoded, decoded_type, attributes, attribute_count);
        csm_arg_bytes_free(&blob);
        csm_arg_value_release(rectangle);
    }

    csm_arg_type_release(two_d);
    csm_arg_value_release(flat);
    csm_arg_value_release(ragged);
    csm_arg_value_release(rect);
}

static void test_infer_cluster_from_error(void)
{
    csm_arg_type_t *inferred = NULL;
    csm_arg_type_t *inferred2 = NULL;
    csm_arg_value_t *value = csm_arg_value_error(1, -1, csm_arg_str_view_cstr("src"));
    csm_arg_bytes_t blob = {NULL, 0};
    csm_arg_value_t *decoded = NULL;
    csm_arg_type_t *decoded_type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;
    TEST_CHECK(value != NULL);
    TEST_OK(csm_arg_type_infer(value, &inferred));
    if (inferred != NULL) {
        TEST_U64_EQ(csm_arg_type_code(inferred), CSM_ARG_TYPE_CLUSTER);
        TEST_U64_EQ(csm_arg_type_field_count(inferred), 3);
        if (csm_arg_type_field_count(inferred) == 3) {
            TEST_CHECK(lv_view_eq(csm_arg_type_field_name(inferred, 0), "status"));
            TEST_CHECK(lv_view_eq(csm_arg_type_field_name(inferred, 1), "code"));
            TEST_CHECK(lv_view_eq(csm_arg_type_field_name(inferred, 2), "source"));
            TEST_CHECK(csm_arg_type_code(csm_arg_type_field_type(inferred, 0)) == CSM_ARG_TYPE_BOOLEAN);
            TEST_CHECK(csm_arg_type_code(csm_arg_type_field_type(inferred, 1)) == CSM_ARG_TYPE_I32);
            TEST_CHECK(csm_arg_type_code(csm_arg_type_field_type(inferred, 2)) == CSM_ARG_TYPE_STRING);
        }
    }
    TEST_OK(csm_arg_build_blob(value, inferred, NULL, 0, &blob));
    TEST_OK(csm_arg_decode_blob(blob.data, blob.len, 0, &decoded, &decoded_type,
                                &attributes, &attribute_count));
    TEST_CHECK(decoded != NULL && lv_value_equal(decoded, value));
    TEST_CHECK(decoded_type != NULL &&
               csm_arg_type_code(decoded_type) == CSM_ARG_TYPE_CLUSTER);
    if (decoded_type != NULL && csm_arg_type_field_count(decoded_type) == 3) {
        TEST_CHECK(lv_view_eq(csm_arg_type_field_name(decoded_type, 0), "status"));
        TEST_CHECK(lv_view_eq(csm_arg_type_field_name(decoded_type, 1), "code"));
        TEST_CHECK(lv_view_eq(csm_arg_type_field_name(decoded_type, 2), "source"));
        TEST_CHECK(csm_arg_type_code(csm_arg_type_field_type(decoded_type, 0)) ==
                   CSM_ARG_TYPE_BOOLEAN);
        TEST_CHECK(csm_arg_type_code(csm_arg_type_field_type(decoded_type, 1)) ==
                   CSM_ARG_TYPE_I32);
        TEST_CHECK(csm_arg_type_code(csm_arg_type_field_type(decoded_type, 2)) ==
                   CSM_ARG_TYPE_STRING);
    } else {
        TEST_CHECK(decoded_type != NULL &&
                   csm_arg_type_field_count(decoded_type) == 3);
    }
    (void)inferred2;
    free_decoded(decoded, decoded_type, attributes, attribute_count);
    csm_arg_bytes_free(&blob);
    csm_arg_type_release(inferred);
    csm_arg_value_release(value);
}

static void test_waveform_round_trip(void)
{
    static const double samples[] = {1.0, 2.0, 3.0};
    csm_arg_bytes_view_t empty = csm_arg_empty_variant_blob();
    csm_arg_type_t *type = lv_type("waveform");
    csm_arg_value_t *value = lv_make_waveform(0, 0, 0.25, samples, 3,
                                              0, 0, "", empty.data, empty.len);
    csm_arg_bytes_t blob = {NULL, 0};
    csm_arg_value_t *decoded = NULL;
    csm_arg_type_t *decoded_type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;
    const csm_arg_waveform_t *waveform;

    TEST_CHECK(type != NULL && value != NULL);
    TEST_OK(csm_arg_build_blob(value, type, NULL, 0, &blob));
    TEST_OK(csm_arg_decode_blob(blob.data, blob.len, 0, &decoded, &decoded_type,
                                &attributes, &attribute_count));
    TEST_CHECK(decoded != NULL && csm_arg_value_kind(decoded) == CSM_ARG_VALUE_WAVEFORM);
    if (decoded != NULL) {
        waveform = csm_arg_value_waveform_get(decoded);
        TEST_CHECK(waveform != NULL);
        if (waveform != NULL) {
            TEST_DOUBLE_EQ(waveform->dt, 0.25);
            TEST_U64_EQ(csm_arg_value_array_count(waveform->samples), 3);
            if (csm_arg_value_array_count(waveform->samples) == 3) {
                TEST_DOUBLE_EQ(csm_arg_value_double(csm_arg_value_array_at(waveform->samples, 0)), 1.0);
                TEST_DOUBLE_EQ(csm_arg_value_double(csm_arg_value_array_at(waveform->samples, 1)), 2.0);
                TEST_DOUBLE_EQ(csm_arg_value_double(csm_arg_value_array_at(waveform->samples, 2)), 3.0);
            }
            TEST_CHECK(waveform->error.status == 0 && waveform->error.code == 0);
            TEST_U64_EQ(waveform->attributes.len, empty.len);
        }
        TEST_CHECK(lv_value_equal(decoded, value));
    }
    free_decoded(decoded, decoded_type, attributes, attribute_count);
    csm_arg_bytes_free(&blob);
    csm_arg_value_release(value);
    csm_arg_type_release(type);
}

static void test_waveform_array_round_trip(void)
{
    static const double first_y[] = {1.0};
    static const double second_y[] = {1.0, 2.0, 3.0};
    csm_arg_bytes_view_t empty = csm_arg_empty_variant_blob();
    csm_arg_bytes_view_t second_attributes_view = {NULL, 0};
    csm_arg_type_t *waveform_type = lv_type("waveform");
    csm_arg_type_t *array_type = csm_arg_type_array(waveform_type, 1);
    csm_arg_value_t *first = lv_make_waveform(0, 0, 0.1, first_y, 1,
                                              0, 0, "", empty.data, empty.len);
    csm_arg_value_t *second_attributes = csm_arg_value_int(7);
    csm_arg_type_t *i32 = lv_type("i32");
    csm_arg_bytes_t second_attributes_blob = {NULL, 0};
    csm_arg_value_t *second;
    csm_arg_value_t *array = csm_arg_value_array();
    csm_arg_value_t *expected = csm_arg_value_array();
    csm_arg_bytes_t blob = {NULL, 0};
    csm_arg_value_t *decoded = NULL;
    csm_arg_type_t *decoded_type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;

    TEST_CHECK(waveform_type != NULL && array_type != NULL && first != NULL &&
               array != NULL && expected != NULL);
    TEST_OK(csm_arg_build_blob(second_attributes, i32, NULL, 0, &second_attributes_blob));
    second_attributes_view.data = second_attributes_blob.data;
    second_attributes_view.len = second_attributes_blob.len;
    second = lv_make_waveform(10, 0, 0.5, second_y, 3, 1, -5, "bad waveform",
                              second_attributes_blob.data, second_attributes_blob.len);
    TEST_CHECK(second != NULL);
    TEST_CHECK(lv_array_push(expected, csm_arg_value_copy(first)));
    TEST_CHECK(lv_array_push(expected, csm_arg_value_copy(second)));
    TEST_CHECK(lv_array_push(array, first));
    first = NULL;
    TEST_CHECK(lv_array_push(array, second));
    second = NULL;

    TEST_OK(csm_arg_build_blob(array, array_type, NULL, 0, &blob));
    TEST_OK(csm_arg_decode_blob(blob.data, blob.len, 0, &decoded, &decoded_type,
                                &attributes, &attribute_count));
    TEST_CHECK(decoded != NULL && csm_arg_value_kind(decoded) == CSM_ARG_VALUE_ARRAY);
    if (decoded != NULL) {
        TEST_U64_EQ(csm_arg_value_array_count(decoded), 2);
        TEST_CHECK(lv_value_equal(decoded, expected));
        if (csm_arg_value_array_count(decoded) == 2) {
            const csm_arg_value_t *item1 = csm_arg_value_array_at(decoded, 1);
            const csm_arg_waveform_t *wf = csm_arg_value_waveform_get(item1);
            TEST_CHECK(wf != NULL);
            if (wf != NULL) {
                csm_arg_str_view_t source = csm_arg_str_view_of(wf->error.source.data,
                                                                 wf->error.source.len);
                TEST_INT_EQ(wf->error.status, 1);
                TEST_INT_EQ(wf->error.code, -5);
                TEST_STR_EQ(source, "bad waveform");
                {
                    csm_arg_bytes_view_t attributes_view;
                    attributes_view.data = wf->attributes.data;
                    attributes_view.len = wf->attributes.len;
                    TEST_CHECK(lv_bytes_view_eq(attributes_view, second_attributes_view));
                }
            }
        }
    }
    TEST_CHECK(decoded_type != NULL &&
               csm_arg_type_code(decoded_type) == CSM_ARG_TYPE_ARRAY);
    free_decoded(decoded, decoded_type, attributes, attribute_count);
    csm_arg_bytes_free(&blob);
    csm_arg_value_release(expected);
    csm_arg_value_release(array);
    csm_arg_bytes_free(&second_attributes_blob);
    csm_arg_value_release(second_attributes);
    csm_arg_type_release(i32);
    csm_arg_type_release(array_type);
    csm_arg_type_release(waveform_type);
}

/* ---- Bounds and malformed inputs ---- */

static const struct {
    const char *name;
    const char *hex;
} MALFORMED[] = {
    {"record count 0xFFFFFFFF", "26008000FFFFFFFF"},
    {"record size past end", "2600800000000001FFFF0003"},
    {"array element count huge (Null element)",
     "2600800000000002"
     "00040000"
     "000C00400001FFFFFFFF0000"
     "00010001"
     "7FFFFFFF"
     "00000000"},
    {"array element count huge (fixed element)",
     "2600800000000002"
     "0005000300"
     "000C00400001FFFFFFFF0000"
     "00010001"
     "0FFFFFFF"
     "00000000"},
    {"negative string length",
     "2600800000000001"
     "00080030FFFFFFFF"
     "00010000"
     "FFFFFFFF"
     "00000000"},
    {"negative array dimension",
     "2600800000000002"
     "0005000300"
     "000C00400001FFFFFFFF0000"
     "00010001"
     "FFFFFFFF"
     "00000000"},
    {"record references itself",
     "2600800000000001"
     "0008005000010000"
     "00010000"
     "00000000"},
    {"attribute count above limit",
     "2600800000000001"
     "0005000300"
     "00010000"
     "00000001"
     "FFFFFFFF"},
    {"cluster field count exceeds record",
     "2600800000000001"
     "0008005027100000"
     "00010000"
     "00000000"},
    {"path rest_size huge",
     "2600800000000001"
     "000C0032FFFFFFFF"
     "00010000"
     "50544830FFFFFFFF"
     "00000000"},
    {"path component count huge",
     "2600800000000001"
     "000C0032FFFFFFFF"
     "00010000"
     "5054483000000004FFFFFFFF"
     "00000000"},
    {"enum item count exceeds record",
     "2600800000000001"
     "0007001500FFFF"
     "00010000"
     "00000000"},
};

static void test_malformed_blobs_are_rejected(void)
{
    uint8_t raw[512];
    size_t index;
    clock_t started = clock();
    double elapsed;
    for (index = 0; index < sizeof(MALFORMED) / sizeof(MALFORMED[0]); ++index) {
        size_t raw_len = decode_sample_hex(MALFORMED[index].hex, raw, sizeof(raw));
        csm_arg_parsed_variant_t parsed;
        csm_arg_value_t *value = NULL;
        csm_arg_type_t *type = NULL;
        csm_arg_decoded_attribute_t *attributes = NULL;
        size_t attribute_count = 0;
        size_t blob_size = 0;
        memset(&parsed, 0, sizeof(parsed));
        TEST_FORMAT_ERROR(csm_arg_parse_blob(raw, raw_len, 0, &parsed));
        TEST_CHECK_MSG(parsed.type == NULL && parsed.attributes == NULL,
                       "malformed parse result: %s", MALFORMED[index].name);
        csm_arg_parsed_variant_free(&parsed);
        TEST_FORMAT_ERROR(csm_arg_decode_blob(raw, raw_len, 0, &value, &type,
                                              &attributes, &attribute_count));
        free_decoded(value, type, attributes, attribute_count);
        TEST_FORMAT_ERROR(csm_arg_blob_size(raw, raw_len, 0, &blob_size));
    }
    /* Huge declared counts must not turn into long loops. */
    elapsed = (double)(clock() - started) / CLOCKS_PER_SEC;
    TEST_CHECK_MSG(elapsed < 5.0, "malformed inputs took %.2f s", elapsed);
}

static void test_every_truncation_is_rejected(void)
{
    uint8_t raw[LV_BLOB_BUFFER];
    size_t index;
    for (index = 0; index < LV_VARIANT_SAMPLE_COUNT; ++index) {
        const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[index];
        size_t raw_len = decode_sample_hex(sample->blob_hex, raw, sizeof(raw));
        size_t length;
        for (length = 1; length < raw_len; ++length) {
            csm_arg_parsed_variant_t parsed;
            csm_arg_value_t *value = NULL;
            csm_arg_type_t *type = NULL;
            csm_arg_decoded_attribute_t *attributes = NULL;
            size_t attribute_count = 0;
            memset(&parsed, 0, sizeof(parsed));
            TEST_FORMAT_ERROR(csm_arg_parse_blob(raw, length, 0, &parsed));
            csm_arg_parsed_variant_free(&parsed);
            TEST_FORMAT_ERROR(csm_arg_decode_blob(raw, length, 0, &value, &type,
                                                  &attributes, &attribute_count));
            free_decoded(value, type, attributes, attribute_count);
        }
    }
}

static void test_empty_and_wrong_cookie_are_rejected(void)
{
    static const uint8_t empty_cases[][4] = {
        {0x00, 0x00, 0x00, 0x00},
        {0x26, 0x00, 0x00, 0x00},
        {0x26, 0x00, 0x80, 0x00}
    };
    static const size_t empty_lengths[] = {0, 1, 3};
    static const uint8_t wrong_cookie[] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01};
    csm_arg_parsed_variant_t parsed;
    csm_arg_value_t *value = NULL;
    csm_arg_type_t *type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;
    size_t blob_size = 0;
    size_t index;

    for (index = 0; index < 3; ++index) {
        memset(&parsed, 0, sizeof(parsed));
        TEST_FORMAT_ERROR(csm_arg_parse_blob(empty_cases[index], empty_lengths[index], 0, &parsed));
        csm_arg_parsed_variant_free(&parsed);
        TEST_FORMAT_ERROR(csm_arg_decode_blob(empty_cases[index], empty_lengths[index], 0,
                                              &value, &type, &attributes, &attribute_count));
        free_decoded(value, type, attributes, attribute_count);
        value = NULL; type = NULL; attributes = NULL; attribute_count = 0;
    }
    memset(&parsed, 0, sizeof(parsed));
    TEST_FORMAT_ERROR(csm_arg_parse_blob(wrong_cookie, sizeof(wrong_cookie), 0, &parsed));
    csm_arg_parsed_variant_free(&parsed);
    TEST_FORMAT_ERROR(csm_arg_blob_size(wrong_cookie, sizeof(wrong_cookie), 0, &blob_size));

    /* Unknown type code 0x99. */
    {
        static const uint8_t unknown_td[] = {0x00, 0x04, 0x00, 0x99};
        csm_arg_type_t *parsed_type = NULL;
        size_t next_offset = 0;
        TEST_FORMAT_ERROR(csm_arg_parse_td(unknown_td, sizeof(unknown_td), 0,
                                           &parsed_type, &next_offset));
        TEST_CHECK(parsed_type == NULL);
    }
}

/* ---- Depth limits and record-table chains ---- */

static size_t build_nested_empty_arrays(size_t levels, uint8_t *out, size_t capacity)
{
    size_t position = 0;
    size_t record_count = levels + 1;
    size_t index;
    uint32_t count32 = (uint32_t)record_count;
    if (capacity < 8 + 4 + levels * 12 + 4 + 4 + 8) {
        return 0;
    }
    out[position++] = 0x26; out[position++] = 0x00;
    out[position++] = 0x80; out[position++] = 0x00;
    out[position++] = (uint8_t)(count32 >> 24);
    out[position++] = (uint8_t)(count32 >> 16);
    out[position++] = (uint8_t)(count32 >> 8);
    out[position++] = (uint8_t)count32;
    /* [0] Null record */
    out[position++] = 0x00; out[position++] = 0x04;
    out[position++] = 0x00; out[position++] = 0x00;
    for (index = 1; index <= levels; ++index) {
        uint16_t child = (uint16_t)(index - 1);
        out[position++] = 0x00; out[position++] = 0x0C;
        out[position++] = 0x00; out[position++] = 0x40;
        out[position++] = 0x00; out[position++] = 0x01;
        out[position++] = 0xFF; out[position++] = 0xFF;
        out[position++] = 0xFF; out[position++] = 0xFF;
        out[position++] = (uint8_t)(child >> 8);
        out[position++] = (uint8_t)child;
    }
    out[position++] = 0x00; out[position++] = 0x01;
    out[position++] = (uint8_t)((record_count - 1) >> 8);
    out[position++] = (uint8_t)(record_count - 1);
    out[position++] = 0x00; out[position++] = 0x00;
    out[position++] = 0x00; out[position++] = 0x00;
    out[position++] = 0x00; out[position++] = 0x00;
    out[position++] = 0x00; out[position++] = 0x00;
    return position;
}

static void test_record_chain_depth_is_limited(void)
{
    uint8_t raw[2048];
    size_t length;
    csm_arg_parsed_variant_t parsed;
    size_t blob_size = 0;
    csm_arg_value_t *value = NULL;
    csm_arg_type_t *type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;

    length = build_nested_empty_arrays(3, raw, sizeof(raw));
    TEST_CHECK(length != 0);
    memset(&parsed, 0, sizeof(parsed));
    TEST_OK(csm_arg_parse_blob(raw, length, 0, &parsed));
    TEST_CHECK(parsed.type != NULL &&
               csm_arg_type_code(parsed.type) == CSM_ARG_TYPE_ARRAY &&
               csm_arg_type_ndims(parsed.type) == 1);
    csm_arg_parsed_variant_free(&parsed);

    length = build_nested_empty_arrays(64 + 8, raw, sizeof(raw));
    TEST_CHECK(length != 0);
    memset(&parsed, 0, sizeof(parsed));
    TEST_FORMAT_ERROR(csm_arg_parse_blob(raw, length, 0, &parsed));
    csm_arg_parsed_variant_free(&parsed);
    TEST_FORMAT_ERROR(csm_arg_blob_size(raw, length, 0, &blob_size));
    TEST_FORMAT_ERROR(csm_arg_decode_blob(raw, length, 0, &value, &type,
                                          &attributes, &attribute_count));
    free_decoded(value, type, attributes, attribute_count);
}

static csm_arg_bytes_t wrap_variant_api(const csm_arg_bytes_t *inner)
{
    csm_arg_type_t *variant_type = csm_arg_type_variant();
    csm_arg_value_t *variant_value = csm_arg_value_bytes(inner->data, inner->len);
    csm_arg_bytes_t blob = {NULL, 0};
    if (variant_type == NULL || variant_value == NULL ||
        csm_arg_build_blob(variant_value, variant_type, NULL, 0, &blob) != CSM_ARG_OK) {
        blob.data = NULL;
        blob.len = 0;
    }
    csm_arg_value_release(variant_value);
    csm_arg_type_release(variant_type);
    return blob;
}

static size_t wrap_variant_raw(const uint8_t *inner, size_t inner_len, size_t layers,
                               uint8_t *out, size_t capacity)
{
    size_t current_len = inner_len;
    size_t layer;
    if (inner_len > capacity) {
        return 0;
    }
    memcpy(out, inner, inner_len);
    for (layer = 0; layer < layers; ++layer) {
        uint8_t *next;
        size_t next_len = current_len + 20;
        if (next_len > capacity) {
            return 0;
        }
        next = (uint8_t *)malloc(next_len);
        if (next == NULL) {
            return 0;
        }
        next[0] = 0x26; next[1] = 0x00; next[2] = 0x80; next[3] = 0x00;
        next[4] = 0x00; next[5] = 0x00; next[6] = 0x00; next[7] = 0x01;
        next[8] = 0x00; next[9] = 0x04; next[10] = 0x00; next[11] = 0x53;
        next[12] = 0x00; next[13] = 0x01; next[14] = 0x00; next[15] = 0x00;
        memcpy(next + 16, out, current_len);
        next[16 + current_len] = 0x00;
        next[17 + current_len] = 0x00;
        next[18 + current_len] = 0x00;
        next[19 + current_len] = 0x00;
        memcpy(out, next, next_len);
        free(next);
        current_len = next_len;
    }
    return current_len;
}

static void test_nested_variant_depth(void)
{
    csm_arg_type_t *i32 = lv_type("i32");
    csm_arg_value_t *one = csm_arg_value_int(1);
    csm_arg_bytes_t blob = {NULL, 0};
    csm_arg_bytes_t temp = {NULL, 0};
    size_t layer;
    csm_arg_value_t *decoded = NULL;
    csm_arg_type_t *decoded_type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;
    uint8_t raw[2048];
    size_t raw_len;
    csm_arg_parsed_variant_t parsed;
    size_t blob_size = 0;

    /* Four legal variant layers are accepted through the public API. */
    TEST_OK(csm_arg_build_blob(one, i32, NULL, 0, &blob));
    for (layer = 0; layer < 4; ++layer) {
        temp = wrap_variant_api(&blob);
        csm_arg_bytes_free(&blob);
        blob = temp;
        TEST_CHECK(blob.data != NULL);
    }
    TEST_OK(csm_arg_decode_blob(blob.data, blob.len, 0, &decoded, &decoded_type,
                                &attributes, &attribute_count));
    TEST_CHECK(decoded != NULL && csm_arg_value_kind(decoded) == CSM_ARG_VALUE_BYTES);
    TEST_CHECK(decoded_type != NULL &&
               csm_arg_type_code(decoded_type) == CSM_ARG_TYPE_VARIANT);
    free_decoded(decoded, decoded_type, attributes, attribute_count);

    /* Raw bytes beyond the 64-layer limit are rejected without stack overflow. */
    raw_len = wrap_variant_raw(blob.data, blob.len, 80, raw, sizeof(raw));
    TEST_CHECK(raw_len != 0);
    memset(&parsed, 0, sizeof(parsed));
    TEST_FORMAT_ERROR(csm_arg_parse_blob(raw, raw_len, 0, &parsed));
    csm_arg_parsed_variant_free(&parsed);
    TEST_FORMAT_ERROR(csm_arg_blob_size(raw, raw_len, 0, &blob_size));
    decoded = NULL; decoded_type = NULL; attributes = NULL; attribute_count = 0;
    TEST_FORMAT_ERROR(csm_arg_decode_blob(raw, raw_len, 0, &decoded, &decoded_type,
                                          &attributes, &attribute_count));
    free_decoded(decoded, decoded_type, attributes, attribute_count);
    csm_arg_bytes_free(&blob);
    csm_arg_value_release(one);
    csm_arg_type_release(i32);
}

static int decodes_cleanly(const csm_arg_bytes_t *blob)
{
    csm_arg_value_t *value = NULL;
    csm_arg_type_t *type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;
    csm_arg_status_t status = csm_arg_decode_blob(blob->data, blob->len, 0, &value, &type,
                                                  &attributes, &attribute_count);
    free_decoded(value, type, attributes, attribute_count);
    return status == CSM_ARG_OK;
}

static void test_build_and_decode_share_depth_limit(void)
{
    csm_arg_type_t *i32 = lv_type("i32");
    csm_arg_value_t *one = csm_arg_value_int(1);
    csm_arg_bytes_t blob = {NULL, 0};
    size_t layers = 0;

    /* Wrapping stops exactly when the decoder would reject the result. */
    TEST_OK(csm_arg_build_blob(one, i32, NULL, 0, &blob));
    for (;;) {
        csm_arg_bytes_t wrapped = wrap_variant_api(&blob);
        if (wrapped.data == NULL) {
            break;
        }
        TEST_CHECK(decodes_cleanly(&wrapped));
        csm_arg_bytes_free(&blob);
        blob = wrapped;
        ++layers;
        if (layers > 200) {
            break;
        }
    }
    TEST_CHECK(layers == 64);
    TEST_CHECK(decodes_cleanly(&blob));

    /* The deepest buildable blob can no longer be attached as an attribute. */
    {
        csm_arg_variant_attribute_view_t attribute;
        csm_arg_bytes_t outer = {NULL, 0};
        attribute.name = csm_arg_str_view_cstr("deep");
        attribute.blob.data = blob.data;
        attribute.blob.len = blob.len;
        TEST_FORMAT_ERROR(csm_arg_build_blob(one, i32, &attribute, 1, &outer));
        csm_arg_bytes_free(&outer);
    }

    /* Attribute blobs must be complete variant blobs. */
    {
        static const uint8_t junk[] = {0x01, 0x02, 0x03};
        csm_arg_variant_attribute_view_t attribute;
        csm_arg_bytes_t outer = {NULL, 0};
        attribute.name = csm_arg_str_view_cstr("junk");
        attribute.blob.data = junk;
        attribute.blob.len = sizeof(junk);
        TEST_FORMAT_ERROR(csm_arg_build_blob(one, i32, &attribute, 1, &outer));
        csm_arg_bytes_free(&outer);
    }
    csm_arg_bytes_free(&blob);
    csm_arg_value_release(one);
    csm_arg_type_release(i32);
}

static uint32_t read_u32_be(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static void test_record_table_matches_blob(void)
{
    size_t index;
    for (index = 0; index < LV_VARIANT_SAMPLE_COUNT; ++index) {
        const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[index];
        csm_arg_type_t *type = lv_sample_type(sample->key);
        uint8_t blob[LV_BLOB_BUFFER];
        size_t blob_len = decode_sample_hex(sample->blob_hex, blob, sizeof(blob));
        csm_arg_bytes_t records = {NULL, 0};
        csm_arg_bytes_t td = {NULL, 0};
        csm_arg_type_t *root = NULL;
        size_t record_count = 0;
        size_t root_index = 99;
        size_t next_offset = 0;
        uint32_t declared;

        TEST_CHECK_MSG(type != NULL && blob_len >= 12, "sample %s", sample->key);
        if (type == NULL || blob_len < 12) {
            csm_arg_type_release(type);
            continue;
        }
        declared = read_u32_be(blob + 4);
        TEST_OK(csm_arg_build_record_table(type, &records, &record_count, &root_index));
        TEST_U64_EQ(record_count, declared);
        TEST_U64_EQ(root_index, record_count - 1u);
        TEST_CHECK_MSG(records.len + 12u <= blob_len &&
                           memcmp(records.data, blob + 8, records.len) == 0,
                       "sample %s record table differs from blob", sample->key);

        TEST_OK(csm_arg_parse_record_table(blob, blob_len, 8, declared, &root, &next_offset));
        TEST_U64_EQ(next_offset, 8u + records.len);
        if (root != NULL) {
            TEST_OK(csm_arg_build_td(root, &td));
            TEST_BYTES_HEX_EQ(td.data, td.len, sample->td_hex);
        }
        csm_arg_bytes_free(&td);
        csm_arg_type_release(root);
        root = NULL;

        TEST_FORMAT_ERROR(csm_arg_parse_record_table(blob, 8u + records.len - 1u, 8, declared,
                                                     &root, &next_offset));
        TEST_CHECK(root == NULL && next_offset == 0);
        csm_arg_bytes_free(&records);
        csm_arg_type_release(type);
    }
}

static void test_record_table_builds_from_records(void)
{
    csm_arg_type_t *i32 = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    csm_arg_type_t *str = csm_arg_type_string();
    csm_arg_type_t *a = csm_arg_type_named(i32, csm_arg_str_view_cstr("a"));
    csm_arg_type_t *b = csm_arg_type_named(str, csm_arg_str_view_cstr("b"));
    csm_arg_field_t fields[2];
    csm_arg_type_t *cluster;
    csm_arg_type_t *array;
    csm_arg_bytes_t table = {NULL, 0};
    csm_arg_bytes_t rec = {NULL, 0};
    csm_arg_type_t *root = NULL;
    uint8_t joined[256];
    size_t joined_len = 0;
    size_t record_count = 0;
    size_t next_offset = 0;
    static const uint16_t cluster_children[] = {0, 1};
    static const uint16_t array_child[] = {2};
    static const uint16_t forward_child[] = {1};

    fields[0].name = csm_arg_str_view_cstr("a");
    fields[0].type = i32;
    fields[1].name = csm_arg_str_view_cstr("b");
    fields[1].type = str;
    cluster = csm_arg_type_cluster(fields, 2);
    array = csm_arg_type_array(cluster, 1);
    TEST_CHECK(a != NULL && b != NULL && cluster != NULL && array != NULL);

    TEST_OK(csm_arg_build_record_table(array, &table, &record_count, NULL));
    TEST_U64_EQ(record_count, 4);

#define APPEND_RECORD(expr)                                                        \
    do {                                                                           \
        TEST_OK(expr);                                                             \
        if (rec.data != NULL && joined_len + rec.len <= sizeof(joined)) {          \
            memcpy(joined + joined_len, rec.data, rec.len);                        \
            joined_len += rec.len;                                                 \
        }                                                                          \
        csm_arg_bytes_free(&rec);                                                  \
    } while (0)
    APPEND_RECORD(csm_arg_build_record(a, NULL, 0, &rec));
    APPEND_RECORD(csm_arg_build_record(b, NULL, 0, &rec));
    APPEND_RECORD(csm_arg_build_record(cluster, cluster_children, 2, &rec));
    APPEND_RECORD(csm_arg_build_record(array, array_child, 1, &rec));
#undef APPEND_RECORD
    TEST_CHECK(joined_len == table.len && memcmp(joined, table.data, table.len) == 0);

    TEST_OK(csm_arg_parse_record_table(table.data, table.len, 0, 4, &root, NULL));
    TEST_CHECK(root != NULL && csm_arg_type_code(root) == CSM_ARG_TYPE_ARRAY);
    if (root != NULL) {
        const csm_arg_type_t *element = csm_arg_type_element(root);
        TEST_CHECK(element != NULL && csm_arg_type_field_count(element) == 2);
        if (element != NULL) {
            TEST_STR_EQ(csm_arg_type_field_name(element, 1), "b");
        }
    }
    csm_arg_type_release(root);
    root = NULL;

    /* Fewer records parse as the sub-tree rooted at the last one. */
    TEST_OK(csm_arg_parse_record_table(table.data, table.len, 0, 3, &root, &next_offset));
    TEST_CHECK(root != NULL && csm_arg_type_code(root) == CSM_ARG_TYPE_CLUSTER);
    csm_arg_type_release(root);
    root = NULL;

    TEST_FORMAT_ERROR(csm_arg_parse_record_table(table.data, table.len, 0, 0, &root, NULL));
    TEST_FORMAT_ERROR(csm_arg_parse_record_table(table.data, table.len, 0, 5, &root, NULL));
    TEST_FORMAT_ERROR(
        csm_arg_parse_record_table(table.data, table.len, 0, 0xFFFFFFFFu, &root, NULL));
    TEST_ERROR(csm_arg_parse_record_table(table.data, table.len, 0, 4, NULL, NULL));
    TEST_ERROR(csm_arg_parse_record_table(NULL, 4, 0, 1, &root, NULL));
    TEST_CHECK(root == NULL);

    /* A record that refers to itself or a later record breaks post-order. */
    TEST_OK(csm_arg_build_record(array, forward_child, 1, &rec));
    TEST_FORMAT_ERROR(csm_arg_parse_record_table(rec.data, rec.len, 0, 1, &root, NULL));
    csm_arg_bytes_free(&rec);

    TEST_FORMAT_ERROR(csm_arg_build_record(array, NULL, 0, &rec));
    TEST_FORMAT_ERROR(csm_arg_build_record(cluster, cluster_children, 1, &rec));
    TEST_FORMAT_ERROR(csm_arg_build_record(i32, array_child, 1, &rec));
    TEST_ERROR(csm_arg_build_record(array, NULL, 1, &rec));
    TEST_ERROR(csm_arg_build_record(NULL, NULL, 0, &rec));
    TEST_ERROR(csm_arg_build_record_table(array, NULL, &record_count, NULL));
    TEST_ERROR(csm_arg_build_record_table(array, &rec, NULL, NULL));
    TEST_CHECK(rec.data == NULL && rec.len == 0);

    csm_arg_bytes_free(&table);
    csm_arg_type_release(array);
    csm_arg_type_release(cluster);
    csm_arg_type_release(b);
    csm_arg_type_release(a);
    csm_arg_type_release(str);
    csm_arg_type_release(i32);
}

static void test_encoder_refuses_excessive_depth(void)
{
    csm_arg_type_t *type = lv_type("i32");
    csm_arg_value_t *value = csm_arg_value_int(1);
    size_t level;
    csm_arg_bytes_t data = {NULL, 0};
    csm_arg_bytes_t blob = {NULL, 0};

    TEST_CHECK(type != NULL && value != NULL);
    for (level = 0; level < 64 + 2; ++level) {
        csm_arg_field_t field;
        csm_arg_type_t *cluster_type;
        csm_arg_type_t *named_type;
        csm_arg_value_t *cluster_value = csm_arg_value_cluster();
        field.name = csm_arg_str_view_cstr("inner");
        field.type = type;
        cluster_type = csm_arg_type_cluster(&field, 1);
        named_type = cluster_type != NULL
                         ? csm_arg_type_named(cluster_type, csm_arg_str_view_cstr("Level"))
                         : NULL;
        csm_arg_type_release(cluster_type);
        csm_arg_type_release(type);
        type = named_type;
        TEST_CHECK(type != NULL);
        TEST_CHECK(cluster_value != NULL);
        if (cluster_value != NULL) {
            TEST_OK(csm_arg_value_cluster_append(cluster_value,
                                                 csm_arg_str_view_cstr("inner"), value));
        }
        csm_arg_value_release(value);
        value = cluster_value;
    }
    TEST_FORMAT_ERROR(csm_arg_encode_data(type, value, &data));
    csm_arg_bytes_free(&data);
    TEST_FORMAT_ERROR(csm_arg_build_blob(value, type, NULL, 0, &blob));
    csm_arg_bytes_free(&blob);

    /* A shallow cluster chain still encodes and decodes. */
    csm_arg_type_release(type);
    csm_arg_value_release(value);
    type = lv_type("i32");
    value = csm_arg_value_int(1);
    for (level = 0; level < 3; ++level) {
        csm_arg_field_t field;
        csm_arg_type_t *cluster_type;
        csm_arg_value_t *cluster_value;
        field.name = csm_arg_str_view_cstr("inner");
        field.type = type;
        cluster_type = csm_arg_type_cluster(&field, 1);
        csm_arg_type_release(type);
        type = cluster_type;
        cluster_value = csm_arg_value_cluster();
        TEST_CHECK(cluster_value != NULL);
        TEST_OK(csm_arg_value_cluster_append(cluster_value,
                                             csm_arg_str_view_cstr("inner"), value));
        csm_arg_value_release(value);
        value = cluster_value;
    }
    TEST_OK(csm_arg_encode_data(type, value, &data));
    TEST_CHECK(data.len > 0);
    csm_arg_bytes_free(&data);
    csm_arg_bytes_free(&blob);
    csm_arg_value_release(value);
    csm_arg_type_release(type);
}

static void test_trailing_bytes_are_ignored(void)
{
    const lv_variant_sample_t *sample = &LV_VARIANT_SAMPLES[0];
    size_t index;
    size_t raw_len = 0;
    uint8_t padded[LV_BLOB_BUFFER];
    csm_arg_value_t *value = NULL;
    csm_arg_type_t *type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;
    size_t blob_size = 0;

    /* Locate the "i32" sample explicitly instead of relying on table order. */
    for (index = 0; index < LV_VARIANT_SAMPLE_COUNT; ++index) {
        if (strcmp(LV_VARIANT_SAMPLES[index].key, "i32") == 0) {
            sample = &LV_VARIANT_SAMPLES[index];
            break;
        }
    }
    raw_len = decode_sample_hex(sample->blob_hex, padded, sizeof(padded) - 8);
    memset(padded + raw_len, 0xFF, 8);
    TEST_OK(csm_arg_decode_blob(padded, raw_len + 8, 0, &value, &type,
                                &attributes, &attribute_count));
    TEST_CHECK(value != NULL && csm_arg_value_kind(value) == CSM_ARG_VALUE_INT &&
               csm_arg_value_int64(value) == 1);
    TEST_OK(csm_arg_blob_size(padded, raw_len + 8, 0, &blob_size));
    TEST_U64_EQ(blob_size, raw_len);
    free_decoded(value, type, attributes, attribute_count);

    value = NULL; type = NULL; attributes = NULL; attribute_count = 0;
    {
        csm_arg_parsed_variant_t parsed;
        memset(&parsed, 0, sizeof(parsed));
        TEST_OK(csm_arg_parse_blob(padded, raw_len + 8, 0, &parsed));
        TEST_U64_EQ(parsed.size, raw_len);
        csm_arg_parsed_variant_free(&parsed);
    }
}

/* ---- Review regressions ---- */

static void test_review_ragged_and_dimension_mismatch(void)
{
    csm_arg_type_t *two = lv_type("api:array_i32_2d");
    csm_arg_type_t *one = lv_type("array_i32");
    csm_arg_value_t *ragged = make_ragged_matrix();
    csm_arg_value_t *flat = lv_value("array_i32");
    csm_arg_value_t *nested = lv_value("array_dbl_2d");
    csm_arg_bytes_t blob = {NULL, 0};

    TEST_CHECK(two != NULL && one != NULL && ragged != NULL && flat != NULL && nested != NULL);
    TEST_FORMAT_ERROR(csm_arg_build_blob(ragged, two, NULL, 0, &blob));
    TEST_FORMAT_ERROR(csm_arg_build_blob(flat, two, NULL, 0, &blob));
    TEST_FORMAT_ERROR(csm_arg_build_blob(nested, one, NULL, 0, &blob));
    csm_arg_bytes_free(&blob);

    csm_arg_value_release(nested);
    csm_arg_value_release(flat);
    csm_arg_value_release(ragged);
    csm_arg_type_release(one);
    csm_arg_type_release(two);
}

static void test_review_inline_td_field_names(void)
{
    csm_arg_type_t *cluster = lv_type("cluster_nested");
    csm_arg_type_t *named = NULL;
    {
        csm_arg_type_t *base = lv_cluster_type2("s", csm_arg_type_string(),
                                                "n", csm_arg_type_numeric(CSM_ARG_TYPE_I32));
        named = lv_named(base, "kclst");
    }
    csm_arg_bytes_t td = {NULL, 0};
    csm_arg_type_t *parsed_type = NULL;
    size_t next_offset = 0;
    csm_arg_value_t *value;
    csm_arg_bytes_t blob = {NULL, 0};
    csm_arg_parsed_variant_t parsed;
    csm_arg_value_t *decoded = NULL;
    csm_arg_type_t *decoded_type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;

    TEST_CHECK(cluster != NULL && named != NULL);
    TEST_OK(csm_arg_build_td(cluster, &td));
    TEST_OK(csm_arg_parse_td(td.data, td.len, 0, &parsed_type, &next_offset));
    TEST_CHECK(parsed_type != NULL);
    if (parsed_type != NULL) {
        TEST_U64_EQ(csm_arg_type_field_count(parsed_type), 1);
        if (csm_arg_type_field_count(parsed_type) == 1) {
            TEST_CHECK(lv_view_eq(csm_arg_type_field_name(parsed_type, 0), "sub"));
        }
        TEST_CHECK(csm_arg_type_code(csm_arg_type_field_type(parsed_type, 0)) == CSM_ARG_TYPE_CLUSTER);
        if (csm_arg_type_code(csm_arg_type_field_type(parsed_type, 0)) == CSM_ARG_TYPE_CLUSTER) {
            const csm_arg_type_t *inner = csm_arg_type_field_type(parsed_type, 0);
            TEST_U64_EQ(csm_arg_type_field_count(inner), 1);
            if (csm_arg_type_field_count(inner) == 1) {
                TEST_CHECK(lv_view_eq(csm_arg_type_field_name(inner, 0), "b"));
            }
        }
    }
    csm_arg_type_release(parsed_type);
    csm_arg_bytes_free(&td);

    /* Inline TD and blob record resolve the same field names and root name. */
    value = lv_cluster2("s", csm_arg_value_string("ab", 2),
                        "n", csm_arg_value_int(1));
    TEST_OK(csm_arg_build_blob(value, named, NULL, 0, &blob));
    memset(&parsed, 0, sizeof(parsed));
    TEST_OK(csm_arg_parse_blob(blob.data, blob.len, 0, &parsed));
    TEST_CHECK(parsed.type != NULL);
    if (parsed.type != NULL) {
        csm_arg_str_view_t parsed_name = csm_arg_type_name(parsed.type);
        TEST_STR_EQ(parsed_name, "kclst");
        TEST_U64_EQ(csm_arg_type_field_count(parsed.type), 2);
        if (csm_arg_type_field_count(parsed.type) == 2) {
            TEST_CHECK(lv_view_eq(csm_arg_type_field_name(parsed.type, 0), "s"));
            TEST_CHECK(lv_view_eq(csm_arg_type_field_name(parsed.type, 1), "n"));
        }
    }
    csm_arg_parsed_variant_free(&parsed);

    TEST_OK(csm_arg_decode_blob(blob.data, blob.len, 0, &decoded, &decoded_type,
                                &attributes, &attribute_count));
    TEST_CHECK(decoded != NULL && lv_value_equal(decoded, value));
    free_decoded(decoded, decoded_type, attributes, attribute_count);
    csm_arg_bytes_free(&blob);
    csm_arg_value_release(value);
    csm_arg_type_release(named);
    csm_arg_type_release(cluster);
}

static void test_review_waveform_element_type_survives(void)
{
    csm_arg_type_t *waveform = lv_waveform_type(csm_arg_type_numeric(CSM_ARG_TYPE_SGL), NULL);
    csm_arg_bytes_t td = {NULL, 0};
    csm_arg_type_t *parsed = NULL;
    size_t next_offset = 0;
    const csm_arg_type_t *element;
    TEST_CHECK(waveform != NULL);
    TEST_OK(csm_arg_build_td(waveform, &td));
    TEST_OK(csm_arg_parse_td(td.data, td.len, 0, &parsed, &next_offset));
    TEST_CHECK(parsed != NULL);
    if (parsed != NULL) {
        element = csm_arg_type_element(parsed);
        TEST_CHECK(element != NULL);
        if (element != NULL) {
            TEST_U64_EQ(csm_arg_type_code(element), CSM_ARG_TYPE_SGL);
        }
    }
    csm_arg_type_release(parsed);
    csm_arg_bytes_free(&td);
    csm_arg_type_release(waveform);
}

static void test_review_negative_timestamp(void)
{
    csm_arg_type_t *type = lv_type("timestamp");
    csm_arg_value_t *value = csm_arg_value_timestamp(-1, (uint64_t)1 << 63);
    csm_arg_bytes_t data = {NULL, 0};
    csm_arg_value_t *decoded = NULL;
    size_t next_offset = 0;
    csm_arg_bytes_t blob = {NULL, 0};
    csm_arg_value_t *decoded_blob = NULL;
    csm_arg_type_t *decoded_type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;

    TEST_OK(csm_arg_encode_data(type, value, &data));
    TEST_BYTES_HEX_EQ(data.data, data.len, "FFFFFFFFFFFFFFFF8000000000000000");
    TEST_OK(csm_arg_decode_data(type, data.data, data.len, 0, &decoded, &next_offset));
    TEST_CHECK(decoded != NULL && lv_value_equal(decoded, value));
    csm_arg_value_release(decoded);
    csm_arg_bytes_free(&data);

    TEST_OK(csm_arg_build_blob(value, type, NULL, 0, &blob));
    TEST_OK(csm_arg_decode_blob(blob.data, blob.len, 0, &decoded_blob, &decoded_type,
                                &attributes, &attribute_count));
    TEST_CHECK(decoded_blob != NULL && lv_value_equal(decoded_blob, value));
    free_decoded(decoded_blob, decoded_type, attributes, attribute_count);
    csm_arg_bytes_free(&blob);
    csm_arg_value_release(value);
    csm_arg_type_release(type);
}

static void test_review_data_offset_and_attributes(void)
{
    csm_arg_type_t *type = lv_type("i32");
    csm_arg_value_t *one = csm_arg_value_int(1);
    csm_arg_value_t *seven = csm_arg_value_int(7);
    csm_arg_bytes_t attribute_blob = {NULL, 0};
    csm_arg_variant_attribute_view_t attribute;
    csm_arg_bytes_t blob = {NULL, 0};
    csm_arg_parsed_variant_t parsed;
    size_t raw_len;

    TEST_OK(csm_arg_build_blob(seven, type, NULL, 0, &attribute_blob));
    attribute.name = csm_arg_str_view_cstr("at");
    attribute.blob.data = attribute_blob.data;
    attribute.blob.len = attribute_blob.len;

    /* Without attributes */
    TEST_OK(csm_arg_build_blob(one, type, NULL, 0, &blob));
    raw_len = blob.len;
    memset(&parsed, 0, sizeof(parsed));
    TEST_OK(csm_arg_parse_blob(blob.data, raw_len, 0, &parsed));
    TEST_CHECK(parsed.data_offset + parsed.data.len + 4 <= raw_len);
    TEST_CHECK(parsed.data.data == blob.data + parsed.data_offset);
    TEST_CHECK(lv_bytes_hex_eq(parsed.data.data, parsed.data.len, "00000001"));
    csm_arg_parsed_variant_free(&parsed);
    csm_arg_bytes_free(&blob);

    /* With one attribute */
    TEST_OK(csm_arg_build_blob(one, type, &attribute, 1, &blob));
    raw_len = blob.len;
    memset(&parsed, 0, sizeof(parsed));
    TEST_OK(csm_arg_parse_blob(blob.data, raw_len, 0, &parsed));
    TEST_CHECK(parsed.data_offset + parsed.data.len + 4 <= raw_len);
    TEST_CHECK(parsed.data.data == blob.data + parsed.data_offset);
    TEST_CHECK(lv_bytes_hex_eq(parsed.data.data, parsed.data.len, "00000001"));
    TEST_U64_EQ(parsed.attribute_count, 1);
    if (parsed.attribute_count == 1) {
        TEST_CHECK(lv_view_eq(parsed.attributes[0].name, "at"));
        TEST_CHECK(parsed.attributes[0].blob.len == attribute_blob.len);
    }
    csm_arg_parsed_variant_free(&parsed);

    csm_arg_bytes_free(&blob);
    csm_arg_bytes_free(&attribute_blob);
    csm_arg_value_release(seven);
    csm_arg_value_release(one);
    csm_arg_type_release(type);
}

static void test_review_blob_header_invariants(void)
{
    csm_arg_type_t *type = lv_type("i32");
    csm_arg_value_t *value = csm_arg_value_int(1);
    csm_arg_bytes_t blob = {NULL, 0};
    csm_arg_parsed_variant_t parsed;
    size_t roots_offset;
    uint8_t broken[256];
    size_t blob_len;
    size_t blob_size = 0;
    csm_arg_value_t *decoded = NULL;
    csm_arg_type_t *decoded_type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;

    TEST_OK(csm_arg_build_blob(value, type, NULL, 0, &blob));
    blob_len = blob.len;
    TEST_CHECK(blob_len <= sizeof(broken));
    memset(&parsed, 0, sizeof(parsed));
    TEST_OK(csm_arg_parse_blob(blob.data, blob.len, 0, &parsed));
    TEST_CHECK(parsed.data_offset >= 4);
    roots_offset = parsed.data_offset - 4;
    csm_arg_parsed_variant_free(&parsed);

    /* n_roots != 1 */
    memcpy(broken, blob.data, blob_len);
    broken[roots_offset] = 0x00;
    broken[roots_offset + 1] = 0x02;
    memset(&parsed, 0, sizeof(parsed));
    TEST_FORMAT_ERROR(csm_arg_parse_blob(broken, blob_len, 0, &parsed));
    csm_arg_parsed_variant_free(&parsed);
    TEST_FORMAT_ERROR(csm_arg_blob_size(broken, blob_len, 0, &blob_size));
    TEST_FORMAT_ERROR(csm_arg_decode_blob(broken, blob_len, 0, &decoded, &decoded_type,
                                          &attributes, &attribute_count));
    free_decoded(decoded, decoded_type, attributes, attribute_count);

    /* n_links mismatch */
    memcpy(broken, blob.data, blob_len);
    broken[roots_offset + 2] = 0x00;
    broken[roots_offset + 3] = 0x05;
    memset(&parsed, 0, sizeof(parsed));
    TEST_FORMAT_ERROR(csm_arg_parse_blob(broken, blob_len, 0, &parsed));
    csm_arg_parsed_variant_free(&parsed);
    TEST_FORMAT_ERROR(csm_arg_blob_size(broken, blob_len, 0, &blob_size));

    /* n_roots = 3 through blob_size */
    memcpy(broken, blob.data, blob_len);
    broken[roots_offset] = 0x00;
    broken[roots_offset + 1] = 0x03;
    TEST_FORMAT_ERROR(csm_arg_blob_size(broken, blob_len, 0, &blob_size));

    csm_arg_bytes_free(&blob);
    csm_arg_value_release(value);
    csm_arg_type_release(type);
}

static void test_review_nested_cookie_validation(void)
{
    csm_arg_type_t *i32 = lv_type("i32");
    csm_arg_type_t *variant_type = csm_arg_type_variant();
    csm_arg_value_t *inner_value = csm_arg_value_int(1);
    csm_arg_bytes_t inner_blob = {NULL, 0};
    csm_arg_value_t *outer_value;
    csm_arg_bytes_t outer_blob = {NULL, 0};
    csm_arg_parsed_variant_t parsed;
    uint8_t broken[256];
    size_t blob_size = 0;
    csm_arg_value_t *decoded = NULL;
    csm_arg_type_t *decoded_type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;

    TEST_OK(csm_arg_build_blob(inner_value, i32, NULL, 0, &inner_blob));
    outer_value = csm_arg_value_bytes(inner_blob.data, inner_blob.len);
    TEST_OK(csm_arg_build_blob(outer_value, variant_type, NULL, 0, &outer_blob));
    memset(&parsed, 0, sizeof(parsed));
    TEST_OK(csm_arg_parse_blob(outer_blob.data, outer_blob.len, 0, &parsed));
    TEST_CHECK(parsed.data_offset + parsed.data.len <= outer_blob.len);
    memcpy(broken, outer_blob.data, outer_blob.len);
    broken[parsed.data_offset] = 0x00;
    broken[parsed.data_offset + 1] = 0x00;
    broken[parsed.data_offset + 2] = 0x00;
    broken[parsed.data_offset + 3] = 0x00;
    csm_arg_parsed_variant_free(&parsed);

    TEST_FORMAT_ERROR(csm_arg_blob_size(broken, outer_blob.len, 0, &blob_size));
    memset(&parsed, 0, sizeof(parsed));
    TEST_FORMAT_ERROR(csm_arg_parse_blob(broken, outer_blob.len, 0, &parsed));
    csm_arg_parsed_variant_free(&parsed);
    TEST_FORMAT_ERROR(csm_arg_decode_blob(broken, outer_blob.len, 0, &decoded,
                                          &decoded_type, &attributes, &attribute_count));
    free_decoded(decoded, decoded_type, attributes, attribute_count);

    csm_arg_bytes_free(&outer_blob);
    csm_arg_value_release(outer_value);
    csm_arg_bytes_free(&inner_blob);
    csm_arg_value_release(inner_value);
    csm_arg_type_release(variant_type);
    csm_arg_type_release(i32);
}

static int patch_first_subtype(uint8_t *blob, size_t blob_len, uint16_t subtype)
{
    uint32_t record_count;
    size_t cursor = 8;
    uint32_t index;
    if (blob_len < 8) {
        return 0;
    }
    record_count = ((uint32_t)blob[4] << 24) | ((uint32_t)blob[5] << 16) |
                   ((uint32_t)blob[6] << 8) | (uint32_t)blob[7];
    for (index = 0; index < record_count; ++index) {
        size_t size;
        if (cursor + 4 > blob_len) {
            return 0;
        }
        size = ((size_t)blob[cursor] << 8) | blob[cursor + 1];
        if (size < 4 || cursor + size > blob_len) {
            return 0;
        }
        if (blob[cursor + 3] == CSM_ARG_TYPE_WAVEFORM) {
            if (size < 6) {
                return 0;
            }
            blob[cursor + 4] = (uint8_t)(subtype >> 8);
            blob[cursor + 5] = (uint8_t)(subtype & 0xFF);
            return 1;
        }
        cursor += size;
    }
    return 0;
}

static const lv_variant_sample_t *find_sample(const char *key)
{
    size_t index;
    for (index = 0; index < LV_VARIANT_SAMPLE_COUNT; ++index) {
        if (strcmp(LV_VARIANT_SAMPLES[index].key, key) == 0) {
            return &LV_VARIANT_SAMPLES[index];
        }
    }
    return NULL;
}

static void test_review_waveform_subtypes(void)
{
    static const uint16_t unsupported[] = {0x0000, 0x0001, 0x0002, 0x0004, 0xFFFF};
    static const char *const keys[] = {"wf", "ts"};
    static const uint16_t expected_subtypes[] = {CSM_ARG_SUBTYPE_WAVEFORM,
                                                 CSM_ARG_SUBTYPE_TIMESTAMP};
    size_t key_index;
    for (key_index = 0; key_index < 2; ++key_index) {
        const lv_variant_sample_t *sample = find_sample(keys[key_index]);
        uint8_t raw[LV_BLOB_BUFFER];
        size_t raw_len;
        size_t sub_index;
        csm_arg_parsed_variant_t parsed;
        TEST_CHECK(sample != NULL);
        if (sample == NULL) {
            continue;
        }
        raw_len = decode_sample_hex(sample->blob_hex, raw, sizeof(raw));
        memset(&parsed, 0, sizeof(parsed));
        TEST_OK(csm_arg_parse_blob(raw, raw_len, 0, &parsed));
        TEST_CHECK(parsed.type != NULL &&
                   csm_arg_type_code(parsed.type) == CSM_ARG_TYPE_WAVEFORM &&
                   csm_arg_type_subtype(parsed.type) == expected_subtypes[key_index]);
        csm_arg_parsed_variant_free(&parsed);

        for (sub_index = 0; sub_index < sizeof(unsupported) / sizeof(unsupported[0]); ++sub_index) {
            uint8_t broken[LV_BLOB_BUFFER];
            memcpy(broken, raw, raw_len);
            TEST_CHECK(patch_first_subtype(broken, raw_len, unsupported[sub_index]));
            memset(&parsed, 0, sizeof(parsed));
            TEST_FORMAT_ERROR(csm_arg_parse_blob(broken, raw_len, 0, &parsed));
            csm_arg_parsed_variant_free(&parsed);
        }
    }
}

static void test_review_physical_unit_types_rejected(void)
{
    static const uint8_t codes[] = {0x0B, 0x0E, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E};
    size_t index;
    csm_arg_value_t *value = csm_arg_value_float(1.5);
    for (index = 0; index < sizeof(codes) / sizeof(codes[0]); ++index) {
        csm_arg_type_t *type = csm_arg_type_numeric(codes[index]);
        csm_arg_bytes_t blob = {NULL, 0};
        csm_arg_bytes_t data = {NULL, 0};
        TEST_CHECK_MSG(type != NULL, "numeric type 0x%02X", codes[index]);
        if (type != NULL) {
            TEST_FORMAT_ERROR(csm_arg_build_blob(value, type, NULL, 0, &blob));
            csm_arg_bytes_free(&blob);
            TEST_FORMAT_ERROR(csm_arg_encode_data(type, value, &data));
            csm_arg_bytes_free(&data);
        }
        csm_arg_type_release(type);
    }
    csm_arg_value_release(value);
}

int main(void)
{
    test_blob_matches_labview();
    test_type_descriptor_matches_labview();
    test_data_area_matches_labview();
    test_decode_round_trip();
    test_encode_decode_round_trip();
    test_blob_size_matches_parse();
    test_nested_variant_round_trip();
    test_attributes_round_trip();
    test_empty_variant();
    test_path_components_round_trip();
    test_timestamp_helpers();
    test_infer_types();
    test_infer_nested_and_empty_arrays();
    test_checked_array_shape();
    test_infer_cluster_from_error();
    test_waveform_round_trip();
    test_waveform_array_round_trip();
    test_malformed_blobs_are_rejected();
    test_every_truncation_is_rejected();
    test_empty_and_wrong_cookie_are_rejected();
    test_record_chain_depth_is_limited();
    test_nested_variant_depth();
    test_build_and_decode_share_depth_limit();
    test_record_table_matches_blob();
    test_record_table_builds_from_records();
    test_encoder_refuses_excessive_depth();
    test_trailing_bytes_are_ignored();
    test_review_ragged_and_dimension_mismatch();
    test_review_inline_td_field_names();
    test_review_waveform_element_type_survives();
    test_review_negative_timestamp();
    test_review_data_offset_and_attributes();
    test_review_blob_header_invariants();
    test_review_nested_cookie_validation();
    test_review_waveform_subtypes();
    test_review_physical_unit_types_rejected();
    return TEST_SUMMARY();
}
