#include "core_internal.h"

/* ---------------------------------------------------------------------------
 * 内部辅助
 * ------------------------------------------------------------------------- */

static csm_arg_value_t *value_alloc(csm_arg_value_kind_t kind)
{
    csm_arg_value_t *value = (csm_arg_value_t *)csm_arg__calloc(1u, sizeof(*value));
    if (value == NULL) {
        return NULL;
    }
    value->kind = kind;
    value->refcount = 1u;
    return value;
}

static csm_arg_status_t dup_char_bytes(const char *data, size_t len, char **out)
{
    char *copy;
    if (data == NULL && len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串数据为空指针");
    }
    if (len == SIZE_MAX) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    copy = (char *)csm_arg__malloc(len + 1u);
    if (copy == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    if (len != 0) {
        memcpy(copy, data, len);
    }
    copy[len] = '\0';
    *out = copy;
    return CSM_ARG_OK;
}

static csm_arg_status_t dup_binary_bytes(const uint8_t *data, size_t len, uint8_t **out)
{
    uint8_t *copy;
    if (data == NULL && len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字节数据为空指针");
    }
    if (len == SIZE_MAX) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    copy = (uint8_t *)csm_arg__malloc(len + 1u);
    if (copy == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    if (len != 0) {
        memcpy(copy, data, len);
    }
    copy[len] = 0;
    *out = copy;
    return CSM_ARG_OK;
}

/* ---------------------------------------------------------------------------
 * 内部构造
 * ------------------------------------------------------------------------- */

csm_arg_status_t csm_arg__value_new_null(csm_arg_value_t **out)
{
    csm_arg_value_t *value;
    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "值输出为空指针");
    }
    *out = NULL;
    value = value_alloc(CSM_ARG_VALUE_NULL);
    if (value == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    *out = value;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__value_new_bool(int value, csm_arg_value_t **out)
{
    csm_arg_value_t *result;
    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "值输出为空指针");
    }
    *out = NULL;
    result = value_alloc(CSM_ARG_VALUE_BOOL);
    if (result == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    result->u.boolean = value ? 1 : 0;
    *out = result;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__value_new_int(int64_t value, csm_arg_value_t **out)
{
    csm_arg_value_t *result;
    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "值输出为空指针");
    }
    *out = NULL;
    result = value_alloc(CSM_ARG_VALUE_INT);
    if (result == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    result->u.integer.i64 = value;
    result->u.integer.u64 = (uint64_t)value;
    result->u.integer.is_unsigned = 0;
    *out = result;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__value_new_uint(uint64_t value, csm_arg_value_t **out)
{
    csm_arg_value_t *result;
    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "值输出为空指针");
    }
    *out = NULL;
    result = value_alloc(CSM_ARG_VALUE_INT);
    if (result == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    result->u.integer.i64 = (int64_t)value;
    result->u.integer.u64 = value;
    result->u.integer.is_unsigned = 1;
    *out = result;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__value_new_float(double value, csm_arg_value_t **out)
{
    csm_arg_value_t *result;
    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "值输出为空指针");
    }
    *out = NULL;
    result = value_alloc(CSM_ARG_VALUE_FLOAT);
    if (result == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    result->u.floating = value;
    *out = result;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__value_new_complex(double real, double imaginary,
                                            csm_arg_value_t **out)
{
    csm_arg_value_t *result;
    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "值输出为空指针");
    }
    *out = NULL;
    result = value_alloc(CSM_ARG_VALUE_COMPLEX);
    if (result == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    result->u.complex_value.real = real;
    result->u.complex_value.imaginary = imaginary;
    *out = result;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__value_new_string(const char *data, size_t len,
                                           csm_arg_value_t **out)
{
    csm_arg_status_t status;
    csm_arg_value_t *result;
    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "值输出为空指针");
    }
    *out = NULL;
    if (data == NULL && len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串数据为空指针");
    }
    result = value_alloc(CSM_ARG_VALUE_STRING);
    if (result == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    status = dup_char_bytes(data, len, &result->u.string.data);
    if (status != CSM_ARG_OK) {
        free(result);
        return status;
    }
    result->u.string.len = len;
    *out = result;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__value_new_bytes(const uint8_t *data, size_t len,
                                          csm_arg_value_t **out)
{
    csm_arg_status_t status;
    csm_arg_value_t *result;
    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "值输出为空指针");
    }
    *out = NULL;
    if (data == NULL && len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字节数据为空指针");
    }
    result = value_alloc(CSM_ARG_VALUE_BYTES);
    if (result == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    status = dup_binary_bytes(data, len, &result->u.bytes.data);
    if (status != CSM_ARG_OK) {
        free(result);
        return status;
    }
    result->u.bytes.len = len;
    *out = result;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__value_new_array(csm_arg_value_t **out)
{
    csm_arg_value_t *result;
    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "值输出为空指针");
    }
    *out = NULL;
    result = value_alloc(CSM_ARG_VALUE_ARRAY);
    if (result == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    *out = result;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__value_new_cluster(csm_arg_value_t **out)
{
    csm_arg_value_t *result;
    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "值输出为空指针");
    }
    *out = NULL;
    result = value_alloc(CSM_ARG_VALUE_CLUSTER);
    if (result == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    *out = result;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__value_new_timestamp(int64_t seconds, uint64_t fraction,
                                              csm_arg_value_t **out)
{
    csm_arg_value_t *result;
    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "值输出为空指针");
    }
    *out = NULL;
    result = value_alloc(CSM_ARG_VALUE_TIMESTAMP);
    if (result == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    result->u.timestamp.seconds = seconds;
    result->u.timestamp.fraction = fraction;
    *out = result;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__value_array_append_own(csm_arg_value_t *array,
                                                 csm_arg_value_t *item)
{
    size_t new_cap;
    csm_arg_value_t **items;

    if (array == NULL || array->kind != CSM_ARG_VALUE_ARRAY) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "数组值为空或不是数组");
    }
    if (array->u.array.count == array->u.array.cap) {
        new_cap = array->u.array.cap != 0 ? array->u.array.cap * 2u : 4u;
        if (new_cap < array->u.array.cap ||
            new_cap > SIZE_MAX / sizeof(*array->u.array.items)) {
            return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
        }
        items = (csm_arg_value_t **)csm_arg__realloc(array->u.array.items,
                                                     new_cap * sizeof(*items));
        if (items == NULL) {
            return CSM_ARG_ERROR_NO_MEMORY;
        }
        array->u.array.items = items;
        array->u.array.cap = new_cap;
    }
    array->u.array.items[array->u.array.count++] = item;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__value_cluster_append_own(csm_arg_value_t *cluster,
                                                   csm_arg_str_view_t field_name,
                                                   csm_arg_value_t *field_value)
{
    size_t new_cap;
    csm_arg_cluster_slot_t *fields;
    csm_arg_cluster_slot_t *slot;
    char *name_copy = NULL;
    csm_arg_status_t status;

    if (cluster == NULL || cluster->kind != CSM_ARG_VALUE_CLUSTER) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "簇值为空或不是簇");
    }
    status = dup_char_bytes(field_name.data, field_name.len, &name_copy);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (cluster->u.cluster.count == cluster->u.cluster.cap) {
        new_cap = cluster->u.cluster.cap != 0 ? cluster->u.cluster.cap * 2u : 4u;
        if (new_cap < cluster->u.cluster.cap) {
            free(name_copy);
            return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
        }
        fields = (csm_arg_cluster_slot_t *)csm_arg__realloc(
            cluster->u.cluster.fields, new_cap * sizeof(*fields));
        if (fields == NULL) {
            free(name_copy);
            return CSM_ARG_ERROR_NO_MEMORY;
        }
        cluster->u.cluster.fields = fields;
        cluster->u.cluster.cap = new_cap;
    }
    slot = &cluster->u.cluster.fields[cluster->u.cluster.count++];
    slot->name = name_copy;
    slot->name_len = field_name.len;
    slot->value = field_value;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__value_new_error(int status_value, int32_t code,
                                          csm_arg_str_view_t source, csm_arg_value_t **out)
{
    csm_arg_status_t status;
    csm_arg_value_t *cluster = NULL;
    csm_arg_value_t *item = NULL;

    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "值输出为空指针");
    }
    *out = NULL;
    if (source.data == NULL && source.len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "错误描述字符串视图无效");
    }
    status = csm_arg__value_new_cluster(&cluster);
    if (status != CSM_ARG_OK) {
        return status;
    }
    status = csm_arg__value_new_bool(status_value, &item);
    if (status == CSM_ARG_OK) {
        status = csm_arg__value_cluster_append_own(cluster, csm_arg_str_view_of("status", 6u),
                                                   item);
        if (status == CSM_ARG_OK) {
            item = NULL;
        }
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__value_new_int((int64_t)code, &item);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__value_cluster_append_own(cluster, csm_arg_str_view_of("code", 4u),
                                                   item);
        if (status == CSM_ARG_OK) {
            item = NULL;
        }
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__value_new_string(source.data, source.len, &item);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__value_cluster_append_own(cluster, csm_arg_str_view_of("source", 6u),
                                                   item);
        if (status == CSM_ARG_OK) {
            item = NULL;
        }
    }
    if (status != CSM_ARG_OK) {
        csm_arg_value_release(item);
        csm_arg_value_release(cluster);
        return status;
    }
    *out = cluster;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__value_new_waveform(
    const csm_arg_timestamp_t *t0, double dt, csm_arg_value_t *samples_owned, int error_status,
    int32_t error_code, csm_arg_str_view_t error_source, const uint8_t *attributes,
    size_t attributes_len, csm_arg_value_t **out)
{
    csm_arg_status_t status;
    csm_arg_value_t *value = NULL;
    csm_arg_value_t *samples = samples_owned;
    char *source_copy = NULL;
    uint8_t *attributes_copy = NULL;
    const uint8_t *attributes_source;
    size_t attributes_size;
    csm_arg_bytes_view_t empty_blob;
    csm_arg_waveform_t *waveform;

    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "值输出为空指针");
    }
    *out = NULL;
    if (samples != NULL && csm_arg_value_kind(samples) != CSM_ARG_VALUE_ARRAY) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形的采样值必须是数组");
    }
    if (error_source.data == NULL && error_source.len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "错误描述字符串视图无效");
    }
    if (attributes == NULL && attributes_len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "波形属性的字节指针为空");
    }
    if (attributes == NULL || attributes_len == 0) {
        empty_blob = csm_arg_empty_variant_blob();
        attributes_source = empty_blob.data;
        attributes_size = empty_blob.len;
    } else {
        attributes_source = attributes;
        attributes_size = attributes_len;
    }
    value = value_alloc(CSM_ARG_VALUE_WAVEFORM);
    if (value == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    if (samples == NULL) {
        status = csm_arg__value_new_array(&samples);
        if (status != CSM_ARG_OK) {
            free(value);
            return status;
        }
    }
    status = dup_char_bytes(error_source.data, error_source.len, &source_copy);
    if (status != CSM_ARG_OK) {
        if (samples_owned == NULL) {
            csm_arg_value_release(samples);
        }
        free(value);
        return status;
    }
    attributes_copy = (uint8_t *)csm_arg__malloc(attributes_size != 0 ? attributes_size : 1u);
    if (attributes_copy == NULL) {
        free(source_copy);
        if (samples_owned == NULL) {
            csm_arg_value_release(samples);
        }
        free(value);
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    if (attributes_size != 0) {
        memcpy(attributes_copy, attributes_source, attributes_size);
    }
    waveform = &value->u.waveform;
    if (t0 != NULL) {
        waveform->t0 = *t0;
    } else {
        waveform->t0.seconds = 0;
        waveform->t0.fraction = 0;
    }
    waveform->dt = dt;
    waveform->samples = samples;
    waveform->error.status = error_status ? 1 : 0;
    waveform->error.code = error_code;
    waveform->error.source.data = source_copy;
    waveform->error.source.len = error_source.len;
    waveform->attributes.data = attributes_copy;
    waveform->attributes.len = attributes_size;
    *out = value;
    return CSM_ARG_OK;
}

/* ---------------------------------------------------------------------------
 * 公共构造
 * ------------------------------------------------------------------------- */

csm_arg_value_t *csm_arg_value_null(void)
{
    csm_arg_value_t *value = NULL;
    (void)csm_arg__value_new_null(&value);
    return value;
}

csm_arg_value_t *csm_arg_value_bool(int value)
{
    csm_arg_value_t *result = NULL;
    (void)csm_arg__value_new_bool(value, &result);
    return result;
}

csm_arg_value_t *csm_arg_value_int(int64_t value)
{
    csm_arg_value_t *result = NULL;
    (void)csm_arg__value_new_int(value, &result);
    return result;
}

csm_arg_value_t *csm_arg_value_uint(uint64_t value)
{
    csm_arg_value_t *result = NULL;
    (void)csm_arg__value_new_uint(value, &result);
    return result;
}

csm_arg_value_t *csm_arg_value_float(double value)
{
    csm_arg_value_t *result = NULL;
    (void)csm_arg__value_new_float(value, &result);
    return result;
}

csm_arg_value_t *csm_arg_value_complex(double real, double imaginary)
{
    csm_arg_value_t *result = NULL;
    (void)csm_arg__value_new_complex(real, imaginary, &result);
    return result;
}

csm_arg_value_t *csm_arg_value_string(const char *data, size_t len)
{
    csm_arg_value_t *result = NULL;
    (void)csm_arg__value_new_string(data, len, &result);
    return result;
}

csm_arg_value_t *csm_arg_value_bytes(const uint8_t *data, size_t len)
{
    csm_arg_value_t *result = NULL;
    (void)csm_arg__value_new_bytes(data, len, &result);
    return result;
}

csm_arg_value_t *csm_arg_value_array(void)
{
    csm_arg_value_t *result = NULL;
    (void)csm_arg__value_new_array(&result);
    return result;
}

csm_arg_value_t *csm_arg_value_cluster(void)
{
    csm_arg_value_t *result = NULL;
    (void)csm_arg__value_new_cluster(&result);
    return result;
}

csm_arg_value_t *csm_arg_value_timestamp(int64_t seconds, uint64_t fraction)
{
    csm_arg_value_t *result = NULL;
    (void)csm_arg__value_new_timestamp(seconds, fraction, &result);
    return result;
}

csm_arg_value_t *csm_arg_value_error(int status, int32_t code, csm_arg_str_view_t source)
{
    csm_arg_value_t *result = NULL;
    (void)csm_arg__value_new_error(status, code, source, &result);
    return result;
}

csm_arg_value_t *csm_arg_value_waveform(
    const csm_arg_timestamp_t *t0, double dt, const csm_arg_value_t *samples,
    int error_status, int32_t error_code, csm_arg_str_view_t error_source,
    const uint8_t *attributes, size_t attributes_len)
{
    csm_arg_status_t status;
    csm_arg_value_t *result = NULL;
    csm_arg_value_t *retained_samples = NULL;

    if (samples != NULL) {
        if (csm_arg_value_kind(samples) != CSM_ARG_VALUE_ARRAY) {
            (void)csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形的采样值必须是数组");
            return NULL;
        }
        retained_samples = csm_arg_value_retain(samples);
    }
    status = csm_arg__value_new_waveform(t0, dt, retained_samples, error_status, error_code,
                                         error_source, attributes, attributes_len, &result);
    if (status != CSM_ARG_OK) {
        csm_arg_value_release(retained_samples);
        return NULL;
    }
    return result;
}

csm_arg_status_t csm_arg_value_array_append(csm_arg_value_t *array,
                                            const csm_arg_value_t *item)
{
    csm_arg_value_t *retained;
    csm_arg_status_t status;
    if (array == NULL || csm_arg_value_kind(array) != CSM_ARG_VALUE_ARRAY) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "数组值为空或不是数组");
    }
    retained = csm_arg_value_retain(item);
    status = csm_arg__value_array_append_own(array, retained);
    if (status != CSM_ARG_OK) {
        csm_arg_value_release(retained);
    }
    return status;
}

