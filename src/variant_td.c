#include "variant_internal.h"

/* ---------------------------------------------------------------------------
 * 类型码分类
 * ------------------------------------------------------------------------- */

int csm_arg__is_numeric_family(uint8_t type_code)
{
    return type_code >= 0x01u && type_code <= 0x1Fu;
}

int csm_arg__is_string_like(uint8_t type_code)
{
    return type_code == CSM_ARG_TYPE_STRING || type_code == CSM_ARG_TYPE_PATH ||
           type_code == CSM_ARG_TYPE_PICTURE;
}

int csm_arg__is_enum_type_code(uint8_t type_code)
{
    return type_code == CSM_ARG_TYPE_ENUM_U8 || type_code == CSM_ARG_TYPE_ENUM_U16 ||
           type_code == CSM_ARG_TYPE_ENUM_U32 || type_code == CSM_ARG_TYPE_ENUM_U64;
}

int csm_arg__fixed_data_size(uint8_t type_code)
{
    switch (type_code) {
    case CSM_ARG_TYPE_NULL:
        return 0;
    case CSM_ARG_TYPE_I8:
    case CSM_ARG_TYPE_U8:
    case CSM_ARG_TYPE_ENUM_U8:
    case CSM_ARG_TYPE_BOOLEAN:
        return 1;
    case CSM_ARG_TYPE_I16:
    case CSM_ARG_TYPE_U16:
    case CSM_ARG_TYPE_ENUM_U16:
        return 2;
    case CSM_ARG_TYPE_I32:
    case CSM_ARG_TYPE_U32:
    case CSM_ARG_TYPE_SGL:
    case CSM_ARG_TYPE_ENUM_U32:
    case CSM_ARG_TYPE_REFNUM:
        return 4;
    case CSM_ARG_TYPE_I64:
    case CSM_ARG_TYPE_U64:
    case CSM_ARG_TYPE_DBL:
    case CSM_ARG_TYPE_CSG:
    case CSM_ARG_TYPE_ENUM_U64:
        return 8;
    case CSM_ARG_TYPE_EXT:
    case CSM_ARG_TYPE_CDB:
        return 16;
    case CSM_ARG_TYPE_CXT:
        return 32;
    default:
        return -1;
    }
}

/* ---------------------------------------------------------------------------
 * 边界检查
 * ------------------------------------------------------------------------- */

csm_arg_status_t csm_arg__check_depth(unsigned depth)
{
    if (depth > CSM_ARG_MAX_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型嵌套超过 %u 层，输入可能被构造",
                             (unsigned)CSM_ARG_MAX_NESTING);
    }
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__check_available(size_t size, size_t offset, uint64_t length,
                                          const char *what)
{
    if (offset > size || length > (uint64_t)(size - offset)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                             "%s超出输入范围：需要 %llu 字节，从偏移 %llu 起只剩 %llu 字节",
                             what != NULL ? what : "数据", (unsigned long long)length,
                             (unsigned long long)offset,
                             (unsigned long long)(offset <= size ? size - offset : 0u));
    }
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__check_count(uint64_t count, size_t unit, int64_t remaining,
                                      const char *what)
{
    if (unit > 0u) {
        if (remaining < 0 || count > (uint64_t)remaining / (uint64_t)unit) {
            return csm_arg__fail(
                CSM_ARG_ERROR_FORMAT, "%s过大：声明 %llu 个，每个至少 %zu 字节，但只剩 %lld 字节",
                what != NULL ? what : "计数", (unsigned long long)count, unit,
                (long long)remaining);
        }
    }
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__check_text_length(int64_t length, int64_t remaining, const char *what)
{
    if (length < 0) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "%s的长度为负：%lld",
                             what != NULL ? what : "文本", (long long)length);
    }
    if (length > remaining) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "%s的长度 %lld 超过剩余 %lld 字节",
                             what != NULL ? what : "文本", (long long)length,
                             (long long)remaining);
    }
    return CSM_ARG_OK;
}

/* ---------------------------------------------------------------------------
 * TD 编码
 * ------------------------------------------------------------------------- */

static csm_arg_status_t append_pstring(csm_arg_buf_t *out, csm_arg_str_view_t text)
{
    csm_arg_status_t status;
    if (text.len > 255u) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "文本过长：%zu 字节（上限 255）", text.len);
    }
    status = csm_arg__buf_append_byte(out, (uint8_t)text.len);
    if (status != CSM_ARG_OK) {
        return status;
    }
    return csm_arg__buf_append(out, text.data, text.len);
}

/* 字段名与子类型自身名字不一致时以字段名为准。 */
static csm_arg_status_t effective_field_type(csm_arg_str_view_t field_name,
                                             const csm_arg_type_t *ftype,
                                             csm_arg_type_t **out, int *owned)
{
    csm_arg_str_view_t type_name;
    *out = NULL;
    *owned = 0;
    if (ftype == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇字段类型为空");
    }
    type_name = csm_arg_type_name(ftype);
    if (field_name.len != 0 &&
        !(type_name.len == field_name.len &&
          (field_name.len == 0 || memcmp(type_name.data, field_name.data, field_name.len) == 0))) {
        csm_arg_status_t status = csm_arg__type_new_named(ftype, field_name, out);
        if (status != CSM_ARG_OK) {
            return status;
        }
        *owned = 1;
        return CSM_ARG_OK;
    }
    *out = (csm_arg_type_t *)ftype;
    return CSM_ARG_OK;
}

