#include "internal.h"

#include <math.h>
#include <stdint.h>

#if defined(_MSC_VER)
#  include <intrin.h>
#endif

#if defined(_MSC_VER)
#  define CSM_ARG_THREAD_LOCAL __declspec(thread)
#else
#  define CSM_ARG_THREAD_LOCAL __thread
#endif

#define CSM_ARG_ERROR_MESSAGE_CAPACITY 1024u

static CSM_ARG_THREAD_LOCAL char g_last_error[CSM_ARG_ERROR_MESSAGE_CAPACITY] = "";

static const uint8_t g_empty_variant_blob[CSM_ARG_EMPTY_VARIANT_BYTES] = {
    0x26, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x04,
    0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

csm_arg_bytes_view_t csm_arg_empty_variant_blob(void)
{
    csm_arg_bytes_view_t view;
    view.data = g_empty_variant_blob;
    view.len = sizeof(g_empty_variant_blob);
    return view;
}

const char *csm_arg_status_name(csm_arg_status_t status)
{
    switch (status) {
    case CSM_ARG_OK:
        return "OK";
    case CSM_ARG_ERROR_FORMAT:
        return "ERROR_FORMAT";
    case CSM_ARG_ERROR_INVALID_ARGUMENT:
        return "ERROR_INVALID_ARGUMENT";
    case CSM_ARG_ERROR_NO_MEMORY:
        return "ERROR_NO_MEMORY";
    case CSM_ARG_ERROR_CORE:
        return "ERROR_CORE";
    default:
        return "UNKNOWN";
    }
}

const char *csm_arg_last_error(void)
{
    return g_last_error;
}

size_t csm_arg_strlen(const char *text)
{
    size_t len = 0;
    if (text == NULL) {
        return 0;
    }
    while (text[len] != '\0') {
        ++len;
    }
    return len;
}

csm_arg_status_t csm_arg_strcpy(char *dst, size_t dst_size, const char *src)
{
    size_t src_len;
    size_t copy_len;

    if (dst == NULL || dst_size == 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串复制目标缓冲区无效");
    }
    if (src == NULL) {
        dst[0] = '\0';
        return CSM_ARG_OK;
    }
    src_len = csm_arg_strlen(src);
    if (src_len < dst_size) {
        if (dst != src) {
            memcpy(dst, src, src_len + 1u);
        }
        return CSM_ARG_OK;
    }
    copy_len = dst_size - 1u;
    if (dst != src && copy_len != 0) {
        memcpy(dst, src, copy_len);
    }
    dst[copy_len] = '\0';
    return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                         "源字符串长度 %zu 超出目标缓冲区容量 %zu", src_len, dst_size);
}

uint32_t csm_arg__refcount_inc(uint32_t *counter)
{
#if defined(_MSC_VER)
    return (uint32_t)_InterlockedIncrement((volatile long *)(void *)counter);
#else
    return __atomic_add_fetch(counter, 1u, __ATOMIC_SEQ_CST);
#endif
}

uint32_t csm_arg__refcount_dec(uint32_t *counter)
{
#if defined(_MSC_VER)
    return (uint32_t)_InterlockedDecrement((volatile long *)(void *)counter);
#else
    return __atomic_sub_fetch(counter, 1u, __ATOMIC_SEQ_CST);
#endif
}

void csm_arg__set_message(const char *format, ...)
{
    va_list args;
    if (format == NULL) {
        g_last_error[0] = '\0';
        return;
    }
    va_start(args, format);
    vsnprintf(g_last_error, sizeof(g_last_error), format, args);
    va_end(args);
    g_last_error[sizeof(g_last_error) - 1] = '\0';
}

csm_arg_status_t csm_arg__fail(csm_arg_status_t status, const char *format, ...)
{
    va_list args;
    if (format != NULL) {
        va_start(args, format);
        vsnprintf(g_last_error, sizeof(g_last_error), format, args);
        va_end(args);
        g_last_error[sizeof(g_last_error) - 1] = '\0';
    }
    return status;
}

void csm_arg_str_free(csm_arg_str_t *str)
{
    if (str == NULL) {
        return;
    }
    free(str->data);
    str->data = NULL;
    str->len = 0;
}

void csm_arg_bytes_free(csm_arg_bytes_t *bytes)
{
    if (bytes == NULL) {
        return;
    }
    free(bytes->data);
    bytes->data = NULL;
    bytes->len = 0;
}

void csm_arg__buf_init(csm_arg_buf_t *buf)
{
    buf->data = NULL;
    buf->len = 0;
    buf->cap = 0;
}

void csm_arg__buf_free(csm_arg_buf_t *buf)
{
    if (buf == NULL) {
        return;
    }
    free(buf->data);
    buf->data = NULL;
    buf->len = 0;
    buf->cap = 0;
}

