#include "internal.h"

typedef struct safe_str_keyword {
    const char *word;
    const char *escaped;
} safe_str_keyword_t;

/* Ordered from CSM - Keywords.vi; longer forms precede shorter ones. */
static const safe_str_keyword_t g_safestr_keywords[] = {
    {"->|", "%2D%3E%7C"},
    {"->", "%2D%3E"},
    {"-@", "%2D%40"},
    {"-&", "%2D%26"},
    {"<-", "%3C%2D"},
    {"\r", "%0D"},
    {"\n", "%0A"},
    {"\t", "%09"},
    {"//", "%2F%2F"},
    {">>>>", "%3E%3E%3E%3E"},
    {">>>", "%3E%3E%3E"},
    {">>", "%3E%3E"},
    {";", "%3B"},
    {",", "%2C"},
};

#define SAFESTR_KEYWORD_COUNT (sizeof(g_safestr_keywords) / sizeof(g_safestr_keywords[0]))
#define SAFESTR_PERCENT_ESCAPE "%25"

static int find_bytes(const uint8_t *data, size_t len, size_t start, const uint8_t *needle,
                      size_t needle_len, size_t *match_pos)
{
    size_t index;

    if (needle_len == 0) {
        *match_pos = start;
        return 1;
    }
    if (start > len || needle_len > len - start) {
        return 0;
    }
    for (index = start; index <= len - needle_len; ++index) {
        if (memcmp(data + index, needle, needle_len) == 0) {
            *match_pos = index;
            return 1;
        }
    }
    return 0;
}

/* Replace every non-overlapping occurrence of `needle` with `replacement`.
 * Returns replaced = 0 and no allocation when nothing matched. */
static csm_arg_status_t replace_all_bytes(csm_arg_str_view_t text, csm_arg_str_view_t needle,
                                          csm_arg_str_view_t replacement, uint8_t **out_data,
                                          size_t *out_len, int *replaced)
{
    csm_arg_buf_t buffer;
    size_t pos = 0;
    size_t match_pos = 0;
    csm_arg_status_t status;

    *out_data = NULL;
    *out_len = 0;
    *replaced = 0;
    if (needle.len == 0 || needle.len > text.len) {
        return CSM_ARG_OK;
    }
    if (!find_bytes((const uint8_t *)text.data, text.len, 0, (const uint8_t *)needle.data,
                    needle.len, &match_pos)) {
        return CSM_ARG_OK;
    }
    csm_arg__buf_init(&buffer);
    while (find_bytes((const uint8_t *)text.data, text.len, pos, (const uint8_t *)needle.data,
                      needle.len, &match_pos)) {
        status = csm_arg__buf_append(&buffer, text.data + pos, match_pos - pos);
        if (status != CSM_ARG_OK) {
            csm_arg__buf_free(&buffer);
            return status;
        }
        status = csm_arg__buf_append(&buffer, replacement.data, replacement.len);
        if (status != CSM_ARG_OK) {
            csm_arg__buf_free(&buffer);
            return status;
        }
        pos = match_pos + needle.len;
    }
    status = csm_arg__buf_append(&buffer, text.data + pos, text.len - pos);
    if (status != CSM_ARG_OK) {
        csm_arg__buf_free(&buffer);
        return status;
    }
    *out_data = buffer.data;
    *out_len = buffer.len;
    *replaced = 1;
    return CSM_ARG_OK;
}

/* Run one table replacement against the current text, taking ownership of any
 * rebuilt buffer and releasing the previous owned buffer on success. */
static csm_arg_status_t replace_table_pass(csm_arg_str_view_t *current, uint8_t **owned,
                                           const char *from, const char *to, int *replaced)
{
    uint8_t *new_data = NULL;
    size_t new_len = 0;
    csm_arg_status_t status;

    status = replace_all_bytes(*current, csm_arg_str_view_cstr(from), csm_arg_str_view_cstr(to),
                               &new_data, &new_len, replaced);
    if (status != CSM_ARG_OK) {
        return status;
    }
    if (*replaced) {
        free(*owned);
        *owned = new_data;
        current->data = (const char *)new_data;
        current->len = new_len;
    }
    return CSM_ARG_OK;
}

