#ifndef CSM_ARGUMENTS_TESTS_LABVIEW_CASE_BUILDERS_H
#define CSM_ARGUMENTS_TESTS_LABVIEW_CASE_BUILDERS_H

#include "csm_arguments.h"
#include "test_util.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Shared builders for the sample tests.
 *
 * lv_type(key) / lv_value(key) accept:
 *   - the 43 labview_type_cases keys (plain, unnamed types),
 *   - "sample:<key>" for the 24 labview_samples entries (named types/values),
 *   - "api:*" and "proto:*" keys used by labview_api_string_cases,
 *   - a few aliases emitted by tests/samples/type_cases.h.
 *
 * Every returned type/value is owned by the caller and released with
 * csm_arg_type_release() / csm_arg_value_release().
 */

/* ---- Small ownership helpers ---- */

static inline int lv_array_push(csm_arg_value_t *array, csm_arg_value_t *item)
{
    csm_arg_status_t status;
    if (item == NULL) {
        return 0;
    }
    status = csm_arg_value_array_append(array, item);
    csm_arg_value_release(item);
    return status == CSM_ARG_OK;
}

static inline int lv_cluster_push(csm_arg_value_t *cluster, const char *name,
                                  csm_arg_value_t *item)
{
    csm_arg_status_t status;
    if (item == NULL) {
        return 0;
    }
    status = csm_arg_value_cluster_append(cluster,
                                          csm_arg_str_view_cstr(name), item);
    csm_arg_value_release(item);
    return status == CSM_ARG_OK;
}

static inline csm_arg_value_t *lv_value_error(int status, int32_t code,
                                              const char *source)
{
    return csm_arg_value_error(status, code, csm_arg_str_view_cstr(source));
}

static inline csm_arg_value_t *lv_array_i64(const int64_t *items, size_t count)
{
    csm_arg_value_t *array = csm_arg_value_array();
    size_t index;
    if (array == NULL) {
        return NULL;
    }
    for (index = 0; index < count; ++index) {
        if (!lv_array_push(array, csm_arg_value_int(items[index]))) {
            csm_arg_value_release(array);
            return NULL;
        }
    }
    return array;
}

static inline csm_arg_value_t *lv_array_u64(const uint64_t *items, size_t count)
{
    csm_arg_value_t *array = csm_arg_value_array();
    size_t index;
    if (array == NULL) {
        return NULL;
    }
    for (index = 0; index < count; ++index) {
        if (!lv_array_push(array, csm_arg_value_uint(items[index]))) {
            csm_arg_value_release(array);
            return NULL;
        }
    }
    return array;
}

static inline csm_arg_value_t *lv_array_f64(const double *items, size_t count)
{
    csm_arg_value_t *array = csm_arg_value_array();
    size_t index;
    if (array == NULL) {
        return NULL;
    }
    for (index = 0; index < count; ++index) {
        if (!lv_array_push(array, csm_arg_value_float(items[index]))) {
            csm_arg_value_release(array);
            return NULL;
        }
    }
    return array;
}

static inline csm_arg_value_t *lv_array_bool(const int *items, size_t count)
{
    csm_arg_value_t *array = csm_arg_value_array();
    size_t index;
    if (array == NULL) {
        return NULL;
    }
    for (index = 0; index < count; ++index) {
        if (!lv_array_push(array, csm_arg_value_bool(items[index]))) {
            csm_arg_value_release(array);
            return NULL;
        }
    }
    return array;
}

static inline csm_arg_value_t *lv_array_str(const char *const *items, size_t count)
{
    csm_arg_value_t *array = csm_arg_value_array();
    size_t index;
    if (array == NULL) {
        return NULL;
    }
    for (index = 0; index < count; ++index) {
        if (!lv_array_push(array, csm_arg_value_string(items[index], strlen(items[index])))) {
            csm_arg_value_release(array);
            return NULL;
        }
    }
    return array;
}

/* Builds a cluster value from `names` and `items`. `items` are released on
 * success and on failure. */
static inline csm_arg_value_t *lv_cluster_from(const char *const *names,
                                               csm_arg_value_t *const *items,
                                               size_t count)
{
    csm_arg_value_t *cluster = csm_arg_value_cluster();
    size_t index;
    if (cluster == NULL) {
        for (index = 0; index < count; ++index) {
            csm_arg_value_release(items[index]);
        }
        return NULL;
    }
    for (index = 0; index < count; ++index) {
        if (!lv_cluster_push(cluster, names[index], items[index])) {
            csm_arg_value_release(cluster);
            for (++index; index < count; ++index) {
                csm_arg_value_release(items[index]);
            }
            return NULL;
        }
    }
    return cluster;
}

static inline csm_arg_value_t *lv_cluster1(const char *name, csm_arg_value_t *item)
{
    const char *names[1];
    csm_arg_value_t *items[1];
    names[0] = name;
    items[0] = item;
    return lv_cluster_from(names, items, 1);
}

static inline csm_arg_value_t *lv_cluster2(const char *name0, csm_arg_value_t *item0,
                                           const char *name1, csm_arg_value_t *item1)
{
    const char *names[2];
    csm_arg_value_t *items[2];
    names[0] = name0;
    names[1] = name1;
    items[0] = item0;
    items[1] = item1;
    return lv_cluster_from(names, items, 2);
}

