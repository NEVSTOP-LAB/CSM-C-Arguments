#ifndef CSM_ARGUMENTS_HEX_STR_H
#define CSM_ARGUMENTS_HEX_STR_H

#include "base.h"
#include "variant.h"
#include "value.h"

#ifdef __cplusplus
extern "C" {
#endif

/* CSM - Convert Data to HexStr.vi.
 * type == NULL infers the type from `variant`; attributes may be NULL. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_convert_data_to_hexstr(
    const csm_arg_value_t *variant, const csm_arg_type_t *type,
    const csm_arg_variant_attribute_view_t *attributes, size_t attribute_count,
    csm_arg_str_t *hex_string);

typedef struct csm_arg_hexstr_result {
    csm_arg_value_t *value; /* owned */
    csm_arg_type_t *type; /* owned; NULL unless with_type is nonzero */
    csm_arg_decoded_attribute_t *attributes; /* owned; NULL unless with_type is nonzero */
    size_t attribute_count;
} csm_arg_hexstr_result_t;

/* CSM - Convert HexStr to Data.vi. The <HEXSTR> marker may be omitted. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_convert_hexstr_to_data(
    csm_arg_str_view_t hex_string, int with_type, csm_arg_hexstr_result_t *result);
CSM_ARGUMENTS_API void csm_arg_hexstr_result_free(csm_arg_hexstr_result_t *result);

#ifdef __cplusplus
}
#endif

#endif /* CSM_ARGUMENTS_HEX_STR_H */
