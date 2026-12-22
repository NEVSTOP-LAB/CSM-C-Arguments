#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "api_string_internal.h"

#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ====================================================================== */
/* Shared string builder and predicates                                   */
/* ====================================================================== */

void api_string__sb_init(api_sb_t *sb)
{
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
}

void api_string__sb_free(api_sb_t *sb)
{
    if (sb == NULL) {
        return;
    }
    free(sb->data);
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
}

static csm_arg_status_t api_sb_reserve(api_sb_t *sb, size_t extra)
{
    size_t needed;
    size_t capacity;
    char *data;

    if (extra > SIZE_MAX - sb->len - 1u) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    needed = sb->len + extra + 1u;
    if (needed <= sb->cap) {
        return CSM_ARG_OK;
    }
    capacity = sb->cap != 0 ? sb->cap : 64u;
    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2u) {
            capacity = needed;
            break;
        }
        capacity *= 2u;
    }
    data = (char *)csm_arg__realloc(sb->data, capacity);
    if (data == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    sb->data = data;
    sb->cap = capacity;
    return CSM_ARG_OK;
}

csm_arg_status_t api_string__sb_append(api_sb_t *sb, const char *data, size_t len)
{
    csm_arg_status_t status;

    if (len == 0) {
        return CSM_ARG_OK;
    }
    if (data == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "追加的数据为空指针");
    }
    status = api_sb_reserve(sb, len);
    if (status != CSM_ARG_OK) {
        return status;
    }
    memcpy(sb->data + sb->len, data, len);
    sb->len += len;
    sb->data[sb->len] = '\0';
    return CSM_ARG_OK;
}

csm_arg_status_t api_string__sb_append_char(api_sb_t *sb, char ch)
{
    return api_string__sb_append(sb, &ch, 1u);
}

csm_arg_status_t api_string__sb_append_cstr(api_sb_t *sb, const char *text)
{
    return api_string__sb_append(sb, text, strlen(text));
}

csm_arg_status_t api_string__sb_append_view(api_sb_t *sb, csm_arg_str_view_t view)
{
    return api_string__sb_append(sb, view.data, view.len);
}

csm_arg_status_t api_string__sb_take(api_sb_t *sb, csm_arg_str_t *out)
{
    csm_arg_status_t status;

    status = api_sb_reserve(sb, 0);
    if (status != CSM_ARG_OK) {
        api_string__sb_free(sb);
        return status;
    }
    sb->data[sb->len] = '\0';
    out->data = sb->data;
    out->len = sb->len;
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
    return CSM_ARG_OK;
}

int api_string__value_is_none(const csm_arg_value_t *value)
{
    if (value == NULL) {
        return 1;
    }
    return csm_arg_value_kind(value) == CSM_ARG_VALUE_NULL;
}

int api_string__type_is_array(const csm_arg_type_t *type)
{
    return type != NULL && csm_arg_type_code(type) == CSM_ARG_TYPE_ARRAY;
}

int api_string__type_is_cluster(const csm_arg_type_t *type)
{
    return type != NULL && csm_arg_type_code(type) == CSM_ARG_TYPE_CLUSTER;
}

/* Normalised input view: a NULL pointer is an empty string. */
static csm_arg_str_view_t api_input_view(csm_arg_str_view_t view)
{
    if (view.data == NULL) {
        view.len = 0;
    }
    return view;
}

/* Trim, then keep the text after the last ':' if any. */
static csm_arg_str_view_t api_strip_tag(csm_arg_str_view_t string)
{
    csm_arg_str_view_t body = csm_arg__trim(string);
    size_t index;

    for (index = body.len; index > 0; --index) {
        if (body.data[index - 1] == ':') {
            return csm_arg__trim(csm_arg_str_view_of(body.data + index, body.len - index));
        }
    }
    return body;
}

static void api_set_empty_str(csm_arg_str_t *out)
{
    if (out != NULL) {
        out->data = NULL;
        out->len = 0;
    }
}

static csm_arg_status_t api_str_out_cstr(csm_arg_str_t *out, const char *text)
{
    return csm_arg__str_out(out, text, strlen(text));
}

/* ====================================================================== */
/* Integers                                                               */
/* ====================================================================== */

typedef struct api_integer {
    int negative;
    uint64_t magnitude;
} api_integer_t;

static csm_arg_status_t api_integer_to_value(const api_integer_t *value,
                                             csm_arg_value_t **out)
{
    csm_arg_value_t *result;

    *out = NULL;
    if (value->negative) {
        if (value->magnitude > 0x8000000000000000ULL) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "整数超出 64 位有符号范围");
        }
        if (value->magnitude == 0x8000000000000000ULL) {
            result = csm_arg_value_int(INT64_MIN);
        } else {
            result = csm_arg_value_int(-(int64_t)value->magnitude);
        }
    } else if (value->magnitude <= (uint64_t)INT64_MAX) {
        result = csm_arg_value_int((int64_t)value->magnitude);
    } else {
        result = csm_arg_value_uint(value->magnitude);
    }
    if (result == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    *out = result;
    return CSM_ARG_OK;
}

/* Normalise BOOL / INT / integral FLOAT to an integer. Values outside the
 * 64-bit range are rejected. */
static csm_arg_status_t api_integer_from_data(const csm_arg_value_t *value,
                                              api_integer_t *out)
{
    if (value == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要整数，得到 None");
    }
    switch (csm_arg_value_kind(value)) {
    case CSM_ARG_VALUE_BOOL:
        out->negative = 0;
        out->magnitude = csm_arg_value_bool_get(value) != 0 ? 1u : 0u;
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_INT:
        if (csm_arg_value_is_unsigned(value)) {
            out->negative = 0;
            out->magnitude = csm_arg_value_uint64(value);
        } else {
            int64_t number = csm_arg_value_int64(value);
            if (number < 0) {
                out->negative = 1;
                out->magnitude = (uint64_t)(-(number + 1)) + 1u;
            } else {
                out->negative = 0;
                out->magnitude = (uint64_t)number;
            }
        }
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_FLOAT: {
        double number = csm_arg_value_double(value);
        if (!isfinite(number) || floor(number) != number) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "值不是整数");
        }
        if (number < 0.0) {
            if (number < -9223372036854775808.0) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "整数超出 64 位可表示范围");
            }
            out->magnitude = (uint64_t)(-number);
            out->negative = out->magnitude != 0 ? 1 : 0;
        } else {
            if (number >= 18446744073709551616.0) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "整数超出 64 位可表示范围");
            }
            out->magnitude = (uint64_t)number;
            out->negative = 0;
        }
        return CSM_ARG_OK;
    }
    default:
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "值不是整数");
    }
}

/* Convert the prototype to an integer for empty text / missing values. */
static csm_arg_status_t api_prototype_to_int(const csm_arg_value_t *prototype,
                                             api_integer_t *out)
{
    if (prototype == NULL) {
        out->negative = 0;
        out->magnitude = 0;
        return CSM_ARG_OK;
    }
    switch (csm_arg_value_kind(prototype)) {
    case CSM_ARG_VALUE_NULL:
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要整数，得到 None");
    case CSM_ARG_VALUE_BOOL:
    case CSM_ARG_VALUE_INT:
        return api_integer_from_data(prototype, out);
    case CSM_ARG_VALUE_FLOAT: {
        double number = csm_arg_value_double(prototype);
        double truncated;
        if (!isfinite(number)) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法把非有限浮点转换为整数");
        }
        truncated = trunc(number);
        if (truncated < 0.0) {
            if (truncated < -9223372036854775808.0) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "整数超出 64 位可表示范围");
            }
            out->magnitude = (uint64_t)(-truncated);
            out->negative = out->magnitude != 0 ? 1 : 0;
        } else {
            if (truncated >= 18446744073709551616.0) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "整数超出 64 位可表示范围");
            }
            out->magnitude = (uint64_t)truncated;
            out->negative = 0;
        }
        return CSM_ARG_OK;
    }
    case CSM_ARG_VALUE_STRING: {
        csm_arg_str_view_t body =
            csm_arg__trim(csm_arg_value_string_get(prototype));
        size_t pos = 0;
        int negative = 0;
        uint64_t magnitude = 0;
        if (body.len == 0) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法把空字符串转换为整数");
        }
        if (body.data[0] == '+' || body.data[0] == '-') {
            negative = body.data[0] == '-';
            pos = 1;
        }
        if (pos >= body.len) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法把该字符串转换为整数");
        }
        for (; pos < body.len; ++pos) {
            unsigned char ch = (unsigned char)body.data[pos];
            unsigned digit;
            if (ch == '_' && pos + 1 < body.len) {
                continue;
            }
            if (ch < '0' || ch > '9') {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法把该字符串转换为整数");
            }
            digit = (unsigned)(ch - '0');
            if (magnitude > (UINT64_MAX - digit) / 10u) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "整数超出 64 位可表示范围");
            }
            magnitude = magnitude * 10u + digit;
        }
        if (negative && magnitude > 0x8000000000000000ULL) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "整数超出 64 位可表示范围");
        }
        out->negative = negative && magnitude != 0 ? 1 : 0;
        out->magnitude = magnitude;
        return CSM_ARG_OK;
    }
    default:
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法把该值转换为整数");
    }
}

static int api_digit_value(unsigned char ch, int base)
{
    unsigned digit;
    if (ch >= '0' && ch <= '9') {
        digit = (unsigned)(ch - '0');
    } else if (ch >= 'a' && ch <= 'f') {
        digit = (unsigned)(ch - 'a' + 10);
    } else if (ch >= 'A' && ch <= 'F') {
        digit = (unsigned)(ch - 'A' + 10);
    } else {
        return -1;
    }
    if (digit >= (unsigned)base) {
        return -1;
    }
    return (int)digit;
}

/* Parse the body of an integer text that has already been trimmed and is
 * non-empty. Returns 1 on success, 0 when the text is not a valid integer. */
static int api_integer_parse_body(csm_arg_str_view_t body, api_integer_t *out)
{
    int negative = 0;
    int base = 10;
    uint64_t factor = 1;
    csm_arg_str_view_t digits;
    uint64_t magnitude = 0;
    size_t index;
    char last;
    int last_lower;

    if (body.len == 0) {
        return 0;
    }
    if (body.data[0] == '+' || body.data[0] == '-') {
        negative = body.data[0] == '-';
        body = csm_arg__trim(csm_arg_str_view_of(body.data + 1, body.len - 1u));
        if (body.len == 0) {
            return 0;
        }
    }
    if (body.len >= 2) {
        int first = csm_arg__ascii_lower((unsigned char)body.data[0]);
        int second = csm_arg__ascii_lower((unsigned char)body.data[1]);
        if (first == '0' && second == 'd') {
            base = 10;
            digits = csm_arg_str_view_of(body.data + 2, body.len - 2u);
        } else if (first == '0' && second == 'x') {
            base = 16;
            digits = csm_arg_str_view_of(body.data + 2, body.len - 2u);
        } else if (first == '0' && second == 'o') {
            base = 8;
            digits = csm_arg_str_view_of(body.data + 2, body.len - 2u);
        } else if (first == '0' && second == 'b') {
            base = 2;
            digits = csm_arg_str_view_of(body.data + 2, body.len - 2u);
        } else {
            goto suffix;
        }
    } else {
    suffix:
        last = body.data[body.len - 1u];
        last_lower = csm_arg__ascii_lower((unsigned char)last);
        if (last_lower == 'd') {
            base = 10;
            digits = csm_arg_str_view_of(body.data, body.len - 1u);
        } else if (last_lower == 'h') {
            base = 16;
            digits = csm_arg_str_view_of(body.data, body.len - 1u);
        } else if (last_lower == 'o') {
            base = 8;
            digits = csm_arg_str_view_of(body.data, body.len - 1u);
        } else if (last_lower == 'b') {
            base = 2;
            digits = csm_arg_str_view_of(body.data, body.len - 1u);
        } else if (last == 'k' || last == 'K') {
            factor = 1000u;
            digits = csm_arg_str_view_of(body.data, body.len - 1u);
        } else if (last == 'm' || last == 'M') {
            factor = 1000000u;
            digits = csm_arg_str_view_of(body.data, body.len - 1u);
        } else {
            digits = body;
        }
    }
    digits = csm_arg__trim(digits);
    if (digits.len == 0) {
        return 0;
    }
    for (index = 0; index < digits.len; ++index) {
        int digit = api_digit_value((unsigned char)digits.data[index], base);
        if (digit < 0) {
            return 0;
        }
        if (magnitude > (UINT64_MAX - (uint64_t)digit) / (uint64_t)base) {
            return 0;
        }
        magnitude = magnitude * (uint64_t)base + (uint64_t)digit;
    }
    if (factor > 1u) {
        if (magnitude > UINT64_MAX / factor) {
            return 0;
        }
        magnitude *= factor;
    }
    if (negative && magnitude > 0x8000000000000000ULL) {
        return 0;
    }
    out->negative = negative && magnitude != 0 ? 1 : 0;
    out->magnitude = magnitude;
    return 1;
}

static int api_integer_parse_string(csm_arg_str_view_t string, api_integer_t *out)
{
    csm_arg_str_view_t body = api_strip_tag(string);
    if (body.len == 0) {
        out->negative = 0;
        out->magnitude = 0;
        return 1;
    }
    return api_integer_parse_body(body, out);
}

static int api_integer_fits_type(const api_integer_t *value, uint8_t code)
{
    uint64_t limit;
    int negative = value->negative;

    switch (code) {
    case CSM_ARG_TYPE_I8:
        limit = negative ? 128u : 127u;
        return value->magnitude <= limit;
    case CSM_ARG_TYPE_I16:
        limit = negative ? 32768u : 32767u;
        return value->magnitude <= limit;
    case CSM_ARG_TYPE_I32:
        limit = negative ? 2147483648u : 2147483647u;
        return value->magnitude <= limit;
    case CSM_ARG_TYPE_I64:
        limit = negative ? 0x8000000000000000ULL : 0x7FFFFFFFFFFFFFFFULL;
        return value->magnitude <= limit;
    case CSM_ARG_TYPE_U8:
        return !negative && value->magnitude <= 255u;
    case CSM_ARG_TYPE_U16:
        return !negative && value->magnitude <= 65535u;
    case CSM_ARG_TYPE_U32:
        return !negative && value->magnitude <= 4294967295ULL;
    case CSM_ARG_TYPE_U64:
        return !negative;
    default:
        return 0;
    }
}

static void api_integer_format_decimal(const api_integer_t *value, char *buffer,
                                       size_t capacity)
{
    if (value->negative) {
        if (value->magnitude == 0x8000000000000000ULL) {
            snprintf(buffer, capacity, "-9223372036854775808");
        } else {
            snprintf(buffer, capacity, "-%llu", (unsigned long long)value->magnitude);
        }
    } else {
        snprintf(buffer, capacity, "%llu", (unsigned long long)value->magnitude);
    }
}

static csm_arg_status_t api_integer_decode(csm_arg_str_view_t string,
                                           const csm_arg_value_t *prototype,
                                           csm_arg_value_t **out)
{
    csm_arg_str_view_t body = api_strip_tag(string);
    api_integer_t parsed;

    if (body.len == 0) {
        csm_arg_status_t status = api_prototype_to_int(prototype, &parsed);
        if (status != CSM_ARG_OK) {
            return status;
        }
        return api_integer_to_value(&parsed, out);
    }
    if (!api_integer_parse_body(body, &parsed)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法识别的整数文本");
    }
    return api_integer_to_value(&parsed, out);
}