static inline csm_arg_type_t *lv_named(csm_arg_type_t *base, const char *name)
{
    csm_arg_type_t *named;
    if (base == NULL) {
        return NULL;
    }
    named = csm_arg_type_named(base, csm_arg_str_view_cstr(name));
    csm_arg_type_release(base);
    return named;
}

static inline csm_arg_type_t *lv_array_type(csm_arg_type_t *element, uint16_t ndims)
{
    csm_arg_type_t *array;
    if (element == NULL) {
        return NULL;
    }
    array = csm_arg_type_array(element, ndims);
    csm_arg_type_release(element);
    return array;
}

static inline csm_arg_type_t *lv_cluster_type1(const char *name0,
                                               csm_arg_type_t *type0)
{
    csm_arg_field_t field;
    csm_arg_type_t *cluster;
    if (type0 == NULL) {
        return NULL;
    }
    field.name = csm_arg_str_view_cstr(name0);
    field.type = type0;
    cluster = csm_arg_type_cluster(&field, 1);
    csm_arg_type_release(type0);
    return cluster;
}

static inline csm_arg_type_t *lv_cluster_type2(const char *name0,
                                               csm_arg_type_t *type0,
                                               const char *name1,
                                               csm_arg_type_t *type1)
{
    csm_arg_field_t fields[2];
    csm_arg_type_t *cluster;
    if (type0 == NULL || type1 == NULL) {
        csm_arg_type_release(type0);
        csm_arg_type_release(type1);
        return NULL;
    }
    fields[0].name = csm_arg_str_view_cstr(name0);
    fields[0].type = type0;
    fields[1].name = csm_arg_str_view_cstr(name1);
    fields[1].type = type1;
    cluster = csm_arg_type_cluster(fields, 2);
    csm_arg_type_release(type0);
    csm_arg_type_release(type1);
    return cluster;
}

static inline csm_arg_type_t *lv_enum_type(uint8_t code, const char *const *items,
                                           size_t count)
{
    csm_arg_str_view_t views[8];
    size_t index;
    if (count > 8) {
        return NULL;
    }
    for (index = 0; index < count; ++index) {
        views[index] = csm_arg_str_view_cstr(items[index]);
    }
    return csm_arg_type_enum(code, views, count);
}

/* Builds a waveform type for `element`, optionally with a root name. */
static inline csm_arg_type_t *lv_waveform_type(csm_arg_type_t *element,
                                               const char *name)
{
    csm_arg_type_t *waveform;
    if (element == NULL) {
        return NULL;
    }
    waveform = csm_arg_type_waveform(element);
    csm_arg_type_release(element);
    if (waveform == NULL) {
        return NULL;
    }
    return name != NULL ? lv_named(waveform, name) : waveform;
}

/* ---- Types ---- */

