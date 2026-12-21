#include "internal.h"

#include "csm_massdata.h"

static const char *massdata_status_name(csm_massdata_status_t status)
{
    switch (status) {
    case CSM_MASSDATA_OK:
        return "OK";
    case CSM_MASSDATA_ERR_INVALID_ARG:
        return "ERR_INVALID_ARG";
    case CSM_MASSDATA_ERR_BUFFER_TOO_SMALL:
        return "ERR_BUFFER_TOO_SMALL";
    case CSM_MASSDATA_ERR_PARSE:
        return "ERR_PARSE";
    case CSM_MASSDATA_ERR_OVERWRITTEN:
        return "ERR_OVERWRITTEN";
    case CSM_MASSDATA_ERR_CACHE_TOO_SMALL:
        return "ERR_CACHE_TOO_SMALL";
    case CSM_MASSDATA_ERR_NO_MEMORY:
        return "ERR_NO_MEMORY";
    case CSM_MASSDATA_ERR_IO:
        return "ERR_IO";
    case CSM_MASSDATA_ERR_ABI_MISMATCH:
        return "ERR_ABI_MISMATCH";
    case CSM_MASSDATA_ERR_ARENA_NAME:
        return "ERR_ARENA_NAME";
    default:
        return "UNKNOWN";
    }
}

static csm_arg_status_t massdata_status_fail(csm_massdata_status_t status)
{
    return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "MassData 共享核心返回 %s(%d)",
                         massdata_status_name(status), (int)status);
}

static csm_arg_status_t massdata_encode(const void *data, size_t size,
                                        csm_arg_str_view_t data_type, int with_data_type,
                                        csm_arg_str_t *argument)
{
    char *type_text = NULL;
    char buffer[CSM_ARG_MASSDATA_MAX_ARGUMENT_LEN];
    const char *terminator;
    csm_massdata_status_t core_status;
    csm_arg_status_t st;
    size_t text_len;

    if (argument == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串输出为空指针");
    }
    argument->data = NULL;
    argument->len = 0;
    if (data == NULL && size != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "MassData 数据为空指针");
    }
    if (with_data_type != 0) {
        if (data_type.data == NULL && data_type.len != 0) {
            return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串视图无效");
        }
        if (data_type.len != 0 &&
            memchr(data_type.data, '\0', data_type.len) != NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "MassData 的 DataType 不能包含 NUL 字符");
        }
        if (data_type.len == SIZE_MAX) {
            return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
        }
        type_text = (char *)csm_arg__malloc(data_type.len + 1u);
        if (type_text == NULL) {
            return CSM_ARG_ERROR_NO_MEMORY;
        }
        if (data_type.len != 0) {
            memcpy(type_text, data_type.data, data_type.len);
        }
        type_text[data_type.len] = '\0';
    }

    buffer[0] = '\0';
    if (with_data_type != 0) {
        core_status = CSM_ConvertMassDataToArgumentWithDataType(
            size != 0 ? data : NULL, size, type_text, buffer, sizeof(buffer));
    } else {
        core_status = CSM_ConvertMassDataToArgument(size != 0 ? data : NULL, size, buffer,
                                                    sizeof(buffer));
    }
    if (type_text != NULL) {
        free(type_text);
    }
    if (core_status != CSM_MASSDATA_OK) {
        return massdata_status_fail(core_status);
    }
    terminator = (const char *)memchr(buffer, '\0', sizeof(buffer));
    if (terminator == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "MassData 共享核心返回的参数未终止");
    }
    text_len = (size_t)(terminator - buffer);
    st = csm_arg__str_out(argument, buffer, text_len);
    return st;
}

csm_arg_status_t csm_arg_convert_massdata_to_argument(const void *data, size_t size,
                                                      csm_arg_str_t *argument)
{
    csm_arg_str_view_t empty_type;

    empty_type.data = NULL;
    empty_type.len = 0;
    return massdata_encode(data, size, empty_type, 0, argument);
}

csm_arg_status_t csm_arg_convert_massdata_to_argument_with_datatype(
    const void *data, size_t size, csm_arg_str_view_t data_type, csm_arg_str_t *argument)
{
    return massdata_encode(data, size, data_type, 1, argument);
}