csm_arg_status_t csm_arg_value_cluster_append(csm_arg_value_t *cluster,
                                              csm_arg_str_view_t field_name,
                                              const csm_arg_value_t *field_value)
{
    csm_arg_value_t *retained;
    csm_arg_status_t status;
    if (cluster == NULL || csm_arg_value_kind(cluster) != CSM_ARG_VALUE_CLUSTER) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "簇值为空或不是簇");
    }
    if (field_name.data == NULL && field_name.len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字段名字符串视图无效");
    }
    retained = csm_arg_value_retain(field_value);
    status = csm_arg__value_cluster_append_own(cluster, field_name, retained);
    if (status != CSM_ARG_OK) {
        csm_arg_value_release(retained);
    }
    return status;
}

/* ---------------------------------------------------------------------------
 * 深拷贝
 * ------------------------------------------------------------------------- */

csm_arg_status_t csm_arg__value_copy_at(const csm_arg_value_t *value, csm_arg_value_t **out)
{
    csm_arg_status_t status = CSM_ARG_OK;
    csm_arg_value_kind_t kind;
    csm_arg_value_t *copy = NULL;
    size_t index;

    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "值输出为空指针");
    }
    *out = NULL;
    if (value == NULL) {
        return CSM_ARG_OK;
    }
    kind = csm_arg_value_kind(value);
    switch (kind) {
    case CSM_ARG_VALUE_NULL:
        status = csm_arg__value_new_null(&copy);
        break;
    case CSM_ARG_VALUE_BOOL:
        status = csm_arg__value_new_bool(csm_arg_value_bool_get(value), &copy);
        break;
    case CSM_ARG_VALUE_INT:
        if (csm_arg_value_is_unsigned(value)) {
            status = csm_arg__value_new_uint(csm_arg_value_uint64(value), &copy);
        } else {
            status = csm_arg__value_new_int(csm_arg_value_int64(value), &copy);
        }
        break;
    case CSM_ARG_VALUE_FLOAT:
        status = csm_arg__value_new_float(csm_arg_value_double(value), &copy);
        break;
    case CSM_ARG_VALUE_COMPLEX: {
        double real = 0.0;
        double imaginary = 0.0;
        csm_arg_value_complex_parts(value, &real, &imaginary);
        status = csm_arg__value_new_complex(real, imaginary, &copy);
        break;
    }
    case CSM_ARG_VALUE_STRING: {
        csm_arg_str_view_t text = csm_arg_value_string_get(value);
        status = csm_arg__value_new_string(text.data, text.len, &copy);
        break;
    }
    case CSM_ARG_VALUE_BYTES: {
        csm_arg_bytes_view_t bytes = csm_arg_value_bytes_get(value);
        status = csm_arg__value_new_bytes(bytes.data, bytes.len, &copy);
        break;
    }
    case CSM_ARG_VALUE_ARRAY: {
        size_t count = csm_arg_value_array_count(value);
        status = csm_arg__value_new_array(&copy);
        for (index = 0; status == CSM_ARG_OK && index < count; ++index) {
            csm_arg_value_t *item = NULL;
            status = csm_arg__value_copy_at(csm_arg_value_array_at(value, index), &item);
            if (status == CSM_ARG_OK) {
                status = csm_arg__value_array_append_own(copy, item);
                if (status != CSM_ARG_OK) {
                    csm_arg_value_release(item);
                }
            }
        }
        break;
    }
    case CSM_ARG_VALUE_CLUSTER: {
        size_t count = csm_arg_value_cluster_count(value);
        status = csm_arg__value_new_cluster(&copy);
        for (index = 0; status == CSM_ARG_OK && index < count; ++index) {
            csm_arg_value_t *item = NULL;
            csm_arg_str_view_t name = csm_arg_value_cluster_field_name(value, index);
            status = csm_arg__value_copy_at(csm_arg_value_cluster_at(value, index), &item);
            if (status == CSM_ARG_OK) {
                status = csm_arg__value_cluster_append_own(copy, name, item);
                if (status != CSM_ARG_OK) {
                    csm_arg_value_release(item);
                }
            }
        }
        break;
    }
    case CSM_ARG_VALUE_TIMESTAMP: {
        const csm_arg_timestamp_t *stamp = csm_arg_value_timestamp_get(value);
        status = csm_arg__value_new_timestamp(stamp != NULL ? stamp->seconds : 0,
                                              stamp != NULL ? stamp->fraction : 0u, &copy);
        break;
    }
    case CSM_ARG_VALUE_WAVEFORM: {
        const csm_arg_waveform_t *waveform = csm_arg_value_waveform_get(value);
        csm_arg_value_t *samples_copy = NULL;
        const csm_arg_timestamp_t *stamp;
        const csm_arg_error_t *error;
        if (waveform == NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形值无效");
        }
        if (waveform->samples != NULL) {
            status = csm_arg__value_copy_at(waveform->samples, &samples_copy);
        }
        if (status == CSM_ARG_OK) {
            stamp = &waveform->t0;
            error = &waveform->error;
            status = csm_arg__value_new_waveform(
                stamp, waveform->dt, samples_copy, error->status, error->code,
                csm_arg_str_view_of(error->source.data, error->source.len),
                waveform->attributes.data, waveform->attributes.len, &copy);
            if (status != CSM_ARG_OK) {
                csm_arg_value_release(samples_copy);
            }
        }
        break;
    }
    default:
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "值类型 %d 无法复制", (int)kind);
    }
    if (status != CSM_ARG_OK) {
        csm_arg_value_release(copy);
        return status;
    }
    *out = copy;
    return CSM_ARG_OK;
}