/* 0x54 在独立 TD 中的内层簇。 */
static csm_arg_status_t make_inner_cluster(const csm_arg_type_t *waveform_type,
                                           csm_arg_type_t **out)
{
    csm_arg_status_t status = CSM_ARG_OK;
    csm_arg_type_t *timestamp = NULL;
    csm_arg_type_t *dbl = NULL;
    csm_arg_type_t *i32 = NULL;
    csm_arg_type_t *boolean = NULL;
    csm_arg_type_t *string_type = NULL;
    csm_arg_type_t *variant_type = NULL;
    csm_arg_type_t *element_array = NULL;
    csm_arg_type_t *y_named = NULL;
    csm_arg_type_t *error_cluster = NULL;
    csm_arg_type_t *error_named = NULL;
    csm_arg_field_t timestamp_fields[4];
    csm_arg_field_t error_fields[3];
    csm_arg_field_t fields[5];
    const csm_arg_type_t *element;
    size_t index;

    *out = NULL;
    if (csm_arg_type_subtype(waveform_type) == CSM_ARG_SUBTYPE_TIMESTAMP) {
        status = csm_arg__type_new_numeric(CSM_ARG_TYPE_I32, &i32);
        if (status != CSM_ARG_OK) {
            return status;
        }
        for (index = 0; index < 4u; ++index) {
            timestamp_fields[index].name = csm_arg_str_view_of("", 0u);
            timestamp_fields[index].type = i32;
        }
        status = csm_arg__type_new_cluster(timestamp_fields, 4u, out);
        csm_arg_type_release(i32);
        return status;
    }
    status = csm_arg__type_new_simple(CSM_ARG_TYPE_WAVEFORM, CSM_ARG_SUBTYPE_TIMESTAMP,
                                      &timestamp);
    if (status == CSM_ARG_OK) {
        status = csm_arg__type_new_numeric(CSM_ARG_TYPE_DBL, &dbl);
    }
    if (status == CSM_ARG_OK) {
        element = csm_arg_type_element(waveform_type);
        status = csm_arg__type_new_array(element != NULL ? element : dbl, 1u, &element_array);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__type_new_named(element_array, csm_arg_str_view_of("Y", 1u), &y_named);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__type_new_simple(CSM_ARG_TYPE_BOOLEAN, 0u, &boolean);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__type_new_numeric(CSM_ARG_TYPE_I32, &i32);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__type_new_simple(CSM_ARG_TYPE_STRING, 0u, &string_type);
    }
    if (status == CSM_ARG_OK) {
        error_fields[0].name = csm_arg_str_view_of("status", 6u);
        error_fields[0].type = boolean;
        error_fields[1].name = csm_arg_str_view_of("code", 4u);
        error_fields[1].type = i32;
        error_fields[2].name = csm_arg_str_view_of("source", 6u);
        error_fields[2].type = string_type;
        status = csm_arg__type_new_cluster(error_fields, 3u, &error_cluster);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__type_new_named(error_cluster, csm_arg_str_view_of("error", 5u),
                                         &error_named);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__type_new_simple(CSM_ARG_TYPE_VARIANT, 0u, &variant_type);
    }
    if (status == CSM_ARG_OK) {
        fields[0].name = csm_arg_str_view_of("t0", 2u);
        fields[0].type = timestamp;
        fields[1].name = csm_arg_str_view_of("dt", 2u);
        fields[1].type = dbl;
        fields[2].name = csm_arg_str_view_of("Y", 1u);
        fields[2].type = y_named;
        fields[3].name = csm_arg_str_view_of("error", 5u);
        fields[3].type = error_named;
        fields[4].name = csm_arg_str_view_of("attributes", 10u);
        fields[4].type = variant_type;
        status = csm_arg__type_new_cluster(fields, 5u, out);
    }
    csm_arg_type_release(timestamp);
    csm_arg_type_release(dbl);
    csm_arg_type_release(i32);
    csm_arg_type_release(boolean);
    csm_arg_type_release(string_type);
    csm_arg_type_release(variant_type);
    csm_arg_type_release(element_array);
    csm_arg_type_release(y_named);
    csm_arg_type_release(error_cluster);
    csm_arg_type_release(error_named);
    return status;
}