csm_arg_status_t csm_arg__buf_reserve(csm_arg_buf_t *buf, size_t extra)
{
    size_t needed;
    size_t capacity;
    uint8_t *data;

    if (extra > SIZE_MAX - buf->len) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    needed = buf->len + extra;
    if (needed <= buf->cap) {
        return CSM_ARG_OK;
    }
    capacity = buf->cap != 0 ? buf->cap : 64u;
    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2u) {
            capacity = needed;
            break;
        }
        capacity *= 2u;
    }
    data = (uint8_t *)realloc(buf->data, capacity);
    if (data == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    buf->data = data;
    buf->cap = capacity;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__buf_append(csm_arg_buf_t *buf, const void *data, size_t len)
{
    csm_arg_status_t status;
    if (len == 0) {
        return CSM_ARG_OK;
    }
    if (data == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "追加的数据为空指针");
    }
    status = csm_arg__buf_reserve(buf, len);
    if (status != CSM_ARG_OK) {
        return status;
    }
    memcpy(buf->data + buf->len, data, len);
    buf->len += len;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__buf_append_byte(csm_arg_buf_t *buf, uint8_t value)
{
    return csm_arg__buf_append(buf, &value, 1u);
}

csm_arg_status_t csm_arg__buf_append_u16(csm_arg_buf_t *buf, uint16_t value)
{
    uint8_t bytes[2];
    bytes[0] = (uint8_t)(value >> 8);
    bytes[1] = (uint8_t)(value & 0xFFu);
    return csm_arg__buf_append(buf, bytes, sizeof(bytes));
}

csm_arg_status_t csm_arg__buf_append_u32(csm_arg_buf_t *buf, uint32_t value)
{
    uint8_t bytes[4];
    bytes[0] = (uint8_t)(value >> 24);
    bytes[1] = (uint8_t)(value >> 16);
    bytes[2] = (uint8_t)(value >> 8);
    bytes[3] = (uint8_t)(value & 0xFFu);
    return csm_arg__buf_append(buf, bytes, sizeof(bytes));
}

csm_arg_status_t csm_arg__buf_append_i32(csm_arg_buf_t *buf, int32_t value)
{
    return csm_arg__buf_append_u32(buf, (uint32_t)value);
}

csm_arg_status_t csm_arg__buf_append_i64(csm_arg_buf_t *buf, int64_t value)
{
    return csm_arg__buf_append_u64(buf, (uint64_t)value);
}

csm_arg_status_t csm_arg__buf_append_u64(csm_arg_buf_t *buf, uint64_t value)
{
    uint8_t bytes[8];
    int index;
    for (index = 0; index < 8; ++index) {
        bytes[index] = (uint8_t)(value >> (56 - 8 * index));
    }
    return csm_arg__buf_append(buf, bytes, sizeof(bytes));
}

csm_arg_status_t csm_arg__buf_append_str(csm_arg_buf_t *buf, csm_arg_str_view_t text)
{
    return csm_arg__buf_append(buf, text.data, text.len);
}

void *csm_arg__malloc(size_t size)
{
    void *pointer;
    if (size == 0) {
        size = 1;
    }
    pointer = malloc(size);
    if (pointer == NULL) {
        csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    return pointer;
}

void *csm_arg__calloc(size_t count, size_t size)
{
    void *pointer;
    if (count == 0 || size == 0) {
        count = 1;
        size = 1;
    }
    pointer = calloc(count, size);
    if (pointer == NULL) {
        csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    return pointer;
}

void *csm_arg__realloc(void *pointer, size_t size)
{
    void *result;
    if (size == 0) {
        size = 1;
    }
    result = realloc(pointer, size);
    if (result == NULL) {
        csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    return result;
}

char *csm_arg__strdup_view(csm_arg_str_view_t text, size_t *len_out)
{
    char *copy;
    if (text.data == NULL && text.len != 0) {
        csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串视图无效");
        return NULL;
    }
    copy = (char *)csm_arg__malloc(text.len + 1u);
    if (copy == NULL) {
        return NULL;
    }
    if (text.len != 0) {
        memcpy(copy, text.data, text.len);
    }
    copy[text.len] = '\0';
    if (len_out != NULL) {
        *len_out = text.len;
    }
    return copy;
}

csm_arg_status_t csm_arg__str_out(csm_arg_str_t *out, const void *data, size_t len)
{
    char *copy;
    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串输出为空指针");
    }
    out->data = NULL;
    out->len = 0;
    if (data == NULL && len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串数据为空指针");
    }
    copy = (char *)csm_arg__malloc(len + 1u);
    if (copy == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    if (len != 0) {
        memcpy(copy, data, len);
    }
    copy[len] = '\0';
    out->data = copy;
    out->len = len;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__bytes_out(csm_arg_bytes_t *out, const void *data, size_t len)
{
    uint8_t *copy;
    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字节输出为空指针");
    }
    out->data = NULL;
    out->len = 0;
    if (data == NULL && len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字节数据为空指针");
    }
    copy = (uint8_t *)csm_arg__malloc(len != 0 ? len : 1u);
    if (copy == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    if (len != 0) {
        memcpy(copy, data, len);
    }
    out->data = copy;
    out->len = len;
    return CSM_ARG_OK;
}

int csm_arg__ascii_lower(int ch)
{
    if (ch >= 'A' && ch <= 'Z') {
        return ch - 'A' + 'a';
    }
    return ch;
}

int csm_arg__ascii_is_space(int ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\v' || ch == '\f';
}

csm_arg_str_view_t csm_arg__trim_left(csm_arg_str_view_t text)
{
    size_t start = 0;
    while (start < text.len && csm_arg__ascii_is_space((unsigned char)text.data[start])) {
        ++start;
    }
    if (start != 0u) {
        text.data += start;
    }
    text.len -= start;
    return text;
}

csm_arg_str_view_t csm_arg__trim_right(csm_arg_str_view_t text)
{
    while (text.len > 0 && csm_arg__ascii_is_space((unsigned char)text.data[text.len - 1])) {
        --text.len;
    }
    return text;
}

csm_arg_str_view_t csm_arg__trim(csm_arg_str_view_t text)
{
    return csm_arg__trim_left(csm_arg__trim_right(text));
}

int csm_arg__view_equal(csm_arg_str_view_t left, csm_arg_str_view_t right)
{
    if (left.len != right.len) {
        return 0;
    }
    if (left.len == 0) {
        return 1;
    }
    return memcmp(left.data, right.data, left.len) == 0;
}

int csm_arg__view_equal_cstr(csm_arg_str_view_t left, const char *right)
{
    return csm_arg__view_equal(left, csm_arg_str_view_cstr(right));
}

int csm_arg__view_iequal(csm_arg_str_view_t left, csm_arg_str_view_t right)
{
    size_t index;
    if (left.len != right.len) {
        return 0;
    }
    for (index = 0; index < left.len; ++index) {
        if (csm_arg__ascii_lower((unsigned char)left.data[index]) !=
            csm_arg__ascii_lower((unsigned char)right.data[index])) {
            return 0;
        }
    }
    return 1;
}

int csm_arg__view_iequal_cstr(csm_arg_str_view_t left, const char *right)
{
    return csm_arg__view_iequal(left, csm_arg_str_view_cstr(right));
}

int csm_arg__view_starts_with(csm_arg_str_view_t text, csm_arg_str_view_t prefix)
{
    if (prefix.len > text.len) {
        return 0;
    }
    if (prefix.len == 0) {
        return 1;
    }
    return memcmp(text.data, prefix.data, prefix.len) == 0;
}

int csm_arg__view_icontains_cstr(csm_arg_str_view_t text, const char *needle)
{
    size_t needle_len;
    size_t index;
    csm_arg_str_view_t needle_view = csm_arg_str_view_cstr(needle);
    if (needle_view.len == 0) {
        return text.len > 0 ? 1 : 1;
    }
    if (needle_view.len > text.len) {
        return 0;
    }
    needle_len = needle_view.len;
    for (index = 0; index + needle_len <= text.len; ++index) {
        if (csm_arg__view_iequal(csm_arg_str_view_of(text.data + index, needle_len), needle_view)) {
            return 1;
        }
    }
    return 0;
}

int csm_arg__value_truthy(const csm_arg_value_t *value)
{
    if (value == NULL) {
        return 0;
    }
    switch (csm_arg_value_kind(value)) {
    case CSM_ARG_VALUE_NULL:
        return 0;
    case CSM_ARG_VALUE_BOOL:
        return csm_arg_value_bool_get(value) != 0;
    case CSM_ARG_VALUE_INT:
        if (csm_arg_value_is_unsigned(value)) {
            return csm_arg_value_uint64(value) != 0;
        }
        return csm_arg_value_int64(value) != 0;
    case CSM_ARG_VALUE_FLOAT:
        return csm_arg_value_double(value) != 0.0;
    case CSM_ARG_VALUE_COMPLEX: {
        double real;
        double imaginary;
        csm_arg_value_complex_parts(value, &real, &imaginary);
        return real != 0.0 || imaginary != 0.0;
    }
    case CSM_ARG_VALUE_STRING:
        return csm_arg_value_string_get(value).len != 0;
    case CSM_ARG_VALUE_BYTES:
        return csm_arg_value_bytes_get(value).len != 0;
    case CSM_ARG_VALUE_ARRAY:
        return csm_arg_value_array_count(value) != 0;
    case CSM_ARG_VALUE_CLUSTER:
        return csm_arg_value_cluster_count(value) != 0;
    case CSM_ARG_VALUE_TIMESTAMP:
    case CSM_ARG_VALUE_WAVEFORM:
        return 1;
    default:
        return 0;
    }
}

csm_arg_status_t csm_arg__value_to_i64(const csm_arg_value_t *value, int64_t *out)
{
    if (value == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要整数，得到 None");
    }
    switch (csm_arg_value_kind(value)) {
    case CSM_ARG_VALUE_BOOL:
        *out = csm_arg_value_bool_get(value) != 0 ? 1 : 0;
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_INT:
        if (csm_arg_value_is_unsigned(value)) {
            uint64_t number = csm_arg_value_uint64(value);
            if (number > (uint64_t)INT64_MAX) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "整数 %llu 超出 64 位有符号范围",
                                     (unsigned long long)number);
            }
            *out = (int64_t)number;
        } else {
            *out = csm_arg_value_int64(value);
        }
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_FLOAT: {
        double number = csm_arg_value_double(value);
        if (!isfinite(number) || floor(number) != number) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "值不是整数");
        }
        if (number < -9223372036854775808.0 || number >= 9223372036854775808.0) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "整数超出 64 位有符号范围");
        }
        *out = (int64_t)number;
        return CSM_ARG_OK;
    }
    default:
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要整数，得到类型 %d",
                             (int)csm_arg_value_kind(value));
    }
}