csm_arg_value_t *csm_arg_value_copy(const csm_arg_value_t *value)
{
    csm_arg_value_t *copy = NULL;
    (void)csm_arg__value_copy_at(value, &copy);
    return copy;
}

csm_arg_value_t *csm_arg_value_retain(const csm_arg_value_t *value)
{
    csm_arg_value_t *mutable_value;
    if (value == NULL) {
        return NULL;
    }
    mutable_value = (csm_arg_value_t *)value;
    ++mutable_value->refcount;
    return mutable_value;
}

void csm_arg_value_release(csm_arg_value_t *value)
{
    size_t index;
    if (value == NULL) {
        return;
    }
    if (value->refcount > 0) {
        --value->refcount;
    }
    if (value->refcount != 0) {
        return;
    }
    switch (value->kind) {
    case CSM_ARG_VALUE_STRING:
        free(value->u.string.data);
        break;
    case CSM_ARG_VALUE_BYTES:
        free(value->u.bytes.data);
        break;
    case CSM_ARG_VALUE_ARRAY:
        for (index = 0; index < value->u.array.count; ++index) {
            csm_arg_value_release(value->u.array.items[index]);
        }
        free(value->u.array.items);
        break;
    case CSM_ARG_VALUE_CLUSTER:
        for (index = 0; index < value->u.cluster.count; ++index) {
            free(value->u.cluster.fields[index].name);
            csm_arg_value_release(value->u.cluster.fields[index].value);
        }
        free(value->u.cluster.fields);
        break;
    case CSM_ARG_VALUE_WAVEFORM:
        csm_arg_value_release(value->u.waveform.samples);
        csm_arg_str_free(&value->u.waveform.error.source);
        free(value->u.waveform.attributes.data);
        break;
    default:
        break;
    }
    free(value);
}

