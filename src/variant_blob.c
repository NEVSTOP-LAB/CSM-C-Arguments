#include "variant_internal.h"

static const uint8_t g_variant_cookie[4] = {0x26, 0x00, 0x80, 0x00};

/* ---------------------------------------------------------------------------
 * 头部与属性表
 * ------------------------------------------------------------------------- */

static csm_arg_status_t check_header(const uint8_t *data, size_t size, size_t offset,
                                     uint32_t *count_out)
{
    csm_arg_status_t status;
    uint32_t count;

    status = csm_arg__check_available(size, offset, 8u, "variant 头部");
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (memcmp(data + offset, g_variant_cookie, sizeof(g_variant_cookie)) != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                             "variant 的 cookie 不是 26008000，实际为 %02X%02X%02X%02X",
                             (unsigned)data[offset], (unsigned)data[offset + 1u],
                             (unsigned)data[offset + 2u], (unsigned)data[offset + 3u]);
    }
    count = csm_arg__get_u32(data + offset + 4u);
    if (count == 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "variant blob 声明的 TD 记录数为 0");
    }
    *count_out = count;
    return CSM_ARG_OK;
}

static csm_arg_status_t check_roots_links(const uint8_t *data, size_t size, size_t offset,
                                          uint32_t count, size_t *next_offset)
{
    csm_arg_status_t status;
    uint16_t roots;
    uint16_t links;

    status = csm_arg__check_available(size, offset, 4u, "n_roots");
    if (status != CSM_ARG_OK) {
        return status;
    }
    roots = csm_arg__get_u16(data + offset);
    links = csm_arg__get_u16(data + offset + 2u);
    if (roots != 1u) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "variant 声明的根个数为 %u，应为 1",
                             (unsigned)roots);
    }
    if ((uint32_t)links != count - 1u) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "variant 声明的链接数为 %u，应为 %u",
                             (unsigned)links, (unsigned)(count - 1u));
    }
    *next_offset = offset + 4u;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__parse_attributes(const uint8_t *data, size_t size, size_t offset,
                                           unsigned depth,
                                           csm_arg_parsed_attribute_t **attributes_out,
                                           size_t *attribute_count_out, size_t *next_offset)
{
    csm_arg_status_t status;
    uint32_t count;
    csm_arg_parsed_attribute_t *attributes = NULL;
    size_t pos;
    size_t index;

    if (attributes_out == NULL || attribute_count_out == NULL || next_offset == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "属性表输出为空指针");
    }
    *attributes_out = NULL;
    *attribute_count_out = 0;
    *next_offset = 0;

    status = csm_arg__check_depth(depth);
    if (status != CSM_ARG_OK) {
        return status;
    }
    status = csm_arg__check_available(size, offset, 4u, "variant 属性个数");
    if (status != CSM_ARG_OK) {
        return status;
    }
    count = csm_arg__get_u32(data + offset);
    if (count > CSM_ARG_MAX_ATTRIBUTES) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "variant 属性个数 %u 超过上限 %u",
                             (unsigned)count, (unsigned)CSM_ARG_MAX_ATTRIBUTES);
    }
    status = csm_arg__check_count(count, 8u, (int64_t)size - (int64_t)offset - 4,
                                  "variant 属性个数");
    if (status != CSM_ARG_OK) {
        return status;
    }
    pos = offset + 4u;
    if (count != 0u) {
        attributes = (csm_arg_parsed_attribute_t *)csm_arg__calloc(count, sizeof(*attributes));
        if (attributes == NULL) {
            return CSM_ARG_ERROR_NO_MEMORY;
        }
    }
    for (index = 0; index < (size_t)count; ++index) {
        uint32_t length;
        size_t blob_len = 0u;
        status = csm_arg__check_available(size, pos, 4u, "属性名长度");
        if (status != CSM_ARG_OK) {
            free(attributes);
            return status;
        }
        length = csm_arg__get_u32(data + pos);
        status = csm_arg__check_text_length((int64_t)length, (int64_t)size - (int64_t)pos - 4,
                                            "属性名");
        if (status != CSM_ARG_OK) {
            free(attributes);
            return status;
        }
        pos += 4u;
        status = csm_arg__check_available(size, pos, (uint64_t)length, "属性名");
        if (status != CSM_ARG_OK) {
            free(attributes);
            return status;
        }
        attributes[index].name.data = (const char *)(data + pos);
        attributes[index].name.len = (size_t)length;
        pos += (size_t)length;
        status = csm_arg__blob_size_at(data, size, pos, depth + 1u, &blob_len);
        if (status != CSM_ARG_OK) {
            free(attributes);
            return status;
        }
        attributes[index].blob.data = data + pos;
        attributes[index].blob.len = blob_len;
        pos += blob_len;
    }
    *attributes_out = attributes;
    *attribute_count_out = (size_t)count;
    *next_offset = pos;
    return CSM_ARG_OK;
}