/* ====================================================================== */
/* Floating point                                                         */
/* ====================================================================== */

static double api_narrow_single(double number)
{
    /* Values at or above the midpoint between FLT_MAX and 2^128 round to
     * 2^128 and overflow to +/-inf (IEEE 754 round-to-nearest-even). */
    if (isnan(number) || isinf(number)) {
        return number;
    }
    if (fabs(number) >= 3.4028235677973366e38) {
        return number > 0.0 ? (double)INFINITY : -(double)INFINITY;
    }
    return (double)(float)number;
}

static char api_engineering_suffix(int exponent)
{
    switch (exponent) {
    case -24: return 'y';
    case -21: return 'z';
    case -18: return 'a';
    case -15: return 'f';
    case -12: return 'p';
    case -9: return 'n';
    case -6: return 'u';
    case -3: return 'm';
    case 0: return '\0';
    case 3: return 'k';
    case 6: return 'M';
    case 9: return 'G';
    case 12: return 'T';
    case 15: return 'P';
    case 18: return 'E';
    case 21: return 'Z';
    case 24: return 'Y';
    default: return '\0';
    }
}

static int api_magnitude_exponent(char ch)
{
    switch (ch) {
    case 'Y': return 24;
    case 'Z': return 21;
    case 'E': return 18;
    case 'P': return 15;
    case 'T': return 12;
    case 'G': return 9;
    case 'M': return 6;
    case 'k': return 3;
    case 'm': return -3;
    case 'u': return -6;
    case 'n': return -9;
    case 'p': return -12;
    case 'f': return -15;
    case 'a': return -18;
    case 'z': return -21;
    case 'y': return -24;
    default: return 1000;
    }
}

static int api_double_bits_equal(double left, double right)
{
    uint64_t a;
    uint64_t b;
    memcpy(&a, &left, sizeof(a));
    memcpy(&b, &right, sizeof(b));
    return a == b;
}

static int api_parse_double_text(const char *data, size_t len, int add_exponent,
                                 int exponent, double *out)
{
    char stack_buffer[128];
    char *buffer = stack_buffer;
    size_t total = len;
    size_t offset = 0;
    char *end = NULL;
    double value = 0.0;

    if (add_exponent) {
        total += 8u;
    }
    if (total + 1u > sizeof(stack_buffer)) {
        buffer = (char *)csm_arg__malloc(total + 1u);
        if (buffer == NULL) {
            return 0;
        }
    }
    if (len != 0) {
        memcpy(buffer, data, len);
    }
    offset = len;
    if (add_exponent) {
        int written = snprintf(buffer + offset, total + 1u - offset, "e%d", exponent);
        if (written < 0) {
            if (buffer != stack_buffer) {
                free(buffer);
            }
            return 0;
        }
        offset += (size_t)written;
    }
    buffer[offset] = '\0';
    value = strtod(buffer, &end);
    if (buffer != stack_buffer) {
        free(buffer);
    }
    if (end == NULL || *end != '\0') {
        return 0;
    }
    *out = value;
    return 1;
}

/* Strip the tag and parse the value; units are ignored. */
static csm_arg_status_t api_floating_parse(csm_arg_str_view_t string, double *out)
{
    csm_arg_str_view_t body = api_strip_tag(string);
    size_t pos = 0;
    size_t number_end;
    size_t digit_start;
    int has_integer_digits;
    csm_arg_str_view_t rest;

    if (body.len == 0) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "浮点文本为空");
    }
    if (csm_arg__view_iequal_cstr(body, "e")) {
        *out = 2.71828182845904523536;
        return CSM_ARG_OK;
    }
    if (csm_arg__view_iequal_cstr(body, "-e")) {
        *out = -2.71828182845904523536;
        return CSM_ARG_OK;
    }
    if (csm_arg__view_iequal_cstr(body, "pi")) {
        *out = 3.14159265358979323846;
        return CSM_ARG_OK;
    }
    if (csm_arg__view_iequal_cstr(body, "-pi")) {
        *out = -3.14159265358979323846;
        return CSM_ARG_OK;
    }
    if (csm_arg__view_iequal_cstr(body, "inf") || csm_arg__view_iequal_cstr(body, "+inf")) {
        *out = (double)INFINITY;
        return CSM_ARG_OK;
    }
    if (csm_arg__view_iequal_cstr(body, "-inf")) {
        *out = -(double)INFINITY;
        return CSM_ARG_OK;
    }
    if (csm_arg__view_iequal_cstr(body, "nan")) {
        *out = (double)NAN;
        return CSM_ARG_OK;
    }

    if (body.data[pos] == '+' || body.data[pos] == '-') {
        ++pos;
    }
    digit_start = pos;
    while (pos < body.len && body.data[pos] >= '0' && body.data[pos] <= '9') {
        ++pos;
    }
    has_integer_digits = pos > digit_start;
    if (!has_integer_digits) {
        size_t fraction_start;
        if (pos < body.len && body.data[pos] == '.') {
            ++pos;
            fraction_start = pos;
            while (pos < body.len && body.data[pos] >= '0' && body.data[pos] <= '9') {
                ++pos;
            }
            if (pos == fraction_start) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法识别的浮点字符串");
            }
        } else {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法识别的浮点字符串");
        }
    } else if (pos < body.len && body.data[pos] == '.') {
        ++pos;
        while (pos < body.len && body.data[pos] >= '0' && body.data[pos] <= '9') {
            ++pos;
        }
    }
    number_end = pos;
    rest = csm_arg_str_view_of(body.data + number_end, body.len - number_end);

    if (rest.len >= 2 && (rest.data[0] == 'e' || rest.data[0] == 'E')) {
        size_t index = 1;
        if (index < rest.len && (rest.data[index] == '+' || rest.data[index] == '-')) {
            ++index;
        }
        if (index < rest.len && rest.data[index] >= '0' && rest.data[index] <= '9') {
            size_t end = index;
            while (end < rest.len && rest.data[end] >= '0' && rest.data[end] <= '9') {
                ++end;
            }
            if (!api_parse_double_text(body.data, number_end + end, 0, 0, out)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法解析浮点数字");
            }
            return CSM_ARG_OK;
        }
    }
    if (rest.len >= 1 && csm_arg__ascii_is_space((unsigned char)rest.data[0])) {
        if (!api_parse_double_text(body.data, number_end, 0, 0, out)) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法解析浮点数字");
        }
        return CSM_ARG_OK;
    }
    if (rest.len >= 1) {
        int exponent = api_magnitude_exponent(rest.data[0]);
        if (exponent != 1000) {
            if (!api_parse_double_text(body.data, number_end, 1, exponent, out)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法解析浮点数字");
            }
            return CSM_ARG_OK;
        }
    }
    if (!api_parse_double_text(body.data, number_end, 0, 0, out)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法解析浮点数字");
    }
    return CSM_ARG_OK;
}

static void api_trim_float_zeros(char *text)
{
    size_t len = strlen(text);
    size_t index;

    for (index = 0; index < len; ++index) {
        if (text[index] == '.') {
            break;
        }
    }
    if (index >= len) {
        return;
    }
    while (len > 0 && text[len - 1] == '0') {
        text[--len] = '\0';
    }
    if (len > 0 && text[len - 1] == '.') {
        text[--len] = '\0';
    }
    if (len == 0) {
        text[0] = '0';
        text[1] = '\0';
    }
}

static csm_arg_status_t api_floating_format_scientific(double number, csm_arg_str_t *out)
{
    char buffer[64];
    int precision;

    for (precision = 1; precision <= 17; ++precision) {
        double parsed;
        char *end = NULL;
        snprintf(buffer, sizeof(buffer), "%.*E", precision - 1, number);
        parsed = strtod(buffer, &end);
        if (end != NULL && *end == '\0' && api_double_bits_equal(parsed, number)) {
            break;
        }
    }
    if (precision > 17) {
        snprintf(buffer, sizeof(buffer), "%.17E", number);
    }
    {
        char *marker = strchr(buffer, 'E');
        char mantissa[48];
        char exponent_text[16];
        const char *digits;
        size_t mantissa_len;
        size_t exponent_len;
        api_sb_t sb;
        csm_arg_status_t status;

        if (marker == NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "科学计数法格式错误");
        }
        mantissa_len = (size_t)(marker - buffer);
        if (mantissa_len >= sizeof(mantissa)) {
            mantissa_len = sizeof(mantissa) - 1u;
        }
        memcpy(mantissa, buffer, mantissa_len);
        mantissa[mantissa_len] = '\0';
        api_trim_float_zeros(mantissa);
        /* The exponent carries its sign already; strip leading zeros. */
        digits = marker + 1;
        exponent_len = strlen(digits);
        if (exponent_len >= sizeof(exponent_text)) {
            exponent_len = sizeof(exponent_text) - 1u;
        }
        memcpy(exponent_text, digits, exponent_len);
        exponent_text[exponent_len] = '\0';
        {
            size_t start = 0;
            char exponent_sign = '\0';
            if (exponent_text[0] == '+' || exponent_text[0] == '-') {
                exponent_sign = exponent_text[0];
                start = 1;
            }
            while (start + 1 < exponent_len && exponent_text[start] == '0') {
                ++start;
            }
            api_string__sb_init(&sb);
            status = api_string__sb_append_cstr(&sb, mantissa);
            if (status == CSM_ARG_OK) {
                status = api_string__sb_append_char(&sb, 'E');
            }
            if (status == CSM_ARG_OK && exponent_sign != '\0') {
                status = api_string__sb_append_char(&sb, exponent_sign);
            }
            if (status == CSM_ARG_OK) {
                status = api_string__sb_append(&sb, exponent_text + start,
                                               exponent_len - start);
            }
            if (status != CSM_ARG_OK) {
                api_string__sb_free(&sb);
                return status;
            }
            status = api_string__sb_take(&sb, out);
            return status;
        }
    }
}

/* Encode a floating-point value in engineering notation with a `digits`-decimal
 * mantissa and an SI suffix. */
static csm_arg_status_t api_floating_encode_digits(double number, int digits,
                                                   csm_arg_str_t *out)
{
    int exponent;
    int index;
    double mantissa;
    char buffer[96];
    char suffix;
    int written;

    if (isnan(number)) {
        return api_str_out_cstr(out, "NaN");
    }
    if (isinf(number)) {
        return api_str_out_cstr(out, number > 0.0 ? "inf" : "-inf");
    }
    if (number == 0.0) {
        return api_str_out_cstr(out, "0");
    }
    index = (int)floor(log10(fabs(number)) / 3.0);
    exponent = index * 3;
    if (index < -8 || index > 8) {
        return api_floating_format_scientific(number, out);
    }
    mantissa = number / pow(10.0, (double)exponent);
    written = snprintf(buffer, sizeof(buffer), "%.*f", digits, mantissa);
    if (written < 0) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "浮点格式化失败");
    }
    api_trim_float_zeros(buffer);
    suffix = api_engineering_suffix(exponent);
    if (suffix != '\0') {
        size_t len = strlen(buffer);
        if (len + 1u < sizeof(buffer)) {
            buffer[len] = suffix;
            buffer[len + 1u] = '\0';
        }
    }
    return api_str_out_cstr(out, buffer);
}

static csm_arg_status_t api_floating_encode(double number, csm_arg_str_t *out)
{
    return api_floating_encode_digits(number, CSM_ARG_FLOAT_PRECISION_DEFAULT, out);
}

/* Convert the prototype to a double for empty text. */
static csm_arg_status_t api_prototype_to_double(const csm_arg_value_t *prototype,
                                                double *out)
{
    if (prototype == NULL) {
        *out = 0.0;
        return CSM_ARG_OK;
    }
    switch (csm_arg_value_kind(prototype)) {
    case CSM_ARG_VALUE_NULL:
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要实数，得到 None");
    case CSM_ARG_VALUE_BOOL:
        *out = csm_arg_value_bool_get(prototype) != 0 ? 1.0 : 0.0;
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_INT:
        *out = csm_arg_value_is_unsigned(prototype)
                   ? (double)csm_arg_value_uint64(prototype)
                   : (double)csm_arg_value_int64(prototype);
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_FLOAT:
        *out = csm_arg_value_double(prototype);
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_STRING: {
        csm_arg_str_view_t body = csm_arg__trim(csm_arg_value_string_get(prototype));
        char stack_buffer[128];
        char *buffer = stack_buffer;
        char *end = NULL;
        double value = 0.0;
        if (body.len == 0) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法把空字符串转换为浮点");
        }
        if (body.len + 1u > sizeof(stack_buffer)) {
            buffer = (char *)csm_arg__malloc(body.len + 1u);
            if (buffer == NULL) {
                return CSM_ARG_ERROR_NO_MEMORY;
            }
        }
        memcpy(buffer, body.data, body.len);
        buffer[body.len] = '\0';
        value = strtod(buffer, &end);
        if (buffer != stack_buffer) {
            free(buffer);
        }
        if (end == NULL || *end != '\0') {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法把该字符串转换为浮点");
        }
        *out = value;
        return CSM_ARG_OK;
    }
    default:
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法把该值转换为浮点");
    }
}