static inline csm_arg_type_t *lv_type(const char *key)
{
    static const char *const alpha_beta[] = {"alpha", "beta"};
    static const char *const alpha_beta_gamma[] = {"alpha", "beta", "gamma"};
    static const char *const seasons[] = {"Spring", "Summer", "Autumn", "Winter"};

    if (key == NULL) {
        return NULL;
    }
    if (strcmp(key, "i8") == 0) return csm_arg_type_numeric(CSM_ARG_TYPE_I8);
    if (strcmp(key, "i16") == 0) return csm_arg_type_numeric(CSM_ARG_TYPE_I16);
    if (strcmp(key, "i32") == 0) return csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    if (strcmp(key, "i64") == 0) return csm_arg_type_numeric(CSM_ARG_TYPE_I64);
    if (strcmp(key, "u8") == 0) return csm_arg_type_numeric(CSM_ARG_TYPE_U8);
    if (strcmp(key, "u16") == 0) return csm_arg_type_numeric(CSM_ARG_TYPE_U16);
    if (strcmp(key, "u32") == 0) return csm_arg_type_numeric(CSM_ARG_TYPE_U32);
    if (strcmp(key, "u64") == 0) return csm_arg_type_numeric(CSM_ARG_TYPE_U64);
    if (strcmp(key, "sgl") == 0) return csm_arg_type_numeric(CSM_ARG_TYPE_SGL);
    if (strcmp(key, "dbl") == 0) return csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
    if (strcmp(key, "csg") == 0) return csm_arg_type_numeric(CSM_ARG_TYPE_CSG);
    if (strcmp(key, "cdb") == 0) return csm_arg_type_numeric(CSM_ARG_TYPE_CDB);
    if (strcmp(key, "bool") == 0) return csm_arg_type_boolean();
    if (strcmp(key, "bool_false") == 0) return csm_arg_type_boolean();
    if (strcmp(key, "string") == 0) return csm_arg_type_string();
    if (strcmp(key, "string_empty") == 0) return csm_arg_type_string();
    if (strcmp(key, "string_keyword") == 0) return csm_arg_type_string();
    if (strcmp(key, "path") == 0) return csm_arg_type_path();
    if (strcmp(key, "picture") == 0) return csm_arg_type_picture();
    if (strcmp(key, "refnum") == 0) return csm_arg_type_refnum();
    if (strcmp(key, "enum_u8") == 0) {
        return lv_enum_type(CSM_ARG_TYPE_ENUM_U8, alpha_beta_gamma, 3);
    }
    if (strcmp(key, "enum_u16") == 0 || strcmp(key, "enum_u32") == 0 ||
        strcmp(key, "enum_u64") == 0) {
        uint8_t code = CSM_ARG_TYPE_ENUM_U16;
        if (strcmp(key, "enum_u32") == 0) code = CSM_ARG_TYPE_ENUM_U32;
        if (strcmp(key, "enum_u64") == 0) code = CSM_ARG_TYPE_ENUM_U64;
        return lv_enum_type(code, alpha_beta, 2);
    }
    if (strcmp(key, "api:enum_seasons") == 0) {
        return lv_enum_type(CSM_ARG_TYPE_ENUM_U8, seasons, 4);
    }
    if (strcmp(key, "timestamp") == 0 || strcmp(key, "timestamp_frac") == 0) {
        return csm_arg_type_timestamp();
    }
    if (strcmp(key, "array_i32") == 0) {
        return lv_array_type(csm_arg_type_numeric(CSM_ARG_TYPE_I32), 1);
    }
    if (strcmp(key, "api:array_i32_2d") == 0) {
        return lv_array_type(csm_arg_type_numeric(CSM_ARG_TYPE_I32), 2);
    }
    if (strcmp(key, "array_u8") == 0) {
        return lv_array_type(csm_arg_type_numeric(CSM_ARG_TYPE_U8), 1);
    }
    if (strcmp(key, "array_bool") == 0) {
        return lv_array_type(csm_arg_type_boolean(), 1);
    }
    if (strcmp(key, "array_string") == 0) {
        return lv_array_type(csm_arg_type_string(), 1);
    }
    if (strcmp(key, "array_dbl_2d") == 0) {
        return lv_array_type(csm_arg_type_numeric(CSM_ARG_TYPE_DBL), 2);
    }
    if (strcmp(key, "array_u8_3d") == 0) {
        return lv_array_type(csm_arg_type_numeric(CSM_ARG_TYPE_U8), 3);
    }
    if (strcmp(key, "array_empty") == 0) {
        return lv_array_type(csm_arg_type_numeric(CSM_ARG_TYPE_I32), 1);
    }
    if (strcmp(key, "array_cluster") == 0) {
        return lv_array_type(lv_cluster_type1("a", csm_arg_type_numeric(CSM_ARG_TYPE_I32)), 1);
    }
    if (strcmp(key, "array_cluster_2d") == 0) {
        return lv_array_type(lv_cluster_type1("a", csm_arg_type_numeric(CSM_ARG_TYPE_I32)), 2);
    }
    if (strcmp(key, "cluster") == 0) {
        return lv_cluster_type2("a", csm_arg_type_numeric(CSM_ARG_TYPE_U8),
                                "b", csm_arg_type_string());
    }
    if (strcmp(key, "cluster_nested") == 0) {
        return lv_cluster_type1("sub", lv_cluster_type1("b", csm_arg_type_boolean()));
    }
    if (strcmp(key, "cluster_array2d") == 0) {
        return lv_cluster_type1("m",
                                lv_array_type(csm_arg_type_numeric(CSM_ARG_TYPE_DBL), 2));
    }
    if (strcmp(key, "error") == 0 || strcmp(key, "error_ok") == 0) {
        return csm_arg_type_error_cluster();
    }
    if (strcmp(key, "null") == 0) return csm_arg_type_null();
    if (strcmp(key, "variant") == 0) return csm_arg_type_variant();
    if (strcmp(key, "waveform") == 0) {
        return lv_waveform_type(csm_arg_type_numeric(CSM_ARG_TYPE_DBL), NULL);
    }
    /* API String cluster shapes. */
    if (strcmp(key, "api:cluster_ab") == 0) {
        return lv_cluster_type2("a", csm_arg_type_numeric(CSM_ARG_TYPE_U8),
                                "b", csm_arg_type_numeric(CSM_ARG_TYPE_I32));
    }
    if (strcmp(key, "api:cluster_fields") == 0) {
        csm_arg_type_t *sub = lv_cluster_type2(
            "b2", csm_arg_type_boolean(),
            "k", csm_arg_type_numeric(CSM_ARG_TYPE_I32));
        csm_arg_field_t fields[4];
        csm_arg_type_t *cluster;
        if (sub == NULL) {
            return NULL;
        }
        fields[0].name = csm_arg_str_view_cstr("b");
        fields[0].type = csm_arg_type_boolean();
        fields[1].name = csm_arg_str_view_cstr("str");
        fields[1].type = csm_arg_type_string();
        fields[2].name = csm_arg_str_view_cstr("n");
        fields[2].type = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
        fields[3].name = csm_arg_str_view_cstr("sub");
        fields[3].type = sub;
        cluster = csm_arg_type_cluster(fields, 4);
        csm_arg_type_release((csm_arg_type_t *)fields[0].type);
        csm_arg_type_release((csm_arg_type_t *)fields[1].type);
        csm_arg_type_release((csm_arg_type_t *)fields[2].type);
        csm_arg_type_release(sub);
        return cluster;
    }

    /* variant sample keys: "sample:<key>" */
    if (strncmp(key, "sample:", 7) == 0) {
        const char *name = key + 7;
        if (strcmp(name, "i8") == 0) return lv_named(csm_arg_type_numeric(CSM_ARG_TYPE_I8), "ki8n");
        if (strcmp(name, "i16") == 0) return lv_named(csm_arg_type_numeric(CSM_ARG_TYPE_I16), "ki16");
        if (strcmp(name, "i32") == 0) return lv_named(csm_arg_type_numeric(CSM_ARG_TYPE_I32), "ki32");
        if (strcmp(name, "i64") == 0) return lv_named(csm_arg_type_numeric(CSM_ARG_TYPE_I64), "ki64");
        if (strcmp(name, "u8") == 0) return lv_named(csm_arg_type_numeric(CSM_ARG_TYPE_U8), "ku8");
        if (strcmp(name, "u16") == 0) return lv_named(csm_arg_type_numeric(CSM_ARG_TYPE_U16), "ku16");
        if (strcmp(name, "u32") == 0) return lv_named(csm_arg_type_numeric(CSM_ARG_TYPE_U32), "ku32");
        if (strcmp(name, "u64") == 0) return lv_named(csm_arg_type_numeric(CSM_ARG_TYPE_U64), "ku64");
        if (strcmp(name, "sgl") == 0) return lv_named(csm_arg_type_numeric(CSM_ARG_TYPE_SGL), "ksgl");
        if (strcmp(name, "dbl") == 0) return lv_named(csm_arg_type_numeric(CSM_ARG_TYPE_DBL), "kdbl");
        if (strcmp(name, "bool") == 0) return lv_named(csm_arg_type_boolean(), "kb1");
        if (strcmp(name, "str") == 0) return lv_named(csm_arg_type_string(), "ks1");
        if (strcmp(name, "path") == 0) return lv_named(csm_arg_type_path(), "kpa");
        if (strcmp(name, "enum") == 0) {
            return lv_named(lv_enum_type(CSM_ARG_TYPE_ENUM_U8, alpha_beta_gamma, 3), "kemu");
        }
        if (strcmp(name, "ar") == 0) {
            return lv_named(lv_array_type(csm_arg_type_numeric(CSM_ARG_TYPE_I32), 1), "kar");
        }
        if (strcmp(name, "aru8") == 0) {
            return lv_named(lv_array_type(csm_arg_type_numeric(CSM_ARG_TYPE_U8), 1), "karu8");
        }
        if (strcmp(name, "arb") == 0) {
            return lv_named(lv_array_type(csm_arg_type_boolean(), 1), "karb");
        }
        if (strcmp(name, "ars") == 0) {
            return lv_named(lv_array_type(csm_arg_type_string(), 1), "kars");
        }
        if (strcmp(name, "ar2d") == 0) {
            return lv_array_type(csm_arg_type_numeric(CSM_ARG_TYPE_I32), 2);
        }
        if (strcmp(name, "clu8") == 0) {
            return lv_named(lv_cluster_type2("a", csm_arg_type_numeric(CSM_ARG_TYPE_U8),
                                             "b", csm_arg_type_numeric(CSM_ARG_TYPE_I32)),
                            "kclu8");
        }
        if (strcmp(name, "clst") == 0) {
            return lv_named(lv_cluster_type2("s", csm_arg_type_string(),
                                             "n", csm_arg_type_numeric(CSM_ARG_TYPE_I32)),
                            "kclst");
        }
        if (strcmp(name, "err") == 0) {
            return lv_named(csm_arg_type_error_cluster(), "kerr");
        }
        if (strcmp(name, "ts") == 0) {
            return lv_named(csm_arg_type_timestamp(), "kts");
        }
        if (strcmp(name, "wf") == 0) {
            return lv_waveform_type(csm_arg_type_numeric(CSM_ARG_TYPE_DBL), NULL);
        }
        return NULL;
    }
    return NULL;
}