/* ---------------------------------------------------------------------------
 * parse_blob 内部部件
 * ------------------------------------------------------------------------- */

void csm_arg__blob_parts_free(csm_arg_blob_parts_t *parts)
{
    if (parts == NULL) {
        return;
    }
    csm_arg_type_release(parts->type);
    free(parts->attributes);
    memset(parts, 0, sizeof(*parts));
}

csm_arg_status_t csm_arg__parse_blob_parts(const uint8_t *data, size_t size, size_t offset,
                                           csm_arg_blob_parts_t *parts)
{
    csm_arg_status_t status;
    uint32_t count = 0u;
    csm_arg_type_t *root = NULL;
    csm_arg_parsed_attribute_t *attributes = NULL;
    size_t attribute_count = 0u;
    size_t pos;
    size_t data_end_offset = 0u;
    size_t next = 0u;

    if (parts == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "blob 输出为空指针");
    }
    memset(parts, 0, sizeof(*parts));
    if (data == NULL && size != 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "blob 数据指针为空");
    }
    status = check_header(data, size, offset, &count);
    if (status != CSM_ARG_OK) {
        return status;
    }
    status = csm_arg__parse_record_table(data, size, offset + 8u, count, &root, &pos);
    if (status != CSM_ARG_OK) {
        return status;
    }
    status = check_roots_links(data, size, pos, count, &pos);
    if (status != CSM_ARG_OK) {
        csm_arg_type_release(root);
        return status;
    }
    status = csm_arg__data_end(root, data, size, pos, 0u, &data_end_offset);
    if (status != CSM_ARG_OK) {
        csm_arg_type_release(root);
        return status;
    }
    status = csm_arg__parse_attributes(data, size, data_end_offset, 0u, &attributes,
                                       &attribute_count, &next);
    if (status != CSM_ARG_OK) {
        csm_arg_type_release(root);
        return status;
    }
    parts->type = root;
    parts->data_offset = pos;
    parts->data_len = data_end_offset - pos;
    parts->size = next - offset;
    parts->attributes = attributes;
    parts->attribute_count = attribute_count;
    return CSM_ARG_OK;
}

/* ---------------------------------------------------------------------------
 * blob_size
 * ------------------------------------------------------------------------- */

csm_arg_status_t csm_arg__blob_size_at(const uint8_t *data, size_t size, size_t offset,
                                       unsigned depth, size_t *out_size)
{
    csm_arg_status_t status;
    uint32_t count = 0u;
    csm_arg_type_t *root = NULL;
    csm_arg_parsed_attribute_t *attributes = NULL;
    size_t attribute_count = 0u;
    size_t pos;
    size_t data_end_offset = 0u;
    size_t next = 0u;

    if (out_size == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "blob_size 输出为空指针");
    }
    *out_size = 0u;
    if (data == NULL && size != 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "blob_size 数据指针为空");
    }
    status = csm_arg__check_depth(depth);
    if (status != CSM_ARG_OK) {
        return status;
    }
    status = check_header(data, size, offset, &count);
    if (status != CSM_ARG_OK) {
        return status;
    }
    status = csm_arg__parse_record_table(data, size, offset + 8u, count, &root, &pos);
    if (status != CSM_ARG_OK) {
        return status;
    }
    status = check_roots_links(data, size, pos, count, &pos);
    if (status != CSM_ARG_OK) {
        csm_arg_type_release(root);
        return status;
    }
    status = csm_arg__data_end(root, data, size, pos, depth, &data_end_offset);
    if (status != CSM_ARG_OK) {
        csm_arg_type_release(root);
        return status;
    }
    csm_arg_type_release(root);
    status = csm_arg__parse_attributes(data, size, data_end_offset, depth, &attributes,
                                       &attribute_count, &next);
    if (status != CSM_ARG_OK) {
        return status;
    }
    free(attributes);
    *out_size = next - offset;
    return CSM_ARG_OK;
}

