#include "variant_internal.h"

#include <float.h>
#include <math.h>

/* ---------------------------------------------------------------------------
 * 公共小工具
 * ------------------------------------------------------------------------- */

static int value_is_none(const csm_arg_value_t *value)
{
    return value == NULL || csm_arg_value_kind(value) == CSM_ARG_VALUE_NULL;
}

static int is_alpha_byte(unsigned char ch)
{
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
}

static int is_numeric_format_code(uint8_t code)
{
    if (code >= CSM_ARG_TYPE_I8 && code <= CSM_ARG_TYPE_DBL) {
        return 1;
    }
    if (code == CSM_ARG_TYPE_CSG || code == CSM_ARG_TYPE_CDB) {
        return 1;
    }
    return csm_arg__is_enum_type_code(code);
}

static uint64_t saturating_mul_u64(uint64_t left, uint64_t right)
{
    if (left == 0u || right == 0u) {
        return 0u;
    }
    if (left > UINT64_MAX / right) {
        return UINT64_MAX;
    }
    return left * right;
}

/* Python bounds.min_data_size */
size_t csm_arg__min_data_size(const csm_arg_type_t *type)
{
    uint8_t code;
    int fixed;

    if (type == NULL) {
        return 0u;
    }
    code = csm_arg_type_code(type);
    if (code == CSM_ARG_TYPE_NULL) {
        return 0u;
    }
    if (code == CSM_ARG_TYPE_ARRAY) {
        return 4u * (size_t)csm_arg_type_ndims(type);
    }
    if (code == CSM_ARG_TYPE_CLUSTER) {
        size_t total = 0u;
        size_t count = csm_arg_type_field_count(type);
        size_t index;
        for (index = 0; index < count; ++index) {
            size_t add = csm_arg__min_data_size(csm_arg_type_field_type(type, index));
            if (add > SIZE_MAX - total) {
                return SIZE_MAX;
            }
            total += add;
        }
        return total;
    }
    if (code == CSM_ARG_TYPE_VARIANT) {
        return (size_t)CSM_ARG_EMPTY_VARIANT_BYTES;
    }
    if (code == CSM_ARG_TYPE_WAVEFORM) {
        if (csm_arg_type_subtype(type) == CSM_ARG_SUBTYPE_TIMESTAMP) {
            return 16u;
        }
        return 16u + 8u + 4u + 1u + 4u + 4u + (size_t)CSM_ARG_EMPTY_VARIANT_BYTES;
    }
    if (csm_arg__is_string_like(code)) {
        return 4u;
    }
    if (code == CSM_ARG_TYPE_PATH) {
        return 8u;
    }
    fixed = csm_arg__fixed_data_size(code);
    if (fixed >= 0) {
        return (size_t)fixed;
    }
    return 0u;
}

/* 单精度收窄：有限值按 IEEE 舍入到最近；超过 FLT_MAX 与 2^128 的中点
 * (3.4028235677973366e+38) 时取 ±inf，与 Python `_single` 的结果一致。 */
static float narrow_single(double value)
{
    const double overflow_threshold = 3.4028235677973366e+38;
    if (isnan(value)) {
        return (float)value;
    }
    if (value >= overflow_threshold) {
        return (float)INFINITY;
    }
    if (value <= -overflow_threshold) {
        return (float)-INFINITY;
    }
    return (float)value;
}

/* Python 内置 round(float)（无 ndigits）：向最近整数取整，恰好一半时取偶数。
 * 这里的输入非负；x >= 2^53 时本身已是整数。 */
static double round_half_even(double value)
{
    double base = floor(value);
    double diff = value - base;
    double half;
    if (diff > 0.5) {
        return base + 1.0;
    }
    if (diff < 0.5) {
        return base;
    }
    half = base * 0.5;
    if (floor(half) == half) {
        return base;
    }
    return base + 1.0;
}

/* ---------------------------------------------------------------------------
 * Path 文本 <-> 路径分量（Python data.path_components/components_to_path）
 * ------------------------------------------------------------------------- */

void csm_arg_str_list_free(csm_arg_str_list_t *list)
{
    size_t index;
    if (list == NULL) {
        return;
    }
    for (index = 0; index < list->count; ++index) {
        csm_arg_str_free(&list->items[index]);
    }
    free(list->items);
    list->items = NULL;
    list->count = 0;
}

static csm_arg_status_t str_list_push(csm_arg_str_list_t *list, csm_arg_str_view_t piece)
{
    csm_arg_str_t *items;
    csm_arg_status_t status;
    size_t new_count = list->count + 1u;
    if (new_count > SIZE_MAX / sizeof(*items)) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    items = (csm_arg_str_t *)csm_arg__realloc(list->items, new_count * sizeof(*items));
    if (items == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    list->items = items;
    list->items[list->count].data = NULL;
    list->items[list->count].len = 0;
    status = csm_arg__str_out(&list->items[list->count], piece.data, piece.len);
    if (status != CSM_ARG_OK) {
        return status;
    }
    list->count = new_count;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg_path_components(csm_arg_str_view_t text,
                                         csm_arg_str_list_t *components)
{
    csm_arg_status_t status = CSM_ARG_OK;
    char *normalized = NULL;
    size_t start = 0;
    size_t index;

    if (components == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "路径分量输出为空指针");
    }
    components->items = NULL;
    components->count = 0;
    if (text.data == NULL && text.len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "路径字符串视图无效");
    }
    if (text.len == 0) {
        return CSM_ARG_OK;
    }
    normalized = (char *)csm_arg__malloc(text.len);
    if (normalized == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    for (index = 0; index < text.len; ++index) {
        normalized[index] = text.data[index] == '\\' ? '/' : text.data[index];
    }
    if (text.len >= 2u && normalized[1] == ':' &&
        is_alpha_byte((unsigned char)normalized[0])) {
        csm_arg_str_view_t drive;
        drive.data = normalized;
        drive.len = 1u;
        status = str_list_push(components, drive);
        if (status != CSM_ARG_OK) {
            free(normalized);
            csm_arg_str_list_free(components);
            return status;
        }
        start = 2u;
    }
    for (index = start; index <= text.len; ++index) {
        if (index == text.len || normalized[index] == '/') {
            if (index > start) {
                csm_arg_str_view_t piece;
                piece.data = normalized + start;
                piece.len = index - start;
                status = str_list_push(components, piece);
                if (status != CSM_ARG_OK) {
                    free(normalized);
                    csm_arg_str_list_free(components);
                    return status;
                }
            }
            start = index + 1u;
        }
    }
    free(normalized);
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg_components_to_path(const csm_arg_str_view_t *components, size_t count,
                                            csm_arg_str_t *text)
{
    int drive;
    size_t total;
    size_t index;
    size_t pos;
    char *output;

    if (text == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "路径文本输出为空指针");
    }
    text->data = NULL;
    text->len = 0;
    if (count != 0u && components == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "路径分量数组为空指针");
    }
    for (index = 0; index < count; ++index) {
        if (components[index].data == NULL && components[index].len != 0) {
            return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "路径分量视图无效");
        }
    }
    if (count == 0u) {
        return csm_arg__str_out(text, "", 0u);
    }
    drive = components[0].len == 1u && components[0].data != NULL &&
            is_alpha_byte((unsigned char)components[0].data[0]);
    total = 0u;
    if (drive) {
        total = 3u; /* "X:\" */
        for (index = 1; index < count; ++index) {
            if (components[index].len > SIZE_MAX - total) {
                return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
            }
            total += components[index].len;
            if (index > 1u) {
                if (total == SIZE_MAX) {
                    return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
                }
                ++total; /* 分隔符 '\' */
            }
        }
    } else {
        for (index = 0; index < count; ++index) {
            if (components[index].len > SIZE_MAX - total) {
                return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
            }
            total += components[index].len;
            if (index != 0u) {
                if (total == SIZE_MAX) {
                    return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
                }
                ++total; /* 分隔符 '/' */
            }
        }
    }
    output = (char *)csm_arg__malloc(total + 1u);
    if (output == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    pos = 0u;
    if (drive) {
        output[pos++] = components[0].data[0];
        output[pos++] = ':';
        output[pos++] = '\\';
        for (index = 1; index < count; ++index) {
            if (index > 1u) {
                output[pos++] = '\\';
            }
            if (components[index].len != 0) {
                memcpy(output + pos, components[index].data, components[index].len);
                pos += components[index].len;
            }
        }
    } else {
        for (index = 0; index < count; ++index) {
            if (index != 0u) {
                output[pos++] = '/';
            }
            if (components[index].len != 0) {
                memcpy(output + pos, components[index].data, components[index].len);
                pos += components[index].len;
            }
        }
    }
    output[pos] = '\0';
    text->data = output;
    text->len = pos;
    return CSM_ARG_OK;
}