/* ---- Values ---- */

static inline csm_arg_value_t *lv_make_waveform(int64_t t0_seconds, uint64_t t0_fraction,
                                                double dt, const double *samples,
                                                size_t sample_count, int error_status,
                                                int32_t error_code, const char *error_source,
                                                const uint8_t *attributes,
                                                size_t attributes_len)
{
    csm_arg_timestamp_t t0;
    csm_arg_value_t *y = lv_array_f64(samples, sample_count);
    csm_arg_value_t *waveform;
    if (y == NULL) {
        return NULL;
    }
    t0.seconds = t0_seconds;
    t0.fraction = t0_fraction;
    waveform = csm_arg_value_waveform(&t0, dt, y, error_status, error_code,
                                      csm_arg_str_view_cstr(error_source),
                                      attributes, attributes_len);
    csm_arg_value_release(y);
    return waveform;
}

static inline csm_arg_value_t *lv_value(const char *key)
{
    csm_arg_bytes_view_t empty_blob = csm_arg_empty_variant_blob();

    if (key == NULL) {
        return NULL;
    }
    /* Scalar type_cases values. */
    if (strcmp(key, "i8") == 0) return csm_arg_value_int(-1);
    if (strcmp(key, "i16") == 0) return csm_arg_value_int(258);
    if (strcmp(key, "i32") == 0) return csm_arg_value_int(1);
    if (strcmp(key, "i64") == 0) return csm_arg_value_int(-1);
    if (strcmp(key, "u8") == 0) return csm_arg_value_int(7);
    if (strcmp(key, "u16") == 0) return csm_arg_value_int(258);
    if (strcmp(key, "u32") == 0) return csm_arg_value_int(1);
    if (strcmp(key, "u64") == 0) return csm_arg_value_int(1);
    if (strcmp(key, "sgl") == 0) return csm_arg_value_float(1.5);
    if (strcmp(key, "dbl") == 0) return csm_arg_value_float(-2.25);
    if (strcmp(key, "csg") == 0) return csm_arg_value_complex(1.5, -2.5);
    if (strcmp(key, "cdb") == 0) return csm_arg_value_complex(1.5, -2.5);
    if (strcmp(key, "bool") == 0 || strcmp(key, "bool_true") == 0) {
        return csm_arg_value_bool(1);
    }
    if (strcmp(key, "bool_false") == 0) return csm_arg_value_bool(0);
    if (strcmp(key, "string") == 0) return csm_arg_value_string("AB", 2);
    if (strcmp(key, "string_empty") == 0) return csm_arg_value_string("", 0);
    if (strcmp(key, "string_keyword") == 0) return csm_arg_value_string("a,b;c", 5);
    if (strcmp(key, "path") == 0) {
        const char *path = "C:\\temp\\a.txt";
        return csm_arg_value_string(path, strlen(path));
    }
    if (strcmp(key, "picture") == 0) return csm_arg_value_string("AB", 2);
    if (strcmp(key, "refnum") == 0) return csm_arg_value_int(3);
    if (strcmp(key, "enum_u8") == 0 || strcmp(key, "enum_u16") == 0 ||
        strcmp(key, "enum_u32") == 0 || strcmp(key, "enum_u64") == 0 ||
        strcmp(key, "api:enum_seasons") == 0) {
        return csm_arg_value_int(1);
    }
    if (strcmp(key, "timestamp") == 0) return csm_arg_value_timestamp(0, 0);
    if (strcmp(key, "timestamp_frac") == 0) {
        return csm_arg_value_timestamp(1, (uint64_t)1 << 63);
    }
    if (strcmp(key, "array_i32") == 0) {
        static const int64_t items[] = {1, 2, 3};
        return lv_array_i64(items, 3);
    }
    if (strcmp(key, "array_u8") == 0) {
        static const int64_t items[] = {1, 2, 3};
        return lv_array_i64(items, 3);
    }
    if (strcmp(key, "array_bool") == 0) {
        static const int items[] = {1, 0};
        return lv_array_bool(items, 2);
    }
    if (strcmp(key, "array_string") == 0) {
        static const char *items[] = {"a", "b"};
        return lv_array_str(items, 2);
    }
    if (strcmp(key, "array_dbl_2d") == 0) {
        static const double row0[] = {1.0, 2.0};
        static const double row1[] = {3.0, 4.0};
        csm_arg_value_t *outer = csm_arg_value_array();
        if (outer == NULL) return NULL;
        if (!lv_array_push(outer, lv_array_f64(row0, 2)) ||
            !lv_array_push(outer, lv_array_f64(row1, 2))) {
            csm_arg_value_release(outer);
            return NULL;
        }
        return outer;
    }
    if (strcmp(key, "array_u8_3d") == 0) {
        csm_arg_value_t *outer;
        csm_arg_value_t *plane0;
        csm_arg_value_t *plane1;
        outer = csm_arg_value_array();
        if (outer == NULL) return NULL;
        {
            static const int64_t row_a[] = {1, 2};
            static const int64_t row_b[] = {3, 4};
            plane0 = csm_arg_value_array();
            plane1 = csm_arg_value_array();
            if (plane0 == NULL || plane1 == NULL ||
                !lv_array_push(plane0, lv_array_i64(row_a, 2)) ||
                !lv_array_push(plane1, lv_array_i64(row_b, 2)) ||
                !lv_array_push(outer, plane0) ||
                !lv_array_push(outer, plane1)) {
                csm_arg_value_release(plane0);
                csm_arg_value_release(plane1);
                csm_arg_value_release(outer);
                return NULL;
            }
        }
        return outer;
    }
    if (strcmp(key, "array_empty") == 0) return csm_arg_value_array();
    if (strcmp(key, "array_cluster") == 0) {
        csm_arg_value_t *array = csm_arg_value_array();
        if (array == NULL) return NULL;
        if (!lv_array_push(array, lv_cluster1("a", csm_arg_value_int(1))) ||
            !lv_array_push(array, lv_cluster1("a", csm_arg_value_int(2)))) {
            csm_arg_value_release(array);
            return NULL;
        }
        return array;
    }
    if (strcmp(key, "array_cluster_2d") == 0) {
        csm_arg_value_t *outer = csm_arg_value_array();
        if (outer == NULL) return NULL;
        {
            csm_arg_value_t *inner = csm_arg_value_array();
            if (inner == NULL ||
                !lv_array_push(inner, lv_cluster1("a", csm_arg_value_int(1))) ||
                !lv_array_push(inner, lv_cluster1("a", csm_arg_value_int(2))) ||
                !lv_array_push(outer, inner)) {
                csm_arg_value_release(inner);
                csm_arg_value_release(outer);
                return NULL;
            }
        }
        return outer;
    }
    if (strcmp(key, "cluster") == 0) {
        return lv_cluster2("a", csm_arg_value_int(1),
                           "b", csm_arg_value_string("x", 1));
    }
    if (strcmp(key, "cluster_nested") == 0) {
        return lv_cluster1("sub", lv_cluster1("b", csm_arg_value_bool(1)));
    }
    if (strcmp(key, "cluster_array2d") == 0) {
        static const double row[] = {1.0, 2.0};
        csm_arg_value_t *matrix = csm_arg_value_array();
        if (matrix == NULL) return NULL;
        if (!lv_array_push(matrix, lv_array_f64(row, 2))) {
            csm_arg_value_release(matrix);
            return NULL;
        }
        return lv_cluster1("m", matrix);
    }
    if (strcmp(key, "error") == 0) return lv_value_error(1, -1, "boom");
    if (strcmp(key, "error_ok") == 0) return lv_value_error(0, 0, "");
    if (strcmp(key, "null") == 0) return csm_arg_value_null();
    if (strcmp(key, "variant") == 0) {
        return csm_arg_value_bytes(empty_blob.data, empty_blob.len);
    }
    if (strcmp(key, "waveform") == 0) {
        static const double y[] = {1.0, 2.0};
        return lv_make_waveform(1, 0, 0.5, y, 2, 0, 0, "",
                                empty_blob.data, empty_blob.len);
    }

    /* API String encode case values. */
    if (strcmp(key, "api:i32_42") == 0) return csm_arg_value_int(42);
    if (strcmp(key, "api:u8_200") == 0) return csm_arg_value_int(200);
    if (strcmp(key, "api:dbl_1p5") == 0) return csm_arg_value_float(1.5);
    if (strcmp(key, "api:array_i32_2d_1234") == 0) {
        static const int64_t row0[] = {1, 2};
        static const int64_t row1[] = {3, 4};
        csm_arg_value_t *outer = csm_arg_value_array();
        if (outer == NULL) return NULL;
        if (!lv_array_push(outer, lv_array_i64(row0, 2)) ||
            !lv_array_push(outer, lv_array_i64(row1, 2))) {
            csm_arg_value_release(outer);
            return NULL;
        }
        return outer;
    }
    if (strcmp(key, "api:cluster_ab_12") == 0) {
        return lv_cluster2("a", csm_arg_value_int(1), "b", csm_arg_value_int(2));
    }

    /* API String prototypes. */
    if (strcmp(key, "proto:int_0") == 0) return csm_arg_value_int(0);
    if (strcmp(key, "proto:int_7") == 0) return csm_arg_value_int(7);
    if (strcmp(key, "proto:dbl_0") == 0) return csm_arg_value_float(0.0);
    if (strcmp(key, "proto:dbl_2p5") == 0) return csm_arg_value_float(2.5);
    if (strcmp(key, "proto:string_x") == 0) return csm_arg_value_string("x", 1);
    if (strcmp(key, "proto:string_proto") == 0) {
        return csm_arg_value_string("proto", 5);
    }
    if (strcmp(key, "proto:array_i32_9") == 0) {
        static const int64_t items[] = {9};
        return lv_array_i64(items, 1);
    }
    if (strcmp(key, "proto:array_string_x") == 0) {
        static const char *items[] = {"x"};
        return lv_array_str(items, 1);
    }
    if (strcmp(key, "proto:array_i32_2d_9") == 0) {
        static const int64_t row[] = {9};
        csm_arg_value_t *outer = csm_arg_value_array();
        if (outer == NULL) return NULL;
        if (!lv_array_push(outer, lv_array_i64(row, 1))) {
            csm_arg_value_release(outer);
            return NULL;
        }
        return outer;
    }
    if (strcmp(key, "proto:array_cluster_9") == 0) {
        csm_arg_value_t *array = csm_arg_value_array();
        if (array == NULL) return NULL;
        if (!lv_array_push(array, lv_cluster1("a", csm_arg_value_int(9)))) {
            csm_arg_value_release(array);
            return NULL;
        }
        return array;
    }
    if (strcmp(key, "proto:cluster_fields") == 0) {
        const char *names[4];
        csm_arg_value_t *items[4];
        names[0] = "b"; names[1] = "str"; names[2] = "n"; names[3] = "sub";
        items[0] = csm_arg_value_bool(0);
        items[1] = csm_arg_value_string("x", 1);
        items[2] = csm_arg_value_int(0);
        items[3] = lv_cluster2("b2", csm_arg_value_bool(0),
                               "k", csm_arg_value_int(0));
        return lv_cluster_from(names, items, 4);
    }
    if (strcmp(key, "proto:cluster_array2d") == 0) {
        static const double row[] = {0.0};
        csm_arg_value_t *matrix = csm_arg_value_array();
        if (matrix == NULL) return NULL;
        if (!lv_array_push(matrix, lv_array_f64(row, 1))) {
            csm_arg_value_release(matrix);
            return NULL;
        }
        return lv_cluster1("m", matrix);
    }
    if (strcmp(key, "proto:error_x") == 0) return lv_value_error(0, 0, "x");

    /* Variant sample values: "sample:<key>" */
    if (strncmp(key, "sample:", 7) == 0) {
        const char *name = key + 7;
        if (strcmp(name, "i8") == 0) return csm_arg_value_int(-1);
        if (strcmp(name, "i16") == 0) return csm_arg_value_int(258);
        if (strcmp(name, "i32") == 0) return csm_arg_value_int(1);
        if (strcmp(name, "i64") == 0) return csm_arg_value_int(1);
        if (strcmp(name, "u8") == 0) return csm_arg_value_int(7);
        if (strcmp(name, "u16") == 0) return csm_arg_value_int(258);
        if (strcmp(name, "u32") == 0) return csm_arg_value_int(1);
        if (strcmp(name, "u64") == 0) return csm_arg_value_int(1);
        if (strcmp(name, "sgl") == 0) return csm_arg_value_float(1.5);
        if (strcmp(name, "dbl") == 0) return csm_arg_value_float(1.5);
        if (strcmp(name, "bool") == 0) return csm_arg_value_bool(1);
        if (strcmp(name, "str") == 0) return csm_arg_value_string("AB", 2);
        if (strcmp(name, "path") == 0) {
            const char *path = "C:\\temp\\a.txt";
            return csm_arg_value_string(path, strlen(path));
        }
        if (strcmp(name, "enum") == 0) return csm_arg_value_int(1);
        if (strcmp(name, "ar") == 0) {
            static const int64_t items[] = {1, 2, 3};
            return lv_array_i64(items, 3);
        }
        if (strcmp(name, "aru8") == 0) {
            static const int64_t items[] = {1, 2, 3};
            return lv_array_i64(items, 3);
        }
        if (strcmp(name, "arb") == 0) {
            static const int items[] = {1, 0};
            return lv_array_bool(items, 2);
        }
        if (strcmp(name, "ars") == 0) {
            static const char *items[] = {"\"AB\"", "\"CD\""};
            return lv_array_str(items, 2);
        }
        if (strcmp(name, "ar2d") == 0) {
            static const int64_t row0[] = {1, 2};
            static const int64_t row1[] = {3, 4};
            csm_arg_value_t *outer = csm_arg_value_array();
            if (outer == NULL) return NULL;
            if (!lv_array_push(outer, lv_array_i64(row0, 2)) ||
                !lv_array_push(outer, lv_array_i64(row1, 2))) {
                csm_arg_value_release(outer);
                return NULL;
            }
            return outer;
        }
        if (strcmp(name, "clu8") == 0) {
            return lv_cluster2("a", csm_arg_value_int(1),
                               "b", csm_arg_value_int(2));
        }
        if (strcmp(name, "clst") == 0) {
            return lv_cluster2("s", csm_arg_value_string("\"AB\"", 4),
                               "n", csm_arg_value_int(1));
        }
        if (strcmp(name, "err") == 0) return lv_value_error(1, -1, "\"src\"");
        if (strcmp(name, "ts") == 0) return csm_arg_value_timestamp(0, 0);
        if (strcmp(name, "wf") == 0) {
            static const double y[] = {1.5, 2.5};
            return lv_make_waveform(1, (uint64_t)1 << 63, 0.5, y, 2, 0, 0, "",
                                    empty_blob.data, empty_blob.len);
        }
        return NULL;
    }
    return NULL;
}