/* ---------------------------------------------------------------------------
 * decode_blob
 * ------------------------------------------------------------------------- */

static csm_arg_status_t decode_blob_at(const uint8_t *data, size_t size, size_t offset,
                                       unsigned depth, csm_arg_value_t **value_out,
                                       csm_arg_type_t **type_out,
                                       csm_arg_decoded_attribute_t **attributes_out,
                                       size_t *attribute_count_out)
{
    csm_arg_status_t status;
    csm_arg_blob_parts_t parts;
    csm_arg_value_t *value = NULL;
    csm_arg_decoded_attribute_t *decoded = NULL;
    size_t decoded_count = 0u;
    size_t next = 0u;
    size_t index;

    if (value_out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "decode_blob 的值输出为空指针");
    }
    *value_out = NULL;
    if (type_out != NULL) {
        *type_out = NULL;
    }
    if (attributes_out != NULL) {
        *attributes_out = NULL;
    }
    if (attribute_count_out != NULL) {
        *attribute_count_out = 0u;
    }
    if (data == NULL && size != 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "decode_blob 数据指针为空");
    }
    memset(&parts, 0, sizeof(parts));
    status = csm_arg__check_depth(depth);
    if (status != CSM_ARG_OK) {
        return status;
    }
    status = csm_arg__parse_blob_parts(data, size, offset, &parts);
    if (status != CSM_ARG_OK) {
        return status;
    }
    status = csm_arg__decode_data_at(parts.type, data + parts.data_offset, parts.data_len, 0u,
                                     0u, &value, &next);
    if (status != CSM_ARG_OK) {
        goto done;
    }
    if (parts.attribute_count != 0u && attributes_out != NULL) {
        if (parts.attribute_count > SIZE_MAX / sizeof(*decoded)) {
            status = csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
            goto done;
        }
        decoded = (csm_arg_decoded_attribute_t *)csm_arg__calloc(parts.attribute_count,
                                                                 sizeof(*decoded));
        if (decoded == NULL) {
            status = CSM_ARG_ERROR_NO_MEMORY;
            goto done;
        }
    }
    for (index = 0; index < parts.attribute_count; ++index) {
        csm_arg_value_t *item_value = NULL;
        csm_arg_type_t *item_type = NULL;
        status = decode_blob_at(parts.attributes[index].blob.data,
                                parts.attributes[index].blob.len, 0u, depth + 1u, &item_value,
                                &item_type, NULL, NULL);
        if (status != CSM_ARG_OK) {
            goto done;
        }
        if (attributes_out != NULL) {
            status = csm_arg__str_out(&decoded[index].name, parts.attributes[index].name.data,
                                      parts.attributes[index].name.len);
            if (status != CSM_ARG_OK) {
                csm_arg_value_release(item_value);
                csm_arg_type_release(item_type);
                goto done;
            }
            decoded[index].value = item_value;
            decoded[index].type = item_type;
            decoded_count = index + 1u;
        } else {
            csm_arg_value_release(item_value);
            csm_arg_type_release(item_type);
        }
    }
    *value_out = value;
    value = NULL;
    if (type_out != NULL) {
        *type_out = parts.type;
        parts.type = NULL;
    }
    if (attributes_out != NULL) {
        *attributes_out = decoded;
        decoded = NULL;
        if (attribute_count_out != NULL) {
            *attribute_count_out = decoded_count;
        }
    } else if (attribute_count_out != NULL) {
        *attribute_count_out = 0u;
    }
    status = CSM_ARG_OK;