csm_arg_status_t csm_arg__build_td_at(const csm_arg_type_t *type, int record,
                                      const uint16_t *child_indices, size_t child_count,
                                      csm_arg_buf_t *out, unsigned depth)
{
    csm_arg_status_t status = CSM_ARG_OK;
    csm_arg_buf_t spec;
    uint8_t code;
    csm_arg_str_view_t name;
    int name_present;
    int insert = 0;
    int pre_pad = 0;
    int post_pad = 0;
    size_t block_len = 0u;
    size_t logical = 0u;
    size_t total_size = 0u;
    size_t index;
    csm_arg_type_t *temp_type = NULL;
    int temp_owned = 0;
    csm_arg_type_t *inner = NULL;

    if (type == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "类型为空指针");
    }
    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "TD 输出缓冲为空指针");
    }
    if (depth > CSM_ARG_MAX_INTERNAL_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型嵌套过深，无法编码 TD");
    }
    code = csm_arg_type_code(type);
    if (record && type->has_typedef) {
        csm_arg_type_t plain = *type;
        csm_arg_buf_t inner_record;
        csm_arg_str_view_t control_name;
        size_t declared_inner;
        size_t f1_total_size = 0u;

        if (code != CSM_ARG_TYPE_CLUSTER) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "typedef 元数据只能附着在簇类型上");
        }
        control_name = csm_arg_str_view_of(type->typedef_name, type->typedef_name_len);
        if (control_name.len > 255u) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "typedef 控件名过长：%zu 字节（上限 255）",
                                 control_name.len);
        }
        plain.has_typedef = 0u;
        plain.typedef_id0 = 0u;
        plain.typedef_id1 = 0u;
        plain.typedef_name = NULL;
        plain.typedef_name_len = 0u;
        csm_arg__buf_init(&inner_record);
        status = csm_arg__build_td_at(&plain, 1, child_indices, child_count, &inner_record,
                                      depth + 1u);
        if (status == CSM_ARG_OK && inner_record.len > 65535u - 4u) {
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "typedef 内层簇记录长度超过 16 位上限");
        }
        if (status == CSM_ARG_OK) {
            declared_inner = inner_record.len + 4u;
            inner_record.data[0] = (uint8_t)(declared_inner >> 8);
            inner_record.data[1] = (uint8_t)(declared_inner & 0xFFu);
            f1_total_size = 4u + 8u + 1u + control_name.len + inner_record.len;
            if (f1_total_size > 65535u) {
                status = csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                       "typedef 记录长度 %zu 超过 16 位上限", f1_total_size);
            }
        }
        if (status == CSM_ARG_OK) {
            status = csm_arg__buf_append_u16(out, (uint16_t)f1_total_size);
        }
        if (status == CSM_ARG_OK) {
            status = csm_arg__buf_append_byte(out, 0u);
        }
        if (status == CSM_ARG_OK) {
            status = csm_arg__buf_append_byte(out, 0xF1u);
        }
        if (status == CSM_ARG_OK) {
            status = csm_arg__buf_append_u32(out, type->typedef_id0);
        }
        if (status == CSM_ARG_OK) {
            status = csm_arg__buf_append_u32(out, type->typedef_id1);
        }
        if (status == CSM_ARG_OK) {
            status = csm_arg__buf_append_byte(out, (uint8_t)control_name.len);
        }
        if (status == CSM_ARG_OK) {
            status = csm_arg__buf_append(out, control_name.data, control_name.len);
        }
        if (status == CSM_ARG_OK) {
            status = csm_arg__buf_append(out, inner_record.data, inner_record.len);
        }
        csm_arg__buf_free(&inner_record);
        return status;
    }
    csm_arg__buf_init(&spec);

    if (csm_arg__is_string_like(code)) {
        status = csm_arg__buf_append_i32(&spec, -1);
    } else if (csm_arg__is_enum_type_code(code)) {
        size_t count = csm_arg_type_enum_item_count(type);
        if (count > 65535u) {
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "枚举项数 %zu 超过 65535", count);
        } else {
            status = csm_arg__buf_append_u16(&spec, (uint16_t)count);
            for (index = 0; status == CSM_ARG_OK && index < count; ++index) {
                status = append_pstring(&spec, csm_arg_type_enum_item(type, index));
            }
        }
    } else if (code == CSM_ARG_TYPE_ARRAY) {
        uint16_t ndims = csm_arg_type_ndims(type);
        status = csm_arg__buf_append_u16(&spec, ndims);
        for (index = 0; status == CSM_ARG_OK && index < (size_t)ndims; ++index) {
            status = csm_arg__buf_append_i32(&spec, -1);
        }
        if (status == CSM_ARG_OK) {
            if (record) {
                if (child_count < 1u || child_indices == NULL) {
                    status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组记录缺少子记录索引");
                } else {
                    status = csm_arg__buf_append_u16(&spec, child_indices[0]);
                }
            } else {
                const csm_arg_type_t *element = csm_arg_type_element(type);
                if (element == NULL) {
                    status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组元素类型为空");
                } else {
                    status = csm_arg__build_td_at(element, 0, NULL, 0u, &spec, depth + 1u);
                }
            }
        }
    } else if (code == CSM_ARG_TYPE_CLUSTER) {
        size_t count = csm_arg_type_field_count(type);
        if (count > 65535u) {
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇字段数 %zu 超过 65535", count);
        } else {
            status = csm_arg__buf_append_u16(&spec, (uint16_t)count);
            if (status == CSM_ARG_OK) {
                if (record) {
                    if (child_count != count || (count != 0 && child_indices == NULL)) {
                        status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇记录的子记录索引个数不符");
                    }
                    for (index = 0; status == CSM_ARG_OK && index < count; ++index) {
                        status = csm_arg__buf_append_u16(&spec, child_indices[index]);
                    }
                } else {
                    for (index = 0; status == CSM_ARG_OK && index < count; ++index) {
                        csm_arg_str_view_t field_name = csm_arg_type_field_name(type, index);
                        const csm_arg_type_t *field_type = csm_arg_type_field_type(type, index);
                        status = effective_field_type(field_name, field_type, &temp_type,
                                                      &temp_owned);
                        if (status == CSM_ARG_OK) {
                            status = csm_arg__build_td_at(temp_type, 0, NULL, 0u, &spec,
                                                          depth + 1u);
                            if (temp_owned) {
                                csm_arg_type_release(temp_type);
                                temp_type = NULL;
                                temp_owned = 0;
                            }
                        }
                    }
                }
            }
        }
    } else if (code == CSM_ARG_TYPE_WAVEFORM) {
        status = csm_arg__buf_append_u16(&spec, csm_arg_type_subtype(type));
        if (status == CSM_ARG_OK && !record) {
            status = make_inner_cluster(type, &inner);
            if (status == CSM_ARG_OK) {
                status = csm_arg__build_td_at(inner, 0, NULL, 0u, &spec, depth + 1u);
                csm_arg_type_release(inner);
                inner = NULL;
            }
        }
    }

    if (status == CSM_ARG_OK) {
        name = csm_arg_type_name(type);
        name_present = name.len > 0;
        if (name_present && name.len > 255u) {
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "文本过长：%zu 字节（上限 255）",
                                   name.len);
        }
    } else {
        name.data = NULL;
        name.len = 0;
        name_present = 0;
    }
    if (status == CSM_ARG_OK) {
        pre_pad = (name_present && ((4u + spec.len) % 2u != 0u)) ? 1 : 0;
        block_len = name_present ? 1u + name.len : 0u;
        logical = 4u + spec.len + (size_t)pre_pad + block_len;
        post_pad = (logical % 2u != 0u) ? 1 : 0;
        insert = (record && csm_arg__is_numeric_family(code)) ? 1 : 0;
        total_size = logical + (size_t)post_pad + (size_t)insert;
        if (total_size > 65535u) {
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "TD 长度 %zu 超过 16 位上限",
                                   total_size);
        }
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append_u16(out, (uint16_t)total_size);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append_byte(out, name_present ? CSM_ARG_FLAG_HAS_NAME : 0u);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append_byte(out, code);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append(out, spec.data, spec.len);
    }
    if (status == CSM_ARG_OK && insert) {
        status = csm_arg__buf_append_byte(out, 0u);
    }
    if (status == CSM_ARG_OK && pre_pad) {
        status = csm_arg__buf_append_byte(out, 0u);
    }
    if (status == CSM_ARG_OK && name_present) {
        status = csm_arg__buf_append_byte(out, (uint8_t)name.len);
        if (status == CSM_ARG_OK) {
            status = csm_arg__buf_append(out, name.data, name.len);
        }
    }
    if (status == CSM_ARG_OK && post_pad) {
        status = csm_arg__buf_append_byte(out, 0u);
    }
    csm_arg__buf_free(&spec);
    return status;
}

typedef struct td_record_memo {
    const csm_arg_type_t *type;
    uint16_t index;
} td_record_memo_t;

typedef struct td_record_memo_list {
    td_record_memo_t *items;
    size_t count;
    size_t cap;
} td_record_memo_list_t;