static inline int lv_build_sample_key(const char *sample_key, char *buffer,
                                      size_t capacity)
{
    size_t length;
    if (sample_key == NULL) {
        return 0;
    }
    length = strlen(sample_key);
    if (length + 8 > capacity) {
        return 0;
    }
    memcpy(buffer, "sample:", 7);
    memcpy(buffer + 7, sample_key, length + 1);
    return 1;
}

static inline csm_arg_type_t *lv_sample_type(const char *sample_key)
{
    char buffer[64];
    if (!lv_build_sample_key(sample_key, buffer, sizeof(buffer))) {
        return NULL;
    }
    return lv_type(buffer);
}

static inline csm_arg_value_t *lv_sample_value(const char *sample_key)
{
    char buffer[64];
    if (!lv_build_sample_key(sample_key, buffer, sizeof(buffer))) {
        return NULL;
    }
    return lv_value(buffer);
}

/* ---- Comparison helpers ---- */

static inline int lv_view_eq(csm_arg_str_view_t view, const char *expected)
{
    return test_view_eq(view, expected);
}

static inline int lv_bytes_hex_eq(const uint8_t *data, size_t len,
                                  const char *expected_hex)
{
    return test_hex_eq(data, len, expected_hex);
}

static inline int lv_view_bytes_eq(csm_arg_str_view_t view, csm_arg_bytes_view_t bytes)
{
    return view.len == bytes.len &&
           (view.len == 0 || memcmp(view.data, bytes.data, view.len) == 0);
}