/* ---------------------------------------------------------------------------
 * 值 -> 整数（Python data._as_integer）
 * ------------------------------------------------------------------------- */

typedef struct integer_target {
    int is_signed;
    unsigned bits;
    size_t width;
} integer_target_t;

static int integer_target_of(uint8_t code, integer_target_t *target)
{
    switch (code) {
    case CSM_ARG_TYPE_I8:
        target->is_signed = 1;
        target->bits = 8u;
        break;
    case CSM_ARG_TYPE_I16:
        target->is_signed = 1;
        target->bits = 16u;
        break;
    case CSM_ARG_TYPE_I32:
        target->is_signed = 1;
        target->bits = 32u;
        break;
    case CSM_ARG_TYPE_I64:
        target->is_signed = 1;
        target->bits = 64u;
        break;
    case CSM_ARG_TYPE_U8:
    case CSM_ARG_TYPE_ENUM_U8:
        target->is_signed = 0;
        target->bits = 8u;
        break;
    case CSM_ARG_TYPE_U16:
    case CSM_ARG_TYPE_ENUM_U16:
        target->is_signed = 0;
        target->bits = 16u;
        break;
    case CSM_ARG_TYPE_U32:
    case CSM_ARG_TYPE_ENUM_U32:
    case CSM_ARG_TYPE_REFNUM:
        target->is_signed = 0;
        target->bits = 32u;
        break;
    case CSM_ARG_TYPE_U64:
    case CSM_ARG_TYPE_ENUM_U64:
        target->is_signed = 0;
        target->bits = 64u;
        break;
    default:
        return 0;
    }
    target->width = (size_t)target->bits / 8u;
    return 1;
}

static csm_arg_status_t append_width_u64(csm_arg_buf_t *out, unsigned bits, uint64_t value)
{
    switch (bits) {
    case 8u:
        return csm_arg__buf_append_byte(out, (uint8_t)(value & 0xFFu));
    case 16u:
        return csm_arg__buf_append_u16(out, (uint16_t)(value & 0xFFFFu));
    case 32u:
        return csm_arg__buf_append_u32(out, (uint32_t)(value & 0xFFFFFFFFu));
    default:
        return csm_arg__buf_append_u64(out, value);
    }
}

static csm_arg_status_t write_as_integer(uint8_t code, const csm_arg_value_t *value,
                                         const char *what, csm_arg_buf_t *out)
{
    integer_target_t target;
    csm_arg_status_t status;

    if (!integer_target_of(code, &target)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型码 0x%02X 不支持整数编码",
                             (unsigned)code);
    }
    if (value_is_none(value)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "%s需要整数，得到 None", what);
    }
    if (target.is_signed) {
        int64_t low;
        int64_t high;
        int64_t number;
        csm_arg_value_kind_t kind = csm_arg_value_kind(value);
        if (target.bits == 64u) {
            low = INT64_MIN;
            high = INT64_MAX;
        } else {
            low = -((int64_t)1 << (target.bits - 1u));
            high = ((int64_t)1 << (target.bits - 1u)) - 1;
        }
        switch (kind) {
        case CSM_ARG_VALUE_BOOL:
            number = csm_arg_value_bool_get(value) != 0 ? 1 : 0;
            break;
        case CSM_ARG_VALUE_INT:
            if (csm_arg_value_is_unsigned(value)) {
                uint64_t u = csm_arg_value_uint64(value);
                if (u > (uint64_t)INT64_MAX) {
                    return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                         "%s%llu 超出类型码 0x%02X 的取值范围 [%lld, %lld]", what,
                                         (unsigned long long)u, (unsigned)code, (long long)low,
                                         (long long)high);
                }
                number = (int64_t)u;
            } else {
                number = csm_arg_value_int64(value);
            }
            break;
        case CSM_ARG_VALUE_FLOAT: {
            double d = csm_arg_value_double(value);
            if (!isfinite(d) || floor(d) != d) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "%s需要整数，得到 float", what);
            }
            if (d < -9223372036854775808.0 || d >= 9223372036854775808.0) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "%s%g 超出类型码 0x%02X 的取值范围",
                                     what, d, (unsigned)code);
            }
            number = (int64_t)d;
            break;
        }
        default:
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "%s需要整数，得到类型 %d", what,
                                 (int)kind);
        }
        if (number < low || number > high) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                 "%s%lld 超出类型码 0x%02X 的取值范围 [%lld, %lld]", what,
                                 (long long)number, (unsigned)code, (long long)low,
                                 (long long)high);
        }
        status = append_width_u64(out, target.bits, (uint64_t)number);
        return status;
    } else {
        uint64_t high;
        uint64_t number;
        csm_arg_value_kind_t kind = csm_arg_value_kind(value);
        if (target.bits == 64u) {
            high = UINT64_MAX;
        } else {
            high = ((uint64_t)1 << target.bits) - 1u;
        }
        switch (kind) {
        case CSM_ARG_VALUE_BOOL:
            number = csm_arg_value_bool_get(value) != 0 ? 1u : 0u;
            break;
        case CSM_ARG_VALUE_INT:
            if (csm_arg_value_is_unsigned(value)) {
                number = csm_arg_value_uint64(value);
            } else {
                int64_t s = csm_arg_value_int64(value);
                if (s < 0) {
                    return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                         "%s%lld 超出类型码 0x%02X 的取值范围 [0, %llu]", what,
                                         (long long)s, (unsigned)code,
                                         (unsigned long long)high);
                }
                number = (uint64_t)s;
            }
            break;
        case CSM_ARG_VALUE_FLOAT: {
            double d = csm_arg_value_double(value);
            if (!isfinite(d) || floor(d) != d) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "%s需要整数，得到 float", what);
            }
            if (d < 0.0 || d >= 18446744073709551616.0) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                     "%s%g 超出类型码 0x%02X 的取值范围 [0, %llu]", what, d,
                                     (unsigned)code, (unsigned long long)high);
            }
            number = (uint64_t)d;
            break;
        }
        default:
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "%s需要整数，得到类型 %d", what,
                                 (int)kind);
        }
        if (number > high) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                 "%s%llu 超出类型码 0x%02X 的取值范围 [0, %llu]", what,
                                 (unsigned long long)number, (unsigned)code,
                                 (unsigned long long)high);
        }
        return append_width_u64(out, target.bits, number);
    }
}

/* ---------------------------------------------------------------------------
 * 值 -> 实数 / 复数（Python data._as_real / complex）
 * ------------------------------------------------------------------------- */

static csm_arg_status_t write_as_real(uint8_t code, const csm_arg_value_t *value,
                                      csm_arg_buf_t *out)
{
    double number;
    csm_arg_status_t status;
    if (value_is_none(value)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型码 0x%02X 需要实数，得到 None",
                             (unsigned)code);
    }
    if (csm_arg_value_kind(value) == CSM_ARG_VALUE_BOOL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型码 0x%02X 需要实数，得到 bool",
                             (unsigned)code);
    }
    status = csm_arg__value_to_double(value, 0, &number);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (code == CSM_ARG_TYPE_SGL) {
        return csm_arg__buf_append_f32(out, narrow_single(number));
    }
    return csm_arg__buf_append_f64(out, number);
}

static csm_arg_status_t write_as_complex(uint8_t code, const csm_arg_value_t *value,
                                         csm_arg_buf_t *out)
{
    double real = 0.0;
    double imaginary = 0.0;
    csm_arg_status_t status;
    if (value_is_none(value)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型码 0x%02X 需要复数，得到 None",
                             (unsigned)code);
    }
    status = csm_arg__value_to_complex(value, &real, &imaginary);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (code == CSM_ARG_TYPE_CSG) {
        status = csm_arg__buf_append_f32(out, narrow_single(real));
        if (status != CSM_ARG_OK) {
            return status;
        }
        return csm_arg__buf_append_f32(out, narrow_single(imaginary));
    }
    status = csm_arg__buf_append_f64(out, real);
    if (status != CSM_ARG_OK) {
        return status;
    }
    return csm_arg__buf_append_f64(out, imaginary);
}

