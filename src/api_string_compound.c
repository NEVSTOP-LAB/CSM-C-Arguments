#include "api_string_internal.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ====================================================================== */
/* Generic helpers                                                        */
/* ====================================================================== */

static void api_set_empty_str(csm_arg_str_t *out)
{
    if (out != NULL) {
        out->data = NULL;
        out->len = 0;
    }
}

static csm_arg_status_t api_new_array_value(csm_arg_value_t **out)
{
    csm_arg_value_t *value = csm_arg_value_array();
    if (value == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    *out = value;
    return CSM_ARG_OK;
}

static csm_arg_status_t api_new_value_failed(csm_arg_value_t *value, csm_arg_value_t **out)
{
    if (value == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    *out = value;
    return CSM_ARG_OK;
}

/* Look up field `index` / `name` in a cluster-like value.
 * CLUSTER values are searched by exact name first (when the name is non-empty)
 * and fall back to the positional index; ARRAY values are positional; None has
 * no fields. Other scalar kinds are rejected like Python cluster_field. */
static csm_arg_status_t api_cluster_get_field(const csm_arg_value_t *value, size_t index,
                                              csm_arg_str_view_t name,
                                              const csm_arg_value_t **out, int *found)
{
    if (out != NULL) {
        *out = NULL;
    }
    if (found != NULL) {
        *found = 0;
    }
    if (value == NULL || csm_arg_value_kind(value) == CSM_ARG_VALUE_NULL) {
        return CSM_ARG_OK;
    }
    switch (csm_arg_value_kind(value)) {
    case CSM_ARG_VALUE_CLUSTER: {
        size_t count = csm_arg_value_cluster_count(value);
        size_t i;
        if (name.len != 0) {
            for (i = 0; i < count; ++i) {
                if (csm_arg__view_equal(csm_arg_value_cluster_field_name(value, i), name)) {
                    if (out != NULL) {
                        *out = csm_arg_value_cluster_at(value, i);
                    }
                    if (found != NULL) {
                        *found = 1;
                    }
                    return CSM_ARG_OK;
                }
            }
        }
        if (index < count) {
            if (out != NULL) {
                *out = csm_arg_value_cluster_at(value, index);
            }
            if (found != NULL) {
                *found = 1;
            }
        }
        return CSM_ARG_OK;
    }
    case CSM_ARG_VALUE_ARRAY:
        if (index < csm_arg_value_array_count(value)) {
            if (out != NULL) {
                *out = csm_arg_value_array_at(value, index);
            }
            if (found != NULL) {
                *found = 1;
            }
        }
        return CSM_ARG_OK;
    default:
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇值不支持该类型");
    }
}

static void api_values_free(csm_arg_value_t **values, size_t count)
{
    size_t index;
    if (values == NULL) {
        return;
    }
    for (index = 0; index < count; ++index) {
        if (values[index] != NULL) {
            csm_arg_value_release(values[index]);
        }
    }
    free(values);
}

/* ====================================================================== */
/* Cluster defaults, current values and materialisation                   */
/* ====================================================================== */

static csm_arg_status_t api_current_values(const csm_arg_type_t *cluster_type,
                                           const csm_arg_value_t *prototype, unsigned depth,
                                           csm_arg_value_t ***values_out, size_t *count_out);
static csm_arg_status_t api_materialize(const csm_arg_type_t *cluster_type,
                                        csm_arg_value_t *const *values, size_t count,
                                        unsigned depth, csm_arg_value_t **out);
static csm_arg_status_t api_default_value(const csm_arg_type_t *type, unsigned depth,
                                          csm_arg_value_t **out);

static csm_arg_status_t api_default_value(const csm_arg_type_t *type, unsigned depth,
                                          csm_arg_value_t **out)
{
    uint8_t code;

    *out = NULL;
    if (depth > CSM_ARG_MAX_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型嵌套层数超出上限");
    }
    if (type == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型不能为空");
    }
    code = csm_arg_type_code(type);
    switch (code) {
    case CSM_ARG_TYPE_BOOLEAN:
        return api_new_value_failed(csm_arg_value_bool(0), out);
    case CSM_ARG_TYPE_CLUSTER: {
        csm_arg_value_t **values = NULL;
        size_t count = 0;
        csm_arg_status_t status =
            api_current_values(type, NULL, depth + 1u, &values, &count);
        if (status != CSM_ARG_OK) {
            return status;
        }
        status = api_materialize(type, values, count, depth + 1u, out);
        api_values_free(values, count);
        return status;
    }
    case CSM_ARG_TYPE_ARRAY:
        return api_new_array_value(out);
    case CSM_ARG_TYPE_VARIANT: {
        csm_arg_bytes_view_t blob = csm_arg_empty_variant_blob();
        return api_new_value_failed(csm_arg_value_bytes(blob.data, blob.len), out);
    }
    case CSM_ARG_TYPE_WAVEFORM: {
        uint16_t subtype = csm_arg_type_subtype(type);
        if (subtype == CSM_ARG_SUBTYPE_TIMESTAMP) {
            return api_new_value_failed(csm_arg_value_timestamp(0, 0), out);
        }
        {
            csm_arg_timestamp_t t0;
            csm_arg_value_t *samples = NULL;
            csm_arg_bytes_view_t blob = csm_arg_empty_variant_blob();
            csm_arg_value_t *waveform;
            csm_arg_status_t status;
            t0.seconds = 0;
            t0.fraction = 0;
            status = api_new_array_value(&samples);
            if (status != CSM_ARG_OK) {
                return status;
            }
            waveform = csm_arg_value_waveform(&t0, 0.0, samples, 0, 0,
                                              csm_arg_str_view_of("", 0), blob.data, blob.len);
            csm_arg_value_release(samples);
            return api_new_value_failed(waveform, out);
        }
    }
    case CSM_ARG_TYPE_STRING:
    case CSM_ARG_TYPE_PATH:
    case CSM_ARG_TYPE_PICTURE:
        return api_new_value_failed(csm_arg_value_string("", 0), out);
    case CSM_ARG_TYPE_SGL:
    case CSM_ARG_TYPE_DBL:
    case CSM_ARG_TYPE_EXT:
        return api_new_value_failed(csm_arg_value_float(0.0), out);
    case CSM_ARG_TYPE_CSG:
    case CSM_ARG_TYPE_CDB:
    case CSM_ARG_TYPE_CXT:
        return api_new_value_failed(csm_arg_value_complex(0.0, 0.0), out);
    case CSM_ARG_TYPE_NULL:
    case CSM_ARG_TYPE_I8:
    case CSM_ARG_TYPE_I16:
    case CSM_ARG_TYPE_I32:
    case CSM_ARG_TYPE_I64:
    case CSM_ARG_TYPE_U8:
    case CSM_ARG_TYPE_U16:
    case CSM_ARG_TYPE_U32:
    case CSM_ARG_TYPE_U64:
    case CSM_ARG_TYPE_ENUM_U8:
    case CSM_ARG_TYPE_ENUM_U16:
    case CSM_ARG_TYPE_ENUM_U32:
    case CSM_ARG_TYPE_ENUM_U64:
    case CSM_ARG_TYPE_REFNUM:
        return api_new_value_failed(csm_arg_value_int(0), out);
    default:
        return api_new_value_failed(csm_arg_value_null(), out);
    }
}

static csm_arg_status_t api_current_values(const csm_arg_type_t *cluster_type,
                                           const csm_arg_value_t *prototype, unsigned depth,
                                           csm_arg_value_t ***values_out, size_t *count_out)
{
    size_t count = csm_arg_type_field_count(cluster_type);
    csm_arg_value_t **values;
    size_t index;
    csm_arg_status_t status = CSM_ARG_OK;
    int prototype_present = !api_string__value_is_none(prototype);

    *values_out = NULL;
    *count_out = 0;
    values = (csm_arg_value_t **)csm_arg__calloc(count != 0 ? count : 1u, sizeof(*values));
    if (values == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    for (index = 0; index < count; ++index) {
        csm_arg_str_view_t name = csm_arg_type_field_name(cluster_type, index);
        const csm_arg_type_t *ftype = csm_arg_type_field_type(cluster_type, index);
        const csm_arg_value_t *raw = NULL;
        int found = 0;
        if (prototype_present) {
            status = api_cluster_get_field(prototype, index, name, &raw, &found);
            if (status != CSM_ARG_OK) {
                break;
            }
        }
        if (!found || api_string__value_is_none(raw)) {
            status = api_default_value(ftype, depth + 1u, &values[index]);
            if (status != CSM_ARG_OK) {
                break;
            }
        } else {
            values[index] = csm_arg_value_retain(raw);
            if (values[index] == NULL) {
                status = csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
                break;
            }
        }
    }
    if (status != CSM_ARG_OK) {
        api_values_free(values, count);
        return status;
    }
    *values_out = values;
    *count_out = count;
    return CSM_ARG_OK;
}

static csm_arg_status_t api_materialize(const csm_arg_type_t *cluster_type,
                                        csm_arg_value_t *const *values, size_t count,
                                        unsigned depth, csm_arg_value_t **out)
{
    csm_arg_value_t *cluster;
    size_t field_count;
    size_t index;
    csm_arg_status_t status = CSM_ARG_OK;

    *out = NULL;
    if (depth > CSM_ARG_MAX_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型嵌套层数超出上限");
    }
    cluster = csm_arg_value_cluster();
    if (cluster == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    field_count = csm_arg_type_field_count(cluster_type);
    for (index = 0; index < field_count; ++index) {
        csm_arg_str_view_t name = csm_arg_type_field_name(cluster_type, index);
        const csm_arg_type_t *ftype = csm_arg_type_field_type(cluster_type, index);
        const csm_arg_value_t *current = index < count ? values[index] : NULL;
        csm_arg_value_t *field = NULL;
        if (api_string__value_is_none(current)) {
            status = api_default_value(ftype, depth + 1u, &field);
        } else if (api_string__type_is_cluster(ftype) &&
                   csm_arg_value_kind(current) != CSM_ARG_VALUE_CLUSTER) {
            csm_arg_value_t **sub_values = NULL;
            size_t sub_count = 0;
            status = api_current_values(ftype, current, depth + 1u, &sub_values, &sub_count);
            if (status == CSM_ARG_OK) {
                status = api_materialize(ftype, sub_values, sub_count, depth + 1u, &field);
            }
            api_values_free(sub_values, sub_count);
        } else {
            field = csm_arg_value_retain(current);
            if (field == NULL) {
                status = csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
            }
        }
        if (status != CSM_ARG_OK) {
            break;
        }
        status = csm_arg_value_cluster_append(cluster, name, field);
        csm_arg_value_release(field);
        if (status != CSM_ARG_OK) {
            break;
        }
    }
    if (status != CSM_ARG_OK) {
        csm_arg_value_release(cluster);
        return status;
    }
    *out = cluster;
    return CSM_ARG_OK;
}

/* ====================================================================== */
/* Cluster encoding                                                       */
/* ====================================================================== */

static csm_arg_status_t api_collect_cluster(const csm_arg_type_t *cluster_type,
                                            const csm_arg_value_t *data,
                                            const char *prefix, size_t prefix_len,
                                            api_sb_t *sb, unsigned depth,
                                            int *next_is_first)
{
    size_t count = csm_arg_type_field_count(cluster_type);
    size_t index;
    csm_arg_status_t status = CSM_ARG_OK;

    for (index = 0; index < count; ++index) {
        csm_arg_str_view_t name = csm_arg_type_field_name(cluster_type, index);
        const csm_arg_type_t *ftype = csm_arg_type_field_type(cluster_type, index);
        const csm_arg_value_t *child = NULL;
        csm_arg_value_t *owned_child = NULL;
        int found = 0;

        if (!api_string__value_is_none(data)) {
            status = api_cluster_get_field(data, index, name, &child, &found);
            if (status != CSM_ARG_OK) {
                return status;
            }
        }
        if (!found || api_string__value_is_none(child)) {
            status = api_default_value(ftype, depth + 1u, &owned_child);
            if (status != CSM_ARG_OK) {
                return status;
            }
            child = owned_child;
        }
        if (api_string__type_is_cluster(ftype)) {
            api_sb_t child_prefix;
            api_string__sb_init(&child_prefix);
            status = api_string__sb_append(&child_prefix, prefix, prefix_len);
            if (status == CSM_ARG_OK) {
                status = api_string__sb_append_view(&child_prefix, name);
            }
            if (status == CSM_ARG_OK) {
                status = api_string__sb_append_char(&child_prefix, '.');
            }
            if (status == CSM_ARG_OK) {
                status = api_collect_cluster(ftype, child,
                                             child_prefix.data != NULL ? child_prefix.data : "",
                                             child_prefix.len, sb, depth + 1u,
                                             next_is_first);
            }
            api_string__sb_free(&child_prefix);
            if (owned_child != NULL) {
                csm_arg_value_release(owned_child);
            }
            if (status != CSM_ARG_OK) {
                return status;
            }
            continue;
        }
        {
            csm_arg_str_t text;
            api_set_empty_str(&text);
            status = api_string__data_to_api_string(child, ftype, depth + 1u, &text);
            if (status == CSM_ARG_OK) {
                if (!*next_is_first) {
                    status = api_string__sb_append_char(sb, ';');
                }
                if (status == CSM_ARG_OK) {
                    *next_is_first = 0;
                    status = api_string__sb_append(sb, prefix, prefix_len);
                }
                if (status == CSM_ARG_OK) {
                    status = api_string__sb_append_view(sb, name);
                }
                if (status == CSM_ARG_OK) {
                    status = api_string__sb_append_char(sb, ':');
                }
                if (status == CSM_ARG_OK) {
                    status = api_string__sb_append_view(
                        sb, csm_arg_str_view_of(text.data, text.len));
                }
            }
            csm_arg_str_free(&text);
            if (status != CSM_ARG_OK) {
                if (owned_child != NULL) {
                    csm_arg_value_release(owned_child);
                }
                return status;
            }
        }
        if (owned_child != NULL) {
            csm_arg_value_release(owned_child);
        }
    }
    return CSM_ARG_OK;
}

csm_arg_status_t api_string__cluster_encode(const csm_arg_value_t *data,
                                            const csm_arg_type_t *cluster_type, unsigned depth,
                                            csm_arg_str_t *out)
{
    api_sb_t sb;
    csm_arg_status_t status;
    int first = 1;

    api_set_empty_str(out);
    if (depth > CSM_ARG_MAX_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型嵌套层数超出上限");
    }
    api_string__sb_init(&sb);
    status = api_string__sb_append_char(&sb, '{');
    if (status == CSM_ARG_OK) {
        status = api_collect_cluster(cluster_type, data, "", 0, &sb, depth, &first);
    }
    if (status == CSM_ARG_OK) {
        status = api_string__sb_append_char(&sb, '}');
    }
    if (status != CSM_ARG_OK) {
        api_string__sb_free(&sb);
        return status;
    }
    return api_string__sb_take(&sb, out);
}

/* ====================================================================== */
/* Cluster decoding                                                       */
/* ====================================================================== */

#define API_MAX_PATH 64

typedef struct api_cluster_path {
    size_t indices[API_MAX_PATH];
    size_t length;
} api_cluster_path_t;

static csm_arg_status_t api_split_top(csm_arg_str_view_t text, char separator,
                                      csm_arg_str_view_t **parts_out, size_t *count_out)
{
    size_t capacity = 4;
    size_t count = 0;
    csm_arg_str_view_t *parts;
    size_t start = 0;
    size_t index;
    int depth = 0;

    *parts_out = NULL;
    *count_out = 0;
    parts = (csm_arg_str_view_t *)csm_arg__malloc(capacity * sizeof(*parts));
    if (parts == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    for (index = 0; index < text.len; ++index) {
        char ch = text.data[index];
        if (ch == '[' || ch == '{') {
            ++depth;
        } else if (ch == ']' || ch == '}') {
            if (depth > 0) {
                --depth;
            }
        }
        if (ch == separator && depth == 0) {
            if (count == capacity) {
                csm_arg_str_view_t *grown;
                capacity *= 2u;
                grown = (csm_arg_str_view_t *)csm_arg__realloc(parts,
                                                               capacity * sizeof(*parts));
                if (grown == NULL) {
                    free(parts);
                    return CSM_ARG_ERROR_NO_MEMORY;
                }
                parts = grown;
            }
            parts[count++] = csm_arg_str_view_of(text.data + start, index - start);
            start = index + 1u;
        }
    }
    if (count == capacity) {
        csm_arg_str_view_t *grown;
        capacity *= 2u;
        grown = (csm_arg_str_view_t *)csm_arg__realloc(parts, capacity * sizeof(*parts));
        if (grown == NULL) {
            free(parts);
            return CSM_ARG_ERROR_NO_MEMORY;
        }
        parts = grown;
    }
    parts[count++] = csm_arg_str_view_of(text.data + start, text.len - start);
    *parts_out = parts;
    *count_out = count;
    return CSM_ARG_OK;
}

static void api_split_first_top(csm_arg_str_view_t text, char separator,
                                csm_arg_str_view_t *left, csm_arg_str_view_t *right,
                                int *found)
{
    size_t index;
    int depth = 0;

    *found = 0;
    for (index = 0; index < text.len; ++index) {
        char ch = text.data[index];
        if (ch == '[' || ch == '{') {
            ++depth;
        } else if (ch == ']' || ch == '}') {
            if (depth > 0) {
                --depth;
            }
        } else if (ch == separator && depth == 0) {
            *left = csm_arg_str_view_of(text.data, index);
            *right = csm_arg_str_view_of(text.data + index + 1u, text.len - index - 1u);
            *found = 1;
            return;
        }
    }
}

static csm_arg_str_view_t api_cluster_strip_braces(csm_arg_str_view_t body)
{
    if (body.len >= 2 && body.data[0] == '{' && body.data[body.len - 1] == '}') {
        return csm_arg__trim(csm_arg_str_view_of(body.data + 1, body.len - 2u));
    }
    return body;
}

static int api_find_field(const csm_arg_type_t *cluster_type, csm_arg_str_view_t name,
                          size_t *index_out)
{
    size_t count = csm_arg_type_field_count(cluster_type);
    size_t index;

    for (index = 0; index < count; ++index) {
        if (csm_arg__view_equal(csm_arg_type_field_name(cluster_type, index), name)) {
            *index_out = index;
            return 1;
        }
    }
    for (index = 0; index < count; ++index) {
        if (csm_arg__view_iequal(csm_arg_type_field_name(cluster_type, index), name)) {
            *index_out = index;
            return 1;
        }
    }
    return 0;
}

static int api_walk_path(const csm_arg_type_t *cluster_type,
                         const csm_arg_str_view_t *segments, size_t segment_count,
                         size_t segment_index, unsigned depth, api_cluster_path_t *path)
{
    size_t field_index;
    const csm_arg_type_t *sub_type;

    if (depth > CSM_ARG_MAX_NESTING) {
        return 0;
    }
    if (!api_find_field(cluster_type, segments[segment_index], &field_index)) {
        return 0;
    }
    if (path->length >= API_MAX_PATH) {
        return 0;
    }
    path->indices[path->length++] = field_index;
    if (segment_index + 1u == segment_count) {
        return 1;
    }
    sub_type = csm_arg_type_field_type(cluster_type, field_index);
    if (!api_string__type_is_cluster(sub_type)) {
        return 0;
    }
    return api_walk_path(sub_type, segments, segment_count, segment_index + 1u, depth + 1u,
                         path);
}

typedef struct api_suffix_search {
    const csm_arg_str_view_t *segments;
    size_t segment_count;
    size_t match_count;
    size_t matched_path[API_MAX_PATH];
    size_t matched_length;
} api_suffix_search_t;

static void api_suffix_dfs(const csm_arg_type_t *cluster_type, csm_arg_str_view_t *names,
                           size_t *indices, size_t depth, unsigned type_depth,
                           api_suffix_search_t *search)
{
    size_t count;
    size_t index;

    if (type_depth > CSM_ARG_MAX_NESTING || depth >= API_MAX_PATH) {
        return;
    }
    count = csm_arg_type_field_count(cluster_type);
    for (index = 0; index < count; ++index) {
        csm_arg_str_view_t field_name = csm_arg_type_field_name(cluster_type, index);
        const csm_arg_type_t *ftype = csm_arg_type_field_type(cluster_type, index);
        names[depth] = field_name;
        indices[depth] = index;
        if (depth + 1u >= search->segment_count) {
            size_t start = depth + 1u - search->segment_count;
            size_t k;
            int matched = 1;
            for (k = 0; k < search->segment_count; ++k) {
                if (!csm_arg__view_iequal(names[start + k], search->segments[k])) {
                    matched = 0;
                    break;
                }
            }
            if (matched) {
                if (search->match_count == 0) {
                    size_t copy_index;
                    for (copy_index = 0; copy_index <= depth; ++copy_index) {
                        search->matched_path[copy_index] = indices[copy_index];
                    }
                    search->matched_length = depth + 1u;
                }
                ++search->match_count;
            }
        }
        if (api_string__type_is_cluster(ftype)) {
            api_suffix_dfs(ftype, names, indices, depth + 1u, type_depth + 1u, search);
        }
    }
}

/* Python cluster._resolve_path. Returns 1 and fills path when uniquely found. */
static int api_resolve_path(const csm_arg_type_t *cluster_type, csm_arg_str_view_t tag,
                            api_cluster_path_t *path_out)
{
    csm_arg_str_view_t segments[API_MAX_PATH];
    size_t segment_count = 0;
    size_t start = 0;
    size_t index;
    api_cluster_path_t path;

    for (index = 0; index <= tag.len; ++index) {
        if (index == tag.len || tag.data[index] == '.') {
            csm_arg_str_view_t piece =
                csm_arg__trim(csm_arg_str_view_of(tag.data + start, index - start));
            if (piece.len != 0) {
                if (segment_count >= API_MAX_PATH) {
                    return 0;
                }
                segments[segment_count++] = piece;
            }
            start = index + 1u;
        }
    }
    if (segment_count == 0) {
        return 0;
    }
    path.length = 0;
    if (api_walk_path(cluster_type, segments, segment_count, 0, 0, &path)) {
        *path_out = path;
        return 1;
    }
    {
        api_suffix_search_t search;
        csm_arg_str_view_t names[API_MAX_PATH];
        size_t indices[API_MAX_PATH];
        memset(&search, 0, sizeof(search));
        search.segments = segments;
        search.segment_count = segment_count;
        api_suffix_dfs(cluster_type, names, indices, 0, 0, &search);
        if (search.match_count == 1) {
            size_t copy_index;
            path.length = search.matched_length;
            for (copy_index = 0; copy_index < search.matched_length; ++copy_index) {
                path.indices[copy_index] = search.matched_path[copy_index];
            }
            *path_out = path;
            return 1;
        }
    }
    return 0;
}

static csm_arg_status_t api_cluster_assign(const csm_arg_type_t *cluster_type,
                                           csm_arg_value_t **values,
                                           const api_cluster_path_t *path,
                                           size_t path_index, csm_arg_str_view_t string,
                                           unsigned depth)
{
    size_t index = path->indices[path_index];
    const csm_arg_type_t *ftype = csm_arg_type_field_type(cluster_type, index);
    csm_arg_status_t status;

    if (path_index + 1u == path->length) {
        csm_arg_value_t *new_value = NULL;
        status = api_string__api_string_to_data(string, ftype, values[index], depth + 1u,
                                                &new_value);
        if (status != CSM_ARG_OK) {
            return status;
        }
        csm_arg_value_release(values[index]);
        values[index] = new_value;
        return CSM_ARG_OK;
    }
    {
        csm_arg_value_t **sub_values = NULL;
        size_t sub_count = 0;
        csm_arg_value_t *materialized = NULL;
        status = api_current_values(ftype, values[index], depth + 1u, &sub_values, &sub_count);
        if (status != CSM_ARG_OK) {
            return status;
        }
        status = api_cluster_assign(ftype, sub_values, path, path_index + 1u, string,
                                    depth + 1u);
        if (status == CSM_ARG_OK) {
            status = api_materialize(ftype, sub_values, sub_count, depth + 1u,
                                     &materialized);
        }
        api_values_free(sub_values, sub_count);
        if (status != CSM_ARG_OK) {
            return status;
        }
        csm_arg_value_release(values[index]);
        values[index] = materialized;
        return CSM_ARG_OK;
    }
}

csm_arg_status_t api_string__cluster_decode(csm_arg_str_view_t string,
                                            const csm_arg_type_t *cluster_type,
                                            const csm_arg_value_t *prototype, unsigned depth,
                                            csm_arg_value_t **out)
{
    csm_arg_str_view_t body;
    csm_arg_value_t **values = NULL;
    size_t count = 0;
    csm_arg_status_t status = CSM_ARG_OK;
    int tag_mode = 0;

    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "数据输出为空指针");
    }
    *out = NULL;
    if (depth > CSM_ARG_MAX_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型嵌套层数超出上限");
    }
    body = csm_arg__trim(string.data != NULL ? string : csm_arg_str_view_of("", 0));
    if (body.len == 0) {
        if (!api_string__value_is_none(prototype)) {
            csm_arg_value_t *copy = csm_arg_value_copy(prototype);
            if (copy == NULL) {
                return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
            }
            *out = copy;
            return CSM_ARG_OK;
        }
        status = api_current_values(cluster_type, NULL, depth, &values, &count);
        if (status != CSM_ARG_OK) {
            return status;
        }
        status = api_materialize(cluster_type, values, count, depth, out);
        api_values_free(values, count);
        return status;
    }
    body = api_cluster_strip_braces(body);
    status = api_current_values(cluster_type, prototype, depth, &values, &count);
    if (status != CSM_ARG_OK) {
        return status;
    }
    {
        csm_arg_str_view_t left;
        csm_arg_str_view_t right;
        int found = 0;
        api_split_first_top(body, ':', &left, &right, &found);
        if (found) {
            api_cluster_path_t probe;
            csm_arg_str_view_t tag = csm_arg__trim(left);
            if (api_resolve_path(cluster_type, tag, &probe)) {
                tag_mode = 1;
            }
        }
    }
    if (tag_mode) {
        csm_arg_str_view_t *parts = NULL;
        size_t part_count = 0;
        size_t index;
        status = api_split_top(body, ';', &parts, &part_count);
        if (status != CSM_ARG_OK) {
            api_values_free(values, count);
            return status;
        }
        for (index = 0; index < part_count; ++index) {
            csm_arg_str_view_t left;
            csm_arg_str_view_t right;
            int found = 0;
            api_cluster_path_t path;
            if (csm_arg__trim(parts[index]).len == 0) {
                continue;
            }
            api_split_first_top(parts[index], ':', &left, &right, &found);
            if (!found) {
                status = csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                       "Tag:Value 模式下的片段缺少冒号");
                break;
            }
            if (!api_resolve_path(cluster_type, csm_arg__trim(left), &path)) {
                status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇中不存在标签对应的元素");
                break;
            }
            status = api_cluster_assign(cluster_type, values, &path, 0,
                                        csm_arg__trim(right), depth + 1u);
            if (status != CSM_ARG_OK) {
                break;
            }
        }
        free(parts);
    } else {
        csm_arg_str_view_t *parts = NULL;
        size_t part_count = 0;
        size_t index;
        size_t field_count = csm_arg_type_field_count(cluster_type);
        status = api_split_top(body, ';', &parts, &part_count);
        if (status != CSM_ARG_OK) {
            api_values_free(values, count);
            return status;
        }
        for (index = 0; index < part_count && index < field_count; ++index) {
            const csm_arg_type_t *ftype = csm_arg_type_field_type(cluster_type, index);
            csm_arg_value_t *new_value = NULL;
            status = api_string__api_string_to_data(parts[index], ftype, values[index],
                                                    depth + 1u, &new_value);
            if (status != CSM_ARG_OK) {
                break;
            }
            csm_arg_value_release(values[index]);
            values[index] = new_value;
        }
        free(parts);
    }
    if (status == CSM_ARG_OK) {
        status = api_materialize(cluster_type, values, count, depth, out);
    }
    api_values_free(values, count);
    if (status != CSM_ARG_OK) {
        *out = NULL;
    }
    return status;
}

/* ====================================================================== */
/* Array encoding                                                         */
/* ====================================================================== */

static uint32_t api_declared_ndims(const csm_arg_type_t *element_type)
{
    if (api_string__type_is_array(element_type)) {
        return (uint32_t)csm_arg_type_ndims(element_type) + 1u;
    }
    return 1;
}

static csm_arg_status_t api_check_dims(const csm_arg_type_t *element_type)
{
    uint32_t ndims = api_declared_ndims(element_type);
    if (ndims > 2u) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                             "API String 只支持最多 2 维数组，收到 %u 维", (unsigned)ndims);
    }
    return CSM_ARG_OK;
}

