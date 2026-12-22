/* Two-way checks against the LabVIEW measured samples collected in
 * NEVSTOP-LAB/poc-variant-binary-inspector (tests/samples/poc_variant_samples.h).
 *
 * - Every supported blob decodes, and re-encoding the decoded value, type and
 *   attributes reproduces the measured bytes.
 * - Selected blobs are checked against independently built values and types in
 *   both directions: decode(blob) == expected, build_blob(expected) == blob.
 * - Standalone TDs from the POC sample table parse to the expected type and
 *   build_td(expected) reproduces them.
 * - The table TDs of #28 (trailing 00 beyond total_size) and #29 (root record
 *   form) are checked against the records in the measured blobs.
 * - PQ (0x1A) and Image typedef (0xF1) samples are rejected with FORMAT.
 */

#include "labview_case_builders.h"
#include "samples/poc_variant_samples.h"

#include <stdint.h>

#define POC_COUNT (sizeof(POC_VARIANT_SAMPLES) / sizeof(POC_VARIANT_SAMPLES[0]))
#define POC_MAX_BYTES 512u

static const poc_variant_sample_t *poc_find(int no)
{
    size_t index;
    for (index = 0; index < POC_COUNT; ++index) {
        if (POC_VARIANT_SAMPLES[index].no == no) {
            return &POC_VARIANT_SAMPLES[index];
        }
    }
    return NULL;
}

static int poc_is_unsupported(int no)
{
    return no == 26 || (no >= 30 && no <= 36);
}

static size_t poc_hex(const char *hex, uint8_t *out)
{
    size_t size = lv_hex_decode(hex, out, POC_MAX_BYTES);
    TEST_CHECK_MSG(size != SIZE_MAX, "invalid hex: %s", hex);
    return size == SIZE_MAX ? 0u : size;
}

static size_t poc_blob(int no, uint8_t *out)
{
    const poc_variant_sample_t *sample = poc_find(no);
    TEST_CHECK_MSG(sample != NULL, "missing POC sample #%d", no);
    return sample == NULL ? 0u : poc_hex(sample->blob_hex, out);
}

static int poc_bytes_eq(const csm_arg_bytes_t *bytes, const uint8_t *data, size_t size)
{
    return bytes->len == size && (size == 0u || memcmp(bytes->data, data, size) == 0);
}

/* ---- Round trip over every supported blob ---- */

static void test_poc_blobs_round_trip(void)
{
    size_t index;
    for (index = 0; index < POC_COUNT; ++index) {
        const poc_variant_sample_t *sample = &POC_VARIANT_SAMPLES[index];
        uint8_t blob[POC_MAX_BYTES];
        size_t size;
        size_t blob_size = 0u;
        csm_arg_parsed_variant_t parsed;
        csm_arg_variant_attribute_view_t views[4];
        csm_arg_value_t *value = NULL;
        csm_arg_type_t *type = NULL;
        csm_arg_type_t *reparsed = NULL;
        csm_arg_decoded_attribute_t *attributes = NULL;
        size_t attribute_count = 0u;
        size_t next = 0u;
        size_t attr;
        csm_arg_bytes_t rebuilt = {0};
        csm_arg_bytes_t td = {0};

        if (poc_is_unsupported(sample->no)) {
            continue;
        }
        size = poc_hex(sample->blob_hex, blob);
        memset(&parsed, 0, sizeof(parsed));

        TEST_OK(csm_arg_blob_size(blob, size, 0u, &blob_size));
        TEST_CHECK_MSG(blob_size == size, "#%d blob size %u != %u", sample->no,
                       (unsigned)blob_size, (unsigned)size);

        TEST_OK(csm_arg_decode_blob(blob, size, 0u, &value, &type, &attributes,
                                    &attribute_count));
        TEST_OK(csm_arg_parse_blob(blob, size, 0u, &parsed));
        TEST_CHECK_MSG(parsed.attribute_count == attribute_count &&
                           attribute_count <= sizeof(views) / sizeof(views[0]),
                       "#%d attribute count", sample->no);
        for (attr = 0; attr < parsed.attribute_count && attr < 4u; ++attr) {
            views[attr].name = parsed.attributes[attr].name;
            views[attr].blob = parsed.attributes[attr].blob;
        }

        if (type != NULL) {
            TEST_OK(csm_arg_build_blob(value, type, views, parsed.attribute_count, &rebuilt));
            TEST_CHECK_MSG(poc_bytes_eq(&rebuilt, blob, size),
                           "#%d re-encoded blob differs from LabVIEW bytes", sample->no);

            TEST_OK(csm_arg_build_td(type, &td));
            TEST_OK(csm_arg_parse_td(td.data, td.len, 0u, &reparsed, &next));
            TEST_CHECK_MSG(next == td.len, "#%d TD length", sample->no);
            TEST_CHECK_MSG(csm_arg_type_equal(reparsed, type), "#%d TD round trip", sample->no);
        }

        csm_arg_type_release(reparsed);
        csm_arg_bytes_free(&td);
        csm_arg_bytes_free(&rebuilt);
        csm_arg_parsed_variant_free(&parsed);
        csm_arg_decoded_attributes_free(attributes, attribute_count);
        csm_arg_type_release(type);
        csm_arg_value_release(value);
    }
}