/* ---------------------------------------------------------------------------
 * 访问器
 * ------------------------------------------------------------------------- */

csm_arg_value_kind_t csm_arg_value_kind(const csm_arg_value_t *value)
{
    if (value == NULL) {
        return CSM_ARG_VALUE_NULL;
    }
    return value->kind;
}

int csm_arg_value_bool_get(const csm_arg_value_t *value)
{
    if (value == NULL || value->kind != CSM_ARG_VALUE_BOOL) {
        return 0;
    }
    return value->u.boolean;
}

int csm_arg_value_is_unsigned(const csm_arg_value_t *value)
{
    if (value == NULL || value->kind != CSM_ARG_VALUE_INT) {
        return 0;
    }
    return value->u.integer.is_unsigned;
}

int64_t csm_arg_value_int64(const csm_arg_value_t *value)
{
    if (value == NULL || value->kind != CSM_ARG_VALUE_INT) {
        return 0;
    }
    return value->u.integer.i64;
}

uint64_t csm_arg_value_uint64(const csm_arg_value_t *value)
{
    if (value == NULL || value->kind != CSM_ARG_VALUE_INT) {
        return 0;
    }
    return value->u.integer.u64;
}

double csm_arg_value_double(const csm_arg_value_t *value)
{
    if (value == NULL || value->kind != CSM_ARG_VALUE_FLOAT) {
        return 0.0;
    }
    return value->u.floating;
}