static csm_arg_status_t api_row_type(const csm_arg_type_t *element_type,
                                     const csm_arg_type_t **out, csm_arg_type_t **owned)
{
    *owned = NULL;
    *out = element_type;
    if (!api_string__type_is_array(element_type)) {
        return CSM_ARG_OK;
    }
    {
        const csm_arg_type_t *inner = csm_arg_type_element(element_type);
        uint16_t ndims = csm_arg_type_ndims(element_type);
        if (inner == NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组类型缺少元素类型");
        }
        if (ndims > 1) {
            csm_arg_type_t *row = csm_arg_type_array(inner, (uint16_t)(ndims - 1u));
            if (row == NULL) {
                return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
            }
            *owned = row;
            *out = row;
        } else {
            *out = inner;
        }
    }
    return CSM_ARG_OK;
}

static csm_arg_status_t api_element_of(const csm_arg_type_t *element_type,
                                       const csm_arg_type_t **out)
{
    if (api_string__type_is_array(element_type)) {
        const csm_arg_type_t *inner = csm_arg_type_element(element_type);
        if (inner == NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组类型缺少元素类型");
        }
        *out = inner;
    } else {
        *out = element_type;
    }
    return CSM_ARG_OK;
}

static csm_arg_status_t api_encode_one(const csm_arg_value_t *data,
                                       const csm_arg_type_t *element_type, unsigned depth,
                                       csm_arg_str_t *out)
{
    if (data != NULL && csm_arg_value_kind(data) == CSM_ARG_VALUE_ARRAY) {
        uint8_t code = csm_arg_type_code(element_type);
        if (code != CSM_ARG_TYPE_CLUSTER && code != CSM_ARG_TYPE_ARRAY &&
            code != CSM_ARG_TYPE_VARIANT && code != CSM_ARG_TYPE_WAVEFORM) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                 "数组元素的类型为 0x%02X（标量），但值是一个序列",
                                 (unsigned)code);
        }
    }
    return api_string__data_to_api_string(data, element_type, depth + 1u, out);
}

