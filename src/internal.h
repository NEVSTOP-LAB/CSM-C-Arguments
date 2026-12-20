#ifndef CSM_ARGUMENTS_INTERNAL_H
#define CSM_ARGUMENTS_INTERNAL_H

#include "csm_arguments.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CSM_ARG_MAX_NESTING 64u
#define CSM_ARG_MAX_ATTRIBUTES 65536u
#define CSM_ARG_EMPTY_VARIANT_BYTES 20u

typedef struct csm_arg_buf {
    uint8_t *data;
    size_t len;
    size_t cap;
} csm_arg_buf_t;

void csm_arg__buf_init(csm_arg_buf_t *buf);
void csm_arg__buf_free(csm_arg_buf_t *buf);
csm_arg_status_t csm_arg__buf_reserve(csm_arg_buf_t *buf, size_t extra);
csm_arg_status_t csm_arg__buf_append(csm_arg_buf_t *buf, const void *data, size_t len);
csm_arg_status_t csm_arg__buf_append_byte(csm_arg_buf_t *buf, uint8_t value);
csm_arg_status_t csm_arg__buf_append_u16(csm_arg_buf_t *buf, uint16_t value);
csm_arg_status_t csm_arg__buf_append_u32(csm_arg_buf_t *buf, uint32_t value);
csm_arg_status_t csm_arg__buf_append_i32(csm_arg_buf_t *buf, int32_t value);
csm_arg_status_t csm_arg__buf_append_i64(csm_arg_buf_t *buf, int64_t value);
csm_arg_status_t csm_arg__buf_append_u64(csm_arg_buf_t *buf, uint64_t value);
csm_arg_status_t csm_arg__buf_append_str(csm_arg_buf_t *buf, csm_arg_str_view_t text);

void *csm_arg__malloc(size_t size);
void *csm_arg__calloc(size_t count, size_t size);
void *csm_arg__realloc(void *pointer, size_t size);
char *csm_arg__strdup_view(csm_arg_str_view_t text, size_t *len_out);
csm_arg_status_t csm_arg__str_out(csm_arg_str_t *out, const void *data, size_t len);
csm_arg_status_t csm_arg__bytes_out(csm_arg_bytes_t *out, const void *data, size_t len);

csm_arg_status_t csm_arg__fail(csm_arg_status_t status, const char *format, ...);
void csm_arg__set_message(const char *format, ...);

/* Atomic reference-count operations for immutable types and values. */
uint32_t csm_arg__refcount_inc(uint32_t *counter);
uint32_t csm_arg__refcount_dec(uint32_t *counter);

int csm_arg__ascii_lower(int ch);
int csm_arg__ascii_is_space(int ch);
csm_arg_str_view_t csm_arg__trim(csm_arg_str_view_t text);
csm_arg_str_view_t csm_arg__trim_left(csm_arg_str_view_t text);
csm_arg_str_view_t csm_arg__trim_right(csm_arg_str_view_t text);
int csm_arg__view_equal(csm_arg_str_view_t left, csm_arg_str_view_t right);
int csm_arg__view_equal_cstr(csm_arg_str_view_t left, const char *right);
int csm_arg__view_iequal(csm_arg_str_view_t left, csm_arg_str_view_t right);
int csm_arg__view_iequal_cstr(csm_arg_str_view_t left, const char *right);
int csm_arg__view_starts_with(csm_arg_str_view_t text, csm_arg_str_view_t prefix);
int csm_arg__view_icontains_cstr(csm_arg_str_view_t text, const char *needle);

/* Shared value helpers. They validate and report CSM_ARG_ERROR_FORMAT. */
int csm_arg__value_truthy(const csm_arg_value_t *value);
csm_arg_status_t csm_arg__value_to_i64(const csm_arg_value_t *value, int64_t *out);
csm_arg_status_t csm_arg__value_to_u64(const csm_arg_value_t *value, uint64_t *out);
csm_arg_status_t csm_arg__value_to_double(const csm_arg_value_t *value, int allow_bool,
                                          double *out);
csm_arg_status_t csm_arg__value_to_complex(const csm_arg_value_t *value, double *real,
                                           double *imaginary);

#ifdef __cplusplus
}
#endif

#endif /* CSM_ARGUMENTS_INTERNAL_H */
