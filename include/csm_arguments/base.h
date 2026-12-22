#ifndef CSM_ARGUMENTS_BASE_H
#define CSM_ARGUMENTS_BASE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#  if defined(CSM_ARGUMENTS_BUILD)
#    define CSM_ARGUMENTS_API __declspec(dllexport)
#  elif defined(CSM_ARGUMENTS_STATIC)
#    define CSM_ARGUMENTS_API
#  else
#    define CSM_ARGUMENTS_API __declspec(dllimport)
#  endif
#else
#  if defined(CSM_ARGUMENTS_BUILD)
#    define CSM_ARGUMENTS_API __attribute__((visibility("default")))
#  else
#    define CSM_ARGUMENTS_API
#  endif
#endif

#define CSM_ARGUMENTS_VERSION_MAJOR 0
#define CSM_ARGUMENTS_VERSION_MINOR 3
#define CSM_ARGUMENTS_VERSION_PATCH 0

/* Return codes. All data validation failures use CSM_ARG_ERROR_FORMAT. */
typedef enum csm_arg_status {
    CSM_ARG_OK = 0,
    CSM_ARG_ERROR_FORMAT = -1,
    CSM_ARG_ERROR_INVALID_ARGUMENT = -2,
    CSM_ARG_ERROR_NO_MEMORY = -3,
    CSM_ARG_ERROR_CORE = -4
} csm_arg_status_t;

CSM_ARGUMENTS_API const char *csm_arg_status_name(csm_arg_status_t status);

/* Returns the calling thread's most recent failure message. The returned
 * pointer is owned by the library and remains valid until the next failure
 * message is written on the same thread. */
CSM_ARGUMENTS_API const char *csm_arg_last_error(void);

/* 返回 NUL 结尾字符串的字节长度（不含 NUL），不做编码转换。
 * text == NULL 返回 0。不分配内存、不写 csm_arg_last_error()，可被多线程同时调用。 */
CSM_ARGUMENTS_API size_t csm_arg_strlen(const char *text);

/* 按字节把 NUL 结尾的 src 复制到 dst，最多写入 dst_size 字节（含结尾 NUL），不分配内存。
 * dst == NULL 或 dst_size == 0：不写任何字节，返回 CSM_ARG_ERROR_INVALID_ARGUMENT。
 * src == NULL：按空串处理；dst 有效且 dst_size > 0 时只写 dst[0] = '\0'，返回 CSM_ARG_OK。
 * src 长度 L 且 dst_size >= L + 1：写入 L + 1 字节（含 NUL），返回 CSM_ARG_OK，不清零多余缓冲区。
 * 0 < dst_size <= L：截断，写入 dst_size - 1 个字节并保证 dst[dst_size - 1] == '\0'，
 * 返回 CSM_ARG_ERROR_FORMAT，csm_arg_last_error() 给出原因。
 * dst == src 时跳过 memcpy，不执行自复制。 */
CSM_ARGUMENTS_API csm_arg_status_t csm_arg_strcpy(char *dst, size_t dst_size, const char *src);

/* Length-delimited byte strings. Inputs are views; outputs are owned and
 * NUL-terminated (the terminator is not counted in len). */
typedef struct csm_arg_str_view {
    const char *data;
    size_t len;
} csm_arg_str_view_t;

typedef struct csm_arg_str {
    char *data;
    size_t len;
} csm_arg_str_t;

typedef struct csm_arg_bytes_view {
    const uint8_t *data;
    size_t len;
} csm_arg_bytes_view_t;

typedef struct csm_arg_bytes {
    uint8_t *data;
    size_t len;
} csm_arg_bytes_t;

CSM_ARGUMENTS_API void csm_arg_str_free(csm_arg_str_t *str);
CSM_ARGUMENTS_API void csm_arg_bytes_free(csm_arg_bytes_t *bytes);

static inline csm_arg_str_view_t csm_arg_str_view_cstr(const char *text)
{
    csm_arg_str_view_t view;
    view.data = text;
    view.len = text ? strlen(text) : 0;
    return view;
}

static inline csm_arg_str_view_t csm_arg_str_view_of(const char *data, size_t len)
{
    csm_arg_str_view_t view;
    view.data = data;
    view.len = len;
    return view;
}

#ifdef __cplusplus
}
#endif

#endif /* CSM_ARGUMENTS_BASE_H */
