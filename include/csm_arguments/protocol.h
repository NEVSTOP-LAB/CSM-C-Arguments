#ifndef CSM_ARGUMENTS_PROTOCOL_H
#define CSM_ARGUMENTS_PROTOCOL_H

#include "base.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CSM_ARG_SAFESTR "SafeStr"
#define CSM_ARG_ERRSTR "ErrStr"
#define CSM_ARG_HEXSTR "HEXSTR"
#define CSM_ARG_MASSDATA "MassData"

/* Extract the leading <...> type marker, preserving its case.
 * Returns an owned empty string when there is no marker or the marker is <>. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_argument_type(csm_arg_str_view_t arguments,
                                                         csm_arg_str_t *argument_type);

/* Split the leading <...> type marker from the body. The body view aliases the
 * input buffer. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_split_argument_type(csm_arg_str_view_t arguments,
                                                               csm_arg_str_t *argument_type,
                                                               csm_arg_str_view_t *body);

#ifdef __cplusplus
}
#endif

#endif /* CSM_ARGUMENTS_PROTOCOL_H */
