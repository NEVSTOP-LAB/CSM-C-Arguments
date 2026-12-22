#include "core_internal.h"

#include <stdio.h>

/* ---------------------------------------------------------------------------
 * 内部辅助
 * ------------------------------------------------------------------------- */

static csm_arg_status_t copy_view_bytes(csm_arg_str_view_t text, char **out, size_t *len_out)
{
    char *copy;
    if (text.data == NULL && text.len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串视图无效");
    }
    if (text.len == SIZE_MAX) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    copy = (char *)csm_arg__malloc(text.len + 1u);
    if (copy == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    if (text.len != 0) {
        memcpy(copy, text.data, text.len);
    }
    copy[text.len] = '\0';
    *out = copy;
    if (len_out != NULL) {
        *len_out = text.len;
    }
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__type_set_typedef(csm_arg_type_t *type, csm_arg_str_view_t name,
                                           uint32_t id0, uint32_t id1)
{
    csm_arg_status_t status;
    char *copy = NULL;
    size_t copy_len = 0u;

    if (type == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "类型为空指针");
    }
    if (type->type_code != CSM_ARG_TYPE_CLUSTER) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "typedef 元数据只能附着在簇类型上");
    }
    status = copy_view_bytes(name, &copy, &copy_len);
    if (status != CSM_ARG_OK) {
        return status;
    }
    free(type->typedef_name);
    type->typedef_name = copy;
    type->typedef_name_len = copy_len;
    type->typedef_id0 = id0;
    type->typedef_id1 = id1;
    type->has_typedef = 1u;
    return CSM_ARG_OK;
}

void csm_arg__type_move_typedef(csm_arg_type_t *dst, csm_arg_type_t *src)
{
    if (dst == NULL || src == NULL || !src->has_typedef) {
        return;
    }
    free(dst->typedef_name);
    dst->typedef_name = src->typedef_name;
    dst->typedef_name_len = src->typedef_name_len;
    dst->typedef_id0 = src->typedef_id0;
    dst->typedef_id1 = src->typedef_id1;
    dst->has_typedef = 1u;
    src->typedef_name = NULL;
    src->typedef_name_len = 0u;
    src->has_typedef = 0u;
}

static int is_enum_code(uint8_t type_code)
{
    return type_code == CSM_ARG_TYPE_ENUM_U8 || type_code == CSM_ARG_TYPE_ENUM_U16 ||
           type_code == CSM_ARG_TYPE_ENUM_U32 || type_code == CSM_ARG_TYPE_ENUM_U64;
}

static int is_valid_numeric_code(uint8_t type_code)
{
    if (type_code >= CSM_ARG_TYPE_I8 && type_code <= CSM_ARG_TYPE_CXT) {
        return 1;
    }
    if (type_code >= 0x19u && type_code <= 0x1Eu) {
        return 1; /* 带物理单位的数值类型：占位，编解码会拒绝 */
    }
    return type_code == CSM_ARG_TYPE_BOOLEAN || type_code == CSM_ARG_TYPE_REFNUM;
}

/* ---------------------------------------------------------------------------
 * 内部构造
 * ------------------------------------------------------------------------- */

csm_arg_status_t csm_arg__type_new_simple(uint8_t type_code, uint16_t sub_type,
                                          csm_arg_type_t **out)
{
    csm_arg_type_t *type;
    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "类型输出为空指针");
    }
    *out = NULL;
    type = (csm_arg_type_t *)csm_arg__calloc(1u, sizeof(*type));
    if (type == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    type->type_code = type_code;
    type->sub_type = sub_type;
    type->refcount = 1u;
    *out = type;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__type_new_numeric(uint8_t type_code, csm_arg_type_t **out)
{
    if (!is_valid_numeric_code(type_code)) {
        if (out != NULL) {
            *out = NULL;
        }
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT,
                             "类型码 0x%02X 不是可构造的定长数值类型", (unsigned)type_code);
    }
    return csm_arg__type_new_simple(type_code, 0u, out);
}

