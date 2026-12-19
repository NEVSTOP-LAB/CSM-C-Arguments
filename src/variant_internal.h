#ifndef CSM_ARGUMENTS_VARIANT_INTERNAL_H
#define CSM_ARGUMENTS_VARIANT_INTERNAL_H

#include "core_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 完整 variant blob 的固定头 */
#define CSM_ARG_VARIANT_COOKIE 0x26008000u

/* ---- 类型码分类 ---- */

int csm_arg__is_numeric_family(uint8_t type_code);
int csm_arg__is_string_like(uint8_t type_code);
int csm_arg__is_enum_type_code(uint8_t type_code);
/* 返回 FIXED_DATA_SIZE[type_code]；不在表内返回 -1。 */
int csm_arg__fixed_data_size(uint8_t type_code);
/* Python bounds.min_data_size；簇字段求和饱和到 SIZE_MAX。 */
size_t csm_arg__min_data_size(const csm_arg_type_t *type);

/* ---- 大端读写 ---- */

static inline uint16_t csm_arg__get_u16(const uint8_t *data)
{
    return (uint16_t)(((uint16_t)data[0] << 8) | (uint16_t)data[1]);
}

static inline uint32_t csm_arg__get_u32(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) | ((uint32_t)data[2] << 8) |
           (uint32_t)data[3];
}

static inline int32_t csm_arg__get_i32(const uint8_t *data)
{
    return (int32_t)csm_arg__get_u32(data);
}

static inline uint64_t csm_arg__get_u64(const uint8_t *data)
{
    uint64_t value = 0;
    int index;
    for (index = 0; index < 8; ++index) {
        value = (value << 8) | (uint64_t)data[index];
    }
    return value;
}

static inline int64_t csm_arg__get_i64(const uint8_t *data)
{
    return (int64_t)csm_arg__get_u64(data);
}

static inline double csm_arg__get_f64(const uint8_t *data)
{
    uint64_t bits = csm_arg__get_u64(data);
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static inline float csm_arg__get_f32(const uint8_t *data)
{
    uint32_t bits = csm_arg__get_u32(data);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static inline csm_arg_status_t csm_arg__buf_append_f64(csm_arg_buf_t *buf, double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return csm_arg__buf_append_u64(buf, bits);
}

static inline csm_arg_status_t csm_arg__buf_append_f32(csm_arg_buf_t *buf, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return csm_arg__buf_append_u32(buf, bits);
}

/* ---- 边界检查（Python bounds） ---- */

csm_arg_status_t csm_arg__check_depth(unsigned depth);
csm_arg_status_t csm_arg__check_available(size_t size, size_t offset, uint64_t length,
                                          const char *what);
csm_arg_status_t csm_arg__check_count(uint64_t count, size_t unit, int64_t remaining,
                                      const char *what);
csm_arg_status_t csm_arg__check_text_length(int64_t length, int64_t remaining, const char *what);

/* ---- TD 编解码（Python typedef） ---- */

csm_arg_status_t csm_arg__build_td_at(const csm_arg_type_t *type, int record,
                                      const uint16_t *child_indices, size_t child_count,
                                      csm_arg_buf_t *out, unsigned depth);
csm_arg_status_t csm_arg__build_record_table(const csm_arg_type_t *type, csm_arg_buf_t *records,
                                             uint16_t *root_index, size_t *count);
/* children 为 NULL 时忽略子记录索引；非 NULL 时 *children 由调用方 free。 */
csm_arg_status_t csm_arg__parse_td_at(const uint8_t *data, size_t size, size_t offset, int record,
                                      unsigned depth, csm_arg_type_t **type,
                                      size_t *next_offset, uint16_t **children,
                                      size_t *child_count);
csm_arg_status_t csm_arg__parse_record_table(const uint8_t *data, size_t size, size_t offset,
                                             uint32_t count, csm_arg_type_t **root,
                                             size_t *next_offset);

/* ---- 数据区编解码（Python data） ---- */

csm_arg_status_t csm_arg__encode_data_at(const csm_arg_type_t *type, const csm_arg_value_t *value,
                                         unsigned depth, csm_arg_buf_t *out);
csm_arg_status_t csm_arg__decode_data_at(const csm_arg_type_t *type, const uint8_t *data,
                                         size_t size, size_t offset, unsigned depth,
                                         csm_arg_value_t **value, size_t *next_offset);
csm_arg_status_t csm_arg__data_end(const csm_arg_type_t *type, const uint8_t *data, size_t size,
                                   size_t offset, unsigned depth, size_t *end);

/* ---- 完整 blob（Python blob） ---- */

typedef struct csm_arg_blob_parts {
    csm_arg_type_t *type; /* owned */
    size_t data_offset;
    size_t data_len;
    size_t size; /* blob 总字节数（不含尾部多余字节） */
    csm_arg_parsed_attribute_t *attributes; /* owned 数组，视图别名输入 */
    size_t attribute_count;
} csm_arg_blob_parts_t;

csm_arg_status_t csm_arg__parse_blob_parts(const uint8_t *data, size_t size, size_t offset,
                                           csm_arg_blob_parts_t *parts);
void csm_arg__blob_parts_free(csm_arg_blob_parts_t *parts);
csm_arg_status_t csm_arg__parse_attributes(const uint8_t *data, size_t size, size_t offset,
                                           unsigned depth,
                                           csm_arg_parsed_attribute_t **attributes,
                                           size_t *attribute_count, size_t *next_offset);
csm_arg_status_t csm_arg__blob_size_at(const uint8_t *data, size_t size, size_t offset,
                                       unsigned depth, size_t *out_size);
csm_arg_status_t csm_arg__decode_blob_at(const uint8_t *data, size_t size, size_t offset,
                                         unsigned depth, csm_arg_value_t **value,
                                         csm_arg_type_t **type,
                                         csm_arg_decoded_attribute_t **attributes,
                                         size_t *attribute_count);

#ifdef __cplusplus
}
#endif

#endif /* CSM_ARGUMENTS_VARIANT_INTERNAL_H */
