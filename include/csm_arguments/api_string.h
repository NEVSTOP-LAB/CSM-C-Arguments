#ifndef CSM_ARGUMENTS_API_STRING_H
#define CSM_ARGUMENTS_API_STRING_H

#include "base.h"
#include "value.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Data To API String Arguments.vi.
 * type == NULL infers the type from `data`. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_convert_data_to_api_string_arguments(
    const csm_arg_value_t *data, const csm_arg_type_t *type,
    csm_arg_str_t *argument_string);

/* Convert API String Arguments to Data(variant).vi.
 * type == NULL requires `prototype` and infers the type from it.
 * `prototype` may be NULL; empty text and missing elements take the prototype
 * value, or the type default when no prototype is given. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_convert_api_string_arguments_to_data(
    csm_arg_str_view_t string, const csm_arg_type_t *type,
    const csm_arg_value_t *prototype, csm_arg_value_t **data);

/* Timestamp to API String text with a LabVIEW format string.
 * `data` is a TIMESTAMP value or numeric seconds since 1904-01-01 UTC.
 * An empty `format_string` (len == 0) writes the default RFC3339 UTC text, the
 * same as csm_arg_convert_data_to_api_string_arguments(). Otherwise the time is
 * formatted in the process local time zone as `<text>(<format_string>)`. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_convert_timestamp_to_api_string_arguments(
    const csm_arg_value_t *data, csm_arg_str_view_t format_string,
    csm_arg_str_t *argument_string);

#define CSM_ARG_FLOAT_PRECISION_DEFAULT 6
#define CSM_ARG_FLOAT_PRECISION_MAX 32

/* DBL to API String text in engineering notation with `precision` mantissa
 * decimals (trailing zeros trimmed). Magnitudes outside the SI suffix range use
 * the shortest round-trip scientific text regardless of `precision`.
 * `precision` must be in [0, CSM_ARG_FLOAT_PRECISION_MAX];
 * CSM_ARG_FLOAT_PRECISION_DEFAULT gives the same text as
 * csm_arg_convert_data_to_api_string_arguments(). */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_convert_float_to_api_string_arguments(
    const csm_arg_value_t *data, int precision, csm_arg_str_t *argument_string);

#ifdef __cplusplus
}
#endif

#endif /* CSM_ARGUMENTS_API_STRING_H */