static csm_arg_status_t api_encode_row(const csm_arg_value_t *row,
                                       const csm_arg_type_t *element_type, unsigned depth,
                                       api_sb_t *sb)
{
    csm_arg_status_t status;
    size_t count;
    size_t index;

    if (row == NULL || csm_arg_value_kind(row) == CSM_ARG_VALUE_NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组行必须是数组");
    }
    if (csm_arg_value_kind(row) != CSM_ARG_VALUE_ARRAY) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组行必须是数组");
    }
    count = csm_arg_value_array_count(row);
    if (api_string__type_is_array(element_type)) {
        const csm_arg_type_t *inner = NULL;
        csm_arg_type_t *owned = NULL;
        status = api_row_type(element_type, &inner, &owned);
        if (status != CSM_ARG_OK) {
            return status;
        }
        status = api_string__sb_append_char(sb, '[');
        for (index = 0; index < count && status == CSM_ARG_OK; ++index) {
            const csm_arg_value_t *item = csm_arg_value_array_at(row, index);
            if (index != 0) {
                status = api_string__sb_append_char(sb, ';');
                if (status != CSM_ARG_OK) {
                    break;
                }
            }
            status = api_encode_row(item, inner, depth + 1u, sb);
        }
        if (owned != NULL) {
            csm_arg_type_release(owned);
        }
        if (status != CSM_ARG_OK) {
            return status;
        }
        return api_string__sb_append_char(sb, ']');
    }
    {
        const csm_arg_type_t *element = NULL;
        int first = 1;
        status = api_element_of(element_type, &element);
        if (status != CSM_ARG_OK) {
            return status;
        }
        for (index = 0; index < count; ++index) {
            const csm_arg_value_t *item = csm_arg_value_array_at(row, index);
            csm_arg_str_t text;
            api_set_empty_str(&text);
            status = api_encode_one(item, element, depth + 1u, &text);
            if (status != CSM_ARG_OK) {
                return status;
            }
            if (!first) {
                status = api_string__sb_append_char(sb, ',');
            }
            first = 0;
            if (status == CSM_ARG_OK) {
                status = api_string__sb_append_view(sb,
                                                    csm_arg_str_view_of(text.data, text.len));
            }
            csm_arg_str_free(&text);
            if (status != CSM_ARG_OK) {
                return status;
            }
        }
        return CSM_ARG_OK;
    }
}