void csm_arg_value_complex_parts(const csm_arg_value_t *value, double *real,
                                 double *imaginary)
{
    if (real != NULL) {
        *real = 0.0;
    }
    if (imaginary != NULL) {
        *imaginary = 0.0;
    }
    if (value == NULL || value->kind != CSM_ARG_VALUE_COMPLEX) {
        return;
    }
    if (real != NULL) {
        *real = value->u.complex_value.real;
    }
    if (imaginary != NULL) {
        *imaginary = value->u.complex_value.imaginary;
    }
}

csm_arg_str_view_t csm_arg_value_string_get(const csm_arg_value_t *value)
{
    csm_arg_str_view_t view;
    if (value == NULL || value->kind != CSM_ARG_VALUE_STRING) {
        view.data = NULL;
        view.len = 0;
        return view;
    }
    view.data = value->u.string.data;
    view.len = value->u.string.len;
    return view;
}

csm_arg_bytes_view_t csm_arg_value_bytes_get(const csm_arg_value_t *value)
{
    csm_arg_bytes_view_t view;
    if (value == NULL || value->kind != CSM_ARG_VALUE_BYTES) {
        view.data = NULL;
        view.len = 0;
        return view;
    }
    view.data = value->u.bytes.data;
    view.len = value->u.bytes.len;
    return view;
}