static csm_arg_status_t api_floating_decode(csm_arg_str_view_t string,
                                            const csm_arg_value_t *prototype, int single,
                                            csm_arg_value_t **out)
{
    csm_arg_str_view_t body = api_strip_tag(string);
    double value = 0.0;
    csm_arg_value_t *result;

    if (body.len == 0) {
        csm_arg_status_t status = api_prototype_to_double(prototype, &value);
        if (status != CSM_ARG_OK) {
            return status;
        }
    } else {
        csm_arg_status_t status = api_floating_parse(body, &value);
        if (status != CSM_ARG_OK) {
            return status;
        }
    }
    if (single) {
        value = api_narrow_single(value);
    }
    result = csm_arg_value_float(value);
    if (result == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    *out = result;
    return CSM_ARG_OK;
}

/* ====================================================================== */
/* Boolean                                                                */
/* ====================================================================== */

static csm_arg_status_t api_boolean_decode(csm_arg_str_view_t string,
                                           const csm_arg_value_t *prototype,
                                           csm_arg_value_t **out)
{
    static const char *const true_words[] = {"t", "true", "on", "enable", "active",
                                             "valid", "1", "open", "non-null"};
    static const char *const false_words[] = {"f", "false", "off", "disable", "inactive",
                                              "invalid", "0", "close", "null"};
    csm_arg_str_view_t body = api_strip_tag(string);
    csm_arg_value_t *result;
    size_t index;

    if (body.len == 0) {
        int truth = api_string__value_is_none(prototype) ? 0 : csm_arg__value_truthy(prototype);
        result = csm_arg_value_bool(truth ? 1 : 0);
        if (result == NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
        }
        *out = result;
        return CSM_ARG_OK;
    }
    for (index = 0; index < sizeof(true_words) / sizeof(true_words[0]); ++index) {
        if (csm_arg__view_iequal_cstr(body, true_words[index])) {
            result = csm_arg_value_bool(1);
            if (result == NULL) {
                return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
            }
            *out = result;
            return CSM_ARG_OK;
        }
    }
    for (index = 0; index < sizeof(false_words) / sizeof(false_words[0]); ++index) {
        if (csm_arg__view_iequal_cstr(body, false_words[index])) {
            result = csm_arg_value_bool(0);
            if (result == NULL) {
                return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
            }
            *out = result;
            return CSM_ARG_OK;
        }
    }
    return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法识别的布尔字符串");
}

/* ====================================================================== */
/* Complex                                                                */
/* ====================================================================== */

static csm_arg_status_t api_prototype_to_complex(const csm_arg_value_t *prototype,
                                                 double *real, double *imaginary)
{
    if (prototype == NULL) {
        *real = 0.0;
        *imaginary = 0.0;
        return CSM_ARG_OK;
    }
    switch (csm_arg_value_kind(prototype)) {
    case CSM_ARG_VALUE_NULL:
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要复数，得到 None");
    case CSM_ARG_VALUE_COMPLEX:
        csm_arg_value_complex_parts(prototype, real, imaginary);
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_BOOL:
        *real = csm_arg_value_bool_get(prototype) != 0 ? 1.0 : 0.0;
        *imaginary = 0.0;
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_INT:
        *real = csm_arg_value_is_unsigned(prototype)
                    ? (double)csm_arg_value_uint64(prototype)
                    : (double)csm_arg_value_int64(prototype);
        *imaginary = 0.0;
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_FLOAT:
        *real = csm_arg_value_double(prototype);
        *imaginary = 0.0;
        return CSM_ARG_OK;
    default:
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法把该值转换为复数");
    }
}

static csm_arg_status_t api_complex_decode(csm_arg_str_view_t string,
                                           const csm_arg_value_t *prototype, int single,
                                           csm_arg_value_t **out)
{
    csm_arg_str_view_t body = api_strip_tag(string);
    double real = 0.0;
    double imaginary = 0.0;
    csm_arg_value_t *result;
    size_t sign_index = 0;
    int found_sign = 0;
    size_t index;

    if (body.len == 0) {
        csm_arg_status_t status = api_prototype_to_complex(prototype, &real, &imaginary);
        if (status != CSM_ARG_OK) {
            return status;
        }
        if (single) {
            real = api_narrow_single(real);
            imaginary = api_narrow_single(imaginary);
        }
        result = csm_arg_value_complex(real, imaginary);
        if (result == NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
        }
        *out = result;
        return CSM_ARG_OK;
    }
    for (index = 1; index < body.len; ++index) {
        char ch = body.data[index];
        if ((ch == '+' || ch == '-') && body.data[index - 1] != 'e' &&
            body.data[index - 1] != 'E') {
            sign_index = index;
            found_sign = 1;
            break;
        }
    }
    if (!found_sign) {
        csm_arg_str_view_t imag_text;
        csm_arg_status_t status;
        if (body.data[body.len - 1] != 'i' && body.data[body.len - 1] != 'I') {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "复数文本缺少虚部符号");
        }
        imag_text = csm_arg__trim(csm_arg_str_view_of(body.data, body.len - 1u));
        if (imag_text.len == 0) {
            imaginary = 1.0;
        } else {
            status = api_floating_parse(imag_text, &imaginary);
            if (status != CSM_ARG_OK) {
                return status;
            }
        }
        real = 0.0;
    } else {
        csm_arg_str_view_t real_text;
        csm_arg_str_view_t imag_text;
        csm_arg_status_t status;
        if (body.data[body.len - 1] != 'i' && body.data[body.len - 1] != 'I') {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "复数文本必须以 i 结尾");
        }
        real_text = csm_arg__trim(csm_arg_str_view_of(body.data, sign_index));
        imag_text =
            csm_arg__trim(csm_arg_str_view_of(body.data + sign_index,
                                              body.len - 1u - sign_index));
        if (real_text.len != 0) {
            status = api_floating_parse(real_text, &real);
            if (status != CSM_ARG_OK) {
                return status;
            }
        } else {
            real = 0.0;
        }
        if (imag_text.len != 0) {
            status = api_floating_parse(imag_text, &imaginary);
            if (status != CSM_ARG_OK) {
                return status;
            }
        } else {
            imaginary = 1.0;
        }
    }
    if (single) {
        real = api_narrow_single(real);
        imaginary = api_narrow_single(imaginary);
    }
    result = csm_arg_value_complex(real, imaginary);
    if (result == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    *out = result;
    return CSM_ARG_OK;
}

static csm_arg_status_t api_complex_encode(const csm_arg_value_t *data, int single,
                                           csm_arg_str_t *out)
{
    double real;
    double imaginary;
    api_sb_t sb;
    csm_arg_status_t status;
    double abs_imag;
    char sign_char;

    if (data == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要复数，得到 None");
    }
    status = csm_arg__value_to_complex(data, &real, &imaginary);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (single) {
        real = api_narrow_single(real);
        imaginary = api_narrow_single(imaginary);
    }
    sign_char = copysign(1.0, imaginary) < 0.0 ? '-' : '+';
    abs_imag = fabs(imaginary);
    {
        csm_arg_str_t real_part;
        csm_arg_str_t imag_part;
        api_set_empty_str(&real_part);
        api_set_empty_str(&imag_part);
        status = api_floating_encode(real, &real_part);
        if (status != CSM_ARG_OK) {
            return status;
        }
        status = api_floating_encode(abs_imag, &imag_part);
        if (status != CSM_ARG_OK) {
            csm_arg_str_free(&real_part);
            return status;
        }
        api_string__sb_init(&sb);
        status = api_string__sb_append_view(&sb, csm_arg_str_view_of(real_part.data, real_part.len));
        if (status == CSM_ARG_OK) {
            status = api_string__sb_append_char(&sb, ' ');
        }
        if (status == CSM_ARG_OK) {
            status = api_string__sb_append_char(&sb, sign_char);
        }
        if (status == CSM_ARG_OK) {
            status = api_string__sb_append_view(&sb, csm_arg_str_view_of(imag_part.data, imag_part.len));
        }
        if (status == CSM_ARG_OK) {
            status = api_string__sb_append_char(&sb, 'i');
        }
        csm_arg_str_free(&real_part);
        csm_arg_str_free(&imag_part);
        if (status != CSM_ARG_OK) {
            api_string__sb_free(&sb);
            return status;
        }
        return api_string__sb_take(&sb, out);
    }
}

/* ====================================================================== */
/* Safe string                                                            */
/* ====================================================================== */

static csm_arg_status_t api_safe_string_encode(const csm_arg_value_t *data,
                                               csm_arg_str_t *out)
{
    csm_arg_str_view_t view = csm_arg_str_view_of("", 0);

    if (data != NULL && csm_arg_value_kind(data) != CSM_ARG_VALUE_NULL) {
        if (csm_arg_value_kind(data) != CSM_ARG_VALUE_STRING) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "字符串类型需要字符串值");
        }
        view = csm_arg_value_string_get(data);
    }
    return csm_arg_make_string_arguments_safe(view, 1, out);
}

static csm_arg_status_t api_safe_string_decode(csm_arg_str_view_t string,
                                               csm_arg_value_t **out)
{
    csm_arg_str_t text;
    csm_arg_status_t status;
    csm_arg_value_t *result;
    csm_arg_str_view_t input = api_input_view(string);

    api_set_empty_str(&text);
    status = csm_arg_revert_arguments_safe_string(input, 1, &text);
    if (status != CSM_ARG_OK) {
        return status;
    }
    result = csm_arg_value_string(text.data != NULL ? text.data : "", text.len);
    csm_arg_str_free(&text);
    if (result == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    *out = result;
    return CSM_ARG_OK;
}

/* ====================================================================== */
/* Timestamp                                                              */
/* ====================================================================== */

#define API_DAYS_1970_FROM_1904 24107LL
#define API_SECONDS_1970_FROM_1904 2082844800LL /* 24107 * 86400 */
#define API_DATETIME_MIN_DAYS_FROM_1970 (-719162LL)
#define API_DATETIME_MAX_DAYS_FROM_1970 2932896LL
#define API_DAYS_1904_MIN (API_DATETIME_MIN_DAYS_FROM_1970 + API_DAYS_1970_FROM_1904)
#define API_DAYS_1904_MAX (API_DATETIME_MAX_DAYS_FROM_1970 + API_DAYS_1970_FROM_1904)
#define API_SECONDS_1904_MIN (API_DAYS_1904_MIN * 86400LL)
#define API_SECONDS_1904_MAX (API_DAYS_1904_MAX * 86400LL + 86399LL)
#define API_FRACTION_Q 18446744073709ULL
#define API_FRACTION_R 551616ULL

static int64_t api_floor_div64(int64_t a, int64_t b)
{
    int64_t quotient = a / b;
    int64_t remainder = a % b;
    if (remainder != 0 && ((remainder < 0) != (b < 0))) {
        --quotient;
    }
    return quotient;
}

static int api_is_leap_year(int year)
{
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

static int api_days_in_month(int year, int month)
{
    static const int days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2 && api_is_leap_year(year)) {
        return 29;
    }
    if (month < 1 || month > 12) {
        return 0;
    }
    return days[month - 1];
}

/* Howard Hinnant civil calendar algorithms; days are relative to 1970-01-01. */
static void api_days_from_civil(int year, int month, int day, int64_t *days)
{
    int64_t y = (int64_t)year - (month <= 2 ? 1 : 0);
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    int64_t yoe = y - era * 400;
    int64_t mp = (int64_t)month + (month > 2 ? -3 : 9);
    int64_t doy = (153 * mp + 2) / 5 + (int64_t)day - 1;
    int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    *days = era * 146097 + doe - 719468;
}

static void api_civil_from_days(int64_t z, int *year, int *month, int *day)
{
    int64_t era;
    int64_t doe;
    int64_t yoe;
    int64_t y;
    int64_t doy;
    int64_t mp;

    z += 719468;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = yoe + era * 400;
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153;
    *day = (int)(doy - (153 * mp + 2) / 5 + 1);
    *month = (int)(mp < 10 ? mp + 3 : mp - 9);
    *year = (int)(y + (*month <= 2 ? 1 : 0));
}

static uint64_t api_micro_from_fraction(uint64_t fraction)
{
    uint64_t high = fraction >> 32;
    uint64_t low = fraction & 0xFFFFFFFFULL;
    uint64_t quotient =
        high * 1000000ULL + ((low * 1000000ULL) >> 32) + (1ULL << 31);
    return quotient >> 32;
}

static uint64_t api_fraction_from_micro(unsigned microsecond)
{
    uint64_t micro = (uint64_t)microsecond;
    return micro * API_FRACTION_Q + (micro * API_FRACTION_R) / 1000000ULL;
}

static int api_validate_datetime(int year, int month, int day, int hour, int minute,
                                 int second, int microsecond)
{
    if (year < 1 || year > 9999 || month < 1 || month > 12 || hour < 0 || hour > 23 ||
        minute < 0 || minute > 59 || second < 0 || second > 59 || microsecond < 0 ||
        microsecond > 999999) {
        return 0;
    }
    return day >= 1 && day <= api_days_in_month(year, month);
}

static csm_arg_status_t api_timestamp_to_fields(const csm_arg_timestamp_t *stamp,
                                                int *year, int *month, int *day, int *hour,
                                                int *minute, int *second, int *microsecond)
{
    int64_t seconds = stamp->seconds;
    int64_t days;
    int64_t remainder;
    int64_t days_since_1970;
    uint64_t micro;

    if (seconds < API_SECONDS_1904_MIN || seconds > API_SECONDS_1904_MAX) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间戳 %lld 秒超出可表示范围",
                             (long long)seconds);
    }
    micro = api_micro_from_fraction(stamp->fraction);
    if (micro >= 1000000ULL) {
        micro -= 1000000ULL;
        if (seconds == API_SECONDS_1904_MAX) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间戳超出可表示范围");
        }
        seconds += 1;
    }
    days = api_floor_div64(seconds, 86400LL);
    if (days < API_DAYS_1904_MIN || days > API_DAYS_1904_MAX) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间戳超出可表示范围");
    }
    remainder = seconds - days * 86400LL;
    days_since_1970 = days - API_DAYS_1970_FROM_1904;
    api_civil_from_days(days_since_1970, year, month, day);
    *hour = (int)(remainder / 3600);
    *minute = (int)((remainder % 3600) / 60);
    *second = (int)(remainder % 60);
    *microsecond = (int)micro;
    if (*year < 1 || *year > 9999) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间戳超出可表示范围");
    }
    return CSM_ARG_OK;
}

/* Numeric seconds use floor and the fractional part is rounded to units of
 * 2^-64. */
static csm_arg_status_t api_timestamp_from_seconds_double(double value,
                                                          csm_arg_timestamp_t *out)
{
    int64_t seconds;
    double rounded;
    uint64_t fraction;

    if (!isfinite(value)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间戳秒数不是有限值");
    }
    if (value < -9223372036854775808.0 || value >= 9223372036854775808.0) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间戳秒数超出 int64 范围");
    }
    seconds = (int64_t)floor(value);
    rounded = nearbyint((value - (double)seconds) * 18446744073709551616.0);
    if (rounded >= 18446744073709551616.0) {
        seconds += 1;
        fraction = 0;
    } else if (rounded <= 0.0) {
        fraction = 0;
    } else {
        fraction = (uint64_t)rounded;
    }
    out->seconds = seconds;
    out->fraction = fraction;
    return CSM_ARG_OK;
}

csm_arg_status_t api_string__timestamp_from_value(const csm_arg_value_t *value,
                                                  csm_arg_timestamp_t *out)
{
    if (api_string__value_is_none(value)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法把 None 转换为时间戳");
    }
    switch (csm_arg_value_kind(value)) {
    case CSM_ARG_VALUE_TIMESTAMP: {
        const csm_arg_timestamp_t *stamp = csm_arg_value_timestamp_get(value);
        if (stamp == NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间戳值无效");
        }
        *out = *stamp;
        return CSM_ARG_OK;
    }
    case CSM_ARG_VALUE_BOOL:
        out->seconds = csm_arg_value_bool_get(value) != 0 ? 1 : 0;
        out->fraction = 0;
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_INT:
        if (csm_arg_value_is_unsigned(value)) {
            uint64_t number = csm_arg_value_uint64(value);
            if (number > (uint64_t)INT64_MAX) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间戳秒数超出 int64 范围");
            }
            out->seconds = (int64_t)number;
        } else {
            out->seconds = csm_arg_value_int64(value);
        }
        out->fraction = 0;
        return CSM_ARG_OK;
    case CSM_ARG_VALUE_FLOAT:
        return api_timestamp_from_seconds_double(csm_arg_value_double(value), out);
    default:
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法把该值转换为时间戳");
    }
}

static csm_arg_status_t api_timestamp_encode_default(const csm_arg_timestamp_t *stamp,
                                                      csm_arg_str_t *out)
{
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    int microsecond = 0;
    char buffer[64];
    int written;
    csm_arg_status_t status;

    status = api_timestamp_to_fields(stamp, &year, &month, &day, &hour, &minute, &second,
                                     &microsecond);
    if (status != CSM_ARG_OK) {
        return status;
    }
    written = snprintf(buffer, sizeof(buffer), "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", year,
                       month, day, hour, minute, second, microsecond / 1000);
    if (written < 0) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间戳格式化失败");
    }
    return csm_arg__str_out(out, buffer, (size_t)written);
}

/* ---- Local time and strftime/strptime subset ---- */

#if defined(_WIN32)
#  define API_LOCALTIME(tm, t) (localtime_s((tm), (t)) == 0)
#  define API_GMTIME(tm, t) (gmtime_s((tm), (t)) == 0)
#else
#  define API_LOCALTIME(tm, t) (localtime_r((t), (tm)) != NULL)
#  define API_GMTIME(tm, t) (gmtime_r((t), (tm)) != NULL)
#endif