csm_arg_status_t api_string__array_encode(const csm_arg_value_t *data,
                                          const csm_arg_type_t *element_type, unsigned depth,
                                          csm_arg_str_t *out)
{
    csm_arg_status_t status;
    uint32_t declared;
    int64_t shape[2] = {0, 0};
    api_sb_t sb;

    api_set_empty_str(out);
    if (depth > CSM_ARG_MAX_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型嵌套层数超出上限");
    }
    status = api_check_dims(element_type);
    if (status != CSM_ARG_OK) {
        return status;
    }
    declared = api_declared_ndims(element_type);
    status = csm_arg_checked_array_shape(data, (uint16_t)declared, shape);
    if (status != CSM_ARG_OK) {
        return status;
    }
    api_string__sb_init(&sb);
    status = api_string__sb_append_char(&sb, '[');
    if (status != CSM_ARG_OK) {
        api_string__sb_free(&sb);
        return status;
    }
    if (api_string__type_is_array(element_type)) {
        const csm_arg_type_t *inner = NULL;
        csm_arg_type_t *owned = NULL;
        size_t count = 0;
        size_t index;
        int first = 1;
        status = api_row_type(element_type, &inner, &owned);
        if (status != CSM_ARG_OK) {
            api_string__sb_free(&sb);
            return status;
        }
        if (!api_string__value_is_none(data)) {
            if (csm_arg_value_kind(data) == CSM_ARG_VALUE_ARRAY) {
                count = csm_arg_value_array_count(data);
            } else {
                count = 1;
            }
        }
        for (index = 0; index < count && status == CSM_ARG_OK; ++index) {
            const csm_arg_value_t *row;
            if (csm_arg_value_kind(data) == CSM_ARG_VALUE_ARRAY) {
                row = csm_arg_value_array_at(data, index);
            } else {
                row = data;
            }
            if (!first) {
                status = api_string__sb_append_char(&sb, ';');
                if (status != CSM_ARG_OK) {
                    break;
                }
            }
            first = 0;
            status = api_encode_row(row, inner, depth + 1u, &sb);
        }
        if (owned != NULL) {
            csm_arg_type_release(owned);
        }
        if (status != CSM_ARG_OK) {
            api_string__sb_free(&sb);
            return status;
        }
        status = api_string__sb_append_char(&sb, ']');
    } else {
        const csm_arg_type_t *element = NULL;
        size_t count = 0;
        size_t index;
        int first = 1;
        status = api_element_of(element_type, &element);
        if (status != CSM_ARG_OK) {
            api_string__sb_free(&sb);
            return status;
        }
        if (!api_string__value_is_none(data)) {
            if (csm_arg_value_kind(data) == CSM_ARG_VALUE_ARRAY) {
                count = csm_arg_value_array_count(data);
            } else {
                count = 1;
            }
        }
        for (index = 0; index < count && status == CSM_ARG_OK; ++index) {
            const csm_arg_value_t *item;
            csm_arg_str_t text;
            if (csm_arg_value_kind(data) == CSM_ARG_VALUE_ARRAY) {
                item = csm_arg_value_array_at(data, index);
            } else {
                item = data;
            }
            api_set_empty_str(&text);
            status = api_encode_one(item, element, depth + 1u, &text);
            if (status != CSM_ARG_OK) {
                break;
            }
            if (!first) {
                status = api_string__sb_append_char(&sb, ',');
            }
            first = 0;
            if (status == CSM_ARG_OK) {
                status = api_string__sb_append_view(
                    &sb, csm_arg_str_view_of(text.data, text.len));
            }
            csm_arg_str_free(&text);
        }
        if (status == CSM_ARG_OK) {
            status = api_string__sb_append_char(&sb, ']');
        }
    }
    if (status != CSM_ARG_OK) {
        api_string__sb_free(&sb);
        return status;
    }
    return api_string__sb_take(&sb, out);
}

