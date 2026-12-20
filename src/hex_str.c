#include "internal.h"

static int hex_nibble(unsigned char ch)
{
    if (ch >= '0' && ch <= '9') {
        return (int)(ch - '0');
    }
    if (ch >= 'a' && ch <= 'f') {
        return (int)(ch - 'a' + 10);
    }
    if (ch >= 'A' && ch <= 'F') {
        return (int)(ch - 'A' + 10);
    }
    return -1;
}

csm_arg_status_t csm_arg_convert_data_to_hexstr(const csm_arg_value_t *variant,
                                                const csm_arg_type_t *type,
                                                const csm_arg_variant_attribute_view_t *attributes,
                                                size_t attribute_count,
                                                csm_arg_str_t *hex_string)
{
    static const char prefix[] = "<HEXSTR>";
    static const char digits[] = "0123456789ABCDEF";
    csm_arg_bytes_t blob;
    csm_arg_status_t st;
    char *text;
    size_t total;
    size_t index;

    if (hex_string == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串输出为空指针");
    }
    hex_string->data = NULL;
    hex_string->len = 0;
    if (attributes == NULL && attribute_count != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "属性列表为空指针");
    }
    blob.data = NULL;
    blob.len = 0;
    st = csm_arg_build_blob(variant, type, attributes, attribute_count, &blob);
    if (st != CSM_ARG_OK) {
        csm_arg_bytes_free(&blob);
        return st;
    }
    if (blob.len > (SIZE_MAX - sizeof(prefix)) / 2u) {
        csm_arg_bytes_free(&blob);
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    total = (sizeof(prefix) - 1u) + blob.len * 2u;
    text = (char *)csm_arg__malloc(total + 1u);
    if (text == NULL) {
        csm_arg_bytes_free(&blob);
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    memcpy(text, prefix, sizeof(prefix) - 1u);
    for (index = 0; index < blob.len; ++index) {
        uint8_t value = blob.data[index];
        text[(sizeof(prefix) - 1u) + index * 2u] = digits[value >> 4];
        text[(sizeof(prefix) - 1u) + index * 2u + 1u] = digits[value & 0x0Fu];
    }
    text[total] = '\0';
    hex_string->data = text;
    hex_string->len = total;
    csm_arg_bytes_free(&blob);
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg_convert_hexstr_to_data(csm_arg_str_view_t hex_string, int with_type,
                                                csm_arg_hexstr_result_t *result)
{
    csm_arg_str_view_t trimmed;
    csm_arg_str_t marker;
    csm_arg_str_view_t body;
    csm_arg_status_t st;
    uint8_t *raw;
    size_t raw_capacity;
    size_t raw_len = 0;
    size_t index = 0;
    int invalid = 0;
    csm_arg_value_t *value = NULL;
    csm_arg_type_t *type = NULL;
    csm_arg_decoded_attribute_t *attributes = NULL;
    size_t attribute_count = 0;

    if (result == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "解码结果为空指针");
    }
    result->value = NULL;
    result->type = NULL;
    result->attributes = NULL;
    result->attribute_count = 0;
    if (hex_string.data == NULL && hex_string.len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串视图无效");
    }

    trimmed = csm_arg__trim(hex_string);
    marker.data = NULL;
    marker.len = 0;
    body.data = NULL;
    body.len = 0;
    st = csm_arg_split_argument_type(trimmed, &marker, &body);
    if (st != CSM_ARG_OK) {
        return st;
    }
    if (marker.len != 0 &&
        !csm_arg__view_iequal(csm_arg_str_view_of(marker.data, marker.len),
                              csm_arg_str_view_cstr(CSM_ARG_HEXSTR))) {
        csm_arg_str_free(&marker);
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "参数的类型标记不是 <HEXSTR>");
    }
    csm_arg_str_free(&marker);
    body = csm_arg__trim(body);
    if (body.len == 0) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "HEXSTR 参数内容为空");
    }

    raw_capacity = body.len / 2u + 1u;
    raw = (uint8_t *)csm_arg__malloc(raw_capacity);
    if (raw == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    while (index < body.len) {
        unsigned char ch = (unsigned char)body.data[index];
        int high;
        int low;

        if (csm_arg__ascii_is_space((int)ch)) {
            ++index;
            continue;
        }
        if (index + 1u >= body.len) {
            invalid = 1;
            break;
        }
        high = hex_nibble((unsigned char)body.data[index]);
        low = hex_nibble((unsigned char)body.data[index + 1u]);
        if (high < 0 || low < 0) {
            invalid = 1;
            break;
        }
        raw[raw_len++] = (uint8_t)((high << 4) | low);
        index += 2u;
    }
    if (invalid) {
        free(raw);
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "HEXSTR 参数不是合法的十六进制字符串");
    }
    st = csm_arg_decode_blob(raw, raw_len, 0, &value, &type, &attributes, &attribute_count);
    free(raw);
    if (st != CSM_ARG_OK) {
        return st;
    }
    if (with_type != 0) {
        result->value = value;
        result->type = type;
        result->attributes = attributes;
        result->attribute_count = attribute_count;
        return CSM_ARG_OK;
    }
    if (type != NULL) {
        csm_arg_type_release(type);
    }
    if (attributes != NULL) {
        csm_arg_decoded_attributes_free(attributes, attribute_count);
    }
    result->value = value;
    result->type = NULL;
    result->attributes = NULL;
    result->attribute_count = 0;
    return CSM_ARG_OK;
}

void csm_arg_hexstr_result_free(csm_arg_hexstr_result_t *result)
{
    if (result == NULL) {
        return;
    }
    if (result->value != NULL) {
        csm_arg_value_release(result->value);
    }
    if (result->type != NULL) {
        csm_arg_type_release(result->type);
    }
    if (result->attributes != NULL) {
        csm_arg_decoded_attributes_free(result->attributes, result->attribute_count);
    }
    result->value = NULL;
    result->type = NULL;
    result->attributes = NULL;
    result->attribute_count = 0;
}