csm_arg_status_t csm_arg_convert_argument_to_massdata(csm_arg_str_view_t argument,
                                                      csm_arg_bytes_t *data)
{
    char *c_argument;
    const char *nul;
    size_t effective_len;
    size_t required = 0;
    size_t attempt;
    csm_massdata_status_t core_status;

    if (data == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字节输出为空指针");
    }
    data->data = NULL;
    data->len = 0;
    if (argument.data == NULL && argument.len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串视图无效");
    }
    if (argument.len == 0) {
        return csm_arg__bytes_out(data, NULL, 0);
    }

    /* Copy as a NUL-terminated C string; bytes after an embedded NUL are
     * ignored, matching Python ctypes c_char_p truncation. */
    effective_len = argument.len;
    nul = (const char *)memchr(argument.data, '\0', argument.len);
    if (nul != NULL) {
        effective_len = (size_t)(nul - argument.data);
    }
    if (effective_len == SIZE_MAX) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    c_argument = (char *)csm_arg__malloc(effective_len + 1u);
    if (c_argument == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    if (effective_len != 0) {
        memcpy(c_argument, argument.data, effective_len);
    }
    c_argument[effective_len] = '\0';

    core_status = CSM_MassDataResolveArgument(c_argument, &required, NULL);
    if (core_status != CSM_MASSDATA_OK) {
        free(c_argument);
        return massdata_status_fail(core_status);
    }

    for (attempt = 0; attempt < 2u; ++attempt) {
        uint8_t *buffer = NULL;
        size_t out_size = 0;

        if (required != 0) {
            buffer = (uint8_t *)csm_arg__malloc(required);
            if (buffer == NULL) {
                free(c_argument);
                return CSM_ARG_ERROR_NO_MEMORY;
            }
        }
        core_status = CSM_ConvertArgumentToMassData(c_argument, buffer, required, &out_size);
        if (core_status == CSM_MASSDATA_OK) {
            free(c_argument);
            if (out_size == 0) {
                free(buffer);
                return csm_arg__bytes_out(data, NULL, 0);
            }
            if (out_size > required) {
                free(buffer);
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                     "MassData 共享核心返回的数据长度超出读取缓冲区");
            }
            data->data = buffer;
            data->len = out_size;
            return CSM_ARG_OK;
        }
        if (core_status == CSM_MASSDATA_ERR_BUFFER_TOO_SMALL && out_size > required) {
            free(buffer);
            required = out_size;
            continue;
        }
        free(buffer);
        free(c_argument);
        return massdata_status_fail(core_status);
    }
    free(c_argument);
    return massdata_status_fail(CSM_MASSDATA_ERR_BUFFER_TOO_SMALL);
}

csm_arg_status_t csm_arg_massdata_data_type_string(csm_arg_str_view_t argument,
                                                   csm_arg_str_t *data_type)
{
    static const char marker[] = "DataType:";
    const size_t marker_len = sizeof(marker) - 1u;
    size_t index;
    size_t start;
    size_t end;

    if (data_type == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串输出为空指针");
    }
    data_type->data = NULL;
    data_type->len = 0;
    if (argument.data == NULL && argument.len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串视图无效");
    }
    if (argument.len < marker_len) {
        return csm_arg__str_out(data_type, NULL, 0);
    }
    for (index = 0; index + marker_len <= argument.len; ++index) {
        if (memcmp(argument.data + index, marker, marker_len) == 0) {
            start = index + marker_len;
            end = start;
            while (end < argument.len && argument.data[end] != ';') {
                ++end;
            }
            return csm_arg__str_out(data_type, argument.data + start, end - start);
        }
    }
    return csm_arg__str_out(data_type, NULL, 0);
}

csm_arg_status_t csm_arg_config_massdata_parameter_cache_size(size_t size, int reset)
{
    csm_massdata_status_t core_status;

    if (reset != 0 && reset != 1) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "MassData 的 reset 必须是布尔值");
    }
    if (size == 0 || size > CSM_ARG_MASSDATA_MAX_CACHE_SIZE) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                             "MassData 缓存容量 %llu 超出范围 [1, %llu]",
                             (unsigned long long)size,
                             (unsigned long long)CSM_ARG_MASSDATA_MAX_CACHE_SIZE);
    }
    core_status = CSM_ConfigMassDataParameterCacheSize((int32_t)size, reset != 0 ? 1 : 0);
    if (core_status != CSM_MASSDATA_OK) {
        return massdata_status_fail(core_status);
    }
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg_massdata_parameter_status(csm_arg_massdata_operation_t *active_read,
                                                   csm_arg_massdata_operation_t *active_write,
                                                   size_t *cache_size)
{
    csm_massdata_operation_t read_op;
    csm_massdata_operation_t write_op;
    int32_t capacity = 0;
    csm_massdata_status_t core_status;

    memset(&read_op, 0, sizeof(read_op));
    memset(&write_op, 0, sizeof(write_op));
    if (active_read != NULL) {
        active_read->start = 0;
        active_read->size = 0;
        active_read->total = 0;
    }
    if (active_write != NULL) {
        active_write->start = 0;
        active_write->size = 0;
        active_write->total = 0;
    }
    if (cache_size != NULL) {
        *cache_size = 0;
    }
    core_status = CSM_MassDataParameterStatus(&read_op, &write_op, &capacity);
    if (core_status != CSM_MASSDATA_OK) {
        return massdata_status_fail(core_status);
    }
    if (active_read != NULL) {
        active_read->start = read_op.start;
        active_read->size = read_op.size;
        active_read->total = read_op.total;
    }
    if (active_write != NULL) {
        active_write->start = write_op.start;
        active_write->size = write_op.size;
        active_write->total = write_op.total;
    }
    if (cache_size != NULL) {
        *cache_size = capacity > 0 ? (size_t)capacity : 0u;
    }
    return CSM_ARG_OK;
}