/* ====================================================================== */
/* Array decoding                                                         */
/* ====================================================================== */

static const csm_arg_value_t *api_prototype_at(const csm_arg_value_t *prototype,
                                               size_t index)
{
    if (prototype != NULL && csm_arg_value_kind(prototype) == CSM_ARG_VALUE_ARRAY &&
        index < csm_arg_value_array_count(prototype)) {
        return csm_arg_value_array_at(prototype, index);
    }
    return NULL;
}

typedef struct api_shape {
    int valid;
    size_t dims;
    int64_t sizes[CSM_ARG_MAX_NESTING + 1u];
} api_shape_t;

static void api_nested_shape(const csm_arg_value_t *value, api_shape_t *shape,
                             unsigned depth)
{
    size_t index;

    shape->valid = 1;
    shape->dims = 0;
    if (value == NULL || csm_arg_value_kind(value) != CSM_ARG_VALUE_ARRAY) {
        return;
    }
    if (depth > CSM_ARG_MAX_NESTING || csm_arg_value_array_count(value) == 0) {
        if (depth > CSM_ARG_MAX_NESTING) {
            shape->valid = 0;
            return;
        }
        shape->dims = 1;
        shape->sizes[0] = 0;
        return;
    }
    {
        api_shape_t inner;
        size_t count = csm_arg_value_array_count(value);
        api_nested_shape(csm_arg_value_array_at(value, 0), &inner, depth + 1u);
        if (!inner.valid) {
            shape->valid = 0;
            return;
        }
        for (index = 1; index < count; ++index) {
            api_shape_t other;
            api_nested_shape(csm_arg_value_array_at(value, index), &other, depth + 1u);
            if (!other.valid || other.dims != inner.dims) {
                shape->valid = 0;
                return;
            }
            {
                size_t k;
                for (k = 0; k < inner.dims; ++k) {
                    if (other.sizes[k] != inner.sizes[k]) {
                        shape->valid = 0;
                        return;
                    }
                }
            }
        }
        shape->dims = inner.dims + 1u;
        shape->sizes[0] = (int64_t)count;
        for (index = 0; index < inner.dims; ++index) {
            shape->sizes[index + 1u] = inner.sizes[index];
        }
    }
}

