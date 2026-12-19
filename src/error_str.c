#include "internal.h"

static int error_is_ascii_alpha(unsigned char ch)
{
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
}

/* Match `^\[([A-Za-z]+):[ \t]*([+-]?[0-9]+)\](.*)$` with `.` matching newline.
 * The source is already trimmed; code saturates to I32. */
static int parse_error_header(csm_arg_str_view_t source, int *status_out, int32_t *code_out,
                              csm_arg_str_view_t *description_out)
{
    static const uint64_t code_limit = 2147483648ull;
    size_t index;
    size_t kind_start;
    size_t kind_len;
    int negative = 0;
    int is_warning;
    uint64_t magnitude = 0;
    int32_t code;
    csm_arg_str_view_t description;

    if (source.len < 5u || source.data == NULL || source.data[0] != '[') {
        return 0;
    }
    index = 1u;
    kind_start = index;
    while (index < source.len && error_is_ascii_alpha((unsigned char)source.data[index])) {
        ++index;
    }
    if (index == kind_start) {
        return 0;
    }
    kind_len = index - kind_start;
    if (index >= source.len || source.data[index] != ':') {
        return 0;
    }
    ++index;
    while (index < source.len &&
           (source.data[index] == ' ' || source.data[index] == '\t')) {
        ++index;
    }
    if (index < source.len && (source.data[index] == '+' || source.data[index] == '-')) {
        negative = source.data[index] == '-';
        ++index;
    }
    if (index >= source.len || source.data[index] < '0' || source.data[index] > '9') {
        return 0;
    }
    while (index < source.len && source.data[index] >= '0' && source.data[index] <= '9') {
        unsigned digit = (unsigned)(source.data[index] - '0');
        if (magnitude < code_limit) {
            magnitude = magnitude * 10u + (uint64_t)digit;
            if (magnitude > code_limit) {
                magnitude = code_limit;
            }
        } else {
            magnitude = code_limit;
        }
        ++index;
    }
    if (index >= source.len || source.data[index] != ']') {
        return 0;
    }
    ++index;
    if (negative) {
        code = magnitude >= code_limit ? INT32_MIN : -(int32_t)magnitude;
    } else {
        code = magnitude > (uint64_t)INT32_MAX ? INT32_MAX : (int32_t)magnitude;
    }
    is_warning = kind_len == 7u &&
                 csm_arg__view_iequal(csm_arg_str_view_of(source.data + kind_start, kind_len),
                                      csm_arg_str_view_cstr("warning"));
    description.data = source.data + index;
    description.len = source.len - index;
    *status_out = is_warning ? 0 : 1;
    *code_out = code;
    *description_out = description;
    return 1;
}

void csm_arg_error_free(csm_arg_error_t *error)
{
    if (error == NULL) {
        return;
    }
    csm_arg_str_free(&error->source);
    error->status = 0;
    error->code = 0;
}

csm_arg_status_t csm_arg_convert_error_to_argument(int status, int64_t code,
                                                   csm_arg_str_view_t source,
                                                   csm_arg_str_t *argument)
{
    csm_arg_str_t body;
    csm_arg_buf_t buffer;
    char header[64];
    const char *kind;
    int header_len;
    csm_arg_status_t st;

    if (argument == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串输出为空指针");
    }
    argument->data = NULL;
    argument->len = 0;
    if (source.data == NULL && source.len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串视图无效");
    }
    if (code < (int64_t)INT32_MIN || code > (int64_t)INT32_MAX) {
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "错误码 %lld 超出 I32 的取值范围 [%d, %d]",
                             (long long)code, (int)INT32_MIN, (int)INT32_MAX);
    }
    if (code == 0) {
        return csm_arg__str_out(argument, NULL, 0);
    }
    kind = status != 0 ? "Error" : "Warning";
    body.data = NULL;
    body.len = 0;
    st = csm_arg_make_string_arguments_safe(source, 1, &body);
    if (st != CSM_ARG_OK) {
        return st;
    }
    header_len = snprintf(header, sizeof(header), "[%s: %lld]", kind, (long long)code);
    if (header_len < 0 || (size_t)header_len >= sizeof(header)) {
        csm_arg_str_free(&body);
        return csm_arg__fail(CSM_ARG_ERROR_FORMAT, "错误参数头部长度异常");
    }
    csm_arg__buf_init(&buffer);
    st = csm_arg__buf_append(&buffer, "<ErrStr>", 8u);
    if (st == CSM_ARG_OK) {
        st = csm_arg__buf_append(&buffer, header, (size_t)header_len);
    }
    if (st == CSM_ARG_OK) {
        st = csm_arg__buf_append(&buffer, body.data, body.len);
    }
    if (st == CSM_ARG_OK) {
        st = csm_arg__str_out(argument, buffer.data, buffer.len);
    }
    csm_arg__buf_free(&buffer);
    csm_arg_str_free(&body);
    return st;
}

