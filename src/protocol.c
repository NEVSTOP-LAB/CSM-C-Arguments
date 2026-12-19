#include "internal.h"

/* Match the leading `<...>` marker: the input must start with '<', the next
 * '<' before any '>' cancels the marker, and a missing '>' means no marker. */
static int find_marker(const char *data, size_t len, size_t *marker_len, size_t *body_offset)
{
    size_t index;

    if (len == 0 || data == NULL || data[0] != '<') {
        return 0;
    }
    for (index = 1u; index < len; ++index) {
        if (data[index] == '<') {
            return 0;
        }
        if (data[index] == '>') {
            *marker_len = index - 1u;
            *body_offset = index + 1u;
            return 1;
        }
    }
    return 0;
}

csm_arg_status_t csm_arg_split_argument_type(csm_arg_str_view_t arguments,
                                             csm_arg_str_t *argument_type,
                                             csm_arg_str_view_t *body)
{
    size_t marker_len = 0;
    size_t body_offset = 0;
    csm_arg_status_t status;

    if (body != NULL) {
        body->data = NULL;
        body->len = 0;
    }
    if (argument_type == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "类型标记输出为空指针");
    }
    argument_type->data = NULL;
    argument_type->len = 0;
    if (body == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "参数内容输出为空指针");
    }
    if (arguments.data == NULL && arguments.len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串视图无效");
    }
    if (find_marker(arguments.data, arguments.len, &marker_len, &body_offset)) {
        status = csm_arg__str_out(argument_type, arguments.data + 1u, marker_len);
        if (status != CSM_ARG_OK) {
            return status;
        }
        body->data = arguments.data + body_offset;
        body->len = arguments.len - body_offset;
        return CSM_ARG_OK;
    }
    status = csm_arg__str_out(argument_type, NULL, 0);
    if (status != CSM_ARG_OK) {
        return status;
    }
    body->data = arguments.data;
    body->len = arguments.len;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg_argument_type(csm_arg_str_view_t arguments,
                                       csm_arg_str_t *argument_type)
{
    csm_arg_str_view_t body;

    body.data = NULL;
    body.len = 0;
    return csm_arg_split_argument_type(arguments, argument_type, &body);
}