/* ---- Independent expectations ---- */

static csm_arg_type_t *num(uint8_t code)
{
    return csm_arg_type_numeric(code);
}

/* Parsed cluster fields carry the field name as the field type's name too. */
static csm_arg_type_t *field(csm_arg_type_t *type, const char *name)
{
    return lv_named(type, name);
}

static csm_arg_type_t *cluster_type3(const char *name0, const char *name1,
                                     const char *name2, uint8_t code)
{
    csm_arg_field_t fields[3];
    csm_arg_type_t *items[3];
    csm_arg_type_t *cluster;
    size_t index;
    const char *names[3];
    names[0] = name0;
    names[1] = name1;
    names[2] = name2;
    for (index = 0; index < 3u; ++index) {
        items[index] = field(num(code), names[index]);
        fields[index].name = csm_arg_str_view_cstr(names[index]);
        fields[index].type = items[index];
    }
    cluster = csm_arg_type_cluster(fields, 3);
    for (index = 0; index < 3u; ++index) {
        csm_arg_type_release(items[index]);
    }
    return cluster;
}

static csm_arg_value_t *array_2x2(void)
{
    static const int64_t row0[] = {1, 2};
    static const int64_t row1[] = {3, 4};
    csm_arg_value_t *outer = csm_arg_value_array();
    if (outer == NULL) {
        return NULL;
    }
    if (!lv_array_push(outer, lv_array_i64(row0, 2)) ||
        !lv_array_push(outer, lv_array_i64(row1, 2))) {
        csm_arg_value_release(outer);
        return NULL;
    }
    return outer;
}

static csm_arg_value_t *hex_value(const char *hex, int as_bytes)
{
    uint8_t data[POC_MAX_BYTES];
    size_t size = poc_hex(hex, data);
    return as_bytes ? csm_arg_value_bytes(data, size)
                    : csm_arg_value_string((const char *)data, size);
}

/* Decode `no` and compare with (value, type); encode (value, type, attributes)
 * and compare with the measured blob; optionally compare build_td with td_hex. */