static const char *const api_weekday_short[7] = {"Mon", "Tue", "Wed", "Thu",
                                                  "Fri", "Sat", "Sun"};
static const char *const api_weekday_long[7] = {"Monday", "Tuesday", "Wednesday",
                                                 "Thursday", "Friday", "Saturday",
                                                 "Sunday"};
static const char *const api_month_short[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                 "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static const char *const api_month_long[12] = {
    "January", "February", "March",     "April",   "May",      "June",
    "July",    "August",   "September", "October", "November", "December"};

typedef struct api_datetime_fields {
    int year;
    int month;
    int day;
    int hour;
    int minute;
    int second;
    int microsecond;
} api_datetime_fields_t;

static csm_arg_str_view_t api_labview_format_to_strftime(csm_arg_str_view_t format)
{
    csm_arg_str_view_t string = csm_arg__trim(format);

    if (string.len >= 4 && string.data[0] == '%' && string.data[1] == '<' &&
        string.data[string.len - 2] == '>' && string.data[string.len - 1] == 'T') {
        return csm_arg_str_view_of(string.data + 2, string.len - 4u);
    }
    return string;
}

static void api_append_sb_number(api_sb_t *sb, int value, int width, char pad,
                                 csm_arg_status_t *status)
{
    char buffer[32];
    if (pad == '0') {
        snprintf(buffer, sizeof(buffer), "%0*d", width, value);
    } else {
        snprintf(buffer, sizeof(buffer), "%*d", width, value);
    }
    if (*status == CSM_ARG_OK) {
        *status = api_string__sb_append_cstr(sb, buffer);
    }
}

/* strftime subset used by the timestamp encoder. */
static csm_arg_status_t api_format_local_time(const api_datetime_fields_t *fields,
                                              csm_arg_str_view_t format,
                                              long offset_seconds,
                                              const char *zone_name, csm_arg_str_t *out)
{
    api_sb_t sb;
    csm_arg_status_t status = CSM_ARG_OK;
    size_t index;
    int64_t days;
    int day_of_year;
    int weekday;

    api_string__sb_init(&sb);
    api_days_from_civil(fields->year, fields->month, fields->day, &days);
    {
        int64_t jan1;
        api_days_from_civil(fields->year, 1, 1, &jan1);
        day_of_year = (int)(days - jan1) + 1;
    }
    weekday = (int)(((days % 7) + 7 + 3) % 7);
    for (index = 0; index < format.len && status == CSM_ARG_OK; ++index) {
        char ch = format.data[index];
        if (ch != '%') {
            status = api_string__sb_append_char(&sb, ch);
            continue;
        }
        if (index + 1u >= format.len) {
            status = api_string__sb_append_char(&sb, '%');
            break;
        }
        ++index;
        ch = format.data[index];
        switch (ch) {
        case 'Y':
            api_append_sb_number(&sb, fields->year, 4, '0', &status);
            break;
        case 'y':
            api_append_sb_number(&sb, ((fields->year % 100) + 100) % 100, 2, '0', &status);
            break;
        case 'm':
            api_append_sb_number(&sb, fields->month, 2, '0', &status);
            break;
        case 'd':
            api_append_sb_number(&sb, fields->day, 2, '0', &status);
            break;
        case 'H':
            api_append_sb_number(&sb, fields->hour, 2, '0', &status);
            break;
        case 'I':
            api_append_sb_number(&sb, fields->hour % 12 == 0 ? 12 : fields->hour % 12, 2,
                                 '0', &status);
            break;
        case 'M':
            api_append_sb_number(&sb, fields->minute, 2, '0', &status);
            break;
        case 'S':
            api_append_sb_number(&sb, fields->second, 2, '0', &status);
            break;
        case 'f':
            api_append_sb_number(&sb, fields->microsecond, 6, '0', &status);
            break;
        case 'p':
            status = api_string__sb_append_cstr(&sb, fields->hour < 12 ? "AM" : "PM");
            break;
        case 'j':
            api_append_sb_number(&sb, day_of_year, 3, '0', &status);
            break;
        case 'a':
            status = api_string__sb_append_cstr(&sb, api_weekday_short[weekday]);
            break;
        case 'A':
            status = api_string__sb_append_cstr(&sb, api_weekday_long[weekday]);
            break;
        case 'b':
            status = api_string__sb_append_cstr(&sb, api_month_short[fields->month - 1]);
            break;
        case 'B':
            status = api_string__sb_append_cstr(&sb, api_month_long[fields->month - 1]);
            break;
        case 'z': {
            char zone_buffer[16];
            long offset = offset_seconds;
            char sign = offset < 0 ? '-' : '+';
            long absolute = offset < 0 ? -offset : offset;
            long hours = absolute / 3600;
            long minutes = (absolute % 3600) / 60;
            snprintf(zone_buffer, sizeof(zone_buffer), "%c%02ld%02ld", sign, hours, minutes);
            status = api_string__sb_append_cstr(&sb, zone_buffer);
            break;
        }
        case 'Z':
            status = api_string__sb_append_cstr(&sb, zone_name != NULL ? zone_name : "");
            break;
        case '%':
            status = api_string__sb_append_char(&sb, '%');
            break;
        default:
            status = api_string__sb_append_char(&sb, '%');
            if (status == CSM_ARG_OK) {
                status = api_string__sb_append_char(&sb, ch);
            }
            break;
        }
    }
    if (status != CSM_ARG_OK) {
        api_string__sb_free(&sb);
        return status;
    }
    return api_string__sb_take(&sb, out);
}

/* Parse an unsigned decimal run of min..max digits from text starting at *pos. */
static int api_parse_digits(csm_arg_str_view_t text, size_t *pos, int min_digits,
                            int max_digits, int *value)
{
    int digits = 0;
    int result = 0;
    size_t index = *pos;
    while (index < text.len && digits < max_digits && text.data[index] >= '0' &&
           text.data[index] <= '9') {
        result = result * 10 + (text.data[index] - '0');
        ++index;
        ++digits;
    }
    if (digits < min_digits) {
        return 0;
    }
    *pos = index;
    *value = result;
    return 1;
}

static int api_match_name_token(csm_arg_str_view_t text, size_t *pos,
                                const char *const *names, size_t count)
{
    size_t index;
    for (index = 0; index < count; ++index) {
        size_t length = strlen(names[index]);
        if (*pos + length <= text.len &&
            csm_arg__view_iequal(csm_arg_str_view_of(text.data + *pos, length),
                                 csm_arg_str_view_of(names[index], length))) {
            *pos += length;
            return (int)index;
        }
    }
    return -1;
}

static int api_parse_zone_offset(csm_arg_str_view_t text, size_t *pos, long *offset)
{
    size_t index = *pos;
    int sign;
    int hours;
    int minutes;
    char ch;

    if (index >= text.len) {
        return 0;
    }
    ch = text.data[index];
    if (ch == 'Z') {
        *pos = index + 1u;
        *offset = 0;
        return 1;
    }
    if (ch != '+' && ch != '-') {
        return 0;
    }
    sign = ch == '-' ? -1 : 1;
    ++index;
    {
        int value = 0;
        int count = 0;
        while (index < text.len && count < 2 && text.data[index] >= '0' &&
               text.data[index] <= '9') {
            value = value * 10 + (text.data[index] - '0');
            ++index;
            ++count;
        }
        if (count != 2) {
            return 0;
        }
        hours = value;
    }
    if (index < text.len && text.data[index] == ':') {
        ++index;
    }
    {
        int value = 0;
        int count = 0;
        while (index < text.len && count < 2 && text.data[index] >= '0' &&
               text.data[index] <= '9') {
            value = value * 10 + (text.data[index] - '0');
            ++index;
            ++count;
        }
        if (count != 2) {
            return 0;
        }
        minutes = value;
    }
    if (hours > 23 || minutes > 59) {
        return 0;
    }
    *offset = (long)sign * (hours * 3600L + minutes * 60L);
    *pos = index;
    return 1;
}

typedef struct api_hour_event {
    int is_am_pm_12;
    int hour;
} api_hour_event_t;

typedef struct api_parsed_time {
    api_datetime_fields_t fields;
    int seen_year;
    int seen_julian;
    int julian;
    int have_offset;
    long offset_seconds;
    int have_zone_name;
    int seen_pm;
    int have_ampm;
    int ampm_is_pm;
} api_parsed_time_t;

/* Parse text with a strftime-subset format. Naive text is interpreted in the
 * local time zone by the caller; %z supplies an explicit offset. */