static csm_arg_status_t api_check_decoded_shape(const csm_arg_value_t *value,
                                                unsigned expected_ndims)
{
    api_shape_t shape;
    api_nested_shape(value, &shape, 0);
    if (!shape.valid) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组文本不是矩形，无法表示 %u 维数组",
                             expected_ndims);
    }
    if (shape.dims != (size_t)expected_ndims) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                             "数组文本的嵌套层数为 %u，与声明的 %u 维不符",
                             (unsigned)shape.dims, expected_ndims);
    }
    return CSM_ARG_OK;
}

csm_arg_status_t api_string__array_decode(csm_arg_str_view_t string,
                                          const csm_arg_type_t *element_type,
                                          const csm_arg_value_t *prototype, unsigned depth,
                                          csm_arg_value_t **out)
{
    csm_arg_str_view_t body;
    csm_arg_status_t status;
    csm_arg_value_t *result = NULL;

    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "数据输出为空指针");
    }
    *out = NULL;
    if (depth > CSM_ARG_MAX_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型嵌套层数超出上限");
    }
    body = csm_arg__trim(string.data != NULL ? string : csm_arg_str_view_of("", 0));
    if (body.len == 0) {
        if (api_string__value_is_none(prototype)) {
            return api_new_array_value(out);
        }
        result = csm_arg_value_copy(prototype);
        if (result == NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
        }
        *out = result;
        return CSM_ARG_OK;
    }
    status = api_check_dims(element_type);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (body.len >= 2 && body.data[0] == '[' && body.data[body.len - 1] == ']') {
        body = csm_arg__trim(csm_arg_str_view_of(body.data + 1, body.len - 2u));
    }
    if (body.len == 0) {
        return api_new_array_value(out);
    }
    if (api_string__type_is_array(element_type)) {
        csm_arg_str_view_t *rows = NULL;
        size_t row_count = 0;
        csm_arg_type_t *owned_row_type = NULL;
        const csm_arg_type_t *row_type = NULL;
        size_t index;
        unsigned expected_ndims = (unsigned)csm_arg_type_ndims(element_type) + 1u;
        status = api_split_top(body, ';', &rows, &row_count);
        if (status != CSM_ARG_OK) {
            return status;
        }
        status = api_row_type(element_type, &row_type, &owned_row_type);
        if (status != CSM_ARG_OK) {
            free(rows);
            return status;
        }
        status = api_new_array_value(&result);
        for (index = 0; index < row_count && status == CSM_ARG_OK; ++index) {
            csm_arg_value_t *row_value = NULL;
            status = api_string__array_decode(rows[index], row_type,
                                              api_prototype_at(prototype, index), depth + 1u,
                                              &row_value);
            if (status != CSM_ARG_OK) {
                break;
            }
            status = csm_arg_value_array_append(result, row_value);
            csm_arg_value_release(row_value);
        }
        if (owned_row_type != NULL) {
            csm_arg_type_release(owned_row_type);
        }
        free(rows);
        if (status != CSM_ARG_OK) {
            csm_arg_value_release(result);
            return status;
        }
        status = api_check_decoded_shape(result, expected_ndims);
        if (status != CSM_ARG_OK) {
            csm_arg_value_release(result);
            return status;
        }
        *out = result;
        return CSM_ARG_OK;
    }
    {
        csm_arg_str_view_t *semicolon_parts = NULL;
        size_t semicolon_count = 0;
        csm_arg_str_view_t *parts = NULL;
        size_t part_count = 0;
        size_t index;
        size_t kept = 0;
        status = api_split_top(body, ';', &semicolon_parts, &semicolon_count);
        if (status != CSM_ARG_OK) {
            return status;
        }
        if (semicolon_count > 1) {
            free(semicolon_parts);
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "一维数组不接受行分隔符 ';'");
        }
        free(semicolon_parts);
        status = api_split_top(body, ',', &parts, &part_count);
        if (status != CSM_ARG_OK) {
            return status;
        }
        status = api_new_array_value(&result);
        for (index = 0; index < part_count && status == CSM_ARG_OK; ++index) {
            csm_arg_str_view_t part = parts[index];
            csm_arg_value_t *value = NULL;
            if (csm_arg__trim(part).len == 0) {
                continue;
            }
            status = api_string__api_string_to_data(part, element_type,
                                                    api_prototype_at(prototype, kept),
                                                    depth + 1u, &value);
            if (status != CSM_ARG_OK) {
                break;
            }
            ++kept;
            status = csm_arg_value_array_append(result, value);
            csm_arg_value_release(value);
        }
        free(parts);
        if (status != CSM_ARG_OK) {
            csm_arg_value_release(result);
            return status;
        }
        *out = result;
        return CSM_ARG_OK;
    }
}

