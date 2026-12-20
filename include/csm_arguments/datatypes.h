#ifndef CSM_ARGUMENTS_DATATYPES_H
#define CSM_ARGUMENTS_DATATYPES_H

#include "base.h"

#ifdef __cplusplus
extern "C" {
#endif

/* LabVIEW timestamp: seconds since 1904-01-01T00:00:00Z and a fractional part
 * in units of 2^-64 seconds. */
typedef struct csm_arg_timestamp {
    int64_t seconds;
    uint64_t fraction;
} csm_arg_timestamp_t;

/* LabVIEW error cluster {status: Boolean, code: I32, source: String}. */
typedef struct csm_arg_error {
    int status;
    int32_t code;
    csm_arg_str_t source;
} csm_arg_error_t;

CSM_ARGUMENTS_API void csm_arg_error_free(csm_arg_error_t *error);

#ifdef __cplusplus
}
#endif

#endif /* CSM_ARGUMENTS_DATATYPES_H */