static void check_two_way(int no, csm_arg_value_t *expected_value,
                          csm_arg_type_t *expected_type,
                          const csm_arg_variant_attribute_view_t *attributes,
                          size_t attribute_count, const char *td_hex)
{
    uint8_t blob[POC_MAX_BYTES];
    size_t size = poc_blob(no, blob);
    csm_arg_value_t *value = NULL;
    csm_arg_type_t *type = NULL;
    csm_arg_decoded_attribute_t *decoded = NULL;
    size_t decoded_count = 0u;
    csm_arg_bytes_t built = {0};
    csm_arg_bytes_t td = {0};

    TEST_CHECK_MSG(expected_type != NULL, "#%d expected type", no);
    TEST_OK(csm_arg_decode_blob(blob, size, 0u, &value, &type, &decoded, &decoded_count));
    TEST_CHECK_MSG(csm_arg_type_equal(type, expected_type), "#%d decoded type", no);
    TEST_CHECK_MSG(lv_value_equal(value, expected_value), "#%d decoded value", no);
    TEST_CHECK_MSG(decoded_count == attribute_count, "#%d attribute count", no);

    TEST_OK(csm_arg_build_blob(expected_value, expected_type, attributes, attribute_count,
                               &built));
    TEST_CHECK_MSG(poc_bytes_eq(&built, blob, size), "#%d encoded blob differs", no);

    if (td_hex != NULL) {
        TEST_OK(csm_arg_build_td(expected_type, &td));
        TEST_BYTES_HEX_EQ(td.data, td.len, td_hex);
    }

    csm_arg_bytes_free(&td);
    csm_arg_bytes_free(&built);
    csm_arg_decoded_attributes_free(decoded, decoded_count);
    csm_arg_type_release(type);
    csm_arg_value_release(value);
    csm_arg_value_release(expected_value);
    csm_arg_type_release(expected_type);
}

static void test_poc_scalars_two_way(void)
{
    check_two_way(1, csm_arg_value_int(1), num(CSM_ARG_TYPE_I32), NULL, 0, "00040003");
    check_two_way(2, csm_arg_value_int(1), lv_named(num(CSM_ARG_TYPE_I32), "ki32"), NULL, 0,
                  "000A4003046B69333200");
    check_two_way(3, csm_arg_value_uint(7), lv_named(num(CSM_ARG_TYPE_U8), "ku8"), NULL, 0,
                  "00084005036B7538");
    check_two_way(4, csm_arg_value_int(-1), lv_named(num(CSM_ARG_TYPE_I8), "ki8n"), NULL, 0,
                  "000A4001046B69386E00");
    check_two_way(5, csm_arg_value_int(258), lv_named(num(CSM_ARG_TYPE_I16), "ki16"), NULL, 0,
                  "000A4002046B69313600");
    check_two_way(6, csm_arg_value_uint(1), lv_named(num(CSM_ARG_TYPE_U32), "ku32"), NULL, 0,
                  "000A4007046B75333200");
    check_two_way(7, csm_arg_value_int(1), lv_named(num(CSM_ARG_TYPE_I64), "ki64"), NULL, 0,
                  "000A4004046B69363400");
    check_two_way(8, csm_arg_value_float(1.5), lv_named(num(CSM_ARG_TYPE_SGL), "ksgl"), NULL,
                  0, "000A4009046B73676C00");
    check_two_way(9, csm_arg_value_float(1.5), lv_named(num(CSM_ARG_TYPE_DBL), "kdbl"), NULL,
                  0, "000A400A046B64626C00");
    check_two_way(10, csm_arg_value_bool(1), lv_named(csm_arg_type_boolean(), "kb1"), NULL, 0,
                  "00084021036B6231");
    check_two_way(11, csm_arg_value_string("AB", 2), lv_named(csm_arg_type_string(), "ks1"),
                  NULL, 0, "000C4030FFFFFFFF036B7331");
}

static void test_poc_compounds_two_way(void)
{
    static const int64_t one_two_three[] = {1, 2, 3};

    check_two_way(14, lv_array_i64(one_two_three, 3),
                  lv_named(lv_array_type(num(CSM_ARG_TYPE_I32), 1), "kar"), NULL, 0,
                  "001240400001FFFFFFFF00040003036B6172");
    check_two_way(18, array_2x2(), lv_array_type(num(CSM_ARG_TYPE_I32), 2), NULL, 0,
                  "001200400002FFFFFFFFFFFFFFFF00040003");
    check_two_way(20,
                  lv_cluster2("s", csm_arg_value_string("AB", 2), "n", csm_arg_value_int(1)),
                  lv_named(lv_cluster_type2("s", field(csm_arg_type_string(), "s"), "n",
                                            field(num(CSM_ARG_TYPE_I32), "n")),
                           "kclst"),
                  NULL, 0,
                  "001C40500002000A4030FFFFFFFF017300064003016E056B636C7374");
    {
        csm_arg_value_t *items = csm_arg_value_array();
        if (items != NULL &&
            !lv_array_push(items, lv_cluster2("a", csm_arg_value_int(1), "b",
                                              csm_arg_value_int(2)))) {
            csm_arg_value_release(items);
            items = NULL;
        }
        check_two_way(22, items,
                      lv_array_type(lv_cluster_type2("a", field(num(CSM_ARG_TYPE_I32), "a"), "b",
                                                     field(num(CSM_ARG_TYPE_I32), "b")),
                                    1),
                      NULL, 0,
                      "001C00400001FFFFFFFF001200500002000640030161000640030162");
    }
    {
        const char *names[3] = {"a", "b", "c"};
        csm_arg_value_t *items[3];
        items[0] = csm_arg_value_int(1);
        items[1] = csm_arg_value_int(2);
        items[2] = csm_arg_value_int(3);
        check_two_way(29, lv_cluster_from(names, items, 3),
                      lv_named(cluster_type3("a", "b", "c", CSM_ARG_TYPE_I32), "v"), NULL, 0,
                      "001A405000030006400301610006400301620006400301630176");
    }
}