csm_arg_status_t csm_arg__type_new_array(const csm_arg_type_t *element, uint16_t ndims,
                                         csm_arg_type_t **out)
{
    csm_arg_status_t status;
    csm_arg_type_t *type = NULL;
    if (element == NULL) {
        if (out != NULL) {
            *out = NULL;
        }
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "数组元素类型为空指针");
    }
    status = csm_arg__type_new_simple(CSM_ARG_TYPE_ARRAY, 0u, &type);
    if (status != CSM_ARG_OK) {
        return status;
    }
    type->ndims = ndims;
    type->element = csm_arg_type_retain(element);
    *out = type;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__type_new_cluster(const csm_arg_field_t *fields, size_t count,
                                           csm_arg_type_t **out)
{
    csm_arg_status_t status;
    csm_arg_type_t *type = NULL;
    size_t index;

    if (count > 65535u) {
        if (out != NULL) {
            *out = NULL;
        }
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "簇字段数 %zu 超过 65535", count);
    }
    if (count != 0 && fields == NULL) {
        if (out != NULL) {
            *out = NULL;
        }
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "簇字段数组为空指针");
    }
    status = csm_arg__type_new_simple(CSM_ARG_TYPE_CLUSTER, 0u, &type);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (count != 0) {
        type->fields = (csm_arg_type_field_t *)csm_arg__calloc(count, sizeof(*type->fields));
        if (type->fields == NULL) {
            csm_arg_type_release(type);
            return CSM_ARG_ERROR_NO_MEMORY;
        }
        for (index = 0; index < count; ++index) {
            if (fields[index].type == NULL) {
                csm_arg_type_release(type);
                return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "簇字段类型为空指针");
            }
            status = copy_view_bytes(fields[index].name, &type->fields[index].name,
                                     &type->fields[index].name_len);
            if (status != CSM_ARG_OK) {
                csm_arg_type_release(type);
                return status;
            }
            type->fields[index].type = csm_arg_type_retain(fields[index].type);
            type->field_count = index + 1u;
        }
    }
    *out = type;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__type_new_enum(uint8_t type_code, const csm_arg_str_view_t *items,
                                        size_t count, csm_arg_type_t **out)
{
    csm_arg_status_t status;
    csm_arg_type_t *type = NULL;
    size_t index;

    if (!is_enum_code(type_code)) {
        if (out != NULL) {
            *out = NULL;
        }
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT,
                             "类型码 0x%02X 不是枚举类型码", (unsigned)type_code);
    }
    if (count > 65535u) {
        if (out != NULL) {
            *out = NULL;
        }
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "枚举项数 %zu 超过 65535", count);
    }
    if (count != 0 && items == NULL) {
        if (out != NULL) {
            *out = NULL;
        }
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "枚举项数组为空指针");
    }
    status = csm_arg__type_new_simple(type_code, 0u, &type);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (count != 0) {
        type->items = (csm_arg_str_t *)csm_arg__calloc(count, sizeof(*type->items));
        if (type->items == NULL) {
            csm_arg_type_release(type);
            return CSM_ARG_ERROR_NO_MEMORY;
        }
        for (index = 0; index < count; ++index) {
            status = copy_view_bytes(items[index], &type->items[index].data,
                                     &type->items[index].len);
            if (status != CSM_ARG_OK) {
                csm_arg_type_release(type);
                return status;
            }
            type->item_count = index + 1u;
        }
    }
    *out = type;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__type_new_waveform(const csm_arg_type_t *element,
                                            csm_arg_type_t **out)
{
    csm_arg_status_t status;
    csm_arg_type_t *type = NULL;
    csm_arg_type_t *default_element = NULL;

    status = csm_arg__type_new_simple(CSM_ARG_TYPE_WAVEFORM, CSM_ARG_SUBTYPE_WAVEFORM, &type);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (element == NULL) {
        status = csm_arg__type_new_numeric(CSM_ARG_TYPE_DBL, &default_element);
        if (status != CSM_ARG_OK) {
            csm_arg_type_release(type);
            return status;
        }
        type->element = default_element;
    } else {
        type->element = csm_arg_type_retain(element);
    }
    *out = type;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__type_new_named(const csm_arg_type_t *type, csm_arg_str_view_t name,
                                         csm_arg_type_t **out)
{
    csm_arg_status_t status;
    csm_arg_type_t *result = NULL;
    size_t index;

    if (type == NULL) {
        if (out != NULL) {
            *out = NULL;
        }
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "类型为空指针");
    }
    if (name.data == NULL && name.len != 0) {
        if (out != NULL) {
            *out = NULL;
        }
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "类型名字符串视图无效");
    }
    status = csm_arg__type_new_simple(type->type_code, type->sub_type, &result);
    if (status != CSM_ARG_OK) {
        return status;
    }
    result->ndims = type->ndims;
    result->has_name = 1u;
    status = copy_view_bytes(name, &result->name, &result->name_len);
    if (status != CSM_ARG_OK) {
        csm_arg_type_release(result);
        return status;
    }
    if (type->element != NULL) {
        result->element = csm_arg_type_retain(type->element);
    }
    if (type->field_count != 0) {
        result->fields = (csm_arg_type_field_t *)csm_arg__calloc(type->field_count,
                                                                 sizeof(*result->fields));
        if (result->fields == NULL) {
            csm_arg_type_release(result);
            return CSM_ARG_ERROR_NO_MEMORY;
        }
        for (index = 0; index < type->field_count; ++index) {
            status = copy_view_bytes(
                csm_arg_str_view_of(type->fields[index].name, type->fields[index].name_len),
                &result->fields[index].name, &result->fields[index].name_len);
            if (status != CSM_ARG_OK) {
                csm_arg_type_release(result);
                return status;
            }
            result->fields[index].type = csm_arg_type_retain(type->fields[index].type);
            result->field_count = index + 1u;
        }
    }
    if (type->item_count != 0) {
        result->items = (csm_arg_str_t *)csm_arg__calloc(type->item_count, sizeof(*result->items));
        if (result->items == NULL) {
            csm_arg_type_release(result);
            return CSM_ARG_ERROR_NO_MEMORY;
        }
        for (index = 0; index < type->item_count; ++index) {
            status = copy_view_bytes(
                csm_arg_str_view_of(type->items[index].data, type->items[index].len),
                &result->items[index].data, &result->items[index].len);
            if (status != CSM_ARG_OK) {
                csm_arg_type_release(result);
                return status;
            }
            result->item_count = index + 1u;
        }
    }
    if (type->has_typedef) {
        status = csm_arg__type_set_typedef(
            result, csm_arg_str_view_of(type->typedef_name, type->typedef_name_len),
            type->typedef_id0, type->typedef_id1);
        if (status != CSM_ARG_OK) {
            csm_arg_type_release(result);
            return status;
        }
    }
    *out = result;
    return CSM_ARG_OK;
}