/* Compares the type code and the root type name. Parsed cluster field types
 * carry the field name on the child type, so a full descriptor comparison is
 * intentionally avoided where only the type code is checked. */
static inline int lv_type_matches_code_and_name(const csm_arg_type_t *left,
                                                const csm_arg_type_t *right)
{
    csm_arg_str_view_t left_name;
    csm_arg_str_view_t right_name;
    if (left == NULL || right == NULL) {
        return 0;
    }
    if (csm_arg_type_code(left) != csm_arg_type_code(right)) {
        return 0;
    }
    left_name = csm_arg_type_name(left);
    right_name = csm_arg_type_name(right);
    return left_name.len == right_name.len &&
           (left_name.len == 0 ||
            memcmp(left_name.data, right_name.data, left_name.len) == 0);
}

static inline int lv_bytes_view_eq(csm_arg_bytes_view_t left, csm_arg_bytes_view_t right)
{
    return left.len == right.len &&
           (left.len == 0 || memcmp(left.data, right.data, left.len) == 0);
}

/* Decodes a hex string (spaces/tabs ignored) into `out`. Returns the number of
 * bytes written, or SIZE_MAX on invalid input or when capacity is too small. */
static inline size_t lv_hex_decode(const char *hex, uint8_t *out, size_t capacity)
{
    size_t pos = 0;
    size_t count = 0;
    int high = -1;
    for (; hex[pos] != '\0'; ++pos) {
        int digit;
        char ch = hex[pos];
        if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') {
            continue;
        }
        digit = test_hex_nibble((unsigned char)ch);
        if (digit < 0) {
            return SIZE_MAX;
        }
        if (high < 0) {
            high = digit;
        } else {
            if (count >= capacity) {
                return SIZE_MAX;
            }
            out[count++] = (uint8_t)((high << 4) | digit);
            high = -1;
        }
    }
    if (high >= 0) {
        return SIZE_MAX;
    }
    return count;
}