csm_arg_status_t csm_arg__value_to_u64(const csm_arg_value_t *value, uint64_t *out)
{
    if (value == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要非负整数，得到 None");
    }
    switch (csm_arg_value_kind(value)) {
    case CSM_ARG_VALUE_BOOL:
        *out = csm_arg_value_bool_get(value) != 0 ? 1u : 0u;
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_INT:
        if (csm_arg_value_is_unsigned(value)) {
            *out = csm_arg_value_uint64(value);
            return CSM_ARG_OK;
        }
        if (csm_arg_value_int64(value) < 0) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要非负整数，得到负数");
        }
        *out = (uint64_t)csm_arg_value_int64(value);
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_FLOAT: {
        double number = csm_arg_value_double(value);
        if (!isfinite(number) || floor(number) != number) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "值不是整数");
        }
        if (number < 0.0 || number >= 18446744073709551616.0) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "整数超出 64 位无符号范围");
        }
        *out = (uint64_t)number;
        return CSM_ARG_OK;
    }
    default:
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要非负整数，得到类型 %d",
                             (int)csm_arg_value_kind(value));
    }
}

csm_arg_status_t csm_arg__value_to_double(const csm_arg_value_t *value, int allow_bool,
                                          double *out)
{
    if (value == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要实数，得到 None");
    }
    switch (csm_arg_value_kind(value)) {
    case CSM_ARG_VALUE_BOOL:
        if (!allow_bool) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要实数，得到布尔值");
        }
        *out = csm_arg_value_bool_get(value) != 0 ? 1.0 : 0.0;
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_FLOAT:
        *out = csm_arg_value_double(value);
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_INT:
        if (csm_arg_value_is_unsigned(value)) {
            *out = (double)csm_arg_value_uint64(value);
        } else {
            *out = (double)csm_arg_value_int64(value);
        }
        return CSM_ARG_OK;
    default:
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要实数，得到类型 %d",
                             (int)csm_arg_value_kind(value));
    }
}

csm_arg_status_t csm_arg__value_to_complex(const csm_arg_value_t *value, double *real,
                                           double *imaginary)
{
    if (value == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要复数，得到 None");
    }
    switch (csm_arg_value_kind(value)) {
    case CSM_ARG_VALUE_COMPLEX:
        csm_arg_value_complex_parts(value, real, imaginary);
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_FLOAT:
        *real = csm_arg_value_double(value);
        *imaginary = 0.0;
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_INT:
        if (csm_arg_value_is_unsigned(value)) {
            *real = (double)csm_arg_value_uint64(value);
        } else {
            *real = (double)csm_arg_value_int64(value);
        }
        *imaginary = 0.0;
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_BOOL:
        *real = csm_arg_value_bool_get(value) != 0 ? 1.0 : 0.0;
        *imaginary = 0.0;
        return CSM_ARG_OK;
    default:
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要复数，得到类型 %d",
                             (int)csm_arg_value_kind(value));
    }
}