static csm_arg_status_t build_record_visit(const csm_arg_type_t *type, csm_arg_buf_t *records,
                                           size_t *record_count, unsigned depth,
                                           uint16_t *out_index, td_record_memo_list_t *memo,
                                           int track)
{
    csm_arg_status_t status = CSM_ARG_OK;
    uint16_t *indices = NULL;
    size_t index_count = 0;
    uint16_t child_index = 0;
    uint8_t code;
    size_t index;
    size_t memo_index;

    if (type == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "类型为空指针");
    }
    if (depth > CSM_ARG_MAX_INTERNAL_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型嵌套过深，无法构建记录表");
    }
    if (track) {
        for (memo_index = 0u; memo_index < memo->count; ++memo_index) {
            if (memo->items[memo_index].type == type) {
                *out_index = memo->items[memo_index].index;
                return CSM_ARG_OK;
            }
        }
    }
    code = csm_arg_type_code(type);
    if (code == CSM_ARG_TYPE_ARRAY) {
        status = build_record_visit(csm_arg_type_element(type), records, record_count,
                                    depth + 1u, &child_index, memo, 1);
        if (status != CSM_ARG_OK) {
            return status;
        }
        indices = &child_index;
        index_count = 1u;
    } else if (code == CSM_ARG_TYPE_CLUSTER) {
        size_t count = csm_arg_type_field_count(type);
        if (count > 65535u) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇字段数 %zu 超过 65535", count);
        }
        if (count != 0) {
            indices = (uint16_t *)csm_arg__calloc(count, sizeof(*indices));
            if (indices == NULL) {
                return CSM_ARG_ERROR_NO_MEMORY;
            }
        }
        for (index = 0; status == CSM_ARG_OK && index < count; ++index) {
            csm_arg_str_view_t field_name = csm_arg_type_field_name(type, index);
            const csm_arg_type_t *field_type = csm_arg_type_field_type(type, index);
            csm_arg_type_t *effective = NULL;
            int owned = 0;
            status = effective_field_type(field_name, field_type, &effective, &owned);
            if (status == CSM_ARG_OK) {
                status = build_record_visit(effective, records, record_count, depth + 1u,
                                            &indices[index], memo, owned ? 0 : 1);
                if (owned) {
                    csm_arg_type_release(effective);
                }
            }
        }
        if (status == CSM_ARG_OK) {
            index_count = count;
        }
    }
    if (status == CSM_ARG_OK) {
        if (*record_count > 65535u) {
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "TD 记录数超过 65536");
        } else {
            *out_index = (uint16_t)(*record_count);
            status = csm_arg__build_td_at(type, 1, indices, index_count, records, depth);
            if (status == CSM_ARG_OK) {
                ++*record_count;
                if (track) {
                    if (memo->count == memo->cap) {
                        size_t new_cap = memo->cap != 0u ? memo->cap * 2u : 16u;
                        td_record_memo_t *items;
                        if (new_cap < memo->cap ||
                            new_cap > SIZE_MAX / sizeof(*items)) {
                            return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
                        }
                        items = (td_record_memo_t *)csm_arg__realloc(
                            memo->items, new_cap * sizeof(*items));
                        if (items == NULL) {
                            return CSM_ARG_ERROR_NO_MEMORY;
                        }
                        memo->items = items;
                        memo->cap = new_cap;
                    }
                    memo->items[memo->count].type = type;
                    memo->items[memo->count].index = *out_index;
                    ++memo->count;
                }
            }
        }
    }
    if (indices != &child_index) {
        free(indices);
    }
    return status;
}

csm_arg_status_t csm_arg__build_record_table(const csm_arg_type_t *type, csm_arg_buf_t *records,
                                             uint16_t *root_index, size_t *count)
{
    csm_arg_status_t status;
    size_t record_count = 0;
    uint16_t root = 0;
    td_record_memo_list_t memo;

    if (type == NULL || records == NULL || root_index == NULL || count == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "记录表构建参数无效");
    }
    memset(&memo, 0, sizeof(memo));
    status = build_record_visit(type, records, &record_count, 0u, &root, &memo, 1);
    free(memo.items);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (record_count == 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "TD 记录表为空");
    }
    *root_index = root;
    *count = record_count;
    return CSM_ARG_OK;
}

/* ---------------------------------------------------------------------------
 * TD 解析
 * ------------------------------------------------------------------------- */

typedef struct u16_vec {
    uint16_t *items;
    size_t count;
    size_t cap;
} u16_vec_t;

static csm_arg_status_t u16_vec_push(u16_vec_t *vec, uint16_t value)
{
    uint16_t *items;
    size_t new_cap;
    if (vec->count == vec->cap) {
        new_cap = vec->cap != 0u ? vec->cap * 2u : 8u;
        if (new_cap < vec->cap || new_cap > SIZE_MAX / sizeof(*items)) {
            return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
        }
        items = (uint16_t *)csm_arg__realloc(vec->items, new_cap * sizeof(*items));
        if (items == NULL) {
            return CSM_ARG_ERROR_NO_MEMORY;
        }
        vec->items = items;
        vec->cap = new_cap;
    }
    vec->items[vec->count++] = value;
    return CSM_ARG_OK;
}