done:
    if (status != CSM_ARG_OK) {
        csm_arg_value_release(value);
        if (decoded != NULL) {
            size_t cleanup_index;
            for (cleanup_index = 0; cleanup_index < decoded_count; ++cleanup_index) {
                csm_arg_str_free(&decoded[cleanup_index].name);
                csm_arg_value_release(decoded[cleanup_index].value);
                csm_arg_type_release(decoded[cleanup_index].type);
            }
            free(decoded);
        }
        *value_out = NULL;
        if (type_out != NULL) {
            *type_out = NULL;
        }
        if (attributes_out != NULL) {
            *attributes_out = NULL;
        }
        if (attribute_count_out != NULL) {
            *attribute_count_out = 0u;
        }
    }
    csm_arg__blob_parts_free(&parts);
    return status;
}

/* ---------------------------------------------------------------------------
 * 公共入口
 * ------------------------------------------------------------------------- */

csm_arg_status_t csm_arg_build_blob(const csm_arg_value_t *value, const csm_arg_type_t *type,
                                    const csm_arg_variant_attribute_view_t *attributes,
                                    size_t attribute_count, csm_arg_bytes_t *blob)
{
    csm_arg_status_t status = CSM_ARG_OK;
    csm_arg_type_t *inferred = NULL;
    const csm_arg_type_t *use_type = type;
    csm_arg_buf_t records;
    csm_arg_buf_t out;
    uint16_t root_index = 0u;
    size_t count = 0u;
    size_t index;

    if (blob != NULL) {
        blob->data = NULL;
        blob->len = 0u;
    }
    if (blob == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "build_blob 的输出为空指针");
    }
    if (attribute_count != 0u && attributes == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "build_blob 的属性数组为空指针");
    }
    if (attribute_count > (size_t)UINT32_MAX) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "variant 属性个数过多");
    }
    for (index = 0; index < attribute_count; ++index) {
        if (attributes[index].name.data == NULL && attributes[index].name.len != 0) {
            return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "属性名字符串视图无效");
        }
        if (attributes[index].blob.data == NULL && attributes[index].blob.len != 0) {
            return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "属性 blob 指针为空");
        }
        if (attributes[index].name.len > (size_t)UINT32_MAX) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "属性名过长");
        }
        {
            size_t blob_len = 0u;
            status = csm_arg__blob_size_at(attributes[index].blob.data,
                                           attributes[index].blob.len, 0u, 1u, &blob_len);
            if (status != CSM_ARG_OK) {
                return status;
            }
            if (blob_len != attributes[index].blob.len) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                     "属性的 %zu 字节不是一个完整 variant blob",
                                     attributes[index].blob.len);
            }
        }
    }
    if (use_type == NULL) {
        status = csm_arg_type_infer(value, &inferred);
        if (status != CSM_ARG_OK) {
            return status;
        }
        use_type = inferred;
    }
    csm_arg__buf_init(&records);
    csm_arg__buf_init(&out);
    status = csm_arg__build_record_table(use_type, &records, &root_index, &count);
    if (status != CSM_ARG_OK) {
        goto done;
    }
    if (count == 0u || count - 1u > 65535u) {
        status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "TD 记录数 %zu 超出可编码范围", count);
        goto done;
    }
    status = csm_arg__buf_append(&out, g_variant_cookie, sizeof(g_variant_cookie));
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append_u32(&out, (uint32_t)count);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append(&out, records.data, records.len);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append_u16(&out, 1u);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append_u16(&out, (uint16_t)(count - 1u));
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__encode_data_at(use_type, value, 0u, &out);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append_u32(&out, (uint32_t)attribute_count);
    }
    for (index = 0; status == CSM_ARG_OK && index < attribute_count; ++index) {
        status = csm_arg__buf_append_u32(&out, (uint32_t)attributes[index].name.len);
        if (status == CSM_ARG_OK) {
            status = csm_arg__buf_append(&out, attributes[index].name.data,
                                         attributes[index].name.len);
        }
        if (status == CSM_ARG_OK) {
            status = csm_arg__buf_append(&out, attributes[index].blob.data,
                                         attributes[index].blob.len);
        }
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__bytes_out(blob, out.data, out.len);
    }