static csm_arg_status_t api_parse_with_format(csm_arg_str_view_t text,
                                              csm_arg_str_view_t format,
                                              api_parsed_time_t *out)
{
    size_t text_pos = 0;
    size_t format_pos = 0;
    int year = 0;
    int month = 1;
    int day = 1;
    int hour = 0;
    int minute = 0;
    int second = 0;
    int microsecond = 0;
    int have_year = 0;
    int have_julian = 0;
    int julian = 0;
    int pm = 0;
    int have_pm = 0;
    int hour_events_count = 0;
    api_hour_event_t hour_events[8];
    size_t hour_events_cap = sizeof(hour_events) / sizeof(hour_events[0]);
    int have_offset = 0;
    long offset_seconds = 0;
    int have_zone_name = 0;

    memset(out, 0, sizeof(*out));
    while (format_pos < format.len) {
        char ch = format.data[format_pos];
        if (csm_arg__ascii_is_space((unsigned char)ch)) {
            while (format_pos < format.len &&
                   csm_arg__ascii_is_space((unsigned char)format.data[format_pos])) {
                ++format_pos;
            }
            if (text_pos >= text.len ||
                !csm_arg__ascii_is_space((unsigned char)text.data[text_pos])) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            while (text_pos < text.len &&
                   csm_arg__ascii_is_space((unsigned char)text.data[text_pos])) {
                ++text_pos;
            }
            continue;
        }
        if (ch != '%') {
            if (text_pos >= text.len ||
                csm_arg__ascii_lower((unsigned char)text.data[text_pos]) !=
                    csm_arg__ascii_lower((unsigned char)ch)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            ++format_pos;
            ++text_pos;
            continue;
        }
        ++format_pos;
        if (format_pos >= format.len) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "格式串以 %% 结尾");
        }
        ch = format.data[format_pos++];
        switch (ch) {
        case 'Y': {
            int value;
            if (!api_parse_digits(text, &text_pos, 4, 4, &value)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            year = value;
            have_year = 1;
            break;
        }
        case 'y': {
            int value;
            if (!api_parse_digits(text, &text_pos, 2, 2, &value)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            year = value <= 68 ? 2000 + value : 1900 + value;
            have_year = 1;
            break;
        }
        case 'm': {
            int value;
            if (!api_parse_digits(text, &text_pos, 1, 2, &value)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            month = value;
            break;
        }
        case 'd': {
            int value;
            if (!api_parse_digits(text, &text_pos, 1, 2, &value)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            day = value;
            break;
        }
        case 'H': {
            int value;
            if (!api_parse_digits(text, &text_pos, 1, 2, &value)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            if (hour_events_count < (int)hour_events_cap) {
                hour_events[hour_events_count].is_am_pm_12 = 0;
                hour_events[hour_events_count].hour = value;
                ++hour_events_count;
            }
            hour = value;
            break;
        }
        case 'I': {
            int value;
            if (!api_parse_digits(text, &text_pos, 1, 2, &value)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            if (value < 1 || value > 12) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "12 小时制小时超出范围");
            }
            if (hour_events_count < (int)hour_events_cap) {
                hour_events[hour_events_count].is_am_pm_12 = 1;
                hour_events[hour_events_count].hour = value;
                ++hour_events_count;
            }
            break;
        }
        case 'M': {
            int value;
            if (!api_parse_digits(text, &text_pos, 1, 2, &value)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            minute = value;
            break;
        }
        case 'S': {
            int value;
            if (!api_parse_digits(text, &text_pos, 1, 2, &value)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            second = value;
            break;
        }
        case 'f': {
            size_t start = text_pos;
            int value;
            int digits = 0;
            if (!api_parse_digits(text, &text_pos, 1, 6, &value)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            digits = (int)(text_pos - start);
            while (digits < 6) {
                value *= 10;
                ++digits;
            }
            microsecond = value;
            break;
        }
        case 'p': {
            if (text_pos + 2u <= text.len &&
                csm_arg__view_iequal(csm_arg_str_view_of(text.data + text_pos, 2),
                                     csm_arg_str_view_of("AM", 2))) {
                pm = 0;
                have_pm = 1;
                text_pos += 2u;
            } else if (text_pos + 2u <= text.len &&
                       csm_arg__view_iequal(csm_arg_str_view_of(text.data + text_pos, 2),
                                            csm_arg_str_view_of("PM", 2))) {
                pm = 1;
                have_pm = 1;
                text_pos += 2u;
            } else {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            break;
        }
        case 'j': {
            int value;
            if (!api_parse_digits(text, &text_pos, 1, 3, &value)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            julian = value;
            have_julian = 1;
            break;
        }
        case 'a': {
            if (api_match_name_token(text, &text_pos, api_weekday_short, 7) < 0) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            break;
        }
        case 'A': {
            if (api_match_name_token(text, &text_pos, api_weekday_long, 7) < 0) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            break;
        }
        case 'b': {
            int matched = api_match_name_token(text, &text_pos, api_month_short, 12);
            if (matched < 0) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            month = matched + 1;
            break;
        }
        case 'B': {
            int matched = api_match_name_token(text, &text_pos, api_month_long, 12);
            if (matched < 0) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            month = matched + 1;
            break;
        }
        case 'z': {
            if (!api_parse_zone_offset(text, &text_pos, &offset_seconds)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本的时区偏移无效");
            }
            have_offset = 1;
            break;
        }
        case 'Z': {
            size_t start = text_pos;
            char token[64];
            size_t length;
            while (text_pos < text.len &&
                   ((text.data[text_pos] >= 'A' && text.data[text_pos] <= 'Z') ||
                    (text.data[text_pos] >= 'a' && text.data[text_pos] <= 'z'))) {
                ++text_pos;
            }
            length = text_pos - start;
            if (length == 0 || length >= sizeof(token)) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本的时区名称无效");
            }
            memcpy(token, text.data + start, length);
            token[length] = '\0';
            if (csm_arg__view_iequal(csm_arg_str_view_of(token, length),
                                     csm_arg_str_view_of("UTC", 3)) ||
                csm_arg__view_iequal(csm_arg_str_view_of(token, length),
                                     csm_arg_str_view_of("GMT", 3))) {
                have_offset = 1;
                offset_seconds = 0;
            } else {
                time_t now = time(NULL);
                struct tm local_tm;
                char zone_buffer[64];
                zone_buffer[0] = '\0';
                if (API_LOCALTIME(&local_tm, &now)) {
                    if (strftime(zone_buffer, sizeof(zone_buffer), "%Z", &local_tm) == 0) {
                        zone_buffer[0] = '\0';
                    }
                }
                if (zone_buffer[0] == '\0' ||
                    !csm_arg__view_iequal(csm_arg_str_view_of(token, length),
                                          csm_arg_str_view_of(zone_buffer,
                                                              strlen(zone_buffer)))) {
                    return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法识别的时区名称");
                }
                have_zone_name = 1;
            }
            break;
        }
        case '%': {
            if (text_pos >= text.len || text.data[text_pos] != '%') {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本与格式串不匹配");
            }
            ++text_pos;
            break;
        }
        default:
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "不支持的格式串指令 %%%c", ch);
        }
    }
    if (text_pos != text.len) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本有多余内容");
    }
    /* Replay hour directives in format order; the last one wins and %I uses
     * the final AM/PM marker, mirroring _strptime's group loop. */
    {
        int index;
        hour = 0;
        for (index = 0; index < hour_events_count; ++index) {
            if (!hour_events[index].is_am_pm_12) {
                hour = hour_events[index].hour;
            } else {
                int value = hour_events[index].hour;
                if (!have_pm || !pm) {
                    if (value == 12) {
                        value = 0;
                    }
                } else if (value != 12) {
                    value += 12;
                }
                hour = value;
            }
        }
    }
    if (!have_year) {
        year = 1900;
        if (month == 2 && day == 29) {
            year = 1904;
        }
    }
    if (have_julian) {
        int64_t jan1;
        int64_t target;
        /* 1..366 is accepted regardless of the year's length; day 366 of a
         * common year rolls into the next year. */
        if (julian < 1 || julian > 366) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "一年中的第几天超出范围");
        }
        api_days_from_civil(year, 1, 1, &jan1);
        target = jan1 + (int64_t)julian - 1;
        api_civil_from_days(target, &year, &month, &day);
    }
    if (!api_validate_datetime(year, month, day, hour, minute, second, microsecond)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间字段不是合法时间");
    }
    out->fields.year = year;
    out->fields.month = month;
    out->fields.day = day;
    out->fields.hour = hour;
    out->fields.minute = minute;
    out->fields.second = second;
    out->fields.microsecond = microsecond;
    out->have_offset = have_offset;
    out->offset_seconds = offset_seconds;
    out->have_zone_name = have_zone_name;
    return CSM_ARG_OK;
}

static csm_arg_status_t api_timestamp_encode_local(const csm_arg_timestamp_t *stamp,
                                                   csm_arg_str_view_t format_string,
                                                   csm_arg_str_t *out)
{
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    int microsecond = 0;
    api_datetime_fields_t local;
    struct tm local_tm;
    struct tm utc_tm;
    time_t instant;
    int64_t unix_seconds;
    long offset = 0;
    char zone_buffer[64];
    csm_arg_str_view_t converted;
    csm_arg_str_t time_text;
    api_sb_t sb;
    csm_arg_status_t status;

    status = api_timestamp_to_fields(stamp, &year, &month, &day, &hour, &minute, &second,
                                     &microsecond);
    if (status != CSM_ARG_OK) {
        return status;
    }
    {
        int64_t days;
        api_days_from_civil(year, month, day, &days);
        unix_seconds = days * 86400LL + (int64_t)hour * 3600 + (int64_t)minute * 60 + second;
    }
    instant = (time_t)unix_seconds;
    if (!API_LOCALTIME(&local_tm, &instant)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法把时间戳转换为本地时间");
    }
    local.year = local_tm.tm_year + 1900;
    local.month = local_tm.tm_mon + 1;
    local.day = local_tm.tm_mday;
    local.hour = local_tm.tm_hour;
    local.minute = local_tm.tm_min;
    local.second = local_tm.tm_sec;
    local.microsecond = microsecond;
    if (!api_validate_datetime(local.year, local.month, local.day, local.hour, local.minute,
                               local.second, local.microsecond)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "本地时间超出可表示范围");
    }
    if (API_GMTIME(&utc_tm, &instant)) {
        int64_t local_days;
        int64_t utc_days;
        int64_t local_wall;
        int64_t utc_wall;
        api_days_from_civil(local.year, local.month, local.day, &local_days);
        api_days_from_civil(utc_tm.tm_year + 1900, utc_tm.tm_mon + 1, utc_tm.tm_mday,
                            &utc_days);
        local_wall = local_days * 86400LL + (int64_t)local.hour * 3600 +
                     (int64_t)local.minute * 60 + local.second;
        utc_wall = utc_days * 86400LL + (int64_t)(utc_tm.tm_hour) * 3600 +
                   (int64_t)utc_tm.tm_min * 60 + utc_tm.tm_sec;
        offset = (long)(local_wall - utc_wall);
    }
    zone_buffer[0] = '\0';
    if (strftime(zone_buffer, sizeof(zone_buffer), "%Z", &local_tm) == 0) {
        zone_buffer[0] = '\0';
    }
    if (zone_buffer[0] == '\0') {
        if (offset == 0) {
            memcpy(zone_buffer, "UTC", 4u);
        } else {
            snprintf(zone_buffer, sizeof(zone_buffer), "%c%02ld%02ld",
                     offset < 0 ? '-' : '+', (offset < 0 ? -offset : offset) / 3600,
                     ((offset < 0 ? -offset : offset) % 3600) / 60);
        }
    }
    converted = api_labview_format_to_strftime(format_string);
    status = api_format_local_time(&local, converted, offset, zone_buffer, &time_text);
    if (status != CSM_ARG_OK) {
        return status;
    }
    api_string__sb_init(&sb);
    status = api_string__sb_append_view(&sb, csm_arg_str_view_of(time_text.data, time_text.len));
    if (status == CSM_ARG_OK) {
        status = api_string__sb_append_char(&sb, '(');
    }
    if (status == CSM_ARG_OK) {
        status = api_string__sb_append_view(&sb, format_string);
    }
    if (status == CSM_ARG_OK) {
        status = api_string__sb_append_char(&sb, ')');
    }
    csm_arg_str_free(&time_text);
    if (status != CSM_ARG_OK) {
        api_string__sb_free(&sb);
        return status;
    }
    return api_string__sb_take(&sb, out);
}

csm_arg_status_t api_string__timestamp_encode_format(const csm_arg_value_t *data,
                                                     csm_arg_str_view_t format_string,
                                                     csm_arg_str_t *out)
{
    csm_arg_timestamp_t stamp = {0, 0};
    csm_arg_status_t status;

    api_set_empty_str(out);
    status = api_string__timestamp_from_value(data, &stamp);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (format_string.data == NULL || format_string.len == 0u) {
        return api_timestamp_encode_default(&stamp, out);
    }
    return api_timestamp_encode_local(&stamp, format_string, out);
}

static csm_arg_status_t api_parse_rfc3339(csm_arg_str_view_t body,
                                          csm_arg_timestamp_t *out)
{
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    int microsecond = 0;
    int zone_sign = 0;
    long zone_offset = 0;
    size_t pos = 0;
    int digits[6];
    int field;
    size_t start;

    /* Fixed layout: YYYY-MM-DD[Tt ]HH:MM:SS */
    if (body.len < 19u) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法识别的时间戳文本");
    }
    start = 0;
    for (field = 0; field < 6; ++field) {
        size_t needed = (field == 0) ? 4u : 2u;
        size_t k;
        int value = 0;
        for (k = 0; k < needed; ++k) {
            char ch = body.data[start + k];
            if (ch < '0' || ch > '9') {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法识别的时间戳文本");
            }
            value = value * 10 + (ch - '0');
        }
        digits[field] = value;
        start += needed;
        if (field < 5) {
            char separator;
            if (field == 0) {
                separator = '-';
            } else if (field == 1) {
                separator = '-';
            } else if (field == 2) {
                separator = body.data[start];
                if (separator != 'T' && separator != 't' && separator != ' ') {
                    return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法识别的时间戳文本");
                }
                start += 1u;
                continue;
            } else if (field == 3) {
                separator = ':';
            } else {
                separator = ':';
            }
            if (start >= body.len || body.data[start] != separator) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法识别的时间戳文本");
            }
            start += 1u;
        }
    }
    year = digits[0];
    month = digits[1];
    day = digits[2];
    hour = digits[3];
    minute = digits[4];
    second = digits[5];
    pos = start;
    microsecond = 0;
    if (pos < body.len && body.data[pos] == '.') {
        size_t frac_start;
        size_t frac_len;
        int value = 0;
        ++pos;
        frac_start = pos;
        while (pos < body.len && body.data[pos] >= '0' && body.data[pos] <= '9') {
            ++pos;
        }
        frac_len = pos - frac_start;
        if (frac_len == 0) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法识别的时间戳文本");
        }
        {
            size_t k;
            for (k = 0; k < 6u; ++k) {
                value *= 10;
                if (k < frac_len) {
                    value += body.data[frac_start + k] - '0';
                }
            }
        }
        microsecond = value;
    }
    if (pos < body.len) {
        char ch = body.data[pos];
        if (ch == 'Z' || ch == 'z') {
            ++pos;
        } else if (ch == '+' || ch == '-') {
            int hours;
            int minutes;
            zone_sign = ch == '+' ? -1 : 1;
            ++pos;
            if (pos + 2u > body.len || body.data[pos] < '0' || body.data[pos] > '9' ||
                body.data[pos + 1] < '0' || body.data[pos + 1] > '9') {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法识别的时间戳文本");
            }
            hours = (body.data[pos] - '0') * 10 + (body.data[pos + 1] - '0');
            pos += 2u;
            if (pos < body.len && body.data[pos] == ':') {
                ++pos;
            }
            if (pos + 2u > body.len || body.data[pos] < '0' || body.data[pos] > '9' ||
                body.data[pos + 1] < '0' || body.data[pos + 1] > '9') {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法识别的时间戳文本");
            }
            minutes = (body.data[pos] - '0') * 10 + (body.data[pos + 1] - '0');
            pos += 2u;
            if (hours > 23 || minutes > 59) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间戳的时区偏移超出范围");
            }
            zone_offset = (long)zone_sign * (hours * 3600L + minutes * 60L);
        } else {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法识别的时间戳文本");
        }
    }
    if (pos != body.len) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法识别的时间戳文本");
    }
    if (!api_validate_datetime(year, month, day, hour, minute, second, microsecond)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间戳文本不是合法时间");
    }
    /* Apply the zone offset then convert to a timestamp. */
    {
        int64_t days;
        int64_t total;
        int64_t utc_total;
        api_days_from_civil(year, month, day, &days);
        total = days * 86400LL + (int64_t)hour * 3600 + (int64_t)minute * 60 + second;
        utc_total = total + (int64_t)zone_offset;
        if (utc_total < API_DATETIME_MIN_DAYS_FROM_1970 * 86400LL ||
            utc_total > API_DATETIME_MAX_DAYS_FROM_1970 * 86400LL + 86399LL) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间戳加上时区偏移后超出可表示范围");
        }
        out->seconds = utc_total + API_SECONDS_1970_FROM_1904;
        out->fraction = api_fraction_from_micro((unsigned)microsecond);
        return CSM_ARG_OK;
    }
}

static csm_arg_status_t api_parse_custom_format(csm_arg_str_view_t text,
                                                csm_arg_str_view_t format,
                                                csm_arg_timestamp_t *out)
{
    api_parsed_time_t parsed;
    csm_arg_status_t status;

    status = api_parse_with_format(text, format, &parsed);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (parsed.have_offset) {
        int64_t days;
        int64_t total;
        int64_t utc_total;
        api_days_from_civil(parsed.fields.year, parsed.fields.month, parsed.fields.day, &days);
        total = days * 86400LL + (int64_t)parsed.fields.hour * 3600 +
                (int64_t)parsed.fields.minute * 60 + parsed.fields.second;
        utc_total = total - (int64_t)parsed.offset_seconds;
        if (utc_total < API_DATETIME_MIN_DAYS_FROM_1970 * 86400LL ||
            utc_total > API_DATETIME_MAX_DAYS_FROM_1970 * 86400LL + 86399LL) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本加上时区偏移后超出可表示范围");
        }
        out->seconds = utc_total + API_SECONDS_1970_FROM_1904;
        out->fraction = api_fraction_from_micro((unsigned)parsed.fields.microsecond);
        return CSM_ARG_OK;
    }
    {
        struct tm tm;
        time_t instant;
        int64_t unix_seconds;
        memset(&tm, 0, sizeof(tm));
        tm.tm_year = parsed.fields.year - 1900;
        tm.tm_mon = parsed.fields.month - 1;
        tm.tm_mday = parsed.fields.day;
        tm.tm_hour = parsed.fields.hour;
        tm.tm_min = parsed.fields.minute;
        tm.tm_sec = parsed.fields.second;
        tm.tm_isdst = -1;
        instant = mktime(&tm);
        unix_seconds = (int64_t)instant;
        if (instant == (time_t)-1) {
            struct tm check;
            if (!API_LOCALTIME(&check, &instant) || check.tm_year != parsed.fields.year - 1900 ||
                check.tm_mon != parsed.fields.month - 1 || check.tm_mday != parsed.fields.day ||
                check.tm_hour != parsed.fields.hour || check.tm_min != parsed.fields.minute ||
                check.tm_sec != parsed.fields.second) {
                return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "无法按本地时区解析时间文本");
            }
        }
        if (unix_seconds < API_DATETIME_MIN_DAYS_FROM_1970 * 86400LL - API_SECONDS_1970_FROM_1904 ||
            unix_seconds > API_DATETIME_MAX_DAYS_FROM_1970 * 86400LL + 86399LL -
                                API_SECONDS_1970_FROM_1904) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "时间文本超出可表示范围");
        }
        out->seconds = unix_seconds + API_SECONDS_1970_FROM_1904;
        out->fraction = api_fraction_from_micro((unsigned)parsed.fields.microsecond);
        return CSM_ARG_OK;
    }
}

static csm_arg_status_t api_timestamp_decode(csm_arg_str_view_t string,
                                             csm_arg_timestamp_t *out)
{
    csm_arg_str_view_t body;
    csm_arg_status_t status;

    body = csm_arg__trim(api_input_view(string));
    if (body.len == 0) {
        time_t now = time(NULL);
        out->seconds = (int64_t)now + API_SECONDS_1970_FROM_1904;
        out->fraction = 0;
        return CSM_ARG_OK;
    }
    if (body.data[body.len - 1] == ')') {
        size_t index;
        size_t opened = 0;
        int found = 0;
        for (index = body.len; index > 0; --index) {
            if (body.data[index - 1] == '(') {
                opened = index - 1u;
                found = 1;
                break;
            }
        }
        if (found && opened > 0) {
            csm_arg_str_view_t time_text =
                csm_arg__trim(csm_arg_str_view_of(body.data, opened));
            csm_arg_str_view_t inner = csm_arg__trim(
                csm_arg_str_view_of(body.data + opened + 1u, body.len - opened - 2u));
            csm_arg_str_view_t format;
            if (inner.len >= 2 &&
                (inner.data[0] == '"' || inner.data[0] == '\'') &&
                inner.data[inner.len - 1] == inner.data[0]) {
                inner = csm_arg_str_view_of(inner.data + 1, inner.len - 2u);
            }
            format = api_labview_format_to_strftime(inner);
            status = api_parse_custom_format(time_text, format, out);
            if (status != CSM_ARG_OK) {
                return status;
            }
            return CSM_ARG_OK;
        }
    }
    return api_parse_rfc3339(body, out);
}