static csm_arg_status_t read_pstring(const uint8_t *data, size_t size, size_t *pos, size_t end,
                                     csm_arg_str_view_t *out)
{
    csm_arg_status_t status;
    uint8_t length;
    status = csm_arg__check_available(size, *pos, 1u, "pstring 长度");
    if (status != CSM_ARG_OK) {
        return status;
    }
    length = data[*pos];
    status = csm_arg__check_available(size, *pos + 1u, length, "pstring 内容");
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (*pos + 1u + (size_t)length > end) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "pstring 越过所在记录的结尾");
    }
    out->data = (const char *)(data + *pos + 1u);
    out->len = length;
    *pos += 1u + (size_t)length;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__parse_td_at(const uint8_t *data, size_t size, size_t offset, int record,
                                      unsigned depth, csm_arg_type_t **type_out,
                                      size_t *next_offset, uint16_t **children_out,
                                      size_t *child_count_out, size_t forced_end)
{
    csm_arg_status_t status = CSM_ARG_OK;
    csm_arg_type_t *type = NULL;
    csm_arg_type_t *element_type = NULL;
    csm_arg_type_t *placeholder_type = NULL;
    csm_arg_type_t *inner_type = NULL;
    csm_arg_type_t *named_type = NULL;
    csm_arg_str_view_t *enum_items = NULL;
    csm_arg_field_t *cluster_fields = NULL;
    size_t cluster_field_count = 0;
    u16_vec_t children;
    size_t size_field;
    size_t end = 0u;
    size_t pos;
    uint8_t flags;
    uint8_t code;
    size_t index;
    int name_found = 0;
    int is_typedef_record = 0;
    const char *name_data = NULL;
    size_t name_len = 0;

    if (type_out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "类型输出为空指针");
    }
    *type_out = NULL;
    if (next_offset != NULL) {
        *next_offset = 0;
    }
    if (children_out != NULL) {
        *children_out = NULL;
    }
    if (child_count_out != NULL) {
        *child_count_out = 0;
    }
    memset(&children, 0, sizeof(children));

    status = csm_arg__check_depth(depth);
    if (status != CSM_ARG_OK) {
        goto done;
    }
    status = csm_arg__check_available(size, offset, 4u, "TD 头");
    if (status != CSM_ARG_OK) {
        goto done;
    }
    size_field = csm_arg__get_u16(data + offset);
    if (size_field < 4u) {
        status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "TD 长度 %zu 小于头部长度", size_field);
        goto done;
    }
    if (forced_end != 0u) {
        if (forced_end < offset + 4u || forced_end > size) {
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "TD 的物理结束位置越界");
            goto done;
        }
        end = forced_end;
    } else {
        status = csm_arg__check_available(size, offset, (uint64_t)size_field, "TD");
        if (status != CSM_ARG_OK) {
            goto done;
        }
        end = offset + size_field;
    }
    flags = data[offset + 2u];
    code = data[offset + 3u];
    pos = offset + 4u;

    if (code == 0xF1u) {
        uint32_t typedef_id0;
        uint32_t typedef_id1;
        csm_arg_str_view_t control_name;
        csm_arg_type_t *f1_inner_type = NULL;
        uint16_t *inner_children = NULL;
        size_t inner_child_count = 0u;
        size_t inner_pos;
        size_t inner_next = 0u;
        size_t inner_declared;
        size_t physical_inner;

        if (!record) {
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                   "0xF1 typedef 记录只能出现在 blob 记录表中");
            goto done;
        }
        if (end - pos < 4u) {
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "typedef 记录缺少第一个 u32");
            goto done;
        }
        typedef_id0 = csm_arg__get_u32(data + pos);
        pos += 4u;
        if (end - pos < 4u) {
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "typedef 记录缺少第二个 u32");
            goto done;
        }
        typedef_id1 = csm_arg__get_u32(data + pos);
        pos += 4u;
        status = read_pstring(data, size, &pos, end, &control_name);
        if (status != CSM_ARG_OK) {
            goto done;
        }
        inner_pos = pos;
        if (end - inner_pos < 4u) {
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "typedef 记录缺少内层簇记录");
            goto done;
        }
        if (data[inner_pos + 3u] != CSM_ARG_TYPE_CLUSTER) {
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                   "typedef 内层记录类型码 0x%02X 不是簇",
                                   (unsigned)data[inner_pos + 3u]);
            goto done;
        }
        inner_declared = csm_arg__get_u16(data + inner_pos);
        physical_inner = end - inner_pos;
        if (inner_declared != physical_inner + 4u) {
            status = csm_arg__fail(
                CSM_ARG_ERROR_FORMAT,
                "typedef 内层簇声明长度 %zu 与物理长度 %zu 不相符（应为物理长度 + 4）",
                inner_declared, physical_inner);
            goto done;
        }
        status = csm_arg__parse_td_at(data, size, inner_pos, 1, depth + 1u, &f1_inner_type,
                                      &inner_next, &inner_children, &inner_child_count, end);
        if (status != CSM_ARG_OK) {
            goto done;
        }
        if (inner_next != end || f1_inner_type == NULL ||
            csm_arg_type_code(f1_inner_type) != CSM_ARG_TYPE_CLUSTER) {
            csm_arg_type_release(f1_inner_type);
            free(inner_children);
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "typedef 内层簇记录解析不完整");
            goto done;
        }
        status = csm_arg__type_set_typedef(f1_inner_type, control_name, typedef_id0, typedef_id1);
        if (status != CSM_ARG_OK) {
            csm_arg_type_release(f1_inner_type);
            free(inner_children);
            goto done;
        }
        type = f1_inner_type;
        children.items = inner_children;
        children.count = inner_child_count;
        children.cap = inner_child_count;
        is_typedef_record = 1;
        pos = end;
    } else if (csm_arg__is_string_like(code)) {
        status = csm_arg__check_available(size, pos, 4u, "文本类型的尺寸字段");
        if (status != CSM_ARG_OK) {
            goto done;
        }
        pos += 4u;
        status = csm_arg__type_new_simple(code, 0u, &type);
    } else if (csm_arg__is_enum_type_code(code)) {
        uint16_t count;
        status = csm_arg__check_available(size, pos, 2u, "枚举项数");
        if (status != CSM_ARG_OK) {
            goto done;
        }
        count = csm_arg__get_u16(data + pos);
        pos += 2u;
        status = csm_arg__check_count(count, 1u, (int64_t)end - (int64_t)pos, "枚举项数");
        if (status != CSM_ARG_OK) {
            goto done;
        }
        if (count != 0u) {
            enum_items = (csm_arg_str_view_t *)csm_arg__calloc(count, sizeof(*enum_items));
            if (enum_items == NULL) {
                status = CSM_ARG_ERROR_NO_MEMORY;
                goto done;
            }
            for (index = 0; status == CSM_ARG_OK && index < (size_t)count; ++index) {
                status = read_pstring(data, size, &pos, end, &enum_items[index]);
            }
            if (status != CSM_ARG_OK) {
                goto done;
            }
        }
        status = csm_arg__type_new_enum(code, enum_items, count, &type);
    } else if (code == CSM_ARG_TYPE_ARRAY) {
        uint16_t ndims;
        status = csm_arg__check_available(size, pos, 2u, "数组维数");
        if (status != CSM_ARG_OK) {
            goto done;
        }
        ndims = csm_arg__get_u16(data + pos);
        pos += 2u;
        status = csm_arg__check_count(ndims, 4u, (int64_t)end - (int64_t)pos, "数组维数");
        if (status != CSM_ARG_OK) {
            goto done;
        }
        for (index = 0; index < (size_t)ndims; ++index) {
            status = csm_arg__check_available(size, pos, 4u, "数组维度尺寸");
            if (status != CSM_ARG_OK) {
                goto done;
            }
            pos += 4u;
        }
        if (record) {
            uint16_t child = 0;
            status = csm_arg__check_available(size, pos, 2u, "元素记录索引");
            if (status != CSM_ARG_OK) {
                goto done;
            }
            child = csm_arg__get_u16(data + pos);
            pos += 2u;
            status = u16_vec_push(&children, child);
            if (status != CSM_ARG_OK) {
                goto done;
            }
            status = csm_arg__type_new_numeric(CSM_ARG_TYPE_DBL, &placeholder_type);
            if (status != CSM_ARG_OK) {
                goto done;
            }
            status = csm_arg__type_new_array(placeholder_type, ndims, &type);
            csm_arg_type_release(placeholder_type);
            placeholder_type = NULL;
        } else {
            size_t next_pos = 0;
            status = csm_arg__parse_td_at(data, size, pos, 0, depth + 1u, &element_type,
                                          &next_pos, NULL, NULL, 0u);
            if (status != CSM_ARG_OK) {
                goto done;
            }
            pos = next_pos;
            status = csm_arg__type_new_array(element_type, ndims, &type);
            csm_arg_type_release(element_type);
            element_type = NULL;
        }
    } else if (code == CSM_ARG_TYPE_CLUSTER) {
        uint16_t count;
        status = csm_arg__check_available(size, pos, 2u, "簇字段数");
        if (status != CSM_ARG_OK) {
            goto done;
        }
        count = csm_arg__get_u16(data + pos);
        pos += 2u;
        if (record) {
            status = csm_arg__check_count(count, 2u, (int64_t)end - (int64_t)pos, "簇字段数");
            if (status != CSM_ARG_OK) {
                goto done;
            }
            if (count != 0u) {
                cluster_fields = (csm_arg_field_t *)csm_arg__calloc(count, sizeof(*cluster_fields));
                if (cluster_fields == NULL) {
                    status = CSM_ARG_ERROR_NO_MEMORY;
                    goto done;
                }
                status = csm_arg__type_new_numeric(CSM_ARG_TYPE_DBL, &placeholder_type);
                if (status != CSM_ARG_OK) {
                    goto done;
                }
                for (index = 0; index < (size_t)count; ++index) {
                    uint16_t child = 0;
                    status = csm_arg__check_available(size, pos, 2u, "字段记录索引");
                    if (status != CSM_ARG_OK) {
                        goto done;
                    }
                    child = csm_arg__get_u16(data + pos);
                    pos += 2u;
                    status = u16_vec_push(&children, child);
                    if (status != CSM_ARG_OK) {
                        goto done;
                    }
                    cluster_fields[index].name = csm_arg_str_view_of("", 0u);
                    cluster_fields[index].type = placeholder_type;
                }
            }
            status = csm_arg__type_new_cluster(cluster_fields, count, &type);
            for (index = 0; index < (size_t)count; ++index) {
                cluster_fields[index].type = NULL;
            }
            csm_arg_type_release(placeholder_type);
            placeholder_type = NULL;
            free(cluster_fields);
            cluster_fields = NULL;
        } else {
            status = csm_arg__check_count(count, 4u, (int64_t)end - (int64_t)pos, "簇字段数");
            if (status != CSM_ARG_OK) {
                goto done;
            }
            if (count != 0u) {
                cluster_fields = (csm_arg_field_t *)csm_arg__calloc(count, sizeof(*cluster_fields));
                if (cluster_fields == NULL) {
                    status = CSM_ARG_ERROR_NO_MEMORY;
                    goto done;
                }
                for (index = 0; index < (size_t)count; ++index) {
                    csm_arg_type_t *field_type = NULL;
                    csm_arg_str_view_t field_name;
                    size_t next_pos = 0;
                    status = csm_arg__parse_td_at(data, size, pos, 0, depth + 1u, &field_type,
                                                  &next_pos, NULL, NULL, 0u);
                    if (status != CSM_ARG_OK) {
                        goto done;
                    }
                    pos = next_pos;
                    cluster_fields[index].type = field_type;
                    cluster_field_count = index + 1u;
                    field_name = csm_arg_type_name(field_type);
                    cluster_fields[index].name = field_name;
                }
            }
            status = csm_arg__type_new_cluster(cluster_fields, count, &type);
        }
    } else if (code == CSM_ARG_TYPE_WAVEFORM) {
        uint16_t subtype;
        status = csm_arg__check_available(size, pos, 2u, "0x54 子类型");
        if (status != CSM_ARG_OK) {
            goto done;
        }
        subtype = csm_arg__get_u16(data + pos);
        pos += 2u;
        if (subtype != CSM_ARG_SUBTYPE_WAVEFORM && subtype != CSM_ARG_SUBTYPE_TIMESTAMP) {
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "0x54 的子类型 0x%04X 不在支持范围",
                                   (unsigned)subtype);
            goto done;
        }
        if (record) {
            if (subtype == CSM_ARG_SUBTYPE_TIMESTAMP) {
                status = csm_arg__type_new_simple(CSM_ARG_TYPE_WAVEFORM, subtype, &type);
            } else {
                status = csm_arg__type_new_waveform(NULL, &type);
            }
        } else {
            size_t next_pos = 0;
            const csm_arg_type_t *element = NULL;
            status = csm_arg__parse_td_at(data, size, pos, 0, depth + 1u, &inner_type,
                                          &next_pos, NULL, NULL, 0u);
            if (status != CSM_ARG_OK) {
                goto done;
            }
            pos = next_pos;
            if (subtype == CSM_ARG_SUBTYPE_TIMESTAMP) {
                status = csm_arg__type_new_simple(CSM_ARG_TYPE_WAVEFORM, subtype, &type);
            } else {
                if (csm_arg_type_code(inner_type) == CSM_ARG_TYPE_CLUSTER) {
                    size_t field_count = csm_arg_type_field_count(inner_type);
                    for (index = 0; index < field_count; ++index) {
                        csm_arg_str_view_t field_name =
                            csm_arg_type_field_name(inner_type, index);
                        const csm_arg_type_t *field_type =
                            csm_arg_type_field_type(inner_type, index);
                        if (field_name.len == 1u && field_name.data != NULL &&
                            field_name.data[0] == 'Y' && field_type != NULL &&
                            csm_arg_type_code(field_type) == CSM_ARG_TYPE_ARRAY) {
                            element = csm_arg_type_element(field_type);
                            break;
                        }
                    }
                }
                status = csm_arg__type_new_waveform(element, &type);
            }
            csm_arg_type_release(inner_type);
            inner_type = NULL;
        }
    } else if (code == CSM_ARG_TYPE_VARIANT) {
        status = csm_arg__type_new_simple(CSM_ARG_TYPE_VARIANT, 0u, &type);
    } else if (csm_arg__fixed_data_size(code) >= 0) {
        if (code == CSM_ARG_TYPE_NULL) {
            status = csm_arg__type_new_simple(CSM_ARG_TYPE_NULL, 0u, &type);
        } else if (code == CSM_ARG_TYPE_BOOLEAN) {
            status = csm_arg__type_new_simple(CSM_ARG_TYPE_BOOLEAN, 0u, &type);
        } else if (code == CSM_ARG_TYPE_REFNUM) {
            status = csm_arg__type_new_simple(CSM_ARG_TYPE_REFNUM, 0u, &type);
        } else {
            status = csm_arg__type_new_numeric(code, &type);
        }
    } else {
        status = csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                               "不支持的 LabVIEW 类型码 0x%02X（偏移 %zu）", (unsigned)code,
                               offset);
    }
    if (status != CSM_ARG_OK) {
        goto done;
    }

    if (record && csm_arg__is_numeric_family(code)) {
        /* blob 记录在 type_specific 之后插入 1 个字节 */
        pos += 1u;
    }
    if (pos > end) {
        status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "TD 的类型描述段越过记录结尾");
        goto done;
    }
    if (!is_typedef_record && (flags & CSM_ARG_FLAG_HAS_NAME) != 0u) {
        for (size_t skip = 0; skip < 2u; ++skip) {
            size_t start;
            size_t stop;
            size_t length;
            if (pos > SIZE_MAX - skip) {
                continue;
            }
            start = pos + skip;
            if (start >= end || start >= size) {
                continue;
            }
            length = data[start];
            if (length > SIZE_MAX - start - 1u) {
                continue;
            }
            stop = start + 1u + length;
            if (stop == end || stop == end - 1u) {
                name_data = (const char *)(data + start + 1u);
                name_len = length;
                pos = stop;
                name_found = 1;
                break;
            }
        }
    }
    if (name_found && name_len > 0u) {
        status = csm_arg__type_new_named(type,
                                         csm_arg_str_view_of(name_data, name_len),
                                         &named_type);
        if (status != CSM_ARG_OK) {
            goto done;
        }
        csm_arg_type_release(type);
        type = named_type;
        named_type = NULL;
    }