/* ---------------------------------------------------------------------------
 * 公共构造
 * ------------------------------------------------------------------------- */

csm_arg_type_t *csm_arg_type_null(void)
{
    csm_arg_type_t *type = NULL;
    (void)csm_arg__type_new_simple(CSM_ARG_TYPE_NULL, 0u, &type);
    return type;
}

csm_arg_type_t *csm_arg_type_numeric(uint8_t type_code)
{
    csm_arg_type_t *type = NULL;
    (void)csm_arg__type_new_numeric(type_code, &type);
    return type;
}

csm_arg_type_t *csm_arg_type_boolean(void)
{
    csm_arg_type_t *type = NULL;
    (void)csm_arg__type_new_simple(CSM_ARG_TYPE_BOOLEAN, 0u, &type);
    return type;
}

csm_arg_type_t *csm_arg_type_string(void)
{
    csm_arg_type_t *type = NULL;
    (void)csm_arg__type_new_simple(CSM_ARG_TYPE_STRING, 0u, &type);
    return type;
}

csm_arg_type_t *csm_arg_type_path(void)
{
    csm_arg_type_t *type = NULL;
    (void)csm_arg__type_new_simple(CSM_ARG_TYPE_PATH, 0u, &type);
    return type;
}

csm_arg_type_t *csm_arg_type_picture(void)
{
    csm_arg_type_t *type = NULL;
    (void)csm_arg__type_new_simple(CSM_ARG_TYPE_PICTURE, 0u, &type);
    return type;
}