static csm_arg_status_t api_timestamp_decode_value(csm_arg_str_view_t string,
                                                   csm_arg_value_t **out)
{
    csm_arg_timestamp_t stamp = {0, 0};
    csm_arg_value_t *result;
    csm_arg_status_t status;

    status = api_timestamp_decode(string, &stamp);
    if (status != CSM_ARG_OK) {
        return status;
    }
    result = csm_arg_value_timestamp(stamp.seconds, stamp.fraction);
    if (result == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    *out = result;
    return CSM_ARG_OK;
}

/* ====================================================================== */
/* Enum matching and the small case-insensitive regex engine              */
/* ====================================================================== */

#define API_RE_MAX_REPEAT 100000u
#define API_RE_INFINITY 0xFFFFFFFFu
#define API_RE_STEP_LIMIT 3000000UL
#define API_RE_MAX_DEPTH 64u

typedef enum api_re_kind {
    API_RE_LITERAL = 0,
    API_RE_DOT,
    API_RE_CLASS,
    API_RE_BOL,
    API_RE_EOL,
    API_RE_CONCAT,
    API_RE_ALT,
    API_RE_REPEAT
} api_re_kind_t;

typedef struct api_re_class {
    unsigned char bits[32];
    int negated;
} api_re_class_t;

typedef struct api_re_node api_re_node_t;
struct api_re_node {
    api_re_kind_t kind;
    union {
        unsigned char literal;
        api_re_class_t cls;
        struct {
            api_re_node_t **items;
            size_t count;
            size_t cap;
        } list;
        struct {
            api_re_node_t *child;
            unsigned min;
            unsigned max;
        } repeat;
    } u;
};

typedef struct api_re_parser {
    const char *data;
    size_t len;
    size_t pos;
    int error;
    int oom;
    unsigned depth;
} api_re_parser_t;

static void api_re_free(api_re_node_t *node)
{
    size_t index;

    if (node == NULL) {
        return;
    }
    switch (node->kind) {
    case API_RE_CONCAT:
    case API_RE_ALT:
        for (index = 0; index < node->u.list.count; ++index) {
            api_re_free(node->u.list.items[index]);
        }
        free(node->u.list.items);
        break;
    case API_RE_REPEAT:
        api_re_free(node->u.repeat.child);
        break;
    default:
        break;
    }
    free(node);
}

static api_re_node_t *api_re_new(api_re_parser_t *p, api_re_kind_t kind)
{
    api_re_node_t *node;
    if (p->oom) {
        return NULL;
    }
    node = (api_re_node_t *)csm_arg__calloc(1, sizeof(*node));
    if (node == NULL) {
        p->oom = 1;
        return NULL;
    }
    node->kind = kind;
    return node;
}

static int api_re_list_push(api_re_parser_t *p, api_re_node_t *list, api_re_node_t *child)
{
    if (list->u.list.count == list->u.list.cap) {
        size_t capacity = list->u.list.cap != 0 ? list->u.list.cap * 2u : 8u;
        api_re_node_t **items;
        if (capacity > SIZE_MAX / sizeof(*items)) {
            p->oom = 1;
            return 0;
        }
        items = (api_re_node_t **)csm_arg__realloc(list->u.list.items,
                                                   capacity * sizeof(*items));
        if (items == NULL) {
            p->oom = 1;
            return 0;
        }
        list->u.list.items = items;
        list->u.list.cap = capacity;
    }
    list->u.list.items[list->u.list.count++] = child;
    return 1;
}

static void api_re_class_add_bit(api_re_class_t *cls, unsigned char ch)
{
    cls->bits[ch >> 3] |= (unsigned char)(1u << (ch & 7u));
}

static void api_re_class_add_range(api_re_class_t *cls, unsigned char start,
                                   unsigned char end)
{
    unsigned value = start;
    for (;;) {
        api_re_class_add_bit(cls, (unsigned char)value);
        if (value == end) {
            break;
        }
        ++value;
    }
}

static int api_re_predefined_contains(int kind, unsigned char ch)
{
    switch (kind) {
    case 0:
        return ch >= '0' && ch <= '9';
    case 1:
        return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') ||
               (ch >= 'A' && ch <= 'Z') || ch == '_';
    default:
        return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\f' ||
               ch == '\v';
    }
}

static void api_re_class_add_set(api_re_class_t *cls, int kind, int negate)
{
    unsigned value;
    for (value = 0; value < 256u; ++value) {
        int inside = api_re_predefined_contains(kind, (unsigned char)value);
        if (negate ? !inside : inside) {
            api_re_class_add_bit(cls, (unsigned char)value);
        }
    }
}

typedef struct api_re_escape {
    int is_class;
    int class_kind;
    int class_negate;
    unsigned char ch;
} api_re_escape_t;

static int api_re_escape_char(char ch, api_re_escape_t *item)
{
    item->is_class = 0;
    item->class_kind = 0;
    item->class_negate = 0;
    switch (ch) {
    case 'd':
        item->is_class = 1;
        item->class_kind = 0;
        return 1;
    case 'D':
        item->is_class = 1;
        item->class_kind = 0;
        item->class_negate = 1;
        return 1;
    case 'w':
        item->is_class = 1;
        item->class_kind = 1;
        return 1;
    case 'W':
        item->is_class = 1;
        item->class_kind = 1;
        item->class_negate = 1;
        return 1;
    case 's':
        item->is_class = 1;
        item->class_kind = 2;
        return 1;
    case 'S':
        item->is_class = 1;
        item->class_kind = 2;
        item->class_negate = 1;
        return 1;
    case 'n':
        item->ch = '\n';
        return 1;
    case 'r':
        item->ch = '\r';
        return 1;
    case 't':
        item->ch = '\t';
        return 1;
    case 'f':
        item->ch = '\f';
        return 1;
    case 'v':
        item->ch = '\v';
        return 1;
    default:
        item->ch = (unsigned char)ch;
        return 1;
    }
}

static int api_re_parse_class_item(api_re_parser_t *p, api_re_escape_t *item)
{
    char ch;
    if (p->pos >= p->len) {
        p->error = 1;
        return 0;
    }
    ch = p->data[p->pos];
    if (ch == '\\') {
        ++p->pos;
        if (p->pos >= p->len) {
            p->error = 1;
            return 0;
        }
        ch = p->data[p->pos++];
        return api_re_escape_char(ch, item);
    }
    ++p->pos;
    item->is_class = 0;
    item->class_kind = 0;
    item->class_negate = 0;
    item->ch = (unsigned char)ch;
    return 1;
}

static api_re_node_t *api_re_parse_class(api_re_parser_t *p)
{
    api_re_class_t cls;
    api_re_node_t *node;
    int first = 1;

    memset(&cls, 0, sizeof(cls));
    ++p->pos; /* '[' */
    if (p->pos < p->len && p->data[p->pos] == '^') {
        cls.negated = 1;
        ++p->pos;
    }
    for (;;) {
        api_re_escape_t first_item;
        if (p->pos >= p->len) {
            p->error = 1;
            return NULL;
        }
        if (p->data[p->pos] == ']' && !first) {
            ++p->pos;
            break;
        }
        first = 0;
        if (!api_re_parse_class_item(p, &first_item)) {
            return NULL;
        }
        if (!first_item.is_class && p->pos + 1u < p->len && p->data[p->pos] == '-' &&
            p->data[p->pos + 1u] != ']') {
            api_re_escape_t second_item;
            ++p->pos; /* '-' */
            if (!api_re_parse_class_item(p, &second_item)) {
                return NULL;
            }
            if (!second_item.is_class) {
                if (first_item.ch > second_item.ch) {
                    p->error = 1;
                    return NULL;
                }
                api_re_class_add_range(&cls, first_item.ch, second_item.ch);
            } else {
                api_re_class_add_bit(&cls, first_item.ch);
                api_re_class_add_bit(&cls, '-');
                api_re_class_add_set(&cls, second_item.class_kind, second_item.class_negate);
            }
            continue;
        }
        if (first_item.is_class) {
            api_re_class_add_set(&cls, first_item.class_kind, first_item.class_negate);
        } else {
            api_re_class_add_bit(&cls, first_item.ch);
        }
    }
    node = api_re_new(p, API_RE_CLASS);
    if (node == NULL) {
        return NULL;
    }
    node->u.cls = cls;
    return node;
}

/* Try to parse "{m}", "{m,}" or "{m,n}" starting at p->pos. Returns 1 when a
 * valid quantifier was consumed, 0 when the text is not a quantifier (position
 * restored) and -1 when the quantifier syntax is invalid. */
static int api_re_try_brace(api_re_parser_t *p, unsigned *min_out, unsigned *max_out)
{
    size_t index;
    unsigned long minimum = 0;
    unsigned long maximum = 0;
    int has_digits = 0;
    int has_max_digits = 0;

    if (p->pos >= p->len || p->data[p->pos] != '{') {
        return 0;
    }
    index = p->pos + 1u;
    while (index < p->len && p->data[index] >= '0' && p->data[index] <= '9') {
        minimum = minimum * 10u + (unsigned long)(p->data[index] - '0');
        if (minimum > API_RE_MAX_REPEAT) {
            return -1;
        }
        has_digits = 1;
        ++index;
    }
    if (!has_digits) {
        /* "{,n}" and "{,}" are accepted as "{0,n}" and "{0,}". */
        if (index >= p->len || p->data[index] != ',') {
            return 0;
        }
        ++index;
        while (index < p->len && p->data[index] >= '0' && p->data[index] <= '9') {
            maximum = maximum * 10u + (unsigned long)(p->data[index] - '0');
            if (maximum > API_RE_MAX_REPEAT) {
                return -1;
            }
            has_max_digits = 1;
            ++index;
        }
        if (index >= p->len || p->data[index] != '}') {
            return 0;
        }
        *min_out = 0;
        *max_out = has_max_digits ? (unsigned)maximum : API_RE_INFINITY;
        p->pos = index + 1u;
        return 1;
    }
    if (index < p->len && p->data[index] == ',') {
        ++index;
        while (index < p->len && p->data[index] >= '0' && p->data[index] <= '9') {
            maximum = maximum * 10u + (unsigned long)(p->data[index] - '0');
            if (maximum > API_RE_MAX_REPEAT) {
                return -1;
            }
            has_max_digits = 1;
            ++index;
        }
        if (index >= p->len || p->data[index] != '}') {
            return 0;
        }
        if (has_max_digits) {
            if (minimum > maximum) {
                return -1;
            }
            *min_out = (unsigned)minimum;
            *max_out = (unsigned)maximum;
        } else {
            *min_out = (unsigned)minimum;
            *max_out = API_RE_INFINITY;
        }
    } else {
        if (index >= p->len || p->data[index] != '}') {
            return 0;
        }
        *min_out = (unsigned)minimum;
        *max_out = (unsigned)minimum;
    }
    p->pos = index + 1u;
    return 1;
}

static api_re_node_t *api_re_parse_alt(api_re_parser_t *p);
static api_re_node_t *api_re_parse_repeat(api_re_parser_t *p);

static api_re_node_t *api_re_parse_concat_impl(api_re_parser_t *p)
{
    api_re_node_t *concat;

    concat = api_re_new(p, API_RE_CONCAT);
    if (concat == NULL) {
        return NULL;
    }
    while (p->pos < p->len && p->data[p->pos] != ')' && p->data[p->pos] != '|') {
        api_re_node_t *repeat = api_re_parse_repeat(p);
        if (repeat == NULL) {
            api_re_free(concat);
            return NULL;
        }
        if (!api_re_list_push(p, concat, repeat)) {
            api_re_free(repeat);
            api_re_free(concat);
            return NULL;
        }
    }
    if (p->error) {
        api_re_free(concat);
        return NULL;
    }
    return concat;
}

/* Create a literal character node. */
static api_re_node_t *api_re_make_literal(api_re_parser_t *p, unsigned char ch)
{
    api_re_node_t *node = api_re_new(p, API_RE_LITERAL);
    if (node != NULL) {
        node->u.literal = ch;
    }
    return node;
}

static api_re_node_t *api_re_make_set(api_re_parser_t *p, int kind, int negate)
{
    api_re_node_t *node = api_re_new(p, API_RE_CLASS);
    if (node != NULL) {
        memset(&node->u.cls, 0, sizeof(node->u.cls));
        node->u.cls.negated = negate;
        api_re_class_add_set(&node->u.cls, kind, 0);
    }
    return node;
}

static api_re_node_t *api_re_parse_atom(api_re_parser_t *p)
{
    char ch;

    if (p->pos >= p->len) {
        return NULL;
    }
    ch = p->data[p->pos];
    switch (ch) {
    case '(': {
        api_re_node_t *inner;
        ++p->pos;
        ++p->depth;
        if (p->depth > API_RE_MAX_DEPTH) {
            p->error = 1;
            return NULL;
        }
        inner = api_re_parse_alt(p);
        if (inner == NULL) {
            return NULL;
        }
        if (p->pos >= p->len || p->data[p->pos] != ')') {
            p->error = 1;
            api_re_free(inner);
            return NULL;
        }
        ++p->pos;
        --p->depth;
        return inner;
    }
    case '[':
        return api_re_parse_class(p);
    case '.': {
        ++p->pos;
        return api_re_new(p, API_RE_DOT);
    }
    case '^': {
        ++p->pos;
        return api_re_new(p, API_RE_BOL);
    }
    case '$': {
        ++p->pos;
        return api_re_new(p, API_RE_EOL);
    }
    case '\\': {
        api_re_escape_t item;
        ++p->pos;
        if (p->pos >= p->len) {
            p->error = 1;
            return NULL;
        }
        ch = p->data[p->pos++];
        if (!api_re_escape_char(ch, &item)) {
            p->error = 1;
            return NULL;
        }
        if (item.is_class) {
            return api_re_make_set(p, item.class_kind, item.class_negate);
        }
        return api_re_make_literal(p, item.ch);
    }
    case '*':
    case '+':
    case '?':
        p->error = 1;
        return NULL;
    case '{': {
        unsigned minimum;
        unsigned maximum;
        int result = api_re_try_brace(p, &minimum, &maximum);
        if (result != 0) {
            p->error = 1;
            return NULL;
        }
        ++p->pos;
        return api_re_make_literal(p, (unsigned char)'{');
    }
    default: {
        ++p->pos;
        return api_re_make_literal(p, (unsigned char)ch);
    }
    }
}

static int api_re_quantifier_follows(api_re_parser_t *p)
{
    if (p->pos < p->len) {
        char ch = p->data[p->pos];
        if (ch == '*' || ch == '+' || ch == '?') {
            return 1;
        }
        if (ch == '{') {
            unsigned minimum;
            unsigned maximum;
            int result = api_re_try_brace(p, &minimum, &maximum);
            if (result == 1) {
                /* restore the consumed brace text; the caller reports the error */
                p->error = 1;
                return 1;
            }
            if (result == -1) {
                p->error = 1;
                return 1;
            }
        }
    }
    return 0;
}

static api_re_node_t *api_re_parse_repeat(api_re_parser_t *p)
{
    api_re_node_t *atom = api_re_parse_atom(p);

    if (atom == NULL) {
        return NULL;
    }
    if (p->pos >= p->len) {
        return atom;
    }
    {
        char ch = p->data[p->pos];
        unsigned minimum = 0;
        unsigned maximum = 0;
        int have = 0;
        if (ch == '*') {
            minimum = 0;
            maximum = API_RE_INFINITY;
            ++p->pos;
            have = 1;
        } else if (ch == '+') {
            minimum = 1;
            maximum = API_RE_INFINITY;
            ++p->pos;
            have = 1;
        } else if (ch == '?') {
            minimum = 0;
            maximum = 1;
            ++p->pos;
            have = 1;
        } else if (ch == '{') {
            int result = api_re_try_brace(p, &minimum, &maximum);
            if (result == 1) {
                have = 1;
            } else if (result == -1) {
                api_re_free(atom);
                p->error = 1;
                return NULL;
            }
        }
        if (have) {
            api_re_node_t *repeat;
            /* A lazy modifier does not change whether a match exists, so it is
             * accepted and ignored. */
            if (p->pos < p->len && p->data[p->pos] == '?') {
                ++p->pos;
            }
            if (api_re_quantifier_follows(p)) {
                api_re_free(atom);
                p->error = 1;
                return NULL;
            }
            repeat = api_re_new(p, API_RE_REPEAT);
            if (repeat == NULL) {
                api_re_free(atom);
                return NULL;
            }
            repeat->u.repeat.child = atom;
            repeat->u.repeat.min = minimum;
            repeat->u.repeat.max = maximum;
            return repeat;
        }
    }
    return atom;
}

static api_re_node_t *api_re_parse_alt_impl(api_re_parser_t *p)
{
    api_re_node_t *alt;
    api_re_node_t *branch;

    branch = api_re_parse_concat_impl(p);
    if (branch == NULL) {
        return NULL;
    }
    if (p->pos >= p->len || p->data[p->pos] != '|') {
        return branch;
    }
    alt = api_re_new(p, API_RE_ALT);
    if (alt == NULL) {
        api_re_free(branch);
        return NULL;
    }
    if (!api_re_list_push(p, alt, branch)) {
        api_re_free(branch);
        api_re_free(alt);
        return NULL;
    }
    while (p->pos < p->len && p->data[p->pos] == '|') {
        ++p->pos;
        branch = api_re_parse_concat_impl(p);
        if (branch == NULL) {
            api_re_free(alt);
            return NULL;
        }
        if (!api_re_list_push(p, alt, branch)) {
            api_re_free(branch);
            api_re_free(alt);
            return NULL;
        }
    }
    return alt;
}

static api_re_node_t *api_re_parse_alt(api_re_parser_t *p)
{
    return api_re_parse_alt_impl(p);
}

/* Compile pattern; returns NULL when the pattern is invalid or out of memory. */
static api_re_node_t *api_re_compile(csm_arg_str_view_t pattern)
{
    api_re_parser_t parser;
    api_re_node_t *node;

    parser.data = pattern.data;
    parser.len = pattern.len;
    parser.pos = 0;
    parser.error = 0;
    parser.oom = 0;
    parser.depth = 0;
    node = api_re_parse_alt(&parser);
    if (node == NULL) {
        return NULL;
    }
    if (parser.error || parser.oom || parser.pos != parser.len) {
        api_re_free(node);
        return NULL;
    }
    return node;
}

typedef struct api_re_state {
    const char *text;
    size_t len;
    unsigned long steps;
    int aborted;
} api_re_state_t;

typedef int (*api_re_cont_t)(void *state, size_t pos, api_re_state_t *ctx);

static int api_re_match_node(const api_re_node_t *node, size_t pos, api_re_cont_t cont,
                             void *cstate, api_re_state_t *ctx);

static int api_re_accept(void *state, size_t pos, api_re_state_t *ctx)
{
    (void)state;
    (void)pos;
    (void)ctx;
    return 1;
}

typedef struct api_re_seq_state {
    const api_re_node_t *node;
    size_t next;
    api_re_cont_t cont;
    void *cstate;
} api_re_seq_state_t;

static int api_re_seq_step(const api_re_node_t *concat, size_t index, size_t pos,
                           api_re_cont_t cont, void *cstate, api_re_state_t *ctx);

static int api_re_seq_continue(void *state, size_t pos, api_re_state_t *ctx)
{
    api_re_seq_state_t *seq = (api_re_seq_state_t *)state;
    return api_re_seq_step(seq->node, seq->next, pos, seq->cont, seq->cstate, ctx);
}

static int api_re_seq_step(const api_re_node_t *concat, size_t index, size_t pos,
                           api_re_cont_t cont, void *cstate, api_re_state_t *ctx)
{
    api_re_seq_state_t next;
    if (ctx->aborted) {
        return 0;
    }
    if (index >= concat->u.list.count) {
        return cont(cstate, pos, ctx);
    }
    next.node = concat;
    next.next = index + 1u;
    next.cont = cont;
    next.cstate = cstate;
    return api_re_match_node(concat->u.list.items[index], pos, api_re_seq_continue, &next,
                             ctx);
}

typedef struct api_re_repeat_state {
    const api_re_node_t *node;
    unsigned count;
    size_t prev_pos;
    api_re_cont_t cont;
    void *cstate;
} api_re_repeat_state_t;

static int api_re_repeat_try(const api_re_node_t *repeat, unsigned count, size_t pos,
                             api_re_cont_t cont, void *cstate, api_re_state_t *ctx);

static int api_re_repeat_continue(void *state, size_t pos, api_re_state_t *ctx)
{
    api_re_repeat_state_t *repeat = (api_re_repeat_state_t *)state;
    if (pos == repeat->prev_pos) {
        /* A zero-length iteration can repeat without consuming input; stop to
         * avoid an infinite loop and let the continuation decide. */
        return repeat->cont(repeat->cstate, pos, ctx);
    }
    return api_re_repeat_try(repeat->node, repeat->count, pos, repeat->cont, repeat->cstate,
                             ctx);
}

static int api_re_repeat_try(const api_re_node_t *repeat, unsigned count, size_t pos,
                             api_re_cont_t cont, void *cstate, api_re_state_t *ctx)
{
    const api_re_node_t *child = repeat->u.repeat.child;
    if (count < repeat->u.repeat.max) {
        api_re_repeat_state_t next;
        next.node = repeat;
        next.count = count + 1u;
        next.prev_pos = pos;
        next.cont = cont;
        next.cstate = cstate;
        if (api_re_match_node(child, pos, api_re_repeat_continue, &next, ctx)) {
            return 1;
        }
        if (ctx->aborted) {
            return 0;
        }
    }
    if (count >= repeat->u.repeat.min) {
        return cont(cstate, pos, ctx);
    }
    return 0;
}

static int api_re_class_match(const api_re_class_t *cls, unsigned char ch)
{
    int member = (cls->bits[ch >> 3] >> (ch & 7u)) & 1;
    if (!member && ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'))) {
        unsigned char folded = (unsigned char)(ch ^ 0x20u);
        member = (cls->bits[folded >> 3] >> (folded & 7u)) & 1;
    }
    return cls->negated ? !member : member;
}

static int api_re_match_node(const api_re_node_t *node, size_t pos, api_re_cont_t cont,
                             void *cstate, api_re_state_t *ctx)
{
    if (ctx->aborted) {
        return 0;
    }
    if (++ctx->steps > API_RE_STEP_LIMIT) {
        ctx->aborted = 1;
        return 0;
    }
    switch (node->kind) {
    case API_RE_LITERAL:
        if (pos < ctx->len &&
            csm_arg__ascii_lower((unsigned char)ctx->text[pos]) ==
                csm_arg__ascii_lower(node->u.literal)) {
            return cont(cstate, pos + 1u, ctx);
        }
        return 0;
    case API_RE_DOT:
        if (pos < ctx->len && ctx->text[pos] != '\n') {
            return cont(cstate, pos + 1u, ctx);
        }
        return 0;
    case API_RE_CLASS:
        if (pos < ctx->len &&
            api_re_class_match(&node->u.cls, (unsigned char)ctx->text[pos])) {
            return cont(cstate, pos + 1u, ctx);
        }
        return 0;
    case API_RE_BOL:
        return pos == 0 ? cont(cstate, pos, ctx) : 0;
    case API_RE_EOL:
        return pos == ctx->len ? cont(cstate, pos, ctx) : 0;
    case API_RE_CONCAT:
        return api_re_seq_step(node, 0, pos, cont, cstate, ctx);
    case API_RE_ALT: {
        size_t index;
        for (index = 0; index < node->u.list.count; ++index) {
            if (api_re_match_node(node->u.list.items[index], pos, cont, cstate, ctx)) {
                return 1;
            }
            if (ctx->aborted) {
                return 0;
            }
        }
        return 0;
    }
    case API_RE_REPEAT:
        return api_re_repeat_try(node, 0, pos, cont, cstate, ctx);
    default:
        return 0;
    }
}

static int api_re_search(const api_re_node_t *node, const char *text, size_t len)
{
    api_re_state_t ctx;
    size_t start;

    ctx.text = text;
    ctx.len = len;
    ctx.steps = 0;
    ctx.aborted = 0;
    for (start = 0; start <= len; ++start) {
        if (api_re_match_node(node, start, api_re_accept, NULL, &ctx)) {
            return 1;
        }
        if (ctx.aborted) {
            return 0;
        }
    }
    return 0;
}

static int api_view_icontains(csm_arg_str_view_t label, csm_arg_str_view_t needle)
{
    size_t start;
    size_t index;

    if (needle.len == 0) {
        return 1;
    }
    if (needle.len > label.len) {
        return 0;
    }
    for (start = 0; start + needle.len <= label.len; ++start) {
        int equal = 1;
        for (index = 0; index < needle.len; ++index) {
            if (csm_arg__ascii_lower((unsigned char)label.data[start + index]) !=
                csm_arg__ascii_lower((unsigned char)needle.data[index])) {
                equal = 0;
                break;
            }
        }
        if (equal) {
            return 1;
        }
    }
    return 0;
}

static int api_enum_match_name(const csm_arg_type_t *type, csm_arg_str_view_t name,
                               size_t *index_out)
{
    size_t count = csm_arg_type_enum_item_count(type);
    size_t index;
    api_re_node_t *pattern;

    for (index = 0; index < count; ++index) {
        csm_arg_str_view_t label = csm_arg_type_enum_item(type, index);
        if (csm_arg__view_iequal(label, name)) {
            *index_out = index;
            return 1;
        }
    }
    pattern = api_re_compile(name);
    if (pattern != NULL) {
        for (index = 0; index < count; ++index) {
            csm_arg_str_view_t label = csm_arg_type_enum_item(type, index);
            if (api_re_search(pattern, label.data != NULL ? label.data : "", label.len)) {
                api_re_free(pattern);
                *index_out = index;
                return 1;
            }
        }
        api_re_free(pattern);
        return 0;
    }
    for (index = 0; index < count; ++index) {
        csm_arg_str_view_t label = csm_arg_type_enum_item(type, index);
        if (api_view_icontains(label, name)) {
            *index_out = index;
            return 1;
        }
    }
    return 0;
}

static size_t api_find_view(csm_arg_str_view_t text, csm_arg_str_view_t needle)
{
    size_t index;
    if (needle.len == 0 || needle.len > text.len) {
        return SIZE_MAX;
    }
    for (index = 0; index + needle.len <= text.len; ++index) {
        if (memcmp(text.data + index, needle.data, needle.len) == 0) {
            return index;
        }
    }
    return SIZE_MAX;
}

static const char *const api_enum_separators[3] = {"--", "__", "=="};

static void api_enum_split_number(csm_arg_str_view_t body,
                                  csm_arg_str_view_t *number_text,
                                  csm_arg_str_view_t *name_text)
{
    size_t sep_index;
    for (sep_index = 0; sep_index < 3u; ++sep_index) {
        csm_arg_str_view_t separator = csm_arg_str_view_cstr(api_enum_separators[sep_index]);
        size_t position = api_find_view(body, separator);
        if (position != SIZE_MAX) {
            *number_text = csm_arg__trim(csm_arg_str_view_of(body.data, position));
            *name_text = csm_arg__trim(
                csm_arg_str_view_of(body.data + position + separator.len,
                                    body.len - position - separator.len));
            return;
        }
    }
    *number_text = csm_arg_str_view_of("", 0);
    *name_text = body;
}

static int api_integer_equal(const api_integer_t *left, const api_integer_t *right)
{
    int left_negative = left->magnitude != 0 && left->negative;
    int right_negative = right->magnitude != 0 && right->negative;
    return left_negative == right_negative && left->magnitude == right->magnitude;
}

static int api_enum_match_number_prefix(const csm_arg_type_t *type,
                                        const api_integer_t *number, size_t *index_out)
{
    size_t count = csm_arg_type_enum_item_count(type);
    size_t item_index;

    for (item_index = 0; item_index < count; ++item_index) {
        csm_arg_str_view_t item = csm_arg_type_enum_item(type, item_index);
        size_t sep_index;
        for (sep_index = 0; sep_index < 3u; ++sep_index) {
            csm_arg_str_view_t separator = csm_arg_str_view_cstr(api_enum_separators[sep_index]);
            size_t position = api_find_view(item, separator);
            if (position != SIZE_MAX) {
                csm_arg_str_view_t head =
                    csm_arg__trim(csm_arg_str_view_of(item.data, position));
                api_integer_t parsed;
                if (api_integer_parse_string(head, &parsed) &&
                    api_integer_equal(&parsed, number)) {
                    *index_out = item_index;
                    return 1;
                }
                break;
            }
        }
    }
    return 0;
}

static csm_arg_status_t api_index_to_value(size_t index, csm_arg_value_t **out)
{
    csm_arg_value_t *result;
    if (index <= (size_t)INT64_MAX) {
        result = csm_arg_value_int((int64_t)index);
    } else {
        result = csm_arg_value_uint((uint64_t)index);
    }
    if (result == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    *out = result;
    return CSM_ARG_OK;
}

static csm_arg_status_t api_enum_encode(const csm_arg_value_t *data,
                                        const csm_arg_type_t *type, csm_arg_str_t *out)
{
    api_integer_t parsed;
    size_t count = csm_arg_type_enum_item_count(type);
    size_t index;
    csm_arg_str_view_t item;
    csm_arg_status_t status;

    status = api_integer_from_data(data, &parsed);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (parsed.negative || parsed.magnitude >= (uint64_t)count) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "枚举下标超出枚举项范围");
    }
    index = (size_t)parsed.magnitude;
    item = csm_arg_type_enum_item(type, index);
    return csm_arg__str_out(out, item.data != NULL ? item.data : "", item.len);
}