done:
    if (status == CSM_ARG_OK) {
        *type_out = type;
        type = NULL;
        if (next_offset != NULL) {
            *next_offset = end;
        }
        if (children_out != NULL) {
            *children_out = children.items;
            children.items = NULL;
            if (child_count_out != NULL) {
                *child_count_out = children.count;
            }
        } else if (child_count_out != NULL) {
            *child_count_out = 0;
        }
    }
    csm_arg_type_release(type);
    csm_arg_type_release(element_type);
    csm_arg_type_release(placeholder_type);
    csm_arg_type_release(inner_type);
    csm_arg_type_release(named_type);
    if (cluster_fields != NULL) {
        for (index = 0; index < cluster_field_count; ++index) {
            csm_arg_type_release((csm_arg_type_t *)cluster_fields[index].type);
        }
        free(cluster_fields);
    }
    free(enum_items);
    free(children.items);
    return status;
}

/* ---------------------------------------------------------------------------
 * 记录表解析与链接
 * ------------------------------------------------------------------------- */

typedef struct td_record_entry {
    csm_arg_type_t *type;
    uint16_t *children;
    size_t child_count;
} td_record_entry_t;

static csm_arg_status_t resolve_records(td_record_entry_t *records, size_t count,
                                        csm_arg_type_t **resolved, size_t *depths, size_t index,
                                        unsigned recursion)
{
    csm_arg_status_t status;
    const csm_arg_type_t *old_type;
    uint8_t code;
    size_t depth = 0;

    (void)count;
    if (resolved[index] != NULL) {
        return CSM_ARG_OK;
    }
    if (recursion > CSM_ARG_MAX_NESTING + 1u) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                             "记录表链接出的类型嵌套超过上限 %u",
                             (unsigned)CSM_ARG_MAX_NESTING);
    }
    old_type = records[index].type;
    if (old_type == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "记录表项缺少类型");
    }
    code = csm_arg_type_code(old_type);
    if (code == CSM_ARG_TYPE_ARRAY && records[index].child_count > 0u) {
        size_t child = records[index].children[0];
        csm_arg_type_t *base = NULL;
        csm_arg_type_t *named = NULL;
        csm_arg_str_view_t old_name;
        status = resolve_records(records, count, resolved, depths, child, recursion + 1u);
        if (status != CSM_ARG_OK) {
            return status;
        }
        depth = depths[child] + 1u;
        if (depth > CSM_ARG_MAX_NESTING) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                 "记录表链接出的类型嵌套 %zu 层，超过上限 %u", depth,
                                 (unsigned)CSM_ARG_MAX_NESTING);
        }
        status = csm_arg__type_new_array(resolved[child], csm_arg_type_ndims(old_type), &base);
        if (status != CSM_ARG_OK) {
            return status;
        }
        old_name = csm_arg_type_name(old_type);
        if (old_name.len > 0u) {
            status = csm_arg__type_new_named(base, old_name, &named);
            csm_arg_type_release(base);
            if (status != CSM_ARG_OK) {
                return status;
            }
            resolved[index] = named;
        } else {
            resolved[index] = base;
        }
        csm_arg_type_release(records[index].type);
        records[index].type = NULL;
        depths[index] = depth;
        return CSM_ARG_OK;
    }
    if (code == CSM_ARG_TYPE_CLUSTER && records[index].child_count > 0u) {
        size_t n = records[index].child_count;
        size_t k;
        csm_arg_field_t *fields;
        csm_arg_type_t *base = NULL;
        csm_arg_type_t *named = NULL;
        csm_arg_str_view_t old_name;
        if (n > 65535u) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇字段数 %zu 超过 65535", n);
        }
        fields = (csm_arg_field_t *)csm_arg__calloc(n, sizeof(*fields));
        if (fields == NULL) {
            return CSM_ARG_ERROR_NO_MEMORY;
        }
        for (k = 0; k < n; ++k) {
            size_t child = records[index].children[k];
            csm_arg_type_t *child_type;
            csm_arg_str_view_t child_name;
            status = resolve_records(records, count, resolved, depths, child, recursion + 1u);
            if (status != CSM_ARG_OK) {
                free(fields);
                return status;
            }
            if (depths[child] + 1u > depth) {
                depth = depths[child] + 1u;
            }
            child_type = resolved[child];
            child_name = csm_arg_type_name(child_type);
            fields[k].name = csm_arg_str_view_of(child_name.data != NULL ? child_name.data : "",
                                                 child_name.len);
            fields[k].type = child_type;
        }
        if (depth > CSM_ARG_MAX_NESTING) {
            free(fields);
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                 "记录表链接出的类型嵌套 %zu 层，超过上限 %u", depth,
                                 (unsigned)CSM_ARG_MAX_NESTING);
        }
        status = csm_arg__type_new_cluster(fields, n, &base);
        free(fields);
        if (status != CSM_ARG_OK) {
            return status;
        }
        old_name = csm_arg_type_name(old_type);
        if (old_name.len > 0u) {
            status = csm_arg__type_new_named(base, old_name, &named);
            csm_arg_type_release(base);
            if (status != CSM_ARG_OK) {
                return status;
            }
            resolved[index] = named;
        } else {
            resolved[index] = base;
        }
        if (records[index].type->has_typedef) {
            csm_arg__type_move_typedef(resolved[index], records[index].type);
        }
        csm_arg_type_release(records[index].type);
        records[index].type = NULL;
        depths[index] = depth;
        return CSM_ARG_OK;
    }
    resolved[index] = records[index].type;
    records[index].type = NULL;
    depths[index] = 0u;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__parse_record_table(const uint8_t *data, size_t size, size_t offset,
                                             uint32_t count, csm_arg_type_t **root,
                                             size_t *next_offset)
{
    csm_arg_status_t status = CSM_ARG_OK;
    td_record_entry_t *records = NULL;
    csm_arg_type_t **resolved = NULL;
    size_t *depths = NULL;
    size_t pos = offset;
    size_t index;

    if (root == NULL || next_offset == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "记录表输出为空指针");
    }
    *root = NULL;
    *next_offset = 0;
    if (count == 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "TD 记录数为 0");
    }
    status = csm_arg__check_count(count, 4u, (int64_t)size - (int64_t)offset, "TD 记录数");
    if (status != CSM_ARG_OK) {
        return status;
    }
    records = (td_record_entry_t *)csm_arg__calloc(count, sizeof(*records));
    if (records == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    resolved = (csm_arg_type_t **)csm_arg__calloc(count, sizeof(*resolved));
    if (resolved == NULL) {
        status = CSM_ARG_ERROR_NO_MEMORY;
        goto done;
    }
    depths = (size_t *)csm_arg__calloc(count, sizeof(*depths));
    if (depths == NULL) {
        status = CSM_ARG_ERROR_NO_MEMORY;
        goto done;
    }
    for (index = 0; index < (size_t)count; ++index) {
        csm_arg_type_t *type = NULL;
        uint16_t *children = NULL;
        size_t child_count = 0;
        size_t next = 0;
        size_t k;
        status = csm_arg__parse_td_at(data, size, pos, 1, 0u, &type, &next, &children,
                                      &child_count, 0u);
        if (status != CSM_ARG_OK) {
            goto done;
        }
        pos = next;
        for (k = 0; k < child_count; ++k) {
            if ((size_t)children[k] >= index) {
                unsigned bad_child = (unsigned)children[k];
                csm_arg_type_release(type);
                free(children);
                status = csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                       "记录 %zu 引用了未在它之前出现的子记录 %u", index,
                                       bad_child);
                goto done;
            }
        }
        records[index].type = type;
        records[index].children = children;
        records[index].child_count = child_count;
    }
    for (index = 0; index < (size_t)count; ++index) {
        status = resolve_records(records, (size_t)count, resolved, depths, index, 0u);
        if (status != CSM_ARG_OK) {
            goto done;
        }
    }
    *root = resolved[count - 1u];
    resolved[count - 1u] = NULL;
    *next_offset = pos;