csm_arg_type_t *csm_arg_type_refnum(void)
{
    csm_arg_type_t *type = NULL;
    (void)csm_arg__type_new_simple(CSM_ARG_TYPE_REFNUM, 0u, &type);
    return type;
}

csm_arg_type_t *csm_arg_type_variant(void)
{
    csm_arg_type_t *type = NULL;
    (void)csm_arg__type_new_simple(CSM_ARG_TYPE_VARIANT, 0u, &type);
    return type;
}

csm_arg_type_t *csm_arg_type_timestamp(void)
{
    csm_arg_type_t *type = NULL;
    (void)csm_arg__type_new_simple(CSM_ARG_TYPE_WAVEFORM, CSM_ARG_SUBTYPE_TIMESTAMP, &type);
    return type;
}

csm_arg_type_t *csm_arg_type_error_cluster(void)
{
    csm_arg_type_t *status_type = NULL;
    csm_arg_type_t *code_type = NULL;
    csm_arg_type_t *source_type = NULL;
    csm_arg_type_t *result = NULL;
    csm_arg_field_t fields[3];

    if (csm_arg__type_new_simple(CSM_ARG_TYPE_BOOLEAN, 0u, &status_type) != CSM_ARG_OK ||
        csm_arg__type_new_numeric(CSM_ARG_TYPE_I32, &code_type) != CSM_ARG_OK ||
        csm_arg__type_new_simple(CSM_ARG_TYPE_STRING, 0u, &source_type) != CSM_ARG_OK) {
        csm_arg_type_release(status_type);
        csm_arg_type_release(code_type);
        csm_arg_type_release(source_type);
        return NULL;
    }
    fields[0].name = csm_arg_str_view_of("status", 6u);
    fields[0].type = status_type;
    fields[1].name = csm_arg_str_view_of("code", 4u);
    fields[1].type = code_type;
    fields[2].name = csm_arg_str_view_of("source", 6u);
    fields[2].type = source_type;
    (void)csm_arg__type_new_cluster(fields, 3u, &result);
    csm_arg_type_release(status_type);
    csm_arg_type_release(code_type);
    csm_arg_type_release(source_type);
    return result;
}

csm_arg_type_t *csm_arg_type_array(const csm_arg_type_t *element, uint16_t ndims)
{
    csm_arg_type_t *type = NULL;
    if (element == NULL) {
        (void)csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "数组元素类型为空指针");
        return NULL;
    }
    if (ndims < 1u) {
        (void)csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "数组维数至少为 1");
        return NULL;
    }
    (void)csm_arg__type_new_array(element, ndims, &type);
    return type;
}

csm_arg_type_t *csm_arg_type_cluster(const csm_arg_field_t *fields, size_t field_count)
{
    csm_arg_type_t *type = NULL;
    (void)csm_arg__type_new_cluster(fields, field_count, &type);
    return type;
}

csm_arg_type_t *csm_arg_type_enum(uint8_t type_code, const csm_arg_str_view_t *items,
                                  size_t item_count)
{
    csm_arg_type_t *type = NULL;
    (void)csm_arg__type_new_enum(type_code, items, item_count, &type);
    return type;
}

csm_arg_type_t *csm_arg_type_waveform(const csm_arg_type_t *element)
{
    csm_arg_type_t *type = NULL;
    (void)csm_arg__type_new_waveform(element, &type);
    return type;
}

csm_arg_type_t *csm_arg_type_named(const csm_arg_type_t *type, csm_arg_str_view_t name)
{
    csm_arg_type_t *result = NULL;
    (void)csm_arg__type_new_named(type, name, &result);
    return result;
}

csm_arg_type_t *csm_arg_type_copy(const csm_arg_type_t *type)
{
    return csm_arg_type_retain(type);
}

csm_arg_type_t *csm_arg_type_retain(const csm_arg_type_t *type)
{
    csm_arg_type_t *mutable_type;
    if (type == NULL) {
        return NULL;
    }
    mutable_type = (csm_arg_type_t *)type;
    (void)csm_arg__refcount_inc(&mutable_type->refcount);
    return mutable_type;
}