static csm_arg_status_t api_enum_decode(csm_arg_str_view_t string,
                                        const csm_arg_type_t *type,
                                        const csm_arg_value_t *prototype,
                                        csm_arg_value_t **out)
{
    csm_arg_str_view_t body = csm_arg__trim(api_input_view(string));
    csm_arg_str_view_t number_text;
    csm_arg_str_view_t name_text;
    csm_arg_str_view_t candidate;
    size_t index;
    size_t count;

    if (body.len == 0) {
        api_integer_t parsed;
        csm_arg_status_t status = api_prototype_to_int(prototype, &parsed);
        if (status != CSM_ARG_OK) {
            return status;
        }
        return api_integer_to_value(&parsed, out);
    }
    count = csm_arg_type_enum_item_count(type);
    if (count == 0) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "枚举类型没有可匹配的枚举项");
    }
    api_enum_split_number(body, &number_text, &name_text);
    if (name_text.len != 0 && api_enum_match_name(type, name_text, &index)) {
        return api_index_to_value(index, out);
    }
    candidate = number_text.len != 0 ? number_text : name_text;
    if (candidate.len != 0) {
        api_integer_t data;
        if (api_integer_parse_string(candidate, &data)) {
            if (api_enum_match_number_prefix(type, &data, &index)) {
                return api_index_to_value(index, out);
            }
            if (!data.negative && data.magnitude < (uint64_t)count) {
                return api_index_to_value((size_t)data.magnitude, out);
            }
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "枚举序号超出枚举项范围");
        }
    }
    return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "枚举文本未匹配任何枚举项");
}