/* ---------------------------------------------------------------------------
 * 时间戳（Python datatypes.timestamp_of）
 * ------------------------------------------------------------------------- */

static csm_arg_status_t timestamp_from_value(const csm_arg_value_t *value,
                                             csm_arg_timestamp_t *stamp)
{
    csm_arg_value_kind_t kind;
    if (value_is_none(value)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法把 None 转换为时间戳");
    }
    kind = csm_arg_value_kind(value);
    switch (kind) {
    case CSM_ARG_VALUE_TIMESTAMP: {
        const csm_arg_timestamp_t *source = csm_arg_value_timestamp_get(value);
        *stamp = *source;
        return CSM_ARG_OK;
    }
    case CSM_ARG_VALUE_BOOL:
        stamp->seconds = csm_arg_value_bool_get(value) != 0 ? 1 : 0;
        stamp->fraction = 0u;
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_INT:
        if (csm_arg_value_is_unsigned(value)) {
            uint64_t u = csm_arg_value_uint64(value);
            if (u >= 0x8000000000000000ULL) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                     "时间戳秒数 %llu 超出 int64 范围", (unsigned long long)u);
            }
            stamp->seconds = (int64_t)u;
        } else {
            stamp->seconds = csm_arg_value_int64(value);
        }
        stamp->fraction = 0u;
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_FLOAT: {
        double d = csm_arg_value_double(value);
        double base;
        double scaled;
        double rounded;
        int64_t seconds;
        if (!isfinite(d)) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间戳秒数不是有限值");
        }
        if (d < -9223372036854775808.0 || d >= 9223372036854775808.0) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间戳秒数 %g 超出 int64 范围", d);
        }
        base = floor(d);
        seconds = (int64_t)base;
        scaled = (d - (double)seconds) * 18446744073709551616.0;
        rounded = round_half_even(scaled);
        stamp->seconds = seconds;
        if (rounded <= 0.0) {
            stamp->fraction = 0u;
        } else if (rounded >= 18446744073709551616.0) {
            if (seconds == INT64_MAX) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间戳秒数超出 int64 范围");
            }
            stamp->seconds = seconds + 1;
            stamp->fraction = 0u;
        } else {
            stamp->fraction = (uint64_t)rounded;
        }
        return CSM_ARG_OK;
    }
    default:
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法把类型 %d 的值转换为时间戳", (int)kind);
    }
}

static csm_arg_status_t encode_timestamp_value(const csm_arg_value_t *value, csm_arg_buf_t *out)
{
    csm_arg_status_t status;
    csm_arg_timestamp_t stamp = {0, 0};
    status = timestamp_from_value(value, &stamp);
    if (status != CSM_ARG_OK) {
        return status;
    }
    status = csm_arg__buf_append_i64(out, stamp.seconds);
    if (status != CSM_ARG_OK) {
        return status;
    }
    return csm_arg__buf_append_u64(out, stamp.fraction);
}

/* ---------------------------------------------------------------------------
 * Path 编码
 * ------------------------------------------------------------------------- */

static csm_arg_status_t encode_path_value(const csm_arg_value_t *value, csm_arg_buf_t *out)
{
    csm_arg_status_t status;
    csm_arg_str_view_t text;
    csm_arg_str_list_t components;
    size_t body_size;
    size_t index;
    static const uint8_t magic[4] = {'P', 'T', 'H', '0'};

    if (value_is_none(value)) {
        text.data = NULL;
        text.len = 0;
    } else if (csm_arg_value_kind(value) == CSM_ARG_VALUE_STRING) {
        text = csm_arg_value_string_get(value);
    } else {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "路径值需要字符串，得到类型 %d",
                             (int)csm_arg_value_kind(value));
    }
    status = csm_arg_path_components(text, &components);
    if (status != CSM_ARG_OK) {
        return status;
    }
    body_size = 4u;
    for (index = 0; index < components.count; ++index) {
        if (components.items[index].len > 255u) {
            csm_arg_status_t too_long = csm_arg__fail(
                CSM_ARG_ERROR_FORMAT, "路径分量 %zu 字节超过上限 255", components.items[index].len);
            csm_arg_str_list_free(&components);
            return too_long;
        }
        if (components.items[index].len > SIZE_MAX - body_size - 1u) {
            csm_arg_str_list_free(&components);
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "路径过长");
        }
        body_size += 1u + components.items[index].len;
    }
    if (components.count > UINT32_MAX || body_size > UINT32_MAX) {
        csm_arg_str_list_free(&components);
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "路径数据过长");
    }
    status = csm_arg__buf_append(out, magic, sizeof(magic));
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append_u32(out, (uint32_t)body_size);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append_u32(out, (uint32_t)components.count);
    }
    for (index = 0; status == CSM_ARG_OK && index < components.count; ++index) {
        status = csm_arg__buf_append_byte(out, (uint8_t)components.items[index].len);
        if (status == CSM_ARG_OK) {
            status = csm_arg__buf_append(out, components.items[index].data,
                                         components.items[index].len);
        }
    }
    csm_arg_str_list_free(&components);
    return status;
}

/* ---------------------------------------------------------------------------
 * 数组编码 / 解码
 * ------------------------------------------------------------------------- */

static csm_arg_status_t encode_array_flatten(const csm_arg_type_t *element,
                                             const csm_arg_value_t *value, uint16_t ndims,
                                             unsigned depth, unsigned recursion,
                                             csm_arg_buf_t *out)
{
    csm_arg_status_t status;
    size_t count;
    size_t index;

    if (recursion > CSM_ARG_MAX_INTERNAL_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组值嵌套过深，无法编码");
    }
    if (ndims <= 1u) {
        if (value_is_none(value)) {
            return CSM_ARG_OK;
        }
        if (csm_arg_value_kind(value) == CSM_ARG_VALUE_ARRAY) {
            count = csm_arg_value_array_count(value);
            for (index = 0; index < count; ++index) {
                status = csm_arg__encode_data_at(element, csm_arg_value_array_at(value, index),
                                                 depth + 1u, out);
                if (status != CSM_ARG_OK) {
                    return status;
                }
            }
            return CSM_ARG_OK;
        }
        return csm_arg__encode_data_at(element, value, depth + 1u, out);
    }
    if (value_is_none(value)) {
        return CSM_ARG_OK;
    }
    if (csm_arg_value_kind(value) != CSM_ARG_VALUE_ARRAY) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组值的嵌套层数不足");
    }
    count = csm_arg_value_array_count(value);
    for (index = 0; index < count; ++index) {
        status = encode_array_flatten(element, csm_arg_value_array_at(value, index),
                                      (uint16_t)(ndims - 1u), depth, recursion + 1u, out);
        if (status != CSM_ARG_OK) {
            return status;
        }
    }
    return CSM_ARG_OK;
}

static csm_arg_status_t encode_array_value(const csm_arg_type_t *type,
                                           const csm_arg_value_t *value, unsigned depth,
                                           csm_arg_buf_t *out)
{
    csm_arg_status_t status;
    uint16_t ndims = csm_arg_type_ndims(type);
    const csm_arg_type_t *element = csm_arg_type_element(type);
    int64_t *shape = NULL;
    size_t index;

    if (element == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组元素类型为空");
    }
    if (ndims == 0u) {
        /* parse_td 可能解析出 0 维数组（异常类型）。按“写 ndims 个维度”的约定
         * 不写任何维度，直接按 ndims <= 1 的展平规则编码元素。 */
        return encode_array_flatten(element, value, ndims, depth, 0u, out);
    }
    shape = (int64_t *)csm_arg__malloc((size_t)ndims * sizeof(*shape));
    if (shape == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    status = csm_arg_checked_array_shape(value, ndims, shape);
    if (status != CSM_ARG_OK) {
        free(shape);
        return status;
    }
    for (index = 0; status == CSM_ARG_OK && index < (size_t)ndims; ++index) {
        if (shape[index] < 0 || shape[index] > INT32_MAX) {
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组维度尺寸 %lld 超出 i32 范围",
                                   (long long)shape[index]);
        } else {
            status = csm_arg__buf_append_i32(out, (int32_t)shape[index]);
        }
    }
    if (status == CSM_ARG_OK) {
        status = encode_array_flatten(element, value, ndims, depth, 0u, out);
    }
    free(shape);
    return status;
}