void csm_arg_type_release(csm_arg_type_t *type)
{
    size_t index;
    if (type == NULL) {
        return;
    }
    if (csm_arg__refcount_dec(&type->refcount) != 0u) {
        return;
    }
    free(type->typedef_name);
    free(type->name);
    csm_arg_type_release(type->element);
    for (index = 0; index < type->field_count; ++index) {
        free(type->fields[index].name);
        csm_arg_type_release(type->fields[index].type);
    }
    free(type->fields);
    for (index = 0; index < type->item_count; ++index) {
        csm_arg_str_free(&type->items[index]);
    }
    free(type->items);
    free(type);
}

/* ---------------------------------------------------------------------------
 * 访问器
 * ------------------------------------------------------------------------- */

uint8_t csm_arg_type_code(const csm_arg_type_t *type)
{
    return type != NULL ? type->type_code : 0u;
}

uint16_t csm_arg_type_subtype(const csm_arg_type_t *type)
{
    return type != NULL ? type->sub_type : 0u;
}

csm_arg_str_view_t csm_arg_type_name(const csm_arg_type_t *type)
{
    csm_arg_str_view_t view;
    if (type == NULL || !type->has_name) {
        view.data = NULL;
        view.len = 0;
        return view;
    }
    view.data = type->name;
    view.len = type->name_len;
    return view;
}

const csm_arg_type_t *csm_arg_type_element(const csm_arg_type_t *type)
{
    return type != NULL ? type->element : NULL;
}

uint16_t csm_arg_type_ndims(const csm_arg_type_t *type)
{
    return type != NULL ? type->ndims : 0u;
}

size_t csm_arg_type_field_count(const csm_arg_type_t *type)
{
    if (type == NULL || type->type_code != CSM_ARG_TYPE_CLUSTER) {
        return 0u;
    }
    return type->field_count;
}

csm_arg_str_view_t csm_arg_type_field_name(const csm_arg_type_t *type, size_t index)
{
    csm_arg_str_view_t view;
    if (type == NULL || type->type_code != CSM_ARG_TYPE_CLUSTER || index >= type->field_count) {
        view.data = NULL;
        view.len = 0;
        return view;
    }
    view.data = type->fields[index].name;
    view.len = type->fields[index].name_len;
    return view;
}

const csm_arg_type_t *csm_arg_type_field_type(const csm_arg_type_t *type, size_t index)
{
    if (type == NULL || type->type_code != CSM_ARG_TYPE_CLUSTER || index >= type->field_count) {
        return NULL;
    }
    return type->fields[index].type;
}

size_t csm_arg_type_enum_item_count(const csm_arg_type_t *type)
{
    if (type == NULL || !is_enum_code(type->type_code)) {
        return 0u;
    }
    return type->item_count;
}

csm_arg_str_view_t csm_arg_type_enum_item(const csm_arg_type_t *type, size_t index)
{
    csm_arg_str_view_t view;
    if (type == NULL || !is_enum_code(type->type_code) || index >= type->item_count) {
        view.data = NULL;
        view.len = 0;
        return view;
    }
    view.data = type->items[index].data;
    view.len = type->items[index].len;
    return view;
}

/* ---------------------------------------------------------------------------
 * 深比较
 * ------------------------------------------------------------------------- */

static int bytes_equal(const char *left, size_t left_len, const char *right, size_t right_len)
{
    if (left_len != right_len) {
        return 0;
    }
    if (left_len == 0) {
        return 1;
    }
    return memcmp(left, right, left_len) == 0;
}

