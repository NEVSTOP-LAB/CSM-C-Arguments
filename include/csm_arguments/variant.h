#ifndef CSM_ARGUMENTS_VARIANT_H
#define CSM_ARGUMENTS_VARIANT_H

#include "base.h"
#include "value.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A named variant attribute. `blob` is a complete variant blob. */
typedef struct csm_arg_variant_attribute_view {
    csm_arg_str_view_t name;
    csm_arg_bytes_view_t blob;
} csm_arg_variant_attribute_view_t;

typedef struct csm_arg_parsed_attribute {
    csm_arg_str_view_t name; /* aliases the input buffer */
    csm_arg_bytes_view_t blob; /* aliases the input buffer */
} csm_arg_parsed_attribute_t;

typedef struct csm_arg_parsed_variant {
    csm_arg_type_t *type; /* owned */
    csm_arg_bytes_view_t data; /* aliases the input buffer */
    size_t data_offset;
    size_t size; /* total bytes of the blob */
    csm_arg_parsed_attribute_t *attributes; /* owned array, views alias input */
    size_t attribute_count;
} csm_arg_parsed_variant_t;

typedef struct csm_arg_decoded_attribute {
    csm_arg_str_t name; /* owned */
    csm_arg_value_t *value; /* owned */
    csm_arg_type_t *type; /* owned */
} csm_arg_decoded_attribute_t;

typedef struct csm_arg_str_list {
    csm_arg_str_t *items;
    size_t count;
} csm_arg_str_list_t;

/* Type descriptors (type strings / TD). */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_build_td(const csm_arg_type_t *type,
                                                    csm_arg_bytes_t *td_bytes);
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_parse_td(const uint8_t *data, size_t size,
                                                    size_t offset, csm_arg_type_t **type,
                                                    size_t *next_offset);

/* TD record tables: the post-order records stored in a variant blob between
 * the 8-byte header and the n_roots/links words. Children precede their parent
 * and the root is the last record (root_index == record_count - 1).
 * root_index may be NULL. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_build_record_table(const csm_arg_type_t *type,
                                                              csm_arg_bytes_t *records,
                                                              size_t *record_count,
                                                              size_t *root_index);
/* Parses `record_count` records from `offset` and links them into the root
 * type (owned by the caller). Every child index must refer to an earlier record.
 * next_offset may be NULL. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_parse_record_table(const uint8_t *data, size_t size,
                                                              size_t offset,
                                                              uint32_t record_count,
                                                              csm_arg_type_t **root,
                                                              size_t *next_offset);
/* One record of a record table. Arrays take exactly one child index (the element
 * record), clusters one per field; other types take none. `child_indices` may
 * be NULL when child_count is 0. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_build_record(const csm_arg_type_t *type,
                                                        const uint16_t *child_indices,
                                                        size_t child_count,
                                                        csm_arg_bytes_t *record);

/* Complete variant blobs. `type` may be NULL to infer it from `value`.
 * `attributes` may be NULL when attribute_count is 0. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_build_blob(
    const csm_arg_value_t *value, const csm_arg_type_t *type,
    const csm_arg_variant_attribute_view_t *attributes, size_t attribute_count,
    csm_arg_bytes_t *blob);
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_parse_blob(const uint8_t *data, size_t size,
                                                      size_t offset,
                                                      csm_arg_parsed_variant_t *parsed);
CSM_ARGUMENTS_API void csm_arg_parsed_variant_free(csm_arg_parsed_variant_t *parsed);
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_blob_size(const uint8_t *data, size_t size,
                                                     size_t offset, size_t *blob_size);
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_decode_blob(
    const uint8_t *data, size_t size, size_t offset, csm_arg_value_t **value,
    csm_arg_type_t **type, csm_arg_decoded_attribute_t **attributes,
    size_t *attribute_count);
CSM_ARGUMENTS_API void csm_arg_decoded_attributes_free(csm_arg_decoded_attribute_t *attributes,
                                                       size_t count);
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_split_blob(const uint8_t *data, size_t size,
                                                      size_t offset, csm_arg_type_t **type,
                                                      csm_arg_bytes_view_t *payload);

/* Data area codec. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_encode_data(const csm_arg_type_t *type,
                                                       const csm_arg_value_t *value,
                                                       csm_arg_bytes_t *data);
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_decode_data(const csm_arg_type_t *type,
                                                       const uint8_t *data, size_t size,
                                                       size_t offset, csm_arg_value_t **value,
                                                       size_t *next_offset);

/* Path text <-> LabVIEW path components. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_path_components(csm_arg_str_view_t text,
                                                           csm_arg_str_list_t *components);
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_components_to_path(
    const csm_arg_str_view_t *components, size_t count, csm_arg_str_t *text);
CSM_ARGUMENTS_API void csm_arg_str_list_free(csm_arg_str_list_t *list);

#ifdef __cplusplus
}
#endif

#endif /* CSM_ARGUMENTS_VARIANT_H */