static csm_arg_status_t reshape_build(csm_arg_value_t **items, size_t count,
                                      const int32_t *shape, size_t ndims, unsigned recursion,
                                      csm_arg_value_t **out)
{
    csm_arg_status_t status;
    csm_arg_value_t *array = NULL;
    size_t stride = 1u;
    size_t outer_count;
    size_t index;

    if (recursion > CSM_ARG_MAX_INTERNAL_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组解码结果嵌套过深");
    }
    status = csm_arg__value_new_array(&array);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (ndims <= 1u) {
        for (index = 0; index < count; ++index) {
            status = csm_arg_value_array_append(array, items[index]);
            if (status != CSM_ARG_OK) {
                csm_arg_value_release(array);
                return status;
            }
        }
        *out = array;
        return CSM_ARG_OK;
    }
    for (index = 1u; index < ndims; ++index) {
        size_t dimension = (size_t)shape[index];
        if (dimension == 0u) {
            stride = 0u;
            break;
        }
        if (stride > SIZE_MAX / dimension) {
            stride = SIZE_MAX;
            break;
        }
        stride *= dimension;
    }
    if (stride == 0u) {
        *out = array;
        return CSM_ARG_OK;
    }
    outer_count = count / stride;
    for (index = 0; index < outer_count; ++index) {
        csm_arg_value_t *child = NULL;
        status = reshape_build(items + index * stride, stride, shape + 1, ndims - 1u,
                               recursion + 1u, &child);
        if (status != CSM_ARG_OK) {
            csm_arg_value_release(array);
            return status;
        }
        status = csm_arg_value_array_append(array, child);
        csm_arg_value_release(child);
        if (status != CSM_ARG_OK) {
            csm_arg_value_release(array);
            return status;
        }
    }
    *out = array;
    return CSM_ARG_OK;
}

static csm_arg_status_t decode_array_value(const csm_arg_type_t *type, const uint8_t *data,
                                           size_t size, size_t offset, unsigned depth,
                                           csm_arg_value_t **out, size_t *next_offset)
{
    csm_arg_status_t status = CSM_ARG_OK;
    uint16_t ndims = csm_arg_type_ndims(type);
    const csm_arg_type_t *element = csm_arg_type_element(type);
    int32_t *shape = NULL;
    uint64_t total = 1u;
    size_t element_min;
    csm_arg_value_t **items = NULL;
    size_t decoded = 0u;
    size_t index;
    csm_arg_value_t *result = NULL;

    if (element == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组元素类型为空");
    }
    if (ndims != 0u) {
        shape = (int32_t *)csm_arg__calloc(ndims, sizeof(*shape));
        if (shape == NULL) {
            return CSM_ARG_ERROR_NO_MEMORY;
        }
    }
    for (index = 0; index < (size_t)ndims; ++index) {
        int32_t dimension;
        status = csm_arg__check_available(size, offset, 4u, "数组维度尺寸");
        if (status != CSM_ARG_OK) {
            goto done;
        }
        dimension = csm_arg__get_i32(data + offset);
        offset += 4u;
        if (dimension < 0) {
            status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组维度尺寸为负：%d",
                                   (int)dimension);
            goto done;
        }
        shape[index] = dimension;
        total = saturating_mul_u64(total, (uint64_t)(uint32_t)dimension);
    }
    element_min = csm_arg__min_data_size(element);
    if (element_min == 0u && total > 0u) {
        status = csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                               "数组元素的数据区长度可能为 0，非空数组无法定位");
        goto done;
    }
    status = csm_arg__check_count(total, element_min, (int64_t)size - (int64_t)offset,
                                  "数组元素个数");
    if (status != CSM_ARG_OK) {
        goto done;
    }
    if (total == 0u) {
        status = csm_arg__value_new_array(&result);
        if (status == CSM_ARG_OK) {
            *out = result;
            *next_offset = offset;
        }
        goto done;
    }
    if (ndims > CSM_ARG_MAX_INTERNAL_NESTING) {
        status = csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组维数 %u 过大，解码结果嵌套过深",
                               (unsigned)ndims);
        goto done;
    }
    if (total > (uint64_t)(SIZE_MAX / sizeof(*items))) {
        status = csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
        goto done;
    }
    items = (csm_arg_value_t **)csm_arg__calloc((size_t)total, sizeof(*items));
    if (items == NULL) {
        status = CSM_ARG_ERROR_NO_MEMORY;
        goto done;
    }
    for (index = 0; index < (size_t)total; ++index) {
        csm_arg_value_t *item = NULL;
        status = csm_arg__decode_data_at(element, data, size, offset, depth + 1u, &item,
                                         &offset);
        if (status != CSM_ARG_OK) {
            goto done;
        }
        items[index] = item;
        decoded = index + 1u;
    }
    status = reshape_build(items, (size_t)total, shape, ndims, 0u, &result);
    if (status == CSM_ARG_OK) {
        *out = result;
        *next_offset = offset;
    }

done:
    if (items != NULL) {
        for (index = 0; index < decoded; ++index) {
            csm_arg_value_release(items[index]);
        }
        free(items);
    }
    free(shape);
    return status;
}

/* ---------------------------------------------------------------------------
 * 簇编码 / 解码
 * ------------------------------------------------------------------------- */

static int view_names_equal(csm_arg_str_view_t left, csm_arg_str_view_t right)
{
    if (left.len != right.len) {
        return 0;
    }
    if (left.len == 0) {
        return 1;
    }
    return memcmp(left.data, right.data, left.len) == 0;
}

static int cluster_names_all_empty(const csm_arg_value_t *value)
{
    size_t count = csm_arg_value_cluster_count(value);
    size_t index;
    for (index = 0; index < count; ++index) {
        if (csm_arg_value_cluster_field_name(value, index).len != 0) {
            return 0;
        }
    }
    return 1;
}

static int find_named_field(const csm_arg_value_t *value, csm_arg_str_view_t name,
                            size_t *index_out)
{
    size_t count = csm_arg_value_cluster_count(value);
    size_t index;
    for (index = 0; index < count; ++index) {
        if (view_names_equal(csm_arg_value_cluster_field_name(value, index), name)) {
            *index_out = index;
            return 1;
        }
    }
    return 0;
}

static int type_has_field_name(const csm_arg_type_t *type, csm_arg_str_view_t name)
{
    size_t count = csm_arg_type_field_count(type);
    size_t index;
    for (index = 0; index < count; ++index) {
        if (view_names_equal(csm_arg_type_field_name(type, index), name)) {
            return 1;
        }
    }
    return 0;
}

static csm_arg_status_t encode_cluster_value(const csm_arg_type_t *type,
                                             const csm_arg_value_t *value, unsigned depth,
                                             csm_arg_buf_t *out)
{
    csm_arg_status_t status;
    size_t field_count = csm_arg_type_field_count(type);
    csm_arg_value_kind_t kind;
    size_t index;

    if (value_is_none(value)) {
        if (field_count != 0u) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇有 %zu 个字段，但值为 None",
                                 field_count);
        }
        return CSM_ARG_OK;
    }
    kind = csm_arg_value_kind(value);
    if (kind == CSM_ARG_VALUE_ARRAY) {
        size_t count = csm_arg_value_array_count(value);
        if (count != field_count) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇有 %zu 个字段，但提供了 %zu 个值",
                                 field_count, count);
        }
        for (index = 0; index < field_count; ++index) {
            const csm_arg_type_t *field_type = csm_arg_type_field_type(type, index);
            if (field_type == NULL) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇字段类型为空");
            }
            status = csm_arg__encode_data_at(field_type, csm_arg_value_array_at(value, index),
                                             depth + 1u, out);
            if (status != CSM_ARG_OK) {
                return status;
            }
        }
        return CSM_ARG_OK;
    }
    if (kind == CSM_ARG_VALUE_CLUSTER) {
        size_t value_count = csm_arg_value_cluster_count(value);
        if (cluster_names_all_empty(value)) {
            if (value_count != field_count) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                     "簇有 %zu 个字段，但提供了 %zu 个值", field_count,
                                     value_count);
            }
            for (index = 0; index < field_count; ++index) {
                const csm_arg_type_t *field_type = csm_arg_type_field_type(type, index);
                if (field_type == NULL) {
                    return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇字段类型为空");
                }
                status = csm_arg__encode_data_at(field_type,
                                                 csm_arg_value_cluster_at(value, index),
                                                 depth + 1u, out);
                if (status != CSM_ARG_OK) {
                    return status;
                }
            }
            return CSM_ARG_OK;
        }
        /* 命名匹配（Python dict 语义）：缺字段与未知字段都拒绝。 */
        for (index = 0; index < field_count; ++index) {
            csm_arg_str_view_t name = csm_arg_type_field_name(type, index);
            size_t found = 0;
            if (!find_named_field(value, name, &found)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇值缺少字段 %.*s", (int)name.len,
                                     name.data != NULL ? name.data : "");
            }
        }
        for (index = 0; index < value_count; ++index) {
            csm_arg_str_view_t name = csm_arg_value_cluster_field_name(value, index);
            if (!type_has_field_name(type, name)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇值存在未知字段 %.*s",
                                     (int)name.len, name.data != NULL ? name.data : "");
            }
        }
        for (index = 0; index < field_count; ++index) {
            csm_arg_str_view_t name = csm_arg_type_field_name(type, index);
            const csm_arg_type_t *field_type = csm_arg_type_field_type(type, index);
            size_t found = 0;
            if (field_type == NULL) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇字段类型为空");
            }
            (void)find_named_field(value, name, &found);
            status = csm_arg__encode_data_at(field_type,
                                             csm_arg_value_cluster_at(value, found),
                                             depth + 1u, out);
            if (status != CSM_ARG_OK) {
                return status;
            }
        }
        return CSM_ARG_OK;
    }
    return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇值不支持类型 %d", (int)kind);
}

