#ifndef CSM_ARGUMENTS_VALUE_H
#define CSM_ARGUMENTS_VALUE_H

#include "base.h"
#include "datatypes.h"

#ifdef __cplusplus
extern "C" {
#endif

/* LabVIEW type codes. */
#define CSM_ARG_TYPE_NULL 0x00
#define CSM_ARG_TYPE_I8 0x01
#define CSM_ARG_TYPE_I16 0x02
#define CSM_ARG_TYPE_I32 0x03
#define CSM_ARG_TYPE_I64 0x04
#define CSM_ARG_TYPE_U8 0x05
#define CSM_ARG_TYPE_U16 0x06
#define CSM_ARG_TYPE_U32 0x07
#define CSM_ARG_TYPE_U64 0x08
#define CSM_ARG_TYPE_SGL 0x09
#define CSM_ARG_TYPE_DBL 0x0A
#define CSM_ARG_TYPE_EXT 0x0B
#define CSM_ARG_TYPE_CSG 0x0C
#define CSM_ARG_TYPE_CDB 0x0D
#define CSM_ARG_TYPE_CXT 0x0E
#define CSM_ARG_TYPE_ENUM_U8 0x15
#define CSM_ARG_TYPE_ENUM_U16 0x16
#define CSM_ARG_TYPE_ENUM_U32 0x17
#define CSM_ARG_TYPE_ENUM_U64 0x18
#define CSM_ARG_TYPE_BOOLEAN 0x21
#define CSM_ARG_TYPE_STRING 0x30
#define CSM_ARG_TYPE_PATH 0x32
#define CSM_ARG_TYPE_PICTURE 0x33
#define CSM_ARG_TYPE_ARRAY 0x40
#define CSM_ARG_TYPE_CLUSTER 0x50
#define CSM_ARG_TYPE_VARIANT 0x53
#define CSM_ARG_TYPE_WAVEFORM 0x54
#define CSM_ARG_TYPE_REFNUM 0x70

#define CSM_ARG_SUBTYPE_WAVEFORM 0x0003
#define CSM_ARG_SUBTYPE_TIMESTAMP 0x0006

/* Empty variant blob (20 bytes): a Null variant without data or attributes. */
CSM_ARGUMENTS_API csm_arg_bytes_view_t csm_arg_empty_variant_blob(void);

typedef struct csm_arg_type csm_arg_type_t;
typedef struct csm_arg_value csm_arg_value_t;

typedef struct csm_arg_field {
    csm_arg_str_view_t name;
    const csm_arg_type_t *type;
} csm_arg_field_t;

/* ---- Type descriptors (immutable, reference counted) ---- */

CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_null(void);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_numeric(uint8_t type_code);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_boolean(void);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_string(void);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_path(void);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_picture(void);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_refnum(void);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_variant(void);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_timestamp(void);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_error_cluster(void);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_array(const csm_arg_type_t *element, uint16_t ndims);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_cluster(const csm_arg_field_t *fields,
                                                       size_t field_count);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_enum(uint8_t type_code,
                                                    const csm_arg_str_view_t *items,
                                                    size_t item_count);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_waveform(const csm_arg_type_t *element);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_named(const csm_arg_type_t *type,
                                                     csm_arg_str_view_t name);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_copy(const csm_arg_type_t *type);
CSM_ARGUMENTS_API csm_arg_type_t *csm_arg_type_retain(const csm_arg_type_t *type);
CSM_ARGUMENTS_API void csm_arg_type_release(csm_arg_type_t *type);

CSM_ARGUMENTS_API uint8_t csm_arg_type_code(const csm_arg_type_t *type);
CSM_ARGUMENTS_API uint16_t csm_arg_type_subtype(const csm_arg_type_t *type);
CSM_ARGUMENTS_API csm_arg_str_view_t csm_arg_type_name(const csm_arg_type_t *type);
CSM_ARGUMENTS_API const csm_arg_type_t *csm_arg_type_element(const csm_arg_type_t *type);
CSM_ARGUMENTS_API uint16_t csm_arg_type_ndims(const csm_arg_type_t *type);
CSM_ARGUMENTS_API size_t csm_arg_type_field_count(const csm_arg_type_t *type);
CSM_ARGUMENTS_API csm_arg_str_view_t csm_arg_type_field_name(const csm_arg_type_t *type,
                                                             size_t index);
CSM_ARGUMENTS_API const csm_arg_type_t *csm_arg_type_field_type(const csm_arg_type_t *type,
                                                                size_t index);
CSM_ARGUMENTS_API size_t csm_arg_type_enum_item_count(const csm_arg_type_t *type);
CSM_ARGUMENTS_API csm_arg_str_view_t csm_arg_type_enum_item(const csm_arg_type_t *type,
                                                            size_t index);
CSM_ARGUMENTS_API int csm_arg_type_equal(const csm_arg_type_t *left,
                                         const csm_arg_type_t *right);

/* Infer the type from a value (Python lv_variant.lvtype.infer). A NULL value is
 * None and infers Null. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_type_infer(const csm_arg_value_t *value,
                                                      csm_arg_type_t **type);

/* Validate the shape of an array value (Python checked_array_shape).
 * shape_out must hold at least ndims int64 entries; for ndims == 0 it may be
 * NULL and the shape is not reported. Returns CSM_ARG_ERROR_FORMAT for a
 * ragged value or a nesting depth that differs from ndims. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_checked_array_shape(const csm_arg_value_t *value,
                                                               uint16_t ndims,
                                                               int64_t *shape_out);

/* ---- Values (reference counted) ---- */

typedef enum csm_arg_value_kind {
    CSM_ARG_VALUE_NULL = 0,
    CSM_ARG_VALUE_BOOL,
    CSM_ARG_VALUE_INT, /* signed int64 or unsigned uint64; see is_unsigned */
    CSM_ARG_VALUE_FLOAT,
    CSM_ARG_VALUE_COMPLEX,
    CSM_ARG_VALUE_STRING,
    CSM_ARG_VALUE_BYTES,
    CSM_ARG_VALUE_ARRAY,
    CSM_ARG_VALUE_CLUSTER,
    CSM_ARG_VALUE_TIMESTAMP,
    CSM_ARG_VALUE_WAVEFORM
} csm_arg_value_kind_t;

typedef struct csm_arg_waveform {
    csm_arg_timestamp_t t0;
    double dt;
    csm_arg_value_t *samples; /* borrowed ARRAY value; owned by the waveform value */
    csm_arg_error_t error; /* source borrowed from the waveform value */
    csm_arg_bytes_t attributes; /* borrowed raw variant blob; owned by the waveform value */
} csm_arg_waveform_t;

CSM_ARGUMENTS_API csm_arg_value_t *csm_arg_value_null(void);
CSM_ARGUMENTS_API csm_arg_value_t *csm_arg_value_bool(int value);
CSM_ARGUMENTS_API csm_arg_value_t *csm_arg_value_int(int64_t value);
CSM_ARGUMENTS_API csm_arg_value_t *csm_arg_value_uint(uint64_t value);
CSM_ARGUMENTS_API csm_arg_value_t *csm_arg_value_float(double value);
CSM_ARGUMENTS_API csm_arg_value_t *csm_arg_value_complex(double real, double imaginary);
CSM_ARGUMENTS_API csm_arg_value_t *csm_arg_value_string(const char *data, size_t len);
CSM_ARGUMENTS_API csm_arg_value_t *csm_arg_value_bytes(const uint8_t *data, size_t len);
CSM_ARGUMENTS_API csm_arg_value_t *csm_arg_value_array(void);
CSM_ARGUMENTS_API csm_arg_value_t *csm_arg_value_cluster(void);
CSM_ARGUMENTS_API csm_arg_value_t *csm_arg_value_timestamp(int64_t seconds, uint64_t fraction);
CSM_ARGUMENTS_API csm_arg_value_t *csm_arg_value_error(int status, int32_t code,
                                                       csm_arg_str_view_t source);
CSM_ARGUMENTS_API csm_arg_value_t *csm_arg_value_waveform(
    const csm_arg_timestamp_t *t0, double dt, const csm_arg_value_t *samples,
    int error_status, int32_t error_code, csm_arg_str_view_t error_source,
    const uint8_t *attributes, size_t attributes_len);

/* Collections are mutable while being built. append retains item and copies
 * the optional field name. */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_value_array_append(csm_arg_value_t *array,
                                                              const csm_arg_value_t *item);
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_value_cluster_append(csm_arg_value_t *cluster,
                                                                csm_arg_str_view_t field_name,
                                                                const csm_arg_value_t *field_value);

CSM_ARGUMENTS_API csm_arg_value_t *csm_arg_value_copy(const csm_arg_value_t *value);
CSM_ARGUMENTS_API csm_arg_value_t *csm_arg_value_retain(const csm_arg_value_t *value);
CSM_ARGUMENTS_API void csm_arg_value_release(csm_arg_value_t *value);

CSM_ARGUMENTS_API csm_arg_value_kind_t csm_arg_value_kind(const csm_arg_value_t *value);
CSM_ARGUMENTS_API int csm_arg_value_bool_get(const csm_arg_value_t *value);
CSM_ARGUMENTS_API int csm_arg_value_is_unsigned(const csm_arg_value_t *value);
CSM_ARGUMENTS_API int64_t csm_arg_value_int64(const csm_arg_value_t *value);
CSM_ARGUMENTS_API uint64_t csm_arg_value_uint64(const csm_arg_value_t *value);
CSM_ARGUMENTS_API double csm_arg_value_double(const csm_arg_value_t *value);
CSM_ARGUMENTS_API void csm_arg_value_complex_parts(const csm_arg_value_t *value, double *real,
                                                   double *imaginary);
CSM_ARGUMENTS_API csm_arg_str_view_t csm_arg_value_string_get(const csm_arg_value_t *value);
CSM_ARGUMENTS_API csm_arg_bytes_view_t csm_arg_value_bytes_get(const csm_arg_value_t *value);
CSM_ARGUMENTS_API size_t csm_arg_value_array_count(const csm_arg_value_t *value);
CSM_ARGUMENTS_API const csm_arg_value_t *csm_arg_value_array_at(const csm_arg_value_t *value,
                                                                size_t index);
CSM_ARGUMENTS_API size_t csm_arg_value_cluster_count(const csm_arg_value_t *value);
CSM_ARGUMENTS_API csm_arg_str_view_t csm_arg_value_cluster_field_name(
    const csm_arg_value_t *value, size_t index);
CSM_ARGUMENTS_API const csm_arg_value_t *csm_arg_value_cluster_at(const csm_arg_value_t *value,
                                                                  size_t index);
CSM_ARGUMENTS_API const csm_arg_timestamp_t *csm_arg_value_timestamp_get(
    const csm_arg_value_t *value);
CSM_ARGUMENTS_API const csm_arg_waveform_t *csm_arg_value_waveform_get(
    const csm_arg_value_t *value);

#ifdef __cplusplus
}
#endif

#endif /* CSM_ARGUMENTS_VALUE_H */