static void test_poc_variants_two_way(void)
{
    const poc_variant_sample_t *inner = poc_find(1);

    check_two_way(23, csm_arg_value_null(), csm_arg_type_null(), NULL, 0, "00040000");
    TEST_CHECK(inner != NULL);
    if (inner != NULL) {
        csm_arg_variant_attribute_view_t attribute;
        uint8_t attribute_blob[POC_MAX_BYTES];

        check_two_way(24, hex_value(inner->blob_hex, 1),
                      lv_named(csm_arg_type_variant(), "Variant"), NULL, 0,
                      "000C40530756617269616E74");

        attribute.name = csm_arg_str_view_cstr("at");
        attribute.blob.data = attribute_blob;
        attribute.blob.len = poc_hex(inner->blob_hex, attribute_blob);
        check_two_way(25, csm_arg_value_int(1), num(CSM_ARG_TYPE_I32), &attribute, 1,
                      "00040003");
    }
}

static void test_poc_attribute_decoded(void)
{
    uint8_t blob[POC_MAX_BYTES];
    size_t size = poc_blob(25, blob);
    csm_arg_value_t *value = NULL;
    csm_arg_type_t *type = NULL;
    csm_arg_type_t *i32 = num(CSM_ARG_TYPE_I32);
    csm_arg_value_t *one = csm_arg_value_int(1);
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t count = 0u;

    TEST_OK(csm_arg_decode_blob(blob, size, 0u, &value, &type, &attributes, &count));
    TEST_U64_EQ(count, 1u);
    if (count == 1u) {
        TEST_STR_EQ(csm_arg_str_view_of(attributes[0].name.data, attributes[0].name.len), "at");
        TEST_CHECK(csm_arg_type_equal(attributes[0].type, i32));
        TEST_CHECK(lv_value_equal(attributes[0].value, one));
    }

    csm_arg_decoded_attributes_free(attributes, count);
    csm_arg_value_release(one);
    csm_arg_type_release(i32);
    csm_arg_type_release(type);
    csm_arg_value_release(value);
}

static void test_poc_pictures_two_way(void)
{
    check_two_way(27, csm_arg_value_string("", 0),
                  lv_named(csm_arg_type_picture(), "kpic_empty"), NULL, 0,
                  "00144033FFFFFFFF0A6B7069635F656D70747900");
    /* Draw Rect(0,0,10,10): two opcodes 0x0029 (pen) and 0x0009 (rect). */
    check_two_way(28,
                  hex_value("0029 00000012 00000002 0000000D 00000000 00010000"
                            " 00000009 00000008 00000000 000A000A",
                            0),
                  lv_named(csm_arg_type_picture(), "new picture"), NULL, 0,
                  "00144033FFFFFFFF0B6E65772070696374757265");
}

/* ---- Standalone TDs from the POC sample table ---- */