static csm_arg_status_t decode_cluster_value(const csm_arg_type_t *type, const uint8_t *data,
                                             size_t size, size_t offset, unsigned depth,
                                             csm_arg_value_t **out, size_t *next_offset)
{
    csm_arg_status_t status;
    csm_arg_value_t *cluster = NULL;
    size_t count = csm_arg_type_field_count(type);
    size_t index;

    status = csm_arg__value_new_cluster(&cluster);
    if (status != CSM_ARG_OK) {
        return status;
    }
    for (index = 0; index < count; ++index) {
        const csm_arg_type_t *field_type = csm_arg_type_field_type(type, index);
        csm_arg_str_view_t field_name = csm_arg_type_field_name(type, index);
        csm_arg_value_t *item = NULL;
        if (field_type == NULL) {
            csm_arg_value_release(cluster);
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇字段类型为空");
        }
        status = csm_arg__decode_data_at(field_type, data, size, offset, depth + 1u, &item,
                                         &offset);
        if (status != CSM_ARG_OK) {
            csm_arg_value_release(cluster);
            return status;
        }
        status = csm_arg_value_cluster_append(cluster, field_name, item);
        csm_arg_value_release(item);
        if (status != CSM_ARG_OK) {
            csm_arg_value_release(cluster);
            return status;
        }
    }
    *out = cluster;
    *next_offset = offset;
    return CSM_ARG_OK;
}

/* ---------------------------------------------------------------------------
 * Waveform 编码 / 解码
 * ------------------------------------------------------------------------- */

static csm_arg_status_t encode_waveform_value(const csm_arg_type_t *type,
                                              const csm_arg_value_t *value, unsigned depth,
                                              csm_arg_buf_t *out)
{
    csm_arg_status_t status;
    const csm_arg_waveform_t *waveform = csm_arg_value_waveform_get(value);
    const csm_arg_type_t *element = csm_arg_type_element(type);
    const csm_arg_value_t *samples;
    size_t count;
    size_t index;
    csm_arg_str_t source;

    if (waveform == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形值无效或不是波形值");
    }
    if (element == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形元素类型为空");
    }
    status = csm_arg__buf_append_i64(out, waveform->t0.seconds);
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append_u64(out, waveform->t0.fraction);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append_f64(out, waveform->dt);
    }
    samples = waveform->samples;
    if (samples != NULL && csm_arg_value_kind(samples) != CSM_ARG_VALUE_ARRAY) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形的采样值必须是数组");
    }
    count = samples != NULL ? csm_arg_value_array_count(samples) : 0u;
    if (count > (size_t)INT32_MAX) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形元素个数过多");
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append_i32(out, (int32_t)count);
    }
    for (index = 0; status == CSM_ARG_OK && index < count; ++index) {
        status = csm_arg__encode_data_at(element, csm_arg_value_array_at(samples, index),
                                         depth + 1u, out);
    }
    if (status != CSM_ARG_OK) {
        return status;
    }
    status = csm_arg__buf_append_byte(out, waveform->error.status ? 1u : 0u);
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append_i32(out, waveform->error.code);
    }
    source = waveform->error.source;
    if (status == CSM_ARG_OK) {
        if (source.len > (size_t)INT32_MAX) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形 error 的描述过长");
        }
        status = csm_arg__buf_append_i32(out, (int32_t)source.len);
    }
    if (status == CSM_ARG_OK) {
        status = csm_arg__buf_append(out, source.data, source.len);
    }
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (waveform->attributes.data == NULL || waveform->attributes.len == 0u) {
        csm_arg_bytes_view_t empty_blob = csm_arg_empty_variant_blob();
        return csm_arg__buf_append(out, empty_blob.data, empty_blob.len);
    } else {
        size_t blob_len = 0u;
        status = csm_arg__blob_size_at(waveform->attributes.data, waveform->attributes.len, 0u,
                                       0u, &blob_len);
        if (status != CSM_ARG_OK) {
            return status;
        }
        if (blob_len != waveform->attributes.len) {
            return csm_arg__fail(
                CSM_ARG_ERROR_FORMAT, "变体值的 %zu 字节不是一个完整 variant blob",
                waveform->attributes.len);
        }
        return csm_arg__buf_append(out, waveform->attributes.data, waveform->attributes.len);
    }
}

static csm_arg_status_t decode_waveform_value(const csm_arg_type_t *type, const uint8_t *data,
                                              size_t size, size_t offset, unsigned depth,
                                              csm_arg_value_t **out, size_t *next_offset)
{
    csm_arg_status_t status = CSM_ARG_OK;
    const csm_arg_type_t *element = csm_arg_type_element(type);
    csm_arg_timestamp_t stamp;
    double dt;
    int32_t count;
    size_t element_min;
    csm_arg_value_t *samples = NULL;
    csm_arg_value_t *result = NULL;
    csm_arg_str_view_t source;
    csm_arg_bytes_view_t attributes;
    size_t index;
    size_t blob_len = 0u;
    int error_status;

    if (element == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形元素类型为空");
    }
    status = csm_arg__check_available(size, offset, 28u, "波形头部");
    if (status != CSM_ARG_OK) {
        return status;
    }
    stamp.seconds = csm_arg__get_i64(data + offset);
    stamp.fraction = csm_arg__get_u64(data + offset + 8u);
    offset += 16u;
    dt = csm_arg__get_f64(data + offset);
    offset += 8u;
    count = csm_arg__get_i32(data + offset);
    offset += 4u;
    if (count < 0) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形元素个数为负：%d", (int)count);
    }
    element_min = csm_arg__min_data_size(element);
    if (element_min == 0u && count > 0) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                             "波形元素的数据区长度可能为 0，非空波形无法定位");
    }
    status = csm_arg__check_count((uint64_t)count, element_min,
                                  (int64_t)size - (int64_t)offset, "波形元素个数");
    if (status != CSM_ARG_OK) {
        return status;
    }
    status = csm_arg__value_new_array(&samples);
    if (status != CSM_ARG_OK) {
        return status;
    }
    for (index = 0; index < (size_t)count; ++index) {
        csm_arg_value_t *item = NULL;
        status = csm_arg__decode_data_at(element, data, size, offset, depth + 1u, &item,
                                         &offset);
        if (status != CSM_ARG_OK) {
            csm_arg_value_release(samples);
            return status;
        }
        status = csm_arg_value_array_append(samples, item);
        csm_arg_value_release(item);
        if (status != CSM_ARG_OK) {
            csm_arg_value_release(samples);
            return status;
        }
    }
    status = csm_arg__check_available(size, offset, 5u, "波形的 error 分量");
    if (status != CSM_ARG_OK) {
        csm_arg_value_release(samples);
        return status;
    }
    error_status = data[offset] != 0u ? 1 : 0;
    offset += 1u;
    source.data = NULL;
    source.len = 0;
    {
        int32_t code = csm_arg__get_i32(data + offset);
        int32_t length;
        offset += 4u;
        status = csm_arg__check_available(size, offset, 4u, "波形 error 的描述长度");
        if (status != CSM_ARG_OK) {
            csm_arg_value_release(samples);
            return status;
        }
        length = csm_arg__get_i32(data + offset);
        offset += 4u;
        status = csm_arg__check_text_length(length, (int64_t)size - (int64_t)offset,
                                            "波形 error 的描述");
        if (status != CSM_ARG_OK) {
            csm_arg_value_release(samples);
            return status;
        }
        source.data = (const char *)(data + offset);
        source.len = (size_t)length;
        offset += (size_t)length;
        status = csm_arg__blob_size_at(data, size, offset, depth + 1u, &blob_len);
        if (status != CSM_ARG_OK) {
            csm_arg_value_release(samples);
            return status;
        }
        status = csm_arg__check_available(size, offset, (uint64_t)blob_len, "波形 attributes");
        if (status != CSM_ARG_OK) {
            csm_arg_value_release(samples);
            return status;
        }
        attributes.data = data + offset;
        attributes.len = blob_len;
        offset += blob_len;
        status = csm_arg__value_new_waveform(&stamp, dt, samples, error_status, code, source,
                                             attributes.data, attributes.len, &result);
        if (status != CSM_ARG_OK) {
            csm_arg_value_release(samples);
            return status;
        }
    }
    *out = result;
    *next_offset = offset;
    return CSM_ARG_OK;
}