size_t csm_arg_value_array_count(const csm_arg_value_t *value)
{
    if (value == NULL || value->kind != CSM_ARG_VALUE_ARRAY) {
        return 0u;
    }
    return value->u.array.count;
}

const csm_arg_value_t *csm_arg_value_array_at(const csm_arg_value_t *value, size_t index)
{
    if (value == NULL || value->kind != CSM_ARG_VALUE_ARRAY ||
        index >= value->u.array.count) {
        return NULL;
    }
    return value->u.array.items[index];
}

size_t csm_arg_value_cluster_count(const csm_arg_value_t *value)
{
    if (value == NULL || value->kind != CSM_ARG_VALUE_CLUSTER) {
        return 0u;
    }
    return value->u.cluster.count;
}

csm_arg_str_view_t csm_arg_value_cluster_field_name(const csm_arg_value_t *value,
                                                    size_t index)
{
    csm_arg_str_view_t view;
    if (value == NULL || value->kind != CSM_ARG_VALUE_CLUSTER ||
        index >= value->u.cluster.count) {
        view.data = NULL;
        view.len = 0;
        return view;
    }
    view.data = value->u.cluster.fields[index].name;
    view.len = value->u.cluster.fields[index].name_len;
    return view;
}

const csm_arg_value_t *csm_arg_value_cluster_at(const csm_arg_value_t *value, size_t index)
{
    if (value == NULL || value->kind != CSM_ARG_VALUE_CLUSTER ||
        index >= value->u.cluster.count) {
        return NULL;
    }
    return value->u.cluster.fields[index].value;
}

const csm_arg_timestamp_t *csm_arg_value_timestamp_get(const csm_arg_value_t *value)
{
    if (value == NULL || value->kind != CSM_ARG_VALUE_TIMESTAMP) {
        return NULL;
    }
    return &value->u.timestamp;
}

const csm_arg_waveform_t *csm_arg_value_waveform_get(const csm_arg_value_t *value)
{
    if (value == NULL || value->kind != CSM_ARG_VALUE_WAVEFORM) {
        return NULL;
    }
    return &value->u.waveform;
}