/* Structural equality for values built or decoded by the library. */
static inline int lv_value_equal(const csm_arg_value_t *left, const csm_arg_value_t *right)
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
            if (!lv_value_equal(csm_arg_value_array_at(left, index),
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
            csm_arg_str_view_t left_name = csm_arg_value_cluster_field_name(left, index);
            csm_arg_str_view_t right_name = csm_arg_value_cluster_field_name(right, index);
            if (left_name.len != right_name.len ||
                (left_name.len != 0 &&
                 memcmp(left_name.data, right_name.data, left_name.len) != 0)) {
                return 0;
            }
            if (!lv_value_equal(csm_arg_value_cluster_at(left, index),
                                csm_arg_value_cluster_at(right, index))) {
                return 0;
            }
        }
        return 1;
    }
    case CSM_ARG_VALUE_TIMESTAMP: {
        const csm_arg_timestamp_t *a = csm_arg_value_timestamp_get(left);
        const csm_arg_timestamp_t *b = csm_arg_value_timestamp_get(right);
        return a->seconds == b->seconds && a->fraction == b->fraction;
    }
    case CSM_ARG_VALUE_WAVEFORM: {
        const csm_arg_waveform_t *a = csm_arg_value_waveform_get(left);
        const csm_arg_waveform_t *b = csm_arg_value_waveform_get(right);
        csm_arg_str_view_t a_source = csm_arg_str_view_of(a->error.source.data,
                                                          a->error.source.len);
        csm_arg_str_view_t b_source = csm_arg_str_view_of(b->error.source.data,
                                                          b->error.source.len);
        csm_arg_bytes_view_t a_attributes;
        csm_arg_bytes_view_t b_attributes;
        a_attributes.data = a->attributes.data;
        a_attributes.len = a->attributes.len;
        b_attributes.data = b->attributes.data;
        b_attributes.len = b->attributes.len;
        return a->t0.seconds == b->t0.seconds &&
               a->t0.fraction == b->t0.fraction &&
               ((isnan(a->dt) && isnan(b->dt)) || a->dt == b->dt) &&
               lv_value_equal(a->samples, b->samples) &&
               a->error.status == b->error.status &&
               a->error.code == b->error.code &&
               a_source.len == b_source.len &&
               (a_source.len == 0 ||
                memcmp(a_source.data, b_source.data, a_source.len) == 0) &&
               lv_bytes_view_eq(a_attributes, b_attributes);
    }
    default:
        return 0;
    }
}

/* Convenience wrappers for expected sample values. */
static inline int lv_value_matches_key(const csm_arg_value_t *value, const char *key)
{
    csm_arg_value_t *expected = lv_value(key);
    int equal = expected != NULL && lv_value_equal(value, expected);
    csm_arg_value_release(expected);
    return equal;
}

static inline int lv_sample_value_matches(const csm_arg_value_t *value, const char *key)
{
    char buffer[64];
    csm_arg_value_t *expected;
    int equal;
    if (!lv_build_sample_key(key, buffer, sizeof(buffer))) {
        return 0;
    }
    expected = lv_value(buffer);
    equal = expected != NULL && lv_value_equal(value, expected);
    csm_arg_value_release(expected);
    return equal;
}

#endif /* CSM_ARGUMENTS_TESTS_LABVIEW_CASE_BUILDERS_H */