/* ---------------------------------------------------------------------------
 * 数据区解码
 * ------------------------------------------------------------------------- */

static csm_arg_status_t decode_integer_value(uint8_t code, const uint8_t *data, size_t size,
                                             size_t offset, csm_arg_value_t **out,
                                             size_t *next_offset)
{
    integer_target_t target;
    csm_arg_status_t status;
    uint64_t raw = 0;
    int64_t signed_value;

    if (!integer_target_of(code, &target)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型码 0x%02X 不支持整数解码",
                             (unsigned)code);
    }
    status = csm_arg__check_available(size, offset, (uint64_t)target.width,
                                      csm_arg__is_enum_type_code(code) ? "枚举值" : "数值");
    if (status != CSM_ARG_OK) {
        return status;
    }
    switch (target.width) {
    case 1u:
        raw = data[offset];
        break;
    case 2u:
        raw = csm_arg__get_u16(data + offset);
        break;
    case 4u:
        raw = csm_arg__get_u32(data + offset);
        break;
    default:
        raw = csm_arg__get_u64(data + offset);
        break;
    }
    if (target.is_signed) {
        switch (target.bits) {
        case 8u:
            signed_value = (int64_t)(int8_t)(uint8_t)raw;
            break;
        case 16u:
            signed_value = (int64_t)(int16_t)(uint16_t)raw;
            break;
        case 32u:
            signed_value = (int64_t)(int32_t)(uint32_t)raw;
            break;
        default:
            signed_value = (int64_t)raw;
            break;
        }
        status = csm_arg__value_new_int(signed_value, out);
    } else {
        status = csm_arg__value_new_uint(raw, out);
    }
    if (status != CSM_ARG_OK) {
        return status;
    }
    *next_offset = offset + target.width;
    return CSM_ARG_OK;
}

static csm_arg_status_t decode_float_value(uint8_t code, const uint8_t *data, size_t size,
                                           size_t offset, csm_arg_value_t **out,
                                           size_t *next_offset)
{
    csm_arg_status_t status;
    size_t width = code == CSM_ARG_TYPE_SGL ? 4u : 8u;
    double number;
    status = csm_arg__check_available(size, offset, (uint64_t)width, "数值");
    if (status != CSM_ARG_OK) {
        return status;
    }
    number = code == CSM_ARG_TYPE_SGL ? (double)csm_arg__get_f32(data + offset)
                                      : csm_arg__get_f64(data + offset);
    status = csm_arg__value_new_float(number, out);
    if (status != CSM_ARG_OK) {
        return status;
    }
    *next_offset = offset + width;
    return CSM_ARG_OK;
}

static csm_arg_status_t decode_complex_value(uint8_t code, const uint8_t *data, size_t size,
                                             size_t offset, csm_arg_value_t **out,
                                             size_t *next_offset)
{
    csm_arg_status_t status;
    size_t width = code == CSM_ARG_TYPE_CSG ? 8u : 16u;
    double real;
    double imaginary;
    status = csm_arg__check_available(size, offset, (uint64_t)width, "数值");
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (code == CSM_ARG_TYPE_CSG) {
        real = (double)csm_arg__get_f32(data + offset);
        imaginary = (double)csm_arg__get_f32(data + offset + 4u);
    } else {
        real = csm_arg__get_f64(data + offset);
        imaginary = csm_arg__get_f64(data + offset + 8u);
    }
    status = csm_arg__value_new_complex(real, imaginary, out);
    if (status != CSM_ARG_OK) {
        return status;
    }
    *next_offset = offset + width;
    return CSM_ARG_OK;
}

static csm_arg_status_t decode_path_value(const uint8_t *data, size_t size, size_t offset,
                                          csm_arg_value_t **out, size_t *next_offset)
{
    csm_arg_status_t status;
    uint32_t rest;
    uint32_t count;
    size_t pos;
    size_t end;
    csm_arg_str_view_t *components = NULL;
    csm_arg_str_t text;
    size_t index;
    csm_arg_value_t *value = NULL;

    status = csm_arg__check_available(size, offset, 8u, "路径头");
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (memcmp(data + offset, "PTH0", 4u) != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "路径数据没有以 'PTH0' 开头");
    }
    rest = csm_arg__get_u32(data + offset + 4u);
    status = csm_arg__check_available(size, offset, 8u + (uint64_t)rest, "路径数据");
    if (status != CSM_ARG_OK) {
        return status;
    }
    end = offset + 8u + (size_t)rest;
    pos = offset + 8u;
    status = csm_arg__check_available(size, pos, 4u, "路径分量个数");
    if (status != CSM_ARG_OK) {
        return status;
    }
    count = csm_arg__get_u32(data + pos);
    pos += 4u;
    status = csm_arg__check_count(count, 1u, (int64_t)end - (int64_t)pos, "路径分量个数");
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (count != 0u) {
        components = (csm_arg_str_view_t *)csm_arg__calloc(count, sizeof(*components));
        if (components == NULL) {
            return CSM_ARG_ERROR_NO_MEMORY;
        }
    }
    for (index = 0; index < (size_t)count; ++index) {
        uint8_t length;
        status = csm_arg__check_available(size, pos, 1u, "路径分量长度");
        if (status != CSM_ARG_OK) {
            free(components);
            return status;
        }
        length = data[pos];
        pos += 1u;
        status = csm_arg__check_available(size, pos, (uint64_t)length, "路径分量内容");
        if (status != CSM_ARG_OK) {
            free(components);
            return status;
        }
        components[index].data = (const char *)(data + pos);
        components[index].len = length;
        pos += (size_t)length;
    }
    if (pos > end) {
        free(components);
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "路径分量越过数据区结尾");
    }
    status = csm_arg_components_to_path(components, (size_t)count, &text);
    free(components);
    if (status != CSM_ARG_OK) {
        return status;
    }
    status = csm_arg__value_new_string(text.data, text.len, &value);
    csm_arg_str_free(&text);
    if (status != CSM_ARG_OK) {
        return status;
    }
    *out = value;
    *next_offset = end;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__decode_data_at(const csm_arg_type_t *type, const uint8_t *data,
                                         size_t size, size_t offset, unsigned depth,
                                         csm_arg_value_t **value_out, size_t *next_offset)
{
    csm_arg_status_t status;
    uint8_t code;
    csm_arg_value_t *value = NULL;
    size_t next = offset;

    if (type == NULL || value_out == NULL || next_offset == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "decode_data 的参数为空指针");
    }
    *value_out = NULL;
    *next_offset = 0;
    if (data == NULL && size != 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "decode_data 的数据指针为空");
    }
    status = csm_arg__check_depth(depth);
    if (status != CSM_ARG_OK) {
        return status;
    }
    code = csm_arg_type_code(type);

    if (code == CSM_ARG_TYPE_NULL) {
        status = csm_arg__value_new_null(&value);
        next = offset;
    } else if (code == CSM_ARG_TYPE_BOOLEAN) {
        status = csm_arg__check_available(size, offset, 1u, "布尔值");
        if (status == CSM_ARG_OK) {
            status = csm_arg__value_new_bool(data[offset] != 0u ? 1 : 0, &value);
            next = offset + 1u;
        }
    } else if (csm_arg__is_enum_type_code(code)) {
        status = decode_integer_value(code, data, size, offset, &value, &next);
    } else if (is_numeric_format_code(code)) {
        if (code == CSM_ARG_TYPE_CSG || code == CSM_ARG_TYPE_CDB) {
            status = decode_complex_value(code, data, size, offset, &value, &next);
        } else if (code == CSM_ARG_TYPE_SGL || code == CSM_ARG_TYPE_DBL) {
            status = decode_float_value(code, data, size, offset, &value, &next);
        } else {
            status = decode_integer_value(code, data, size, offset, &value, &next);
        }
    } else if (code == CSM_ARG_TYPE_STRING || code == CSM_ARG_TYPE_PICTURE) {
        int32_t length;
        size_t start;
        status = csm_arg__check_available(size, offset, 4u, "文本长度");
        if (status == CSM_ARG_OK) {
            length = csm_arg__get_i32(data + offset);
            status = csm_arg__check_text_length(length, (int64_t)size - (int64_t)offset - 4,
                                                "文本");
            if (status == CSM_ARG_OK) {
                start = offset + 4u;
                status = csm_arg__value_new_string((const char *)(data + start), (size_t)length,
                                                   &value);
                next = start + (size_t)length;
            }
        }
    } else if (code == CSM_ARG_TYPE_PATH) {
        status = decode_path_value(data, size, offset, &value, &next);
    } else if (code == CSM_ARG_TYPE_ARRAY) {
        status = decode_array_value(type, data, size, offset, depth, &value, &next);
    } else if (code == CSM_ARG_TYPE_CLUSTER) {
        status = decode_cluster_value(type, data, size, offset, depth, &value, &next);
    } else if (code == CSM_ARG_TYPE_VARIANT) {
        size_t blob_len = 0u;
        status = csm_arg__blob_size_at(data, size, offset, depth + 1u, &blob_len);
        if (status == CSM_ARG_OK) {
            status = csm_arg__check_available(size, offset, (uint64_t)blob_len, "variant 数据");
        }
        if (status == CSM_ARG_OK) {
            status = csm_arg__value_new_bytes(data + offset, blob_len, &value);
            next = offset + blob_len;
        }
    } else if (code == CSM_ARG_TYPE_WAVEFORM) {
        if (csm_arg_type_subtype(type) == CSM_ARG_SUBTYPE_TIMESTAMP) {
            status = csm_arg__check_available(size, offset, 16u, "时间戳数据");
            if (status == CSM_ARG_OK) {
                status = csm_arg__value_new_timestamp(csm_arg__get_i64(data + offset),
                                                      csm_arg__get_u64(data + offset + 8u),
                                                      &value);
                next = offset + 16u;
            }
        } else {
            status = decode_waveform_value(type, data, size, offset, depth, &value, &next);
        }
    } else if (code == CSM_ARG_TYPE_REFNUM) {
        status = decode_integer_value(code, data, size, offset, &value, &next);
    } else {
        status = csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                               "类型码 0x%02X 不在支持范围内，无法解码数据", (unsigned)code);
    }
    if (status != CSM_ARG_OK) {
        csm_arg_value_release(value);
        return status;
    }
    *value_out = value;
    *next_offset = next;
    return CSM_ARG_OK;
}