static int type_equal_internal(const csm_arg_type_t *left, const csm_arg_type_t *right)
{
    size_t index;
    if (left == right) {
        return 1;
    }
    if (left == NULL || right == NULL) {
        return 0;
    }
    if (left->type_code != right->type_code || left->sub_type != right->sub_type) {
        return 0;
    }
    if (left->has_name != right->has_name) {
        return 0;
    }
    if (left->has_name &&
        !bytes_equal(left->name, left->name_len, right->name, right->name_len)) {
        return 0;
    }
    if (left->type_code == CSM_ARG_TYPE_ARRAY) {
        if (left->ndims != right->ndims) {
            return 0;
        }
        return type_equal_internal(left->element, right->element);
    }
    if (left->type_code == CSM_ARG_TYPE_CLUSTER) {
        if (left->field_count != right->field_count) {
            return 0;
        }
        for (index = 0; index < left->field_count; ++index) {
            if (!bytes_equal(left->fields[index].name, left->fields[index].name_len,
                             right->fields[index].name, right->fields[index].name_len)) {
                return 0;
            }
            if (!type_equal_internal(left->fields[index].type, right->fields[index].type)) {
                return 0;
            }
        }
        return 1;
    }
    if (is_enum_code(left->type_code)) {
        if (left->item_count != right->item_count) {
            return 0;
        }
        for (index = 0; index < left->item_count; ++index) {
            if (!bytes_equal(left->items[index].data, left->items[index].len,
                             right->items[index].data, right->items[index].len)) {
                return 0;
            }
        }
        return 1;
    }
    if (left->type_code == CSM_ARG_TYPE_WAVEFORM &&
        left->sub_type == CSM_ARG_SUBTYPE_WAVEFORM) {
        return type_equal_internal(left->element, right->element);
    }
    return 1;
}

int csm_arg_type_equal(const csm_arg_type_t *left, const csm_arg_type_t *right)
{
    if (left == right) {
        return 1;
    }
    return type_equal_internal(left, right);
}

/* ---------------------------------------------------------------------------
 * 数组形状校验
 * ------------------------------------------------------------------------- */

static int value_is_none(const csm_arg_value_t *value)
{
    return value == NULL || csm_arg_value_kind(value) == CSM_ARG_VALUE_NULL;
}

static csm_arg_status_t check_shape_rec(const csm_arg_value_t *value, uint16_t ndims, int top,
                                        unsigned depth, int64_t *shape)
{
    csm_arg_status_t status;
    size_t count;
    size_t index;
    int64_t *first = NULL;
    int64_t *current = NULL;

    if (depth > CSM_ARG_MAX_INTERNAL_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组值的嵌套层数超过上限，输入可能被构造");
    }
    if (value_is_none(value)) {
        for (index = 0; index < (size_t)ndims; ++index) {
            shape[index] = 0;
        }
        return CSM_ARG_OK;
    }
    if (csm_arg_value_kind(value) != CSM_ARG_VALUE_ARRAY) {
        if (ndims <= 1u && top) {
            shape[0] = 1;
            return CSM_ARG_OK;
        }
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组的维数为 %u，但值的嵌套层数不足",
                             (unsigned)ndims);
    }
    count = csm_arg_value_array_count(value);
    if (ndims <= 1u) {
        shape[0] = (int64_t)count;
        return CSM_ARG_OK;
    }
    if (count == 0) {
        for (index = 0; index < (size_t)ndims; ++index) {
            shape[index] = 0;
        }
        return CSM_ARG_OK;
    }
    first = (int64_t *)csm_arg__malloc((size_t)(ndims - 1u) * sizeof(int64_t));
    if (first == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    current = (int64_t *)csm_arg__malloc((size_t)(ndims - 1u) * sizeof(int64_t));
    if (current == NULL) {
        free(first);
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    for (index = 0; index < count; ++index) {
        status = check_shape_rec(csm_arg_value_array_at(value, index), (uint16_t)(ndims - 1u), 0,
                                 depth + 1u, current);
        if (status != CSM_ARG_OK) {
            free(first);
            free(current);
            return status;
        }
        if (index == 0) {
            memcpy(first, current, (size_t)(ndims - 1u) * sizeof(int64_t));
        } else if (memcmp(first, current, (size_t)(ndims - 1u) * sizeof(int64_t)) != 0) {
            free(first);
            free(current);
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                 "数组不是矩形：各分支的维度尺寸不一致");
        }
    }
    shape[0] = (int64_t)count;
    memcpy(shape + 1, first, (size_t)(ndims - 1u) * sizeof(int64_t));
    free(first);
    free(current);
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg_checked_array_shape(const csm_arg_value_t *value, uint16_t ndims,
                                             int64_t *shape_out)
{
    /* ndims == 0 时按 ndims <= 1 的规则取尺寸：None -> [0]，标量/序列 -> 长度，
     * 不检查元素的嵌套层数，因而永不报错；此时不报告形状（shape_out 可为 NULL）。 */
    if (ndims == 0u) {
        return CSM_ARG_OK;
    }
    if (shape_out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "数组形状输出为空指针");
    }
    return check_shape_rec(value, ndims, 1, 0u, shape_out);
}

