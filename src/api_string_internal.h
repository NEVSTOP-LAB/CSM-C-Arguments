#ifndef CSM_ARGUMENTS_API_STRING_INTERNAL_H
#define CSM_ARGUMENTS_API_STRING_INTERNAL_H

#include "internal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Growable NUL-terminated text builder shared by the API String codecs. */
typedef struct api_sb {
    char *data;
    size_t len;
    size_t cap;
} api_sb_t;

void api_string__sb_init(api_sb_t *sb);
void api_string__sb_free(api_sb_t *sb);
csm_arg_status_t api_string__sb_append(api_sb_t *sb, const char *data, size_t len);
csm_arg_status_t api_string__sb_append_char(api_sb_t *sb, char ch);
csm_arg_status_t api_string__sb_append_cstr(api_sb_t *sb, const char *text);
csm_arg_status_t api_string__sb_append_view(api_sb_t *sb, csm_arg_str_view_t view);
csm_arg_status_t api_string__sb_take(api_sb_t *sb, csm_arg_str_t *out);

/* Shared type/value predicates. A NULL pointer and a value of kind NULL both
 * represent Python None. */
int api_string__value_is_none(const csm_arg_value_t *value);
int api_string__type_is_array(const csm_arg_type_t *type);
int api_string__type_is_cluster(const csm_arg_type_t *type);

/* Python datatypes.timestamp_of for a TIMESTAMP value or numeric seconds. */
csm_arg_status_t api_string__timestamp_from_value(const csm_arg_value_t *value,
                                                  csm_arg_timestamp_t *out);

/* Internal dispatch mirroring convert.data_to_api_string /
 * convert.api_string_to_data. `depth` guards recursive container types. */
csm_arg_status_t api_string__data_to_api_string(const csm_arg_value_t *data,
                                                const csm_arg_type_t *type, unsigned depth,
                                                csm_arg_str_t *out);
csm_arg_status_t api_string__api_string_to_data(csm_arg_str_view_t string,
                                                const csm_arg_type_t *type,
                                                const csm_arg_value_t *prototype, unsigned depth,
                                                csm_arg_value_t **out);

/* Timestamp encoding with an optional LabVIEW format string (NULL = RFC3339). */
csm_arg_status_t api_string__timestamp_encode_format(const csm_arg_value_t *data,
                                                     csm_arg_str_view_t format_string,
                                                     csm_arg_str_t *out);

/* Compound codecs implemented in api_string_compound.c. */
csm_arg_status_t api_string__array_encode(const csm_arg_value_t *data,
                                          const csm_arg_type_t *element_type, unsigned depth,
                                          csm_arg_str_t *out);
csm_arg_status_t api_string__array_decode(csm_arg_str_view_t string,
                                          const csm_arg_type_t *element_type,
                                          const csm_arg_value_t *prototype, unsigned depth,
                                          csm_arg_value_t **out);
csm_arg_status_t api_string__cluster_encode(const csm_arg_value_t *data,
                                            const csm_arg_type_t *cluster_type, unsigned depth,
                                            csm_arg_str_t *out);
csm_arg_status_t api_string__cluster_decode(csm_arg_str_view_t string,
                                            const csm_arg_type_t *cluster_type,
                                            const csm_arg_value_t *prototype, unsigned depth,
                                            csm_arg_value_t **out);
csm_arg_status_t api_string__waveform_encode(const csm_arg_value_t *data,
                                             const csm_arg_type_t *waveform_type, unsigned depth,
                                             csm_arg_str_t *out);
csm_arg_status_t api_string__waveform_decode(csm_arg_str_view_t string,
                                             const csm_arg_type_t *waveform_type,
                                             const csm_arg_value_t *prototype, unsigned depth,
                                             csm_arg_value_t **out);

#ifdef __cplusplus
}
#endif

#endif /* CSM_ARGUMENTS_API_STRING_INTERNAL_H */