done:
    if (resolved != NULL) {
        for (index = 0; index < (size_t)count; ++index) {
            csm_arg_type_release(resolved[index]);
        }
        free(resolved);
    }
    free(depths);
    if (records != NULL) {
        for (index = 0; index < (size_t)count; ++index) {
            csm_arg_type_release(records[index].type);
            free(records[index].children);
        }
        free(records);
    }
    if (status != CSM_ARG_OK) {
        *root = NULL;
        *next_offset = 0;
    }
    return status;
}

/* ---------------------------------------------------------------------------
 * 公共 TD 入口
 * ------------------------------------------------------------------------- */

csm_arg_status_t csm_arg_build_td(const csm_arg_type_t *type, csm_arg_bytes_t *td_bytes)
{
    csm_arg_buf_t buf;
    csm_arg_status_t status;

    if (td_bytes != NULL) {
        td_bytes->data = NULL;
        td_bytes->len = 0;
    }
    if (type == NULL || td_bytes == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "build_td 的参数为空指针");
    }
    csm_arg__buf_init(&buf);
    status = csm_arg__build_td_at(type, 0, NULL, 0u, &buf, 0u);
    if (status == CSM_ARG_OK) {
        status = csm_arg__bytes_out(td_bytes, buf.data, buf.len);
    }
    csm_arg__buf_free(&buf);
    if (status != CSM_ARG_OK) {
        td_bytes->data = NULL;
        td_bytes->len = 0;
    }
    return status;
}