static void check_td(const char *td_hex, csm_arg_type_t *expected)
{
    uint8_t td[POC_MAX_BYTES];
    size_t size = poc_hex(td_hex, td);
    size_t next = 0u;
    csm_arg_type_t *parsed = NULL;
    csm_arg_bytes_t built = {0};

    TEST_CHECK(expected != NULL);
    TEST_OK(csm_arg_parse_td(td, size, 0u, &parsed, &next));
    TEST_U64_EQ(next, size);
    TEST_CHECK_MSG(csm_arg_type_equal(parsed, expected), "parse_td: %s", td_hex);
    TEST_OK(csm_arg_build_td(expected, &built));
    TEST_CHECK_MSG(poc_bytes_eq(&built, td, size), "build_td: %s", td_hex);

    csm_arg_bytes_free(&built);
    csm_arg_type_release(parsed);
    csm_arg_type_release(expected);
}

static void test_poc_standalone_tds(void)
{
    static const char *const alpha_beta_gamma[] = {"alpha", "beta", "gamma"};

    check_td("000C4032FFFFFFFF036B7061", lv_named(csm_arg_type_path(), "kpa"));
    check_td("001E4016000305616C70686104626574610567616D6D6100046B656D7500",
             lv_named(lv_enum_type(CSM_ARG_TYPE_ENUM_U16, alpha_beta_gamma, 3), "kemu"));
    check_td("001440400001FFFFFFFF00040005056B61727538",
             lv_named(lv_array_type(num(CSM_ARG_TYPE_U8), 1), "karu8"));
    check_td("001440400001FFFFFFFF00040021046B61726200",
             lv_named(lv_array_type(csm_arg_type_boolean(), 1), "karb"));
    check_td("001840400001FFFFFFFF00080030FFFFFFFF046B61727300",
             lv_named(lv_array_type(csm_arg_type_string(), 1), "kars"));
    check_td("001240500001000640030161046B636C3100",
             lv_named(lv_cluster_type1("a", field(num(CSM_ARG_TYPE_I32), "a")), "kcl1"));
    check_td("001840500002000640050161000640030162056B636C7538",
             lv_named(lv_cluster_type2("a", field(num(CSM_ARG_TYPE_U8), "a"), "b",
                                       field(num(CSM_ARG_TYPE_I32), "b")),
                      "kclu8"));
    check_td("001840500002000640210166000640090167056B636C6267",
             lv_named(lv_cluster_type2("f", field(csm_arg_type_boolean(), "f"), "g",
                                       field(num(CSM_ARG_TYPE_SGL), "g")),
                      "kclbg"));
}

/* ---- POC §6 table TD column vs. the measured blobs ---- */

/* #28: the table lists 21 bytes; total_size 0x14 covers 20 bytes and the blob
 * holds the same 20-byte record followed by n_roots = 1, root index 0. */
static void test_poc_table_td_28(void)
{
    static const char table_td[] = "00144033FFFFFFFF0B6E65772070696374757265 00";
    static const char td_hex[] = "00144033FFFFFFFF0B6E65772070696374757265";
    uint8_t blob[POC_MAX_BYTES];
    uint8_t td[POC_MAX_BYTES];
    size_t blob_size = poc_blob(28, blob);
    size_t td_size = poc_hex(table_td, td);
    csm_arg_type_t *expected = lv_named(csm_arg_type_picture(), "new picture");
    csm_arg_type_t *parsed = NULL;
    csm_arg_bytes_t built = {0};
    size_t next = 0u;

    TEST_U64_EQ(td_size, 21u);
    TEST_OK(csm_arg_parse_td(td, td_size, 0u, &parsed, &next));
    TEST_U64_EQ(next, 20u);
    TEST_CHECK(csm_arg_type_equal(parsed, expected));
    TEST_OK(csm_arg_build_td(expected, &built));
    TEST_BYTES_HEX_EQ(built.data, built.len, td_hex);

    /* blob: header(8) | record(20) | n_roots 00 01 | root 00 00 | data */
    TEST_CHECK(blob_size >= 32u);
    if (blob_size >= 32u) {
        TEST_BYTES_HEX_EQ(blob + 8, 20u, td_hex);
        TEST_BYTES_HEX_EQ(blob + 28, 4u, "00010000");
    }

    csm_arg_bytes_free(&built);
    csm_arg_type_release(parsed);
    csm_arg_type_release(expected);
}