/* ---------------------------------------------------------------------------
 * 类型推断
 * ------------------------------------------------------------------------- */

static csm_arg_status_t infer_value(const csm_arg_value_t *value, unsigned depth,
                                    csm_arg_type_t **out);

static csm_arg_status_t infer_array_value(const csm_arg_value_t *value, unsigned depth,
                                          csm_arg_type_t **out)
{
    csm_arg_status_t status;
    const csm_arg_value_t *node = value;
    size_t ndims = 1u;
    csm_arg_type_t *element = NULL;
    int64_t *shape = NULL;

    while (!value_is_none(node) && csm_arg_value_kind(node) == CSM_ARG_VALUE_ARRAY &&
           csm_arg_value_array_count(node) != 0) {
        const csm_arg_value_t *first = csm_arg_value_array_at(node, 0);
        if (!value_is_none(first) && csm_arg_value_kind(first) == CSM_ARG_VALUE_ARRAY) {
            if (ndims >= 65535u) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组维数超过 65535");
            }
            ++ndims;
            node = first;
        } else {
            break;
        }
    }
    if (!value_is_none(node) && csm_arg_value_kind(node) == CSM_ARG_VALUE_ARRAY &&
        csm_arg_value_array_count(node) != 0) {
        status = infer_value(csm_arg_value_array_at(node, 0), depth + 1u, &element);
        if (status != CSM_ARG_OK) {
            return status;
        }
    } else {
        status = csm_arg__type_new_numeric(CSM_ARG_TYPE_DBL, &element);
        if (status != CSM_ARG_OK) {
            return status;
        }
    }
    shape = (int64_t *)csm_arg__malloc(ndims * sizeof(int64_t));
    if (shape == NULL) {
        csm_arg_type_release(element);
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    status = check_shape_rec(value, (uint16_t)ndims, 1, 0u, shape);
    free(shape);
    if (status != CSM_ARG_OK) {
        csm_arg_type_release(element);
        return status;
    }
    status = csm_arg__type_new_array(element, (uint16_t)ndims, out);
    csm_arg_type_release(element);
    return status;
}

static csm_arg_status_t infer_cluster_value(const csm_arg_value_t *value, unsigned depth,
                                            csm_arg_type_t **out)
{
    csm_arg_status_t status = CSM_ARG_OK;
    size_t count = csm_arg_value_cluster_count(value);
    csm_arg_field_t *fields = NULL;
    csm_arg_type_t **owned = NULL;
    char *generated = NULL;
    size_t index;

    if (count > 65535u) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇字段数 %zu 超过上限 65535", count);
    }
    if (count != 0) {
        fields = (csm_arg_field_t *)csm_arg__calloc(count, sizeof(*fields));
        owned = (csm_arg_type_t **)csm_arg__calloc(count, sizeof(*owned));
        generated = (char *)csm_arg__calloc(count, 32u);
        if (fields == NULL || owned == NULL || generated == NULL) {
            free(fields);
            free(owned);
            free(generated);
            return CSM_ARG_ERROR_NO_MEMORY;
        }
    }
    for (index = 0; index < count; ++index) {
        csm_arg_str_view_t name = csm_arg_value_cluster_field_name(value, index);
        if (name.len == 0) {
            char *slot = generated + index * 32u;
            snprintf(slot, 32u, "f%zu", index);
            fields[index].name = csm_arg_str_view_cstr(slot);
        } else {
            fields[index].name = name;
        }
        status = infer_value(csm_arg_value_cluster_at(value, index), depth + 1u, &owned[index]);
        if (status != CSM_ARG_OK) {
            break;
        }
        fields[index].type = owned[index];
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__type_new_cluster(fields, count, out);
    }
    for (index = 0; index < count; ++index) {
        csm_arg_type_release(owned != NULL ? owned[index] : NULL);
    }
    free(fields);
    free(owned);
    free(generated);
    return status;
}

