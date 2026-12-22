#ifndef CSM_ARGUMENTS_CORE_INTERNAL_H
#define CSM_ARGUMENTS_CORE_INTERNAL_H

#include "internal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 内部实现的类型与值结构。外部只能通过公共头访问；这些结构只被核心层和
 * variant 编解码文件使用。 */

/* 数组形状校验与 TD 构建的递归上限，防止手工构造的超深结构耗尽栈。
 * 超过上限按格式错误返回。 */
#define CSM_ARG_MAX_INTERNAL_NESTING 1024u

/* TD 记录中 flags 的“带名字”位 */
#define CSM_ARG_FLAG_HAS_NAME 0x40u

typedef struct csm_arg_type_field {
    char *name; /* 总是非空指针，可为空串 */
    size_t name_len;
    csm_arg_type_t *type;
} csm_arg_type_field_t;

struct csm_arg_type {
    uint8_t type_code;
    uint16_t sub_type;
    uint8_t has_name; /* 区分“无名字”与“空名字” */
    uint8_t has_typedef;
    uint32_t typedef_id0;
    uint32_t typedef_id1;
    char *typedef_name;
    size_t typedef_name_len;
    char *name;
    size_t name_len;
    uint16_t ndims;
    csm_arg_type_t *element;
    csm_arg_type_field_t *fields;
    size_t field_count;
    csm_arg_str_t *items;
    size_t item_count;
    uint32_t refcount;
};

typedef struct csm_arg_int_storage {
    int64_t i64;
    uint64_t u64;
    int is_unsigned;
} csm_arg_int_storage_t;

typedef struct csm_arg_array_storage {
    csm_arg_value_t **items;
    size_t count;
    size_t cap;
} csm_arg_array_storage_t;

typedef struct csm_arg_cluster_slot {
    char *name;
    size_t name_len;
    csm_arg_value_t *value;
} csm_arg_cluster_slot_t;

typedef struct csm_arg_cluster_storage {
    csm_arg_cluster_slot_t *fields;
    size_t count;
    size_t cap;
} csm_arg_cluster_storage_t;

struct csm_arg_value {
    csm_arg_value_kind_t kind;
    uint32_t refcount;
    union {
        int boolean;
        csm_arg_int_storage_t integer;
        double floating;
        struct {
            double real;
            double imaginary;
        } complex_value;
        struct {
            char *data;
            size_t len;
        } string;
        struct {
            uint8_t *data;
            size_t len;
        } bytes;
        csm_arg_array_storage_t array;
        csm_arg_cluster_storage_t cluster;
        csm_arg_timestamp_t timestamp;
        csm_arg_waveform_t waveform;
    } u;
};

/* ---- 类型的内部构造（返回状态，失败时已设置错误） ---- */

csm_arg_status_t csm_arg__type_new_simple(uint8_t type_code, uint16_t sub_type,
                                          csm_arg_type_t **out);
csm_arg_status_t csm_arg__type_new_numeric(uint8_t type_code, csm_arg_type_t **out);
csm_arg_status_t csm_arg__type_new_array(const csm_arg_type_t *element, uint16_t ndims,
                                         csm_arg_type_t **out);
csm_arg_status_t csm_arg__type_new_cluster(const csm_arg_field_t *fields, size_t count,
                                           csm_arg_type_t **out);
csm_arg_status_t csm_arg__type_new_enum(uint8_t type_code, const csm_arg_str_view_t *items,
                                        size_t count, csm_arg_type_t **out);
csm_arg_status_t csm_arg__type_new_waveform(const csm_arg_type_t *element,
                                            csm_arg_type_t **out);
csm_arg_status_t csm_arg__type_new_named(const csm_arg_type_t *type, csm_arg_str_view_t name,
                                         csm_arg_type_t **out);
csm_arg_status_t csm_arg__type_set_typedef(csm_arg_type_t *type, csm_arg_str_view_t name,
                                           uint32_t id0, uint32_t id1);
void csm_arg__type_move_typedef(csm_arg_type_t *dst, csm_arg_type_t *src);

/* ---- 值的内部构造（返回状态） ---- */

csm_arg_status_t csm_arg__value_new_null(csm_arg_value_t **out);
csm_arg_status_t csm_arg__value_new_bool(int value, csm_arg_value_t **out);
csm_arg_status_t csm_arg__value_new_int(int64_t value, csm_arg_value_t **out);
csm_arg_status_t csm_arg__value_new_uint(uint64_t value, csm_arg_value_t **out);
csm_arg_status_t csm_arg__value_new_float(double value, csm_arg_value_t **out);
csm_arg_status_t csm_arg__value_new_complex(double real, double imaginary,
                                            csm_arg_value_t **out);
csm_arg_status_t csm_arg__value_new_string(const char *data, size_t len,
                                           csm_arg_value_t **out);
csm_arg_status_t csm_arg__value_new_bytes(const uint8_t *data, size_t len,
                                          csm_arg_value_t **out);
csm_arg_status_t csm_arg__value_new_array(csm_arg_value_t **out);
csm_arg_status_t csm_arg__value_new_cluster(csm_arg_value_t **out);
csm_arg_status_t csm_arg__value_new_timestamp(int64_t seconds, uint64_t fraction,
                                              csm_arg_value_t **out);
csm_arg_status_t csm_arg__value_new_error(int status, int32_t code, csm_arg_str_view_t source,
                                          csm_arg_value_t **out);

/* samples_owned：成功时所有权转交给 waveform（NULL 表示新建空数组）；
 * 失败时调用方仍拥有它。 */
csm_arg_status_t csm_arg__value_new_waveform(
    const csm_arg_timestamp_t *t0, double dt, csm_arg_value_t *samples_owned, int error_status,
    int32_t error_code, csm_arg_str_view_t error_source, const uint8_t *attributes,
    size_t attributes_len, csm_arg_value_t **out);

csm_arg_status_t csm_arg__value_array_append_own(csm_arg_value_t *array,
                                                 csm_arg_value_t *item);
csm_arg_status_t csm_arg__value_cluster_append_own(csm_arg_value_t *cluster,
                                                   csm_arg_str_view_t field_name,
                                                   csm_arg_value_t *field_value);
csm_arg_status_t csm_arg__value_copy_at(const csm_arg_value_t *value,
                                        csm_arg_value_t **out);

#ifdef __cplusplus
}
#endif

#endif /* CSM_ARGUMENTS_CORE_INTERNAL_H */