csm_arg_status_t csm_arg_parse_td(const uint8_t *data, size_t size, size_t offset,
                                  csm_arg_type_t **type, size_t *next_offset)
{
    csm_arg_status_t status;
    csm_arg_type_t *result = NULL;
    size_t next = 0;

    if (type != NULL) {
        *type = NULL;
    }
    if (next_offset != NULL) {
        *next_offset = 0;
    }
    if (type == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "parse_td 的类型输出为空指针");
    }
    if (data == NULL && size != 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "parse_td 的数据指针为空");
    }
    status = csm_arg__parse_td_at(data, size, offset, 0, 0u, &result, &next, NULL, NULL, 0u);
    if (status != CSM_ARG_OK) {
        return status;
    }
    *type = result;
    if (next_offset != NULL) {
        *next_offset = next;
    }
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg_build_record_table(const csm_arg_type_t *type, csm_arg_bytes_t *records,
                                            size_t *record_count, size_t *root_index)
{
    csm_arg_buf_t buf;
    csm_arg_status_t status;
    uint16_t root = 0u;
    size_t count = 0u;

    if (records != NULL) {
        records->data = NULL;
        records->len = 0;
    }
    if (record_count != NULL) {
        *record_count = 0u;
    }
    if (root_index != NULL) {
        *root_index = 0u;
    }
    if (type == NULL || records == NULL || record_count == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT,
                             "build_record_table 的参数为空指针");
    }
    csm_arg__buf_init(&buf);
    status = csm_arg__build_record_table(type, &buf, &root, &count);
    if (status == CSM_ARG_OK) {
        status = csm_arg__bytes_out(records, buf.data, buf.len);
    }
    csm_arg__buf_free(&buf);
    if (status != CSM_ARG_OK) {
        records->data = NULL;
        records->len = 0;
        return status;
    }
    *record_count = count;
    if (root_index != NULL) {
        *root_index = (size_t)root;
    }
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg_parse_record_table(const uint8_t *data, size_t size, size_t offset,
                                            uint32_t record_count, csm_arg_type_t **root,
                                            size_t *next_offset)
{
    csm_arg_status_t status;
    size_t next = 0u;

    if (root != NULL) {
        *root = NULL;
    }
    if (next_offset != NULL) {
        *next_offset = 0u;
    }
    if (root == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT,
                             "parse_record_table 的类型输出为空指针");
    }
    if (data == NULL && size != 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT,
                             "parse_record_table 的数据指针为空");
    }
    status = csm_arg__parse_record_table(data, size, offset, record_count, root, &next);
    if (status == CSM_ARG_OK && next_offset != NULL) {
        *next_offset = next;
    }
    return status;
}

csm_arg_status_t csm_arg_build_record(const csm_arg_type_t *type, const uint16_t *child_indices,
                                      size_t child_count, csm_arg_bytes_t *record)
{
    csm_arg_buf_t buf;
    csm_arg_status_t status;
    uint8_t code;

    if (record != NULL) {
        record->data = NULL;
        record->len = 0;
    }
    if (type == NULL || record == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "build_record 的参数为空指针");
    }
    if (child_count != 0u && child_indices == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "build_record 的子记录索引为空指针");
    }
    code = csm_arg_type_code(type);
    if (code == CSM_ARG_TYPE_ARRAY && child_count != 1u) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组记录需要 1 个子记录索引，得到 %zu 个",
                             child_count);
    }
    if (code != CSM_ARG_TYPE_ARRAY && code != CSM_ARG_TYPE_CLUSTER && child_count != 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型码 0x%02X 的记录不接受子记录索引",
                             (unsigned)code);
    }
    csm_arg__buf_init(&buf);
    status = csm_arg__build_td_at(type, 1, child_indices, child_count, &buf, 0u);
    if (status == CSM_ARG_OK) {
        status = csm_arg__bytes_out(record, buf.data, buf.len);
    }
    csm_arg__buf_free(&buf);
    if (status != CSM_ARG_OK) {
        record->data = NULL;
        record->len = 0;
    }
    return status;
}