/* ---------------------------------------------------------------------------
 * 数据区编码入口（递归）
 * ------------------------------------------------------------------------- */

csm_arg_status_t csm_arg__encode_data_at(const csm_arg_type_t *type, const csm_arg_value_t *value,
                                         unsigned depth, csm_arg_buf_t *out)
{
    csm_arg_status_t status;
    uint8_t code;

    if (type == NULL || out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "encode_data 的参数为空指针");
    }
    status = csm_arg__check_depth(depth);
    if (status != CSM_ARG_OK) {
        return status;
    }
    code = csm_arg_type_code(type);

    if (code == CSM_ARG_TYPE_NULL) {
        return CSM_ARG_OK;
    }
    if (code == CSM_ARG_TYPE_BOOLEAN) {
        return csm_arg__buf_append_byte(out, csm_arg__value_truthy(value) ? 1u : 0u);
    }
    if (csm_arg__is_enum_type_code(code)) {
        return write_as_integer(code, value, "枚举值", out);
    }
    if (is_numeric_format_code(code)) {
        if (code == CSM_ARG_TYPE_CSG || code == CSM_ARG_TYPE_CDB) {
            return write_as_complex(code, value, out);
        }
        if (code == CSM_ARG_TYPE_SGL || code == CSM_ARG_TYPE_DBL) {
            return write_as_real(code, value, out);
        }
        return write_as_integer(code, value, "数值", out);
    }
    if (code == CSM_ARG_TYPE_STRING || code == CSM_ARG_TYPE_PICTURE) {
        const char *raw = NULL;
        size_t length = 0u;
        if (!value_is_none(value)) {
            csm_arg_value_kind_t kind = csm_arg_value_kind(value);
            if (kind == CSM_ARG_VALUE_STRING) {
                csm_arg_str_view_t text = csm_arg_value_string_get(value);
                raw = text.data;
                length = text.len;
            } else if (kind == CSM_ARG_VALUE_BYTES) {
                csm_arg_bytes_view_t bytes = csm_arg_value_bytes_get(value);
                raw = (const char *)bytes.data;
                length = bytes.len;
            } else {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                     "文本类型的值必须是字符串或字节串，得到类型 %d", (int)kind);
            }
        }
        if (length > (size_t)INT32_MAX) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "文本过长");
        }
        status = csm_arg__buf_append_i32(out, (int32_t)length);
        if (status != CSM_ARG_OK) {
            return status;
        }
        return csm_arg__buf_append(out, raw, length);
    }
    if (code == CSM_ARG_TYPE_PATH) {
        return encode_path_value(value, out);
    }
    if (code == CSM_ARG_TYPE_ARRAY) {
        return encode_array_value(type, value, depth, out);
    }
    if (code == CSM_ARG_TYPE_CLUSTER) {
        return encode_cluster_value(type, value, depth, out);
    }
    if (code == CSM_ARG_TYPE_VARIANT) {
        if (value_is_none(value)) {
            csm_arg_bytes_view_t empty_blob = csm_arg_empty_variant_blob();
            return csm_arg__buf_append(out, empty_blob.data, empty_blob.len);
        }
        if (csm_arg_value_kind(value) == CSM_ARG_VALUE_BYTES) {
            csm_arg_bytes_view_t bytes = csm_arg_value_bytes_get(value);
            if (bytes.len == 0u) {
                csm_arg_bytes_view_t empty_blob = csm_arg_empty_variant_blob();
                return csm_arg__buf_append(out, empty_blob.data, empty_blob.len);
            } else {
                size_t blob_len = 0u;
                status = csm_arg__blob_size_at(bytes.data, bytes.len, 0u, 0u, &blob_len);
                if (status != CSM_ARG_OK) {
                    return status;
                }
                if (blob_len != bytes.len) {
                    return csm_arg__fail(
                        CSM_ARG_ERROR_FORMAT, "变体值的 %zu 字节不是一个完整 variant blob",
                        bytes.len);
                }
                return csm_arg__buf_append(out, bytes.data, bytes.len);
            }
        }
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "变体值必须是字节串，得到类型 %d",
                             (int)csm_arg_value_kind(value));
    }
    if (code == CSM_ARG_TYPE_WAVEFORM) {
        if (csm_arg_type_subtype(type) == CSM_ARG_SUBTYPE_TIMESTAMP) {
            return encode_timestamp_value(value, out);
        }
        return encode_waveform_value(type, value, depth, out);
    }
    if (code == CSM_ARG_TYPE_REFNUM) {
        return write_as_integer(code, value, "引用号", out);
    }
    return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型码 0x%02X 不在支持范围内，无法编码数据",
                         (unsigned)code);
}

/* ---------------------------------------------------------------------------
 * 数据区长度遍历（_data_end）
 * ------------------------------------------------------------------------- */