done:
    csm_arg__buf_free(&records);
    csm_arg__buf_free(&out);
    csm_arg_type_release(inferred);
    if (status != CSM_ARG_OK) {
        blob->data = NULL;
        blob->len = 0u;
    }
    return status;
}

csm_arg_status_t csm_arg_parse_blob(const uint8_t *data, size_t size, size_t offset,
                                    csm_arg_parsed_variant_t *parsed)
{
    csm_arg_status_t status;
    csm_arg_blob_parts_t parts;

    if (parsed == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "parse_blob 的输出为空指针");
    }
    memset(parsed, 0, sizeof(*parsed));
    if (data == NULL && size != 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "parse_blob 的数据指针为空");
    }
    memset(&parts, 0, sizeof(parts));
    status = csm_arg__parse_blob_parts(data, size, offset, &parts);
    if (status != CSM_ARG_OK) {
        return status;
    }
    parsed->type = parts.type;
    parsed->data.data = data + parts.data_offset;
    parsed->data.len = parts.data_len;
    parsed->data_offset = parts.data_offset;
    parsed->size = parts.size;
    parsed->attributes = parts.attributes;
    parsed->attribute_count = parts.attribute_count;
    memset(&parts, 0, sizeof(parts));
    return CSM_ARG_OK;
}

void csm_arg_parsed_variant_free(csm_arg_parsed_variant_t *parsed)
{
    if (parsed == NULL) {
        return;
    }
    csm_arg_type_release(parsed->type);
    free(parsed->attributes);
    memset(parsed, 0, sizeof(*parsed));
}

csm_arg_status_t csm_arg_blob_size(const uint8_t *data, size_t size, size_t offset,
                                   size_t *blob_size)
{
    if (blob_size == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "blob_size 的输出为空指针");
    }
    *blob_size = 0u;
    if (data == NULL && size != 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "blob_size 的数据指针为空");
    }
    return csm_arg__blob_size_at(data, size, offset, 0u, blob_size);
}

csm_arg_status_t csm_arg_decode_blob(const uint8_t *data, size_t size, size_t offset,
                                     csm_arg_value_t **value, csm_arg_type_t **type,
                                     csm_arg_decoded_attribute_t **attributes,
                                     size_t *attribute_count)
{
    if (value != NULL) {
        *value = NULL;
    }
    if (type != NULL) {
        *type = NULL;
    }
    if (attributes != NULL) {
        *attributes = NULL;
    }
    if (attribute_count != NULL) {
        *attribute_count = 0u;
    }
    if (value == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "decode_blob 的值输出为空指针");
    }
    if (data == NULL && size != 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "decode_blob 的数据指针为空");
    }
    return decode_blob_at(data, size, offset, 0u, value, type, attributes, attribute_count);
}

void csm_arg_decoded_attributes_free(csm_arg_decoded_attribute_t *attributes, size_t count)
{
    size_t index;
    if (attributes == NULL) {
        return;
    }
    for (index = 0; index < count; ++index) {
        csm_arg_str_free(&attributes[index].name);
        csm_arg_value_release(attributes[index].value);
        csm_arg_type_release(attributes[index].type);
    }
    free(attributes);
}

csm_arg_status_t csm_arg_split_blob(const uint8_t *data, size_t size, size_t offset,
                                    csm_arg_type_t **type, csm_arg_bytes_view_t *payload)
{
    csm_arg_status_t status;
    csm_arg_blob_parts_t parts;

    if (type != NULL) {
        *type = NULL;
    }
    if (payload != NULL) {
        payload->data = NULL;
        payload->len = 0u;
    }
    if (type == NULL || payload == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "split_blob 的输出为空指针");
    }
    if (data == NULL && size != 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "split_blob 的数据指针为空");
    }
    memset(&parts, 0, sizeof(parts));
    status = csm_arg__parse_blob_parts(data, size, offset, &parts);
    if (status != CSM_ARG_OK) {
        return status;
    }
    *type = parts.type;
    parts.type = NULL;
    payload->data = data + parts.data_offset;
    payload->len = parts.data_len;
    csm_arg__blob_parts_free(&parts);
    return CSM_ARG_OK;
}