static csm_arg_status_t infer_value(const csm_arg_value_t *value, unsigned depth,
                                    csm_arg_type_t **out)
{
    csm_arg_value_kind_t kind;

    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "类型输出为空指针");
    }
    *out = NULL;
    if (depth > CSM_ARG_MAX_INTERNAL_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "值嵌套过深，无法推导类型");
    }
    if (value == NULL) {
        return csm_arg__type_new_simple(CSM_ARG_TYPE_NULL, 0u, out);
    }
    kind = csm_arg_value_kind(value);
    switch (kind) {
    case CSM_ARG_VALUE_NULL:
        return csm_arg__type_new_simple(CSM_ARG_TYPE_NULL, 0u, out);
    case CSM_ARG_VALUE_BOOL:
        return csm_arg__type_new_simple(CSM_ARG_TYPE_BOOLEAN, 0u, out);
    case CSM_ARG_VALUE_INT:
        if (!csm_arg_value_is_unsigned(value)) {
            return csm_arg__type_new_numeric(CSM_ARG_TYPE_I32, out);
        }
        if (csm_arg_value_uint64(value) <= 0xFFFFFFFFu) {
            return csm_arg__type_new_numeric(CSM_ARG_TYPE_U32, out);
        }
        return csm_arg__type_new_numeric(CSM_ARG_TYPE_U64, out);
    case CSM_ARG_VALUE_FLOAT:
        return csm_arg__type_new_numeric(CSM_ARG_TYPE_DBL, out);
    case CSM_ARG_VALUE_COMPLEX:
        return csm_arg__type_new_numeric(CSM_ARG_TYPE_CDB, out);
    case CSM_ARG_VALUE_STRING:
        return csm_arg__type_new_simple(CSM_ARG_TYPE_STRING, 0u, out);
    case CSM_ARG_VALUE_BYTES:
        return csm_arg__type_new_simple(CSM_ARG_TYPE_VARIANT, 0u, out);
    case CSM_ARG_VALUE_TIMESTAMP:
        return csm_arg__type_new_simple(CSM_ARG_TYPE_WAVEFORM, CSM_ARG_SUBTYPE_TIMESTAMP, out);
    case CSM_ARG_VALUE_ARRAY:
        return infer_array_value(value, depth, out);
    case CSM_ARG_VALUE_CLUSTER:
        return infer_cluster_value(value, depth, out);
    case CSM_ARG_VALUE_WAVEFORM: {
        const csm_arg_waveform_t *waveform = csm_arg_value_waveform_get(value);
        csm_arg_type_t *element = NULL;
        csm_arg_status_t status;
        if (waveform != NULL && waveform->samples != NULL &&
            csm_arg_value_kind(waveform->samples) == CSM_ARG_VALUE_ARRAY &&
            csm_arg_value_array_count(waveform->samples) != 0) {
            status = infer_value(csm_arg_value_array_at(waveform->samples, 0), depth + 1u,
                                 &element);
            if (status != CSM_ARG_OK) {
                return status;
            }
        } else {
            status = csm_arg__type_new_numeric(CSM_ARG_TYPE_DBL, &element);
            if (status != CSM_ARG_OK) {
                return status;
            }
        }
        status = csm_arg__type_new_waveform(element, out);
        csm_arg_type_release(element);
        return status;
    }
    default:
        break;
    }
    return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法从值的类型 %d 推导 LabVIEW 类型",
                         (int)kind);
}

csm_arg_status_t csm_arg_type_infer(const csm_arg_value_t *value, csm_arg_type_t **type)
{
    csm_arg_status_t status;
    if (type == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "类型输出为空指针");
    }
    *type = NULL;
    status = infer_value(value, 0u, type);
    if (status != CSM_ARG_OK) {
        *type = NULL;
    }
    return status;
}