static csm_arg_status_t waveform_data_end(const csm_arg_type_t *type, const uint8_t *data,
                                          size_t size, size_t offset, unsigned depth,
                                          size_t *end)
{
    csm_arg_status_t status;
    const csm_arg_type_t *element = csm_arg_type_element(type);
    size_t pos;
    int32_t count;
    size_t element_min;
    size_t index;
    int32_t source_length;
    size_t blob_len = 0u;

    if (element == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形元素类型为空");
    }
    status = csm_arg__check_available(size, offset, 24u, "波形头部");
    if (status != CSM_ARG_OK) {
        return status;
    }
    pos = offset + 24u;
    status = csm_arg__check_available(size, pos, 4u, "波形元素个数");
    if (status != CSM_ARG_OK) {
        return status;
    }
    count = csm_arg__get_i32(data + pos);
    pos += 4u;
    if (count < 0) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "波形元素个数为负：%d", (int)count);
    }
    element_min = csm_arg__min_data_size(element);
    if (element_min == 0u && count > 0) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                             "波形元素的数据区长度可能为 0，非空波形无法定位");
    }
    status = csm_arg__check_count((uint64_t)count, element_min,
                                  (int64_t)size - (int64_t)pos, "波形元素个数");
    if (status != CSM_ARG_OK) {
        return status;
    }
    for (index = 0; index < (size_t)count; ++index) {
        status = csm_arg__data_end(element, data, size, pos, depth + 1u, &pos);
        if (status != CSM_ARG_OK) {
            return status;
        }
    }
    status = csm_arg__check_available(size, pos, 5u, "波形的 error 分量");
    if (status != CSM_ARG_OK) {
        return status;
    }
    pos += 5u;
    status = csm_arg__check_available(size, pos, 4u, "波形 error 的描述长度");
    if (status != CSM_ARG_OK) {
        return status;
    }
    source_length = csm_arg__get_i32(data + pos);
    pos += 4u;
    status = csm_arg__check_text_length(source_length, (int64_t)size - (int64_t)pos,
                                        "波形 error 的描述");
    if (status != CSM_ARG_OK) {
        return status;
    }
    pos += (size_t)source_length;
    status = csm_arg__blob_size_at(data, size, pos, depth + 1u, &blob_len);
    if (status != CSM_ARG_OK) {
        return status;
    }
    *end = pos + blob_len;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg__data_end(const csm_arg_type_t *type, const uint8_t *data, size_t size,
                                   size_t offset, unsigned depth, size_t *end)
{
    csm_arg_status_t status;
    uint8_t code;

    if (type == NULL || end == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "data_end 的参数为空指针");
    }
    status = csm_arg__check_depth(depth);
    if (status != CSM_ARG_OK) {
        return status;
    }
    code = csm_arg_type_code(type);
    if (code == CSM_ARG_TYPE_NULL) {
        *end = offset;
        return CSM_ARG_OK;
    }
    if (code == CSM_ARG_TYPE_ARRAY) {
        size_t pos = offset;
        uint64_t total = 1u;
        uint16_t ndims = csm_arg_type_ndims(type);
        const csm_arg_type_t *element = csm_arg_type_element(type);
        size_t element_min;
        size_t index;
        uint64_t count;
        for (index = 0; index < (size_t)ndims; ++index) {
            int32_t dimension;
            status = csm_arg__check_available(size, pos, 4u, "数组维度尺寸");
            if (status != CSM_ARG_OK) {
                return status;
            }
            dimension = csm_arg__get_i32(data + pos);
            if (dimension < 0) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组维度尺寸为负：%d",
                                     (int)dimension);
            }
            total = saturating_mul_u64(total, (uint64_t)(uint32_t)dimension);
            pos += 4u;
        }
        if (element == NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组元素类型为空");
        }
        element_min = csm_arg__min_data_size(element);
        if (element_min == 0u && total > 0u) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                 "数组元素的数据区长度可能为 0，非空数组无法定位");
        }
        status = csm_arg__check_count(total, element_min, (int64_t)size - (int64_t)pos,
                                      "数组元素个数");
        if (status != CSM_ARG_OK) {
            return status;
        }
        for (count = 0; count < total; ++count) {
            status = csm_arg__data_end(element, data, size, pos, depth + 1u, &pos);
            if (status != CSM_ARG_OK) {
                return status;
            }
        }
        *end = pos;
        return CSM_ARG_OK;
    }
    if (code == CSM_ARG_TYPE_CLUSTER) {
        size_t pos = offset;
        size_t count = csm_arg_type_field_count(type);
        size_t index;
        for (index = 0; index < count; ++index) {
            const csm_arg_type_t *field_type = csm_arg_type_field_type(type, index);
            if (field_type == NULL) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "簇字段类型为空");
            }
            status = csm_arg__data_end(field_type, data, size, pos, depth + 1u, &pos);
            if (status != CSM_ARG_OK) {
                return status;
            }
        }
        *end = pos;
        return CSM_ARG_OK;
    }
    if (code == CSM_ARG_TYPE_VARIANT) {
        size_t blob_len = 0u;
        status = csm_arg__blob_size_at(data, size, offset, depth + 1u, &blob_len);
        if (status != CSM_ARG_OK) {
            return status;
        }
        *end = offset + blob_len;
        return CSM_ARG_OK;
    }
    if (code == CSM_ARG_TYPE_WAVEFORM) {
        if (csm_arg_type_subtype(type) == CSM_ARG_SUBTYPE_TIMESTAMP) {
            status = csm_arg__check_available(size, offset, 16u, "时间戳数据");
            if (status != CSM_ARG_OK) {
                return status;
            }
            *end = offset + 16u;
            return CSM_ARG_OK;
        }
        return waveform_data_end(type, data, size, offset, depth, end);
    }
    if (code == CSM_ARG_TYPE_STRING || code == CSM_ARG_TYPE_PICTURE) {
        int32_t length;
        status = csm_arg__check_available(size, offset, 4u, "文本长度");
        if (status != CSM_ARG_OK) {
            return status;
        }
        length = csm_arg__get_i32(data + offset);
        status = csm_arg__check_text_length(length, (int64_t)size - (int64_t)offset - 4, "文本");
        if (status != CSM_ARG_OK) {
            return status;
        }
        *end = offset + 4u + (size_t)length;
        return CSM_ARG_OK;
    }
    if (code == CSM_ARG_TYPE_PATH) {
        uint32_t rest;
        status = csm_arg__check_available(size, offset, 8u, "路径长度");
        if (status != CSM_ARG_OK) {
            return status;
        }
        rest = csm_arg__get_u32(data + offset + 4u);
        status = csm_arg__check_available(size, offset, 8u + (uint64_t)rest, "路径数据");
        if (status != CSM_ARG_OK) {
            return status;
        }
        *end = offset + 8u + (size_t)rest;
        return CSM_ARG_OK;
    }
    {
        int fixed = csm_arg__fixed_data_size(code);
        if (fixed < 0) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT,
                                 "类型码 0x%02X 不在支持范围内，无法定位数据", (unsigned)code);
        }
        status = csm_arg__check_available(size, offset, (uint64_t)fixed, "定长数据");
        if (status != CSM_ARG_OK) {
            return status;
        }
        *end = offset + (size_t)fixed;
        return CSM_ARG_OK;
    }
}

/* ---------------------------------------------------------------------------
 * 公共数据区入口
 * ------------------------------------------------------------------------- */

csm_arg_status_t csm_arg_encode_data(const csm_arg_type_t *type, const csm_arg_value_t *value,
                                     csm_arg_bytes_t *data)
{
    csm_arg_status_t status;
    csm_arg_buf_t buffer;

    if (data != NULL) {
        data->data = NULL;
        data->len = 0;
    }
    if (type == NULL || data == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "encode_data 的参数为空指针");
    }
    csm_arg__buf_init(&buffer);
    status = csm_arg__encode_data_at(type, value, 0u, &buffer);
    if (status == CSM_ARG_OK) {
        status = csm_arg__bytes_out(data, buffer.data, buffer.len);
    }
    csm_arg__buf_free(&buffer);
    if (status != CSM_ARG_OK) {
        data->data = NULL;
        data->len = 0;
    }
    return status;
}

csm_arg_status_t csm_arg_decode_data(const csm_arg_type_t *type, const uint8_t *data, size_t size,
                                     size_t offset, csm_arg_value_t **value,
                                     size_t *next_offset)
{
    csm_arg_status_t status;
    csm_arg_value_t *result = NULL;
    size_t next = 0u;

    if (value != NULL) {
        *value = NULL;
    }
    if (next_offset != NULL) {
        *next_offset = 0u;
    }
    if (type == NULL || value == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "decode_data 的参数为空指针");
    }
    if (data == NULL && size != 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "decode_data 的数据指针为空");
    }
    status = csm_arg__decode_data_at(type, data, size, offset, 0u, &result, &next);
    if (status != CSM_ARG_OK) {
        *value = NULL;
        return status;
    }
    *value = result;
    if (next_offset != NULL) {
        *next_offset = next;
    }
    return CSM_ARG_OK;
}