/* ====================================================================== */
/* HEXSTR fallback                                                        */
/* ====================================================================== */

static csm_arg_status_t api_hexstr_encode(const csm_arg_value_t *data, csm_arg_str_t *out)
{
    static const char digits[] = "0123456789ABCDEF";
    csm_arg_bytes_view_t bytes = {NULL, 0};
    api_sb_t sb;
    csm_arg_status_t status;
    size_t index;

    if (data != NULL && csm_arg_value_kind(data) != CSM_ARG_VALUE_NULL) {
        if (csm_arg_value_kind(data) != CSM_ARG_VALUE_BYTES) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "HEXSTR 的值必须是字节串");
        }
        bytes = csm_arg_value_bytes_get(data);
    }
    api_string__sb_init(&sb);
    status = api_string__sb_append_cstr(&sb, "<" CSM_ARG_HEXSTR ">");
    for (index = 0; index < bytes.len && status == CSM_ARG_OK; ++index) {
        char pair[2];
        pair[0] = digits[bytes.data[index] >> 4];
        pair[1] = digits[bytes.data[index] & 0x0Fu];
        status = api_string__sb_append(&sb, pair, 2u);
    }
    if (status != CSM_ARG_OK) {
        api_string__sb_free(&sb);
        return status;
    }
    return api_string__sb_take(&sb, out);
}

static int api_hex_nibble(unsigned char ch)
{
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return ch - 'a' + 10;
    }
    if (ch >= 'A' && ch <= 'F') {
        return ch - 'A' + 10;
    }
    return -1;
}

static csm_arg_status_t api_hexstr_decode(csm_arg_str_view_t string,
                                          const csm_arg_value_t *prototype,
                                          csm_arg_value_t **out)
{
    csm_arg_str_view_t body = csm_arg__trim(api_input_view(string));
    uint8_t *buffer;
    size_t length = 0;
    int high = -1;
    size_t index;
    csm_arg_value_t *result;

    if (body.len == 0) {
        if (api_string__value_is_none(prototype)) {
            uint8_t dummy = 0;
            result = csm_arg_value_bytes(&dummy, 0);
        } else {
            result = csm_arg_value_copy(prototype);
        }
        if (result == NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
        }
        *out = result;
        return CSM_ARG_OK;
    }
    if (body.data[0] == '<') {
        csm_arg_str_t marker;
        csm_arg_str_view_t rest;
        csm_arg_status_t status;

        marker.data = NULL;
        marker.len = 0;
        rest.data = NULL;
        rest.len = 0;
        status = csm_arg_split_argument_type(body, &marker, &rest);
        if (status != CSM_ARG_OK) {
            return status;
        }
        if (!csm_arg__view_iequal(csm_arg_str_view_of(marker.data, marker.len),
                                  csm_arg_str_view_cstr(CSM_ARG_HEXSTR))) {
            csm_arg_str_free(&marker);
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "HEXSTR 文本的标记错误");
        }
        csm_arg_str_free(&marker);
        body = csm_arg__trim(rest);
    }
    buffer = (uint8_t *)csm_arg__malloc(body.len / 2u + 1u);
    if (buffer == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    for (index = 0; index < body.len; ++index) {
        unsigned char ch = (unsigned char)body.data[index];
        int nibble;
        if (csm_arg__ascii_is_space(ch)) {
            continue;
        }
        nibble = api_hex_nibble(ch);
        if (nibble < 0) {
            free(buffer);
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "HEXSTR 内容不是合法的十六进制字符串");
        }
        if (high < 0) {
            high = nibble;
        } else {
            buffer[length++] = (uint8_t)((high << 4) | nibble);
            high = -1;
        }
    }
    if (high >= 0) {
        free(buffer);
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "HEXSTR 内容不是合法的十六进制字符串");
    }
    result = csm_arg_value_bytes(buffer, length);
    free(buffer);
    if (result == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    *out = result;
    return CSM_ARG_OK;
}

/* ====================================================================== */
/* Type dispatch                                                          */
/* ====================================================================== */

static int api_is_integer_code(uint8_t code)
{
    return code >= CSM_ARG_TYPE_I8 && code <= CSM_ARG_TYPE_U64;
}

static int api_is_float_code(uint8_t code)
{
    return code == CSM_ARG_TYPE_SGL || code == CSM_ARG_TYPE_DBL;
}

static int api_is_complex_code(uint8_t code)
{
    return code == CSM_ARG_TYPE_CSG || code == CSM_ARG_TYPE_CDB;
}

static int api_is_string_code(uint8_t code)
{
    return code == CSM_ARG_TYPE_STRING || code == CSM_ARG_TYPE_PATH ||
           code == CSM_ARG_TYPE_PICTURE || code == CSM_ARG_TYPE_REFNUM;
}

static int api_is_enum_code(uint8_t code)
{
    return code >= CSM_ARG_TYPE_ENUM_U8 && code <= CSM_ARG_TYPE_ENUM_U64;
}

static csm_arg_status_t api_base_code(const csm_arg_type_t *type, uint8_t *code_out)
{
    uint8_t code = 0;

    if (type == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "目标类型不能为空");
    }
    code = csm_arg_type_code(type);
    if (code == CSM_ARG_TYPE_EXT || code == CSM_ARG_TYPE_CXT ||
        (code >= 0x19 && code <= 0x1E)) {
        return csm_arg__fail(
            CSM_ARG_ERROR_FORMAT,
            "类型码 0x%02X 不在支持范围：CSM API String 只支持 SGL/DBL 与 CSG/CDB", code);
    }
    *code_out = code;
    return CSM_ARG_OK;
}

csm_arg_status_t api_string__data_to_api_string(const csm_arg_value_t *data,
                                                const csm_arg_type_t *type, unsigned depth,
                                                csm_arg_str_t *out)
{
    uint8_t code = 0;
    csm_arg_status_t status;

    api_set_empty_str(out);
    if (depth > CSM_ARG_MAX_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型嵌套层数超出上限");
    }
    status = api_base_code(type, &code);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (code == CSM_ARG_TYPE_BOOLEAN) {
        if (api_string__value_is_none(data) || !csm_arg__value_truthy(data)) {
            return api_str_out_cstr(out, "FALSE");
        }
        return api_str_out_cstr(out, "TRUE");
    }
    if (api_is_integer_code(code)) {
        api_integer_t parsed;
        char buffer[32];
        status = api_integer_from_data(data, &parsed);
        if (status != CSM_ARG_OK) {
            return status;
        }
        if (!api_integer_fits_type(&parsed, code)) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "整数超出类型码 0x%02X 的取值范围",
                                 (unsigned)code);
        }
        api_integer_format_decimal(&parsed, buffer, sizeof(buffer));
        return csm_arg__str_out(out, buffer, strlen(buffer));
    }
    if (api_is_float_code(code)) {
        double value = 0.0;
        status = csm_arg__value_to_double(data, 0, &value);
        if (status != CSM_ARG_OK) {
            return status;
        }
        if (code == CSM_ARG_TYPE_SGL) {
            value = api_narrow_single(value);
        }
        return api_floating_encode(value, out);
    }
    if (api_is_complex_code(code)) {
        return api_complex_encode(data, code == CSM_ARG_TYPE_CSG, out);
    }
    if (api_is_string_code(code)) {
        return api_safe_string_encode(data, out);
    }
    if (api_is_enum_code(code)) {
        return api_enum_encode(data, type, out);
    }
    if (code == CSM_ARG_TYPE_ARRAY) {
        const csm_arg_type_t *element = csm_arg_type_element(type);
        uint16_t ndims = csm_arg_type_ndims(type);
        csm_arg_type_t *row = NULL;
        const csm_arg_type_t *target = element;
        if (element == NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组类型缺少元素类型");
        }
        if (ndims > 1) {
            row = csm_arg_type_array(element, (uint16_t)(ndims - 1u));
            if (row == NULL) {
                return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
            }
            target = row;
        }
        status = api_string__array_encode(data, target, depth + 1u, out);
        if (row != NULL) {
            csm_arg_type_release(row);
        }
        if (status != CSM_ARG_OK) {
            api_set_empty_str(out);
        }
        return status;
    }
    if (code == CSM_ARG_TYPE_CLUSTER) {
        return api_string__cluster_encode(data, type, depth + 1u, out);
    }
    if (code == CSM_ARG_TYPE_WAVEFORM) {
        uint16_t subtype = csm_arg_type_subtype(type);
        if (subtype == CSM_ARG_SUBTYPE_TIMESTAMP) {
            return api_string__timestamp_encode_format(
                data, csm_arg_str_view_of(NULL, 0), out);
        }
        if (subtype == CSM_ARG_SUBTYPE_WAVEFORM) {
            return api_string__waveform_encode(data, type, depth + 1u, out);
        }
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型码 0x54 的子类型 %u 没有 API String 形式",
                             (unsigned)subtype);
    }
    if (code == CSM_ARG_TYPE_NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "空变体类型没有 API String 形式");
    }
    return api_hexstr_encode(data, out);
}

csm_arg_status_t api_string__api_string_to_data(csm_arg_str_view_t string,
                                                const csm_arg_type_t *type,
                                                const csm_arg_value_t *prototype, unsigned depth,
                                                csm_arg_value_t **out)
{
    uint8_t code = 0;
    csm_arg_status_t status;

    if (out == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "数据输出为空指针");
    }
    *out = NULL;
    if (depth > CSM_ARG_MAX_NESTING) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型嵌套层数超出上限");
    }
    status = api_base_code(type, &code);
    if (status != CSM_ARG_OK) {
        return status;
    }
    string = api_input_view(string);
    if (code == CSM_ARG_TYPE_BOOLEAN) {
        return api_boolean_decode(string, prototype, out);
    }
    if (api_is_integer_code(code)) {
        return api_integer_decode(string, prototype, out);
    }
    if (api_is_float_code(code)) {
        return api_floating_decode(string, prototype, code == CSM_ARG_TYPE_SGL, out);
    }
    if (api_is_complex_code(code)) {
        return api_complex_decode(string, prototype, code == CSM_ARG_TYPE_CSG, out);
    }
    if (api_is_string_code(code)) {
        return api_safe_string_decode(string, out);
    }
    if (api_is_enum_code(code)) {
        return api_enum_decode(string, type, prototype, out);
    }
    if (code == CSM_ARG_TYPE_ARRAY) {
        const csm_arg_type_t *element = csm_arg_type_element(type);
        uint16_t ndims = csm_arg_type_ndims(type);
        csm_arg_type_t *row = NULL;
        const csm_arg_type_t *target = element;
        if (element == NULL) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "数组类型缺少元素类型");
        }
        if (ndims > 1) {
            row = csm_arg_type_array(element, (uint16_t)(ndims - 1u));
            if (row == NULL) {
                return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
            }
            target = row;
        }
        status = api_string__array_decode(string, target, prototype, depth + 1u, out);
        if (row != NULL) {
            csm_arg_type_release(row);
        }
        return status;
    }
    if (code == CSM_ARG_TYPE_CLUSTER) {
        return api_string__cluster_decode(string, type, prototype, depth + 1u, out);
    }
    if (code == CSM_ARG_TYPE_WAVEFORM) {
        uint16_t subtype = csm_arg_type_subtype(type);
        if (subtype == CSM_ARG_SUBTYPE_TIMESTAMP) {
            return api_timestamp_decode_value(string, out);
        }
        if (subtype == CSM_ARG_SUBTYPE_WAVEFORM) {
            return api_string__waveform_decode(string, type, prototype, depth + 1u, out);
        }
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "类型码 0x54 的子类型 %u 没有 API String 形式",
                             (unsigned)subtype);
    }
    if (code == CSM_ARG_TYPE_NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "空变体类型没有 API String 形式");
    }
    return api_hexstr_decode(string, prototype, out);
}

/* ====================================================================== */
/* Public entry points                                                    */
/* ====================================================================== */

csm_arg_status_t csm_arg_convert_data_to_api_string_arguments(const csm_arg_value_t *data,
                                                              const csm_arg_type_t *type,
                                                              csm_arg_str_t *argument_string)
{
    csm_arg_type_t *inferred = NULL;
    const csm_arg_type_t *target = type;
    csm_arg_status_t status;

    if (argument_string == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串输出为空指针");
    }
    argument_string->data = NULL;
    argument_string->len = 0;
    if (target == NULL) {
        status = csm_arg_type_infer(data, &inferred);
        if (status != CSM_ARG_OK) {
            return status;
        }
        target = inferred;
    }
    status = api_string__data_to_api_string(data, target, 0, argument_string);
    if (inferred != NULL) {
        csm_arg_type_release(inferred);
    }
    if (status != CSM_ARG_OK) {
        csm_arg_str_free(argument_string);
        argument_string->data = NULL;
        argument_string->len = 0;
    }
    return status;
}

csm_arg_status_t csm_arg_convert_api_string_arguments_to_data(
    csm_arg_str_view_t string, const csm_arg_type_t *type, const csm_arg_value_t *prototype,
    csm_arg_value_t **data)
{
    csm_arg_type_t *inferred = NULL;
    const csm_arg_type_t *target = type;
    csm_arg_status_t status;

    if (data == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "数据输出为空指针");
    }
    *data = NULL;
    if (target == NULL) {
        if (api_string__value_is_none(prototype)) {
            return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "目标类型不能为空");
        }
        status = csm_arg_type_infer(prototype, &inferred);
        if (status != CSM_ARG_OK) {
            return status;
        }
        target = inferred;
    }
    status = api_string__api_string_to_data(string, target, prototype, 0, data);
    if (inferred != NULL) {
        csm_arg_type_release(inferred);
    }
    if (status != CSM_ARG_OK) {
        if (*data != NULL) {
            csm_arg_value_release(*data);
            *data = NULL;
        }
    }
    return status;
}

csm_arg_status_t csm_arg_convert_timestamp_to_api_string_arguments(
    const csm_arg_value_t *data, csm_arg_str_view_t format_string,
    csm_arg_str_t *argument_string)
{
    csm_arg_status_t status;

    if (argument_string == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串输出为空指针");
    }
    argument_string->data = NULL;
    argument_string->len = 0;
    if (format_string.data == NULL && format_string.len != 0u) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "格式串视图无效");
    }
    if (api_string__value_is_none(data)) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "需要时间戳，得到 None");
    }
    status = api_string__timestamp_encode_format(data, format_string, argument_string);
    if (status != CSM_ARG_OK) {
        csm_arg_str_free(argument_string);
        argument_string->data = NULL;
        argument_string->len = 0;
    }
    return status;
}

csm_arg_status_t csm_arg_convert_float_to_api_string_arguments(const csm_arg_value_t *data,
                                                               int precision,
                                                               csm_arg_str_t *argument_string)
{
    double value = 0.0;
    csm_arg_status_t status;

    if (argument_string == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串输出为空指针");
    }
    argument_string->data = NULL;
    argument_string->len = 0;
    if (precision < 0 || precision > CSM_ARG_FLOAT_PRECISION_MAX) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "浮点精度 %d 不在 [0, %d] 内",
                             precision, CSM_ARG_FLOAT_PRECISION_MAX);
    }
    status = csm_arg__value_to_double(data, 0, &value);
    if (status != CSM_ARG_OK) {
        return status;
    }
    return api_floating_encode_digits(value, precision, argument_string);
}

#ifdef __cplusplus
}
#endif
