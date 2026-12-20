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

#ifdef __cplusplus
}
#endif

#endif /* CSM_ARGUMENTS_API_STRING_H */