static csm_arg_status_t assemble_text(csm_arg_str_t *out, csm_arg_str_view_t prefix,
                                      csm_arg_str_view_t body)
{
    char *result;
    size_t total;

    if (prefix.len >= SIZE_MAX || body.len > SIZE_MAX - prefix.len - 1u) {
        return csm_arg__fail(CSM_ARG_ERROR_NO_MEMORY, "内存不足");
    }
    total = prefix.len + body.len;
    result = (char *)csm_arg__malloc(total + 1u);
    if (result == NULL) {
        return CSM_ARG_ERROR_NO_MEMORY;
    }
    if (prefix.len != 0) {
        memcpy(result, prefix.data, prefix.len);
    }
    if (body.len != 0) {
        memcpy(result + prefix.len, body.data, body.len);
    }
    result[total] = '\0';
    out->data = result;
    out->len = total;
    return CSM_ARG_OK;
}

csm_arg_status_t csm_arg_make_string_arguments_safe(csm_arg_str_view_t argument_string,
                                                    int ignore_argument_type,
                                                    csm_arg_str_t *safe_argument_string)
{
    csm_arg_str_view_t current;
    uint8_t *owned = NULL;
    int replaced = 0;
    int escaped_keyword = 0;
    size_t index;
    csm_arg_status_t status;

    if (safe_argument_string == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串输出为空指针");
    }
    safe_argument_string->data = NULL;
    safe_argument_string->len = 0;
    if (argument_string.data == NULL && argument_string.len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串视图无效");
    }

    current = argument_string;
    status = replace_table_pass(&current, &owned, "%", SAFESTR_PERCENT_ESCAPE, &replaced);
    if (status != CSM_ARG_OK) {
        free(owned);
        return status;
    }
    for (index = 0; index < SAFESTR_KEYWORD_COUNT; ++index) {
        status = replace_table_pass(&current, &owned, g_safestr_keywords[index].word,
                                    g_safestr_keywords[index].escaped, &replaced);
        if (status != CSM_ARG_OK) {
            free(owned);
            return status;
        }
        if (replaced) {
            escaped_keyword = 1;
        }
    }
    if (escaped_keyword && ignore_argument_type == 0) {
        status = assemble_text(safe_argument_string, csm_arg_str_view_cstr("<SafeStr>"), current);
    } else {
        status = csm_arg__str_out(safe_argument_string, current.data, current.len);
    }
    free(owned);
    return status;
}

csm_arg_status_t csm_arg_revert_arguments_safe_string(csm_arg_str_view_t safe_argument_string,
                                                      int force_convert,
                                                      csm_arg_str_t *origin_argument_string)
{
    csm_arg_str_t marker;
    csm_arg_str_view_t body;
    csm_arg_str_view_t current;
    uint8_t *owned = NULL;
    int replaced = 0;
    int marker_is_safestr;
    size_t index;
    csm_arg_status_t status;

    if (origin_argument_string == NULL) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串输出为空指针");
    }
    origin_argument_string->data = NULL;
    origin_argument_string->len = 0;
    if (safe_argument_string.data == NULL && safe_argument_string.len != 0) {
        return csm_arg__fail(CSM_ARG_ERROR_INVALID_ARGUMENT, "字符串视图无效");
    }

    marker.data = NULL;
    marker.len = 0;
    body.data = NULL;
    body.len = 0;
    status = csm_arg_split_argument_type(safe_argument_string, &marker, &body);
    if (status != CSM_ARG_OK) {
        return status;
    }
    marker_is_safestr = csm_arg__view_iequal(csm_arg_str_view_of(marker.data, marker.len),
                                             csm_arg_str_view_cstr(CSM_ARG_SAFESTR));
    if (!marker_is_safestr && force_convert == 0) {
        csm_arg_str_free(&marker);
        return csm_arg__str_out(origin_argument_string, safe_argument_string.data,
                                safe_argument_string.len);
    }
    current = marker_is_safestr ? body : safe_argument_string;
    csm_arg_str_free(&marker);

    for (index = 0; index < SAFESTR_KEYWORD_COUNT; ++index) {
        status = replace_table_pass(&current, &owned, g_safestr_keywords[index].escaped,
                                    g_safestr_keywords[index].word, &replaced);
        if (status != CSM_ARG_OK) {
            free(owned);
            return status;
        }
    }
    status = replace_table_pass(&current, &owned, SAFESTR_PERCENT_ESCAPE, "%", &replaced);
    if (status != CSM_ARG_OK) {
        free(owned);
        return status;
    }
    status = csm_arg__str_out(origin_argument_string, current.data, current.len);
    free(owned);
    return status;
}
