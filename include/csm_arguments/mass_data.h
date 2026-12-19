#ifndef CSM_ARGUMENTS_MASS_DATA_H
#define CSM_ARGUMENTS_MASS_DATA_H

#include "base.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CSM_ARG_MASSDATA_DEFAULT_CACHE_SIZE ((size_t)50000000u)
#define CSM_ARG_MASSDATA_MAX_CACHE_SIZE ((size_t)1073741824u)
#define CSM_ARG_MASSDATA_MAX_ARGUMENT_LEN 256u
#define CSM_ARG_MASSDATA_MAX_DATATYPE_LEN 128u

typedef struct csm_arg_massdata_operation {
    int32_t start;
    int32_t size;
    int32_t total;
} csm_arg_massdata_operation_t;

/* CSM - Convert MassData to Argument.vim */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_convert_massdata_to_argument(
    const void *data, size_t size, csm_arg_str_t *argument);

/* CSM - Convert MassData to Argument With DataType.vim */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_convert_massdata_to_argument_with_datatype(
    const void *data, size_t size, csm_arg_str_view_t data_type, csm_arg_str_t *argument);

/* CSM - Convert Argument to MassData.vim */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_convert_argument_to_massdata(
    csm_arg_str_view_t argument, csm_arg_bytes_t *data);

/* CSM - MassData Data Type String.vi */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_massdata_data_type_string(
    csm_arg_str_view_t argument, csm_arg_str_t *data_type);

/* CSM - Config MassData Parameter Cache Size.vi */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_config_massdata_parameter_cache_size(
    size_t size, int reset);

/* CSM - MassData Parameter Status.vi */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_massdata_parameter_status(
    csm_arg_massdata_operation_t *active_read, csm_arg_massdata_operation_t *active_write,
    size_t *cache_size);

#ifdef __cplusplus
}
#endif

#endif /* CSM_ARGUMENTS_MASS_DATA_H */