/* #29: the table lists the root record of the blob (fields as record indices
 * 0, 1, 2), not the standalone TD (fields inline). */
static void test_poc_table_td_29(void)
{
    static const char table_td[] = "000E40500003000000010002 0176";
    static const char standalone_td[] =
        "001A405000030006400301610006400301620006400301630176";
    static const uint16_t children[3] = {0u, 1u, 2u};
    uint8_t blob[POC_MAX_BYTES];
    uint8_t td[POC_MAX_BYTES];
    size_t blob_size = poc_blob(29, blob);
    size_t td_size = poc_hex(table_td, td);
    csm_arg_type_t *expected = lv_named(cluster_type3("a", "b", "c", CSM_ARG_TYPE_I32), "v");
    csm_arg_type_t *root = NULL;
    csm_arg_type_t *parsed = NULL;
    csm_arg_bytes_t record = {0};
    csm_arg_bytes_t built = {0};
    size_t next = 0u;

    /* blob: header(8) | 3 field records of 7 bytes | root record(14) at 29 |
     * n_roots 00 01 | root 00 03 | data */
    TEST_OK(csm_arg_parse_record_table(blob, blob_size, 8u, 4u, &root, &next));
    TEST_U64_EQ(next, 43u);
    TEST_CHECK(csm_arg_type_equal(root, expected));
    TEST_CHECK(blob_size >= 47u);
    if (blob_size >= 47u) {
        TEST_BYTES_HEX_EQ(blob + 29, 14u, table_td);
        TEST_BYTES_HEX_EQ(blob + 43, 4u, "00010003");
    }

    TEST_OK(csm_arg_build_record(expected, children, 3u, &record));
    TEST_BYTES_HEX_EQ(record.data, record.len, table_td);

    TEST_OK(csm_arg_build_td(expected, &built));
    TEST_BYTES_HEX_EQ(built.data, built.len, standalone_td);
    TEST_CHECK(!poc_bytes_eq(&built, td, td_size));

    TEST_FORMAT_ERROR(csm_arg_parse_td(td, td_size, 0u, &parsed, &next));
    TEST_CHECK(parsed == NULL);

    csm_arg_bytes_free(&built);
    csm_arg_bytes_free(&record);
    csm_arg_type_release(root);
    csm_arg_type_release(expected);
}

/* ---- Unsupported samples ---- */

static void test_poc_unsupported_rejected(void)
{
    static const char pq_td[] =
        "0020401A00040002FFFD00030002000400010005FFFF086B70715F766F6C7400";
    size_t index;
    uint8_t td[POC_MAX_BYTES];
    size_t td_size;
    csm_arg_type_t *type = NULL;
    size_t next = 0u;

    for (index = 0; index < POC_COUNT; ++index) {
        const poc_variant_sample_t *sample = &POC_VARIANT_SAMPLES[index];
        uint8_t blob[POC_MAX_BYTES];
        size_t size;
        csm_arg_value_t *value = NULL;
        csm_arg_decoded_attribute_t *attributes = NULL;
        size_t count = 0u;
        if (!poc_is_unsupported(sample->no)) {
            continue;
        }
        size = poc_hex(sample->blob_hex, blob);
        TEST_FORMAT_ERROR(csm_arg_decode_blob(blob, size, 0u, &value, &type, &attributes,
                                              &count));
        TEST_CHECK(value == NULL && type == NULL && attributes == NULL);
    }

    td_size = poc_hex(pq_td, td);
    TEST_FORMAT_ERROR(csm_arg_parse_td(td, td_size, 0u, &type, &next));
    TEST_CHECK(type == NULL);
}

int main(void)
{
    test_poc_blobs_round_trip();
    test_poc_scalars_two_way();
    test_poc_compounds_two_way();
    test_poc_variants_two_way();
    test_poc_attribute_decoded();
    test_poc_pictures_two_way();
    test_poc_standalone_tds();
    test_poc_table_td_28();
    test_poc_table_td_29();
    test_poc_unsupported_rejected();
    return TEST_SUMMARY();
}
