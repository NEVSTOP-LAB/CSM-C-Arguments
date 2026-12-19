#ifndef CSM_ARGUMENTS_ERROR_STR_H
#define CSM_ARGUMENTS_ERROR_STR_H

#include "datatypes.h"

#ifdef __cplusplus
extern "C" {
#endif

/* CSM - Convert Error to Argument.vi.
 * code must fit in I32; code == 0 yields an empty argument. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_convert_error_to_argument(
    int status, int64_t code, csm_arg_str_view_t source, csm_arg_str_t *argument);

/* CSM - Convert Argument to Error.vi. Never fails on malformed text: unparsable
 * input becomes status = true, code = 0 and the text as source. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_convert_argument_to_error(
    csm_arg_str_view_t argument, csm_arg_error_t *error);

#ifdef __cplusplus
}
#endif

#endif /* CSM_ARGUMENTS_ERROR_STR_H */