/* ====================================================================== */
/* Waveform                                                               */
/* ====================================================================== */

static csm_arg_status_t api_waveform_cluster_type(const csm_arg_type_t *waveform_type,
                                                   int with_attributes,
                                                   csm_arg_type_t **out)
{
    csm_arg_type_t *t_t0 = NULL;
    csm_arg_type_t *t_dt = NULL;
    csm_arg_type_t *t_owned_element = NULL;
    csm_arg_type_t *t_y = NULL;
    csm_arg_type_t *t_error = NULL;
    csm_arg_type_t *t_attributes = NULL;
    csm_arg_type_t *cluster = NULL;
    const csm_arg_type_t *element = csm_arg_type_element(waveform_type);
    csm_arg_field_t fields[5];
    csm_arg_status_t status = CSM_ARG_OK;

    t_t0 = csm_arg_type_timestamp();
    t_dt = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
    if (element == NULL) {
        t_owned_element = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
        element = t_owned_element;
    }
    if (t_t0 == NULL || t_dt == NULL || element == NULL ||
        (t_y = csm_arg_type_array(element, 1)) == NULL ||
        (t_error = csm_arg_type_error_cluster()) == NULL ||
        (with_attributes && (t_attributes = csm_arg_type_variant()) == NULL)) {
        status = csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
        goto done;
    }
    fields[0].name = csm_arg_str_view_cstr("t0");
    fields[0].type = t_t0;
    fields[1].name = csm_arg_str_view_cstr("dt");
    fields[1].type = t_dt;
    fields[2].name = csm_arg_str_view_cstr("Y");
    fields[2].type = t_y;
    fields[3].name = csm_arg_str_view_cstr("error");
    fields[3].type = t_error;
    if (with_attributes) {
        fields[4].name = csm_arg_str_view_cstr("attributes");
        fields[4].type = t_attributes;
    }
    cluster = csm_arg_type_cluster(fields, with_attributes ? 5u : 4u);
    if (cluster == NULL) {
        status = csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
done:
    if (t_t0 != NULL) {
        csm_arg_type_release(t_t0);
    }
    if (t_dt != NULL) {
        csm_arg_type_release(t_dt);
    }
    if (t_owned_element != NULL) {
        csm_arg_type_release(t_owned_element);
    }
    if (t_y != NULL) {
        csm_arg_type_release(t_y);
    }
    if (t_error != NULL) {
        csm_arg_type_release(t_error);
    }
    if (t_attributes != NULL) {
        csm_arg_type_release(t_attributes);
    }
    *out = cluster;
    return status;
}

static csm_arg_status_t api_cluster_append_own(csm_arg_value_t *cluster, const char *name,
                                               csm_arg_value_t *value)
{
    csm_arg_status_t status;
    if (value == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    status = csm_arg_value_cluster_append(cluster, csm_arg_str_view_cstr(name), value);
    csm_arg_value_release(value);
    return status;
}

static csm_arg_status_t api_waveform_value_to_cluster(const csm_arg_waveform_t *waveform,
                                                       int with_attributes,
                                                       csm_arg_value_t **out)
{
    csm_arg_value_t *cluster;
    csm_arg_value_t *samples;
    csm_arg_status_t status;

    *out = NULL;
    cluster = csm_arg_value_cluster();
    if (cluster == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    status = api_cluster_append_own(
        cluster, "t0", csm_arg_value_timestamp(waveform->t0.seconds, waveform->t0.fraction));
    if (status == CSM_ARG_OK) {
        status = api_cluster_append_own(cluster, "dt", csm_arg_value_float(waveform->dt));
    }
    if (status == CSM_ARG_OK) {
        samples = waveform->samples != NULL ? csm_arg_value_retain(waveform->samples)
                                             : csm_arg_value_array();
        status = api_cluster_append_own(cluster, "Y", samples);
    }
    if (status == CSM_ARG_OK) {
        csm_arg_str_view_t source =
            csm_arg_str_view_of(waveform->error.source.data != NULL ? waveform->error.source.data
                                                                    : "",
                                waveform->error.source.len);
        status = api_cluster_append_own(
            cluster, "error",
            csm_arg_value_error(waveform->error.status, waveform->error.code, source));
    }
    if (status == CSM_ARG_OK && with_attributes) {
        const uint8_t *data = waveform->attributes.data;
        size_t len = waveform->attributes.len;
        static const uint8_t dummy = 0;
        if (data == NULL && len == 0) {
            data = &dummy;
        }
        status = api_cluster_append_own(cluster, "attributes",
                                        csm_arg_value_bytes(data, len));
    }
    if (status != CSM_ARG_OK) {
        csm_arg_value_release(cluster);
        return status;
    }
    *out = cluster;
    return CSM_ARG_OK;
}

csm_arg_status_t api_string__waveform_encode(const csm_arg_value_t *data,
                                             const csm_arg_type_t *waveform_type, unsigned depth,
                                             csm_arg_str_t *out)
{
    csm_arg_type_t *cluster_type = NULL;
    csm_arg_status_t status;

    api_set_empty_str(out);
    if (depth > CSM_ARG_MAX_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型嵌套层数超出上限");
    }
    status = api_waveform_cluster_type(waveform_type, 0, &cluster_type);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (data != NULL && csm_arg_value_kind(data) == CSM_ARG_VALUE_WAVEFORM) {
        const csm_arg_waveform_t *waveform = csm_arg_value_waveform_get(data);
        csm_arg_value_t *cluster = NULL;
        if (waveform == NULL) {
            csm_arg_type_release(cluster_type);
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形值无效");
        }
        status = api_waveform_value_to_cluster(waveform, 0, &cluster);
        if (status == CSM_ARG_OK) {
            status = api_string__cluster_encode(cluster, cluster_type, depth + 1u, out);
            csm_arg_value_release(cluster);
        }
    } else {
        status = api_string__cluster_encode(data, cluster_type, depth + 1u, out);
    }
    csm_arg_type_release(cluster_type);
    return status;
}

static csm_arg_status_t api_waveform_from_cluster(const csm_arg_value_t *cluster,
                                                  csm_arg_value_t **out)
{
    const csm_arg_value_t *field = NULL;
    int found = 0;
    csm_arg_timestamp_t t0;
    double dt = 0.0;
    csm_arg_value_t *samples = NULL;
    int status_flag = 0;
    int32_t code = 0;
    csm_arg_str_view_t source = csm_arg_str_view_of("", 0);
    csm_arg_bytes_view_t attributes = csm_arg_empty_variant_blob();
    csm_arg_status_t status;

    *out = NULL;
    t0.seconds = 0;
    t0.fraction = 0;
    status = api_cluster_get_field(cluster, 0, csm_arg_str_view_cstr("t0"), &field, &found);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (found && !api_string__value_is_none(field)) {
        status = api_string__timestamp_from_value(field, &t0);
        if (status != CSM_ARG_OK) {
            return status;
        }
    }
    status = api_cluster_get_field(cluster, 1, csm_arg_str_view_cstr("dt"), &field, &found);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (found && !api_string__value_is_none(field)) {
        status = csm_arg__value_to_double(field, 1, &dt);
        if (status != CSM_ARG_OK) {
            return status;
        }
    }
    status = api_cluster_get_field(cluster, 2, csm_arg_str_view_cstr("Y"), &field, &found);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (found && !api_string__value_is_none(field)) {
        if (csm_arg_value_kind(field) != CSM_ARG_VALUE_ARRAY) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形 Y 需要数组值");
        }
        samples = csm_arg_value_retain(field);
        if (samples == NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
        }
    }
    if (samples == NULL) {
        status = api_new_array_value(&samples);
        if (status != CSM_ARG_OK) {
            return status;
        }
    }
    status = api_cluster_get_field(cluster, 3, csm_arg_str_view_cstr("error"), &field, &found);
    if (status != CSM_ARG_OK) {
        csm_arg_value_release(samples);
        return status;
    }
    if (found && !api_string__value_is_none(field)) {
        const csm_arg_value_t *sub = NULL;
        int sub_found = 0;
        status = api_cluster_get_field(field, 0, csm_arg_str_view_cstr("status"), &sub,
                                       &sub_found);
        if (status == CSM_ARG_OK && sub_found && !api_string__value_is_none(sub)) {
            status_flag = csm_arg__value_truthy(sub) ? 1 : 0;
        }
        if (status == CSM_ARG_OK) {
            status = api_cluster_get_field(field, 1, csm_arg_str_view_cstr("code"), &sub,
                                           &sub_found);
        }
        if (status == CSM_ARG_OK && sub_found && !api_string__value_is_none(sub)) {
            int64_t number = 0;
            status = csm_arg__value_to_i64(sub, &number);
            if (status == CSM_ARG_OK) {
                if (number < (int64_t)INT32_MIN || number > (int64_t)INT32_MAX) {
                    status = csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                           "波形 error.code 超出 I32 范围");
                } else {
                    code = (int32_t)number;
                }
            }
        }
        if (status == CSM_ARG_OK) {
            status = api_cluster_get_field(field, 2, csm_arg_str_view_cstr("source"), &sub,
                                           &sub_found);
        }
        if (status == CSM_ARG_OK && sub_found && !api_string__value_is_none(sub)) {
            if (csm_arg_value_kind(sub) != CSM_ARG_VALUE_STRING) {
                status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形 error.source 需要字符串");
            } else {
                source = csm_arg_value_string_get(sub);
            }
        }
        if (status != CSM_ARG_OK) {
            csm_arg_value_release(samples);
            return status;
        }
    }
    status = api_cluster_get_field(cluster, 4, csm_arg_str_view_cstr("attributes"), &field,
                                   &found);
    if (status != CSM_ARG_OK) {
        csm_arg_value_release(samples);
        return status;
    }
    if (found && !api_string__value_is_none(field)) {
        if (csm_arg_value_kind(field) != CSM_ARG_VALUE_BYTES) {
            csm_arg_value_release(samples);
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形 attributes 需要字节串");
        }
        attributes = csm_arg_value_bytes_get(field);
    }
    {
        csm_arg_value_t *result = csm_arg_value_waveform(&t0, dt, samples, status_flag, code,
                                                         source, attributes.data,
                                                         attributes.len);
        csm_arg_value_release(samples);
        if (result == NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
        }
        *out = result;
        return CSM_ARG_OK;
    }
}

csm_arg_status_t api_string__waveform_decode(csm_arg_str_view_t string,
                                             const csm_arg_type_t *waveform_type,
                                             const csm_arg_value_t *prototype, unsigned depth,
                                             csm_arg_value_t **out)
{
    csm_arg_type_t *cluster_type = NULL;
    csm_arg_value_t *prototype_cluster = NULL;
    const csm_arg_value_t *cluster_prototype = prototype;
    csm_arg_value_t *result = NULL;
    csm_arg_status_t status;
    csm_arg_str_view_t body;

    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "数据输出为空指针");
    }
    *out = NULL;
    if (depth > CSM_ARG_MAX_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型嵌套层数超出上限");
    }
    body = csm_arg__trim(string.data != NULL ? string : csm_arg_str_view_of("", 0));
    if (prototype != NULL && csm_arg_value_kind(prototype) == CSM_ARG_VALUE_WAVEFORM &&
        body.len == 0) {
        result = csm_arg_value_copy(prototype);
        if (result == NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
        }
        *out = result;
        return CSM_ARG_OK;
    }
    status = api_waveform_cluster_type(waveform_type, 1, &cluster_type);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (prototype != NULL && csm_arg_value_kind(prototype) == CSM_ARG_VALUE_WAVEFORM) {
        const csm_arg_waveform_t *waveform = csm_arg_value_waveform_get(prototype);
        if (waveform == NULL) {
            csm_arg_type_release(cluster_type);
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形原型无效");
        }
        status = api_waveform_value_to_cluster(waveform, 1, &prototype_cluster);
        if (status != CSM_ARG_OK) {
            csm_arg_type_release(cluster_type);
            return status;
        }
        cluster_prototype = prototype_cluster;
    }
    status = api_string__cluster_decode(string, cluster_type, cluster_prototype, depth + 1u,
                                        &result);
    if (prototype_cluster != NULL) {
        csm_arg_value_release(prototype_cluster);
    }
    csm_arg_type_release(cluster_type);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (csm_arg_value_kind(result) != CSM_ARG_VALUE_CLUSTER) {
        *out = result;
        return CSM_ARG_OK;
    }
    status = api_waveform_from_cluster(result, out);
    csm_arg_value_release(result);
    return status;
}

#ifdef __cplusplus
}
#endif
