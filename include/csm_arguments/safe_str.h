#ifndef CSM_ARGUMENTS_SAFE_STR_H
#define CSM_ARGUMENTS_SAFE_STR_H

#include "base.h"

#ifdef __cplusplus
extern "C" {
#endif

/* CSM - Make String Arguments Safe.vi */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_make_string_arguments_safe(
    csm_arg_str_view_t argument_string, int ignore_argument_type,
    csm_arg_str_t *safe_argument_string);

/* CSM - Revert Arguments-Safe String.vi */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_revert_arguments_safe_string(
    csm_arg_str_view_t safe_argument_string, int force_convert,
    csm_arg_str_t *origin_argument_string);

#ifdef __cplusplus
}
#endif

#endif /* CSM_ARGUMENTS_SAFE_STR_H */