csm_arg_status_t csm_arg_convert_argument_to_error(csm_arg_str_view_t argument,
                                                   csm_arg_error_t *error)
{
    csm_arg_str_view_t trimmed;
    csm_arg_str_t marker;
    csm_arg_str_view_t body;
    csm_arg_str_view_t source_view;
    csm_arg_str_t reverted;
    csm_arg_str_view_t source;
    csm_arg_str_view_t description;
    csm_arg_status_t st;
    int parsed_status = 0;
    int32_t parsed_code = 0;
    int is_safe_marker;
    int is_err_marker;
    csm_arg_str_view_t marker_view;

    if (error == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "错误输出为空指针");
    }
    error->status = 0;
    error->code = 0;
    error->source.data = NULL;
    error->source.len = 0;
    if (argument.data == NULL && argument.len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串视图无效");
    }

    trimmed = csm_arg__trim(argument);
    if (trimmed.len == 0) {
        return csm_arg__str_out(&error->source, NULL, 0);
    }

    marker.data = NULL;
    marker.len = 0;
    body.data = NULL;
    body.len = 0;
    st = csm_arg_split_argument_type(argument, &marker, &body);
    if (st != CSM_ARG_OK) {
        return st;
    }
    marker_view = csm_arg_str_view_of(marker.data, marker.len);
    is_safe_marker = csm_arg__view_iequal(marker_view, csm_arg_str_view_cstr(CSM_ARG_SAFESTR));
    if (is_safe_marker) {
        csm_arg_str_free(&marker);
        reverted.data = NULL;
        reverted.len = 0;
        st = csm_arg_revert_arguments_safe_string(argument, 1, &reverted);
        if (st != CSM_ARG_OK) {
            return st;
        }
        {
            csm_arg_str_view_t kept = csm_arg__trim_right(
                csm_arg_str_view_of(reverted.data, reverted.len));
            reverted.data[kept.len] = '\0';
            reverted.len = kept.len;
            error->source = reverted;
        }
        error->status = 1;
        error->code = 0;
        return CSM_ARG_OK;
    }
    is_err_marker = csm_arg__view_iequal(marker_view, csm_arg_str_view_cstr(CSM_ARG_ERRSTR));
    source_view = is_err_marker ? body : argument;
    csm_arg_str_free(&marker);

    reverted.data = NULL;
    reverted.len = 0;
    st = csm_arg_revert_arguments_safe_string(source_view, 1, &reverted);
    if (st != CSM_ARG_OK) {
        return st;
    }
    source = csm_arg__trim(csm_arg_str_view_of(reverted.data, reverted.len));
    description.data = NULL;
    description.len = 0;
    if (parse_error_header(source, &parsed_status, &parsed_code, &description)) {
        csm_arg_str_view_t desc_trimmed = csm_arg__trim(description);
        st = csm_arg__str_out(&error->source, desc_trimmed.data, desc_trimmed.len);
        if (st == CSM_ARG_OK) {
            error->status = parsed_status;
            error->code = parsed_code;
        }
    } else {
        st = csm_arg__str_out(&error->source, source.data, source.len);
        if (st == CSM_ARG_OK) {
            error->status = 1;
            error->code = 0;
        }
    }
    csm_arg_str_free(&reverted);
    return st;
}
