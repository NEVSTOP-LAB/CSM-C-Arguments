# C 接口说明

公共入口头为 `#include <csm_arguments.h>`，它一次包含
`include/csm_arguments/` 下的 `base.h`、`datatypes.h`、`protocol.h`、`safe_str.h`、
`error_str.h`、`mass_data.h`、`value.h`、`variant.h`、`hex_str.h`、`api_string.h`。
接口以 C11 编写，全部声明带 `extern "C"`，符号通过 `CSM_ARGUMENTS_API` 导出：

- 构建动态库时定义 `CSM_ARGUMENTS_BUILD`，Windows 导出 `__declspec(dllexport)`，其他平台
  默认可见性；
- 使用方不定义 `CSM_ARGUMENTS_BUILD` 时，Windows 默认按 `__declspec(dllimport)` 导入；
  静态链接时定义 `CSM_ARGUMENTS_STATIC` 取消导入声明。
- 头文件用 `CSM_ARGUMENTS_VERSION_MAJOR`、`CSM_ARGUMENTS_VERSION_MINOR`、
  `CSM_ARGUMENTS_VERSION_PATCH` 宏给出接口版本。

本文只描述当前公共头与实现约定。函数名、结构体名与字段名均以 `include/csm_arguments/*.h`
为准；与 Python 参考实现的映射见文末。

## 错误处理与内存所有权

### 状态码与错误消息

所有可能因输入内容失败的操作返回 `csm_arg_status_t`；不返回状态的查询/释放函数按各自
契约工作。返回值总是一个状态码（`csm_arg_value_bool` 等工厂函数返回对象指针，失败返回
`NULL` 并写入错误消息）。

| 状态码 | 值 | 含义 |
| --- | --- | --- |
| `CSM_ARG_OK` | `0` | 成功 |
| `CSM_ARG_ERROR_FORMAT` | `-1` | 数据或格式校验失败，对应 Python 的 `ArgumentFormatError` |
| `CSM_ARG_ERROR_INVALID_ARGUMENT` | `-2` | 调用方式错误：必要的输出指针为 `NULL`、视图 `data == NULL && len != 0`、缺少必需参数等 |
| `CSM_ARG_ERROR_NO_MEMORY` | `-3` | 内存分配失败 |
| `CSM_ARG_ERROR_CORE` | `-4` | 底层核心调用失败（保留状态码；当前 MassData 包装把共享核心失败映射为 `CSM_ARG_ERROR_FORMAT` 并在消息中注明核心状态名） |

- `csm_arg_status_name(status)`：返回状态码的静态名称（`"OK"`、`"ERROR_FORMAT"`、
  `"ERROR_INVALID_ARGUMENT"`、`"ERROR_NO_MEMORY"`、`"ERROR_CORE"`，未知值为
  `"UNKNOWN"`），不需要释放。
- `csm_arg_last_error()`：返回本线程最近一次失败的可读消息（UTF-8 字节串，线程局部缓冲区
  内以 NUL 结尾，初始为空串）。返回的指针由库拥有，不要释放或修改；内容在下一次本线程
  写入错误消息前有效。成功调用不保证清空之前的消息，只在需要诊断时于失败后读取。
- 错误消息放在线程局部存储中，不同线程互不覆盖。
- 输出参数在验证开始时就写成安全的空值（字符串/字节/结果结构的指针置 `NULL`、长度置 0），
  因此失败后调用方仍可安全调用对应的 `*_free` 函数或释放已成功返回的对象。

### 视图、拥有对象与释放

字符串与字节串统一采用“指针 + 长度”模型，输入输出都不依赖 NUL 结尾，内容可以包含
内嵌 NUL：

| 类型 | 内存归属 | 释放方式 |
| --- | --- | --- |
| `csm_arg_str_view_t` | 借用输入缓冲区，不拥有内存 | 不释放；生命周期跟随提供数据的对象 |
| `csm_arg_bytes_view_t` | 借用输入缓冲区，不拥有内存 | 不释放；生命周期跟随提供数据的对象 |
| `csm_arg_str_t` | 拥有 `data`；分配时额外写入结尾 NUL，`len` 不计结尾 NUL | `csm_arg_str_free(&str)` |
| `csm_arg_bytes_t` | 拥有 `data` | `csm_arg_bytes_free(&bytes)` |
| `csm_arg_error_t` | 拥有 `source`（`csm_arg_str_t`） | `csm_arg_error_free(&error)` |
| `csm_arg_hexstr_result_t` | 拥有 `value`、`type`（非 `with_type` 时为 `NULL`）与 `attributes` | `csm_arg_hexstr_result_free(&result)` |
| `csm_arg_parsed_variant_t` | 拥有 `type` 与 `attributes` 数组；`data` 视图借用输入 | `csm_arg_parsed_variant_free(&parsed)` |
| `csm_arg_decoded_attribute_t[]` | 每个元素的 `name`、`value`、`type` 由调用方拥有 | `csm_arg_decoded_attributes_free(attrs, count)` |
| `csm_arg_str_list_t` | 拥有 `items` 数组与每个字符串 | `csm_arg_str_list_free(&list)` |
| `csm_arg_type_t *` | 不可变、原子引用计数 | `csm_arg_type_release(type)` |
| `csm_arg_value_t *` | 原子引用计数；`ARRAY` / `CLUSTER` 在构建阶段可变，追加操作会 retain 元素并复制字段名 | `csm_arg_value_release(value)` |

通用约定：

- 所有 `*_free` 与 `*_release` 接受 `NULL` 并安全返回；释放后会把结构体字段清空或把所有权
  交还，避免重复释放。
- 字符串/字节视图允许 `data == NULL` 且 `len == 0` 表示空串；`data == NULL` 且 `len != 0`
  返回 `CSM_ARG_ERROR_INVALID_ARGUMENT`。
- 类型与值的构造器会 retain 传入的子类型/子值（例如 `csm_arg_type_array()` retain 元素类型、
  `csm_arg_type_cluster()` retain 各字段类型、`csm_arg_value_array_append()` /
  `csm_arg_value_cluster_append()` retain 被追加的值、`csm_arg_value_waveform()` retain
  `samples` 值并复制 `error.source` 与 `attributes` 字节），调用方可在构造/追加后立即释放
  自己的临时引用。
- 访问器返回的指针与视图都是借用的，生命周期跟随所属对象；如果值/类型要脱离原作用域，
  用 `csm_arg_value_retain()` / `csm_arg_value_copy()` 或 `csm_arg_type_retain()` /
  `csm_arg_type_copy()` 取得自己的引用。
- `csm_arg_last_error()` 的消息不跨线程保存；跨线程调用时各自读取本线程消息。

### 线程安全

- 库内没有可变的进程级全局状态；编码、解码、格式化与查询函数可被多个线程同时调用，输出与临时缓冲都在调用方或线程局部。
- `csm_arg_last_error()` 的缓冲区是线程局部存储，每个线程只读写自己的消息；返回的指针在下一次本线程写入失败消息前有效，不能跨线程共享该指针。
- `csm_arg_type_t` 不可变；`csm_arg_value_t` 在构造完成（`ARRAY` / `CLUSTER` 的 `append` 结束）后只读。两者的引用计数使用原子操作，可跨线程共享同一类型/值并并发调用 `csm_arg_type_retain()` / `csm_arg_type_release()` 与 `csm_arg_value_retain()` / `csm_arg_value_release()`。
- `csm_arg_value_array_append()` 与 `csm_arg_value_cluster_append()` 修改集合本身，不是线程安全的：同一 `csm_arg_value_t` 的构建阶段由单线程独占，或由调用方自行同步；不要在追加期间并发读取或追加同一对象。
- MassData 的共享核心在内部加锁，`csm_arg_config_massdata_parameter_cache_size()`、`csm_arg_convert_massdata_to_argument*()`、`csm_arg_convert_argument_to_massdata()` 与 `csm_arg_massdata_parameter_status()` 可被多个线程并发调用。
- API String 的本地时间格式解析/输出使用 CRT 的 `localtime_s()` / `localtime_r()`、`gmtime_s()` / `gmtime_r()` 与 `mktime()`，库本身不读取或修改 `TZ`。修改 `TZ` 后按平台调用 `_tzset()` 或 `tzset()`，且不要在其他线程进行本地时间转换时并发修改 `TZ`。
- `tests/test_thread_safety.c` 覆盖 `csm_arg_last_error()` 的线程局部隔离、共享类型/值的并发引用计数与编解码、并发 API String 与本地时间转换。

## 类型与值模型

### 类型码

`value.h` 给出 LabVIEW 类型码宏，`csm_arg_type_code()` 返回该值：

| 宏 | 类型码 | 宏 | 类型码 |
| --- | --- | --- | --- |
| `CSM_ARG_TYPE_NULL` | `0x00` | `CSM_ARG_TYPE_ENUM_U8` | `0x15` |
| `CSM_ARG_TYPE_I8` | `0x01` | `CSM_ARG_TYPE_ENUM_U16` | `0x16` |
| `CSM_ARG_TYPE_I16` | `0x02` | `CSM_ARG_TYPE_ENUM_U32` | `0x17` |
| `CSM_ARG_TYPE_I32` | `0x03` | `CSM_ARG_TYPE_ENUM_U64` | `0x18` |
| `CSM_ARG_TYPE_I64` | `0x04` | `CSM_ARG_TYPE_BOOLEAN` | `0x21` |
| `CSM_ARG_TYPE_U8` | `0x05` | `CSM_ARG_TYPE_STRING` | `0x30` |
| `CSM_ARG_TYPE_U16` | `0x06` | `CSM_ARG_TYPE_PATH` | `0x32` |
| `CSM_ARG_TYPE_U32` | `0x07` | `CSM_ARG_TYPE_PICTURE` | `0x33` |
| `CSM_ARG_TYPE_U64` | `0x08` | `CSM_ARG_TYPE_ARRAY` | `0x40` |
| `CSM_ARG_TYPE_SGL` | `0x09` | `CSM_ARG_TYPE_CLUSTER` | `0x50` |
| `CSM_ARG_TYPE_DBL` | `0x0A` | `CSM_ARG_TYPE_VARIANT` | `0x53` |
| `CSM_ARG_TYPE_EXT` | `0x0B` | `CSM_ARG_TYPE_WAVEFORM` | `0x54` |
| `CSM_ARG_TYPE_CSG` | `0x0C` | `CSM_ARG_TYPE_REFNUM` | `0x70` |
| `CSM_ARG_TYPE_CDB` | `0x0D` | `CSM_ARG_SUBTYPE_WAVEFORM` | `0x0003` |
| `CSM_ARG_TYPE_CXT` | `0x0E` | `CSM_ARG_SUBTYPE_TIMESTAMP` | `0x0006` |

`EXT`（`0x0B`）、`CXT`（`0x0E`）与带物理单位的数值（`0x19..0x1E`）可被类型表识别，但
编码与解码都返回 `CSM_ARG_ERROR_FORMAT`；`0x37`（DAQ）同样不在支持范围。Refnum 与
`uint64` 枚举在本库内可编解码，但无法与 LabVIEW 2026 经 `HEXSTR` 互操作。

### 类型描述符

`csm_arg_type_t` 是不可变、引用计数的类型描述符。构造与解析函数返回调用方持有的引用，
用 `csm_arg_type_release()` 释放；访问器返回借用指针或借用视图。

- 标量类型：`csm_arg_type_null()`、`csm_arg_type_numeric(type_code)`、
  `csm_arg_type_boolean()`、`csm_arg_type_string()`、`csm_arg_type_path()`、
  `csm_arg_type_picture()`、`csm_arg_type_refnum()`、`csm_arg_type_variant()`、
  `csm_arg_type_timestamp()`、`csm_arg_type_error_cluster()`。
- 复合类型：`csm_arg_type_array(element, ndims)`（`ndims >= 1`，retain 元素类型）、
  `csm_arg_type_cluster(fields, field_count)`（复制字段名并 retain 每个字段类型）、
  `csm_arg_type_enum(type_code, items, item_count)`（`type_code` 为
  `CSM_ARG_TYPE_ENUM_U8`…`CSM_ARG_TYPE_ENUM_U64`，复制项名）、
  `csm_arg_type_waveform(element)`（元素类型为 `NULL` 时按 `DBL` 处理，retain 元素类型）。
- `csm_arg_type_named(type, name)`：返回带名字的副本（TD 的 name 块）；`name` 为空视图时
  与无名类型等价。`csm_arg_type_copy()` 返回同一不可变类型的另一个引用（等价于
  `csm_arg_type_retain()`，不复制结构）；`csm_arg_type_retain()` 增加引用计数并返回同一指针。
- 相等性：`csm_arg_type_equal()` 深比较类型码、子类型、名字、数组的维数与元素类型、
  簇的字段名与字段类型、枚举项等结构信息（返回 1 表示相等、0 表示不等）；名字计入比较，
  `csm_arg_type_named(t, "")` 与无名类型不相等（但 TD 编码上等价，空名按无名写出）。
  两侧都传 `NULL` 视为相等，仅一侧为 `NULL` 返回 0。
- 时间戳类型是 `0x54` + 子类型 `0x0006`，其内层簇为 4 个无名 `I32`；错误簇类型是字段为
  `status`（Boolean）、`code`（I32）、`source`（String）的普通簇，类型码为
  `CSM_ARG_TYPE_CLUSTER`，没有单独的错误簇类型码。波形类型是 `0x54` + 子类型 `0x0003`，
  内层簇为 `t0`（Timestamp）、`dt`（DBL）、`Y`（`Array{元素}`，默认 DBL）、`error`
  （错误簇）、`attributes`（Variant）。

### 值对象

`csm_arg_value_t` 是引用计数的值对象，`csm_arg_value_kind()` 返回
`csm_arg_value_kind_t` 之一：

| kind | 承载数据 | 构造/读取 |
| --- | --- | --- |
| `CSM_ARG_VALUE_NULL` | 无 | `csm_arg_value_null()` |
| `CSM_ARG_VALUE_BOOL` | `int`（0/非 0） | `csm_arg_value_bool()` / `csm_arg_value_bool_get()` |
| `CSM_ARG_VALUE_INT` | 有符号 `int64_t` 或无符号 `uint64_t` | `csm_arg_value_int()` / `csm_arg_value_uint()`；`csm_arg_value_is_unsigned()` 区分，`csm_arg_value_int64()` / `csm_arg_value_uint64()` 读取 |
| `CSM_ARG_VALUE_FLOAT` | `double` | `csm_arg_value_float()` / `csm_arg_value_double()` |
| `CSM_ARG_VALUE_COMPLEX` | 实部、虚部 `double` | `csm_arg_value_complex()` / `csm_arg_value_complex_parts()` |
| `CSM_ARG_VALUE_STRING` | 占有的字节串（UTF-8 文本，可含内嵌 NUL） | `csm_arg_value_string()` / `csm_arg_value_string_get()` 返回借用视图 |
| `CSM_ARG_VALUE_BYTES` | 占有的字节串（变体 blob、波形 attributes 等） | `csm_arg_value_bytes()` / `csm_arg_value_bytes_get()` 返回借用视图 |
| `CSM_ARG_VALUE_ARRAY` | 有序值列表 | `csm_arg_value_array()`、`csm_arg_value_array_append()`、`csm_arg_value_array_count()`、`csm_arg_value_array_at()` |
| `CSM_ARG_VALUE_CLUSTER` | 带可选字段名的有序值列表 | `csm_arg_value_cluster()`、`csm_arg_value_cluster_append()`、`csm_arg_value_cluster_count()`、`csm_arg_value_cluster_field_name()`、`csm_arg_value_cluster_at()` |
| `CSM_ARG_VALUE_TIMESTAMP` | `csm_arg_timestamp_t`（`seconds` 自 1904-01-01T00:00:00Z，`fraction` 单位 2^-64 秒） | `csm_arg_value_timestamp()` / `csm_arg_value_timestamp_get()` |
| `CSM_ARG_VALUE_WAVEFORM` | `csm_arg_waveform_t`：`t0`、`dt`、`samples`（借用 ARRAY）、`error`（`csm_arg_error_t`，`source` 借用自波形值）、`attributes`（借用原始 blob 字节） | `csm_arg_value_waveform()` / `csm_arg_value_waveform_get()` |

语义规则：

- 字符串值与字节值按长度保存，可包含任意字节，包括内嵌 NUL。
- 整数只有 64 位：有符号值用 `csm_arg_value_int()` 构造，无符号值用
  `csm_arg_value_uint()` 构造；`csm_arg_value_is_unsigned()` 只对无符号值返回 1。读取时
  按对应符号访问器读取（有符号调 `int64()`，无符号调 `uint64()`）；8/16/32 位类型的范围
  校验发生在编码阶段，而不是构造值对象时。
- `ARRAY` 与 `CLUSTER` 在构建阶段可追加；`csm_arg_value_array_append()` 与
  `csm_arg_value_cluster_append()` 会 retain 被追加的值；簇字段名会被复制到簇值内部，空
  字段名视图表示无名字段。构建完成后通过 `csm_arg_value_retain()` 共享，或
  `csm_arg_value_copy()` 深拷贝。
- 错误簇与时间戳是可编码的普通值：`csm_arg_value_error()` 构造字段名固定为
  `status`、`code`、`source` 的 `CSM_ARG_VALUE_CLUSTER`；读取错误字段时可用簇访问器或在
  ERRSTR 入口直接使用 `csm_arg_error_t`。
- 波形值内部持有一份 `samples` 数组、`error.source` 文本与 `attributes` 字节；访问器返回
  的 `const csm_arg_waveform_t *` 在波形值存活期间有效，其中 `samples`、`error.source`、
  `attributes` 都是借用视图，不要单独释放。

## 头文件与函数说明

以下按公共头顺序列出每个函数。`[Python]` 标注对应的参考实现函数，`[VI]` 标注对应的
LabVIEW VI；C 侧内存管理与类型/值模型没有 Python 对应项时标注为 C 侧约定。

### `include/csm_arguments/base.h`

基础类型：

```c
typedef struct csm_arg_str_view { const char *data; size_t len; } csm_arg_str_view_t;
typedef struct csm_arg_str { char *data; size_t len; } csm_arg_str_t;
typedef struct csm_arg_bytes_view { const uint8_t *data; size_t len; } csm_arg_bytes_view_t;
typedef struct csm_arg_bytes { uint8_t *data; size_t len; } csm_arg_bytes_t;
```

| 函数 | 参数、返回值与错误条件 | 对应 |
| --- | --- | --- |
| `const char *csm_arg_status_name(csm_arg_status_t status)` | 返回状态码的静态名称；未知值返回 `"UNKNOWN"`；不失败、不需释放 | C 侧约定 |
| `const char *csm_arg_last_error(void)` | 返回本线程最近一次失败消息的借用指针；内容为空串或 UTF-8 错误描述；不失败、不需释放 | C 侧约定 |
| `void csm_arg_str_free(csm_arg_str_t *str)` | 释放 `str->data` 并将字段清空；`str == NULL` 安全 | C 侧约定 |
| `void csm_arg_bytes_free(csm_arg_bytes_t *bytes)` | 释放 `bytes->data` 并将字段清空；`bytes == NULL` 安全 | C 侧约定 |
| `static inline csm_arg_str_view_t csm_arg_str_view_cstr(const char *text)` | 由 NUL 结尾字符串构造视图；`text == NULL` 时得到 `{NULL, 0}` | C 侧约定 |
| `static inline csm_arg_str_view_t csm_arg_str_view_of(const char *data, size_t len)` | 由指针与长度构造视图，不复制、不检查 NUL；调用方保证指针与长度有效 | C 侧约定 |

### `include/csm_arguments/protocol.h`

宏：`CSM_ARG_SAFESTR`（`"SafeStr"`）、`CSM_ARG_ERRSTR`（`"ErrStr"`）、
`CSM_ARG_HEXSTR`（`"HEXSTR"`）、`CSM_ARG_MASSDATA`（`"MassData"`）。

| 函数 | 参数、返回值与错误条件 | 对应 |
| --- | --- | --- |
| `csm_arg_status_t csm_arg_argument_type(csm_arg_str_view_t arguments, csm_arg_str_t *argument_type)` | 提取开头 `<...>` 内的类型标记，保留大小写；无标记或 `<>` 时输出空串（仍拥有非空指针，释放 `argument_type`）。`argument_type` 为 `NULL` 或视图非法返回 `INVALID_ARGUMENT`；分配失败返回 `NO_MEMORY` | Python `protocol.argument_type`；VI `CSM - Argument Type.vi` |
| `csm_arg_status_t csm_arg_split_argument_type(csm_arg_str_view_t arguments, csm_arg_str_t *argument_type, csm_arg_str_view_t *body)` | 同时返回拥有的类型标记与正文视图；正文 `body` 指向 `arguments` 缓冲区、不复制，无标记时正文为整段输入。标记规则：必须位于开头；`<` 与 `>` 之间出现 `<` 或缺少 `>` 视为无标记；`<>` 的标记为空串并跳过两个字节。输出指针为 `NULL` 或视图非法返回 `INVALID_ARGUMENT` | Python 内部 `protocol._split_argument_type`（`argument_type` 公开） |

### `include/csm_arguments/safe_str.h`

| 函数 | 参数、返回值与错误条件 | 对应 |
| --- | --- | --- |
| `csm_arg_status_t csm_arg_make_string_arguments_safe(csm_arg_str_view_t argument_string, int ignore_argument_type, csm_arg_str_t *safe_argument_string)` | 把 `%` 转义为 `%25`，按先长后短替换关键字，仅当发生关键字替换且 `ignore_argument_type == 0` 时加 `<SafeStr>` 前缀。输出拥有并由调用方释放。`safe_argument_string == NULL` 或输入视图非法返回 `INVALID_ARGUMENT`；分配失败返回 `NO_MEMORY` | Python `SafeStr.make_string_arguments_safe`；VI `CSM - Make String Arguments Safe.vi` |
| `csm_arg_status_t csm_arg_revert_arguments_safe_string(csm_arg_str_view_t safe_argument_string, int force_convert, csm_arg_str_t *origin_argument_string)` | 识别开头 `<SafeStr>` 标记（不区分大小写）：是则去掉一个标记并还原；否则 `force_convert == 0` 时原样复制返回，非 0 时对整段输入还原。只换回关键字表与 `%25`，不裁空白。输出指针为 `NULL` 或视图非法返回 `INVALID_ARGUMENT`；分配失败返回 `NO_MEMORY` | Python `SafeStr.revert_arguments_safe_string`；VI `CSM - Revert Arguments-Safe String.vi` |

### `include/csm_arguments/error_str.h`

| 函数 | 参数、返回值与错误条件 | 对应 |
| --- | --- | --- |
| `csm_arg_status_t csm_arg_convert_error_to_argument(int status, int64_t code, csm_arg_str_view_t source, csm_arg_str_t *argument)` | 编码为 `<ErrStr>[Error|Warning: code] escaped-source`；`status != 0` 为 `Error`，否则 `Warning`；描述按 SAFESTR 规则转义但不加 `<SafeStr>`；`code` 必须为 I32 范围内，否则返回 `FORMAT`；`code == 0` 时输出空串（不编码描述）；不裁描述空白。`argument == NULL` 或视图非法返回 `INVALID_ARGUMENT` | Python `ErrorStr.convert_error_to_argument`；VI `CSM - Convert Error to Argument.vi` |
| `csm_arg_status_t csm_arg_convert_argument_to_error(csm_arg_str_view_t argument, csm_arg_error_t *error)` | 解码为 `csm_arg_error_t`，任何文本内容都不会返回 `FORMAT`。空串或仅空白返回 `{0, 0, ""}`；开头 `<SafeStr>` 标记剥离后还原、只去尾部空白作为 `source`，`status=1`、`code=0`；`<ErrStr>` 标记剥离正文，无标记或未知标记保留整段；还原 SAFESTR（强制）并去两端空白后解析开头 `[Kind: code]` 头部，`Kind` 非 `Warning` 即 `status=1`，`code` 超出 I32 按边界饱和，描述去两端空白；头部不合法则 `status=1`、`code=0`、整段作为 `source`。`error == NULL` 或视图非法返回 `INVALID_ARGUMENT`；分配 `source` 失败返回 `NO_MEMORY` | Python `ErrorStr.convert_argument_to_error`；VI `CSM - Convert Argument to Error.vi` |

### `include/csm_arguments/hex_str.h`

```c
typedef struct csm_arg_hexstr_result {
    csm_arg_value_t *value;                /* owned */
    csm_arg_type_t *type;                  /* owned; NULL unless with_type is nonzero */
    csm_arg_decoded_attribute_t *attributes; /* owned; NULL unless with_type is nonzero */
    size_t attribute_count;
} csm_arg_hexstr_result_t;
```

| 函数 | 参数、返回值与错误条件 | 对应 |
| --- | --- | --- |
| `csm_arg_status_t csm_arg_convert_data_to_hexstr(const csm_arg_value_t *variant, const csm_arg_type_t *type, const csm_arg_variant_attribute_view_t *attributes, size_t attribute_count, csm_arg_str_t *hex_string)` | 把值（`type == NULL` 时按 `variant` 推导类型）与可选属性编码为 variant 完整 blob，再输出 `<HEXSTR>` 加大写十六进制串。`variant == NULL` 视作 Null 值（`type == NULL` 时推导为 Null 类型，与 `csm_arg_value_null()` 等价）；`attributes == NULL && attribute_count != 0` 返回 `INVALID_ARGUMENT`；类型/值/属性/blob 校验失败返回 `FORMAT`；分配失败返回 `NO_MEMORY` | Python `HexStr.convert_data_to_hexstr`；VI `CSM - Convert Data to HexStr.vi` |
| `csm_arg_status_t csm_arg_convert_hexstr_to_data(csm_arg_str_view_t hex_string, int with_type, csm_arg_hexstr_result_t *result)` | 解析 `<HEXSTR>` 十六进制串（标记可省略，允许 ASCII 空白分隔十六进制数字；非 `HEXSTR` 标记、空内容、非法十六进制或非法 variant blob 返回 `FORMAT`）。`with_type == 0` 时只填 `result->value`，`type`/`attributes` 为 `NULL`、`attribute_count` 为 0；非 0 时一并填出类型与属性。`result == NULL` 或视图非法返回 `INVALID_ARGUMENT` | Python `HexStr.convert_hexstr_to_data`；VI `CSM - Convert HexStr to Data.vi` |
| `void csm_arg_hexstr_result_free(csm_arg_hexstr_result_t *result)` | 释放 `value`、`type` 与 `attributes` 并清零；`result == NULL` 安全 | C 侧约定 |

### `include/csm_arguments/mass_data.h`

常量：`CSM_ARG_MASSDATA_DEFAULT_CACHE_SIZE`（`50000000`）、
`CSM_ARG_MASSDATA_MAX_CACHE_SIZE`（`1073741824`）、`CSM_ARG_MASSDATA_MAX_ARGUMENT_LEN`
（`256`）、`CSM_ARG_MASSDATA_MAX_DATATYPE_LEN`（`128`）。结构体：

```c
typedef struct csm_arg_massdata_operation {
    int32_t start;
    int32_t size;
    int32_t total;
} csm_arg_massdata_operation_t;
```

| 函数 | 参数、返回值与错误条件 | 对应 |
| --- | --- | --- |
| `csm_arg_status_t csm_arg_convert_massdata_to_argument(const void *data, size_t size, csm_arg_str_t *argument)` | 把 `size` 字节写入共享核心环形缓冲区，返回 `<MassData>Start:<N>;Size:<N>`。`data == NULL && size != 0` 返回 `INVALID_ARGUMENT`；`size` 超过当前缓存容量、参数总长（含结尾 NUL）达到 256 字节或共享核心失败返回 `FORMAT`；分配失败返回 `NO_MEMORY` | Python `MassData.convert_massdata_to_argument`；VI `CSM - Convert MassData to Argument.vim` |
| `csm_arg_status_t csm_arg_convert_massdata_to_argument_with_datatype(const void *data, size_t size, csm_arg_str_view_t data_type, csm_arg_str_t *argument)` | 同上，并在参数末尾追加 `;DataType:<data_type>`。`data_type` 不能包含 NUL，否则返回 `FORMAT`；允许 `;`、`<`、`>` 与任意非 NUL 字节；不按 `MAX_DATATYPE_LEN` 截断或拒绝 | Python `MassData.convert_massdata_to_argument_with_datatype`；VI `CSM - Convert MassData to Argument With DataType.vim` |
| `csm_arg_status_t csm_arg_convert_argument_to_massdata(csm_arg_str_view_t argument, csm_arg_bytes_t *data)` | 按引用参数读取扁平化字节并返回拥有的字节串。空参数返回空字节；输入中若含内嵌 NUL，按 C 字符串语义忽略首个 NUL 之后的内容；前缀/字段/数字不合法、引用范围超出当前缓存容量或共享核心失败返回 `FORMAT`。`data == NULL` 或视图非法返回 `INVALID_ARGUMENT` | Python `MassData.convert_argument_to_massdata`；VI `CSM - Convert Argument to MassData.vim` |
| `csm_arg_status_t csm_arg_massdata_data_type_string(csm_arg_str_view_t argument, csm_arg_str_t *data_type)` | 提取第一个 `DataType:` 之后、下一个 `;` 之前的文本；没有该字段返回空串；不校验参数是否完整合法。输出指针为 `NULL` 或视图非法返回 `INVALID_ARGUMENT`；分配失败返回 `NO_MEMORY` | Python `MassData.massdata_data_type_string`；VI `CSM - MassData Data Type String.vi` |
| `csm_arg_status_t csm_arg_config_massdata_parameter_cache_size(size_t size, int reset)` | 配置共享核心环形缓冲区容量。`size` 必须在 `[1, CSM_ARG_MASSDATA_MAX_CACHE_SIZE]`；`reset` 必须为 0 或 1；非法值或共享核心失败返回 `FORMAT`。`reset` 非 0 时重建数据区并归零写游标与读写状态；`reset == 0` 且容量未变不切换数据区，容量改变时重建数据区并从旧写游标之后继续 | Python `MassData.config_massdata_parameter_cache_size`；VI `CSM - Config MassData Parameter Cache Size.vi` |
| `csm_arg_status_t csm_arg_massdata_parameter_status(csm_arg_massdata_operation_t *active_read, csm_arg_massdata_operation_t *active_write, size_t *cache_size)` | 读取最近读/写操作与当前缓存容量；三个输出指针都允许为 `NULL`（忽略对应输出）。共享核心失败返回 `FORMAT` | Python `MassData.massdata_parameter_status`；VI `CSM - MassData Parameter Status.vi` |

### `include/csm_arguments/datatypes.h`

```c
typedef struct csm_arg_timestamp {
    int64_t seconds;   /* 1904-01-01T00:00:00Z 起算秒数 */
    uint64_t fraction; /* 单位为 2^-64 秒 */
} csm_arg_timestamp_t;

typedef struct csm_arg_error {
    int status;
    int32_t code;
    csm_arg_str_t source;
} csm_arg_error_t;
```

| 函数 | 参数、返回值与错误条件 | 对应 |
| --- | --- | --- |
| `void csm_arg_error_free(csm_arg_error_t *error)` | 释放 `error->source` 并清零 `status`、`code`；`error == NULL` 安全 | Python `datatypes.LVError` 生命周期由垃圾回收管理；C 侧显式释放 |

### `include/csm_arguments/value.h`

结构体：

```c
typedef struct csm_arg_field {
    csm_arg_str_view_t name;
    const csm_arg_type_t *type;
} csm_arg_field_t;

typedef struct csm_arg_waveform {
    csm_arg_timestamp_t t0;
    double dt;
    csm_arg_value_t *samples;   /* 借用的 ARRAY 值；由波形值持有 */
    csm_arg_error_t error;      /* source 借用自波形值 */
    csm_arg_bytes_t attributes; /* 借用的原始 variant blob；由波形值持有 */
} csm_arg_waveform_t;
```

| 函数 | 参数、返回值与错误条件 | 对应 |
| --- | --- | --- |
| `csm_arg_bytes_view_t csm_arg_empty_variant_blob(void)` | 返回 20 字节空 variant blob 的借用只读视图（`data` 指向静态常量、`len == 20`）；不需要释放、不失败 | Python `datatypes.EMPTY_VARIANT_BLOB` |

**类型构造与生命周期**

| 函数 | 参数、返回值与错误条件 | 对应 |
| --- | --- | --- |
| `csm_arg_type_t *csm_arg_type_null(void)` | 返回 `0x00` Null 类型的新引用；分配失败返回 `NULL` | Python `lv_variant.Null` |
| `csm_arg_type_t *csm_arg_type_numeric(uint8_t type_code)` | 返回定长数值/浮点/复数等类型：接受 `0x01`…`0x0E`（含 `EXT` / `CXT` 占位）、`0x19`…`0x1E`（带物理单位的数值占位）、`0x21`（Boolean）与 `0x70`（Refnum）；拒绝 `0x15`…`0x18`（用 `csm_arg_type_enum`）、`0x00`（用 `csm_arg_type_null`）与字符串/容器/变体/波形类型码；非法类型码返回 `NULL` 并设置错误消息 | Python `lv_variant.I8` … `CXT`、`LVNumeric` |
| `csm_arg_type_t *csm_arg_type_boolean(void)` | 返回 `0x21` Boolean 类型 | Python `lv_variant.Boolean` |
| `csm_arg_type_t *csm_arg_type_string(void)` | 返回 `0x30` String 类型 | Python `lv_variant.String` |
| `csm_arg_type_t *csm_arg_type_path(void)` | 返回 `0x32` Path 类型 | Python `lv_variant.Path` |
| `csm_arg_type_t *csm_arg_type_picture(void)` | 返回 `0x33` Picture 类型 | Python `lv_variant.Picture` |
| `csm_arg_type_t *csm_arg_type_refnum(void)` | 返回 `0x70` Refnum 类型 | Python `lv_variant.Refnum` |
| `csm_arg_type_t *csm_arg_type_variant(void)` | 返回 `0x53` Variant 类型 | Python `lv_variant.Variant` |
| `csm_arg_type_t *csm_arg_type_timestamp(void)` | 返回 `0x54` + 子类型 `0x0006` 的 Timestamp 类型 | Python `lv_variant.TimestampType` |
| `csm_arg_type_t *csm_arg_type_error_cluster(void)` | 返回字段为 `status`（Boolean）、`code`（I32）、`source`（String）的簇类型 | Python 用 `LVCluster([...], py_type=LVError)` 构造；VI `CSM - Convert Error to Argument.vi` 的 Error 簇 |
| `csm_arg_type_t *csm_arg_type_array(const csm_arg_type_t *element, uint16_t ndims)` | 构造 `ndims` 维数组类型（`ndims >= 1`），retain `element`；`element == NULL` 或 `ndims == 0` 返回 `NULL` | Python `lv_variant.array_of` |
| `csm_arg_type_t *csm_arg_type_cluster(const csm_arg_field_t *fields, size_t field_count)` | 构造簇类型，复制每个字段名并 retain 每个字段类型；`fields == NULL && field_count != 0` 或字段类型为 `NULL` 返回 `NULL` | Python `lv_variant.cluster_of` |
| `csm_arg_type_t *csm_arg_type_enum(uint8_t type_code, const csm_arg_str_view_t *items, size_t item_count)` | 构造枚举类型；`type_code` 必须为 `CSM_ARG_TYPE_ENUM_U8`…`ENUM_U64`，非法或 `items == NULL && item_count != 0` 返回 `NULL` | Python `lv_variant.enum_of` |
| `csm_arg_type_t *csm_arg_type_waveform(const csm_arg_type_t *element)` | 构造波形类型（`element` 为 `NULL` 时按 `DBL`），retain 元素类型 | Python `lv_variant.waveform_of` |
| `csm_arg_type_t *csm_arg_type_named(const csm_arg_type_t *type, csm_arg_str_view_t name)` | 返回带名字的新类型引用；`type == NULL`、名字视图非法（`data == NULL && len != 0`）或分配失败返回 `NULL`；名字被复制，空名字仍视为“有名字” | Python `LVType.named()` |
| `csm_arg_type_t *csm_arg_type_copy(const csm_arg_type_t *type)` | 返回同一不可变类型的另一个引用（等价于 `csm_arg_type_retain()`）；`type == NULL` 返回 `NULL` | Python `LVType.copy()`（C 侧类型不可变，引用计数共享） |
| `csm_arg_type_t *csm_arg_type_retain(const csm_arg_type_t *type)` | 增加引用计数并返回同一指针；`type == NULL` 返回 `NULL` | C 侧引用计数 |
| `void csm_arg_type_release(csm_arg_type_t *type)` | 减少引用计数，归零时释放；`type == NULL` 安全 | C 侧引用计数 |

**类型查询**

以下查询函数在 `type == NULL` 时返回空视图、0 或 `NULL`（不写错误消息），下标越界时
返回空视图或 `NULL`：

| 函数 | 参数、返回值与错误条件 | 对应 |
| --- | --- | --- |
| `uint8_t csm_arg_type_code(const csm_arg_type_t *type)` | 返回类型码 | Python `LVType.type_code` |
| `uint16_t csm_arg_type_subtype(const csm_arg_type_t *type)` | 返回 `0x54` 的子类型（`CSM_ARG_SUBTYPE_WAVEFORM` / `CSM_ARG_SUBTYPE_TIMESTAMP`） | Python `LVType.sub_type` |
| `csm_arg_str_view_t csm_arg_type_name(const csm_arg_type_t *type)` | 返回借用名字视图，无名时为空 | Python `LVType.name` |
| `const csm_arg_type_t *csm_arg_type_element(const csm_arg_type_t *type)` | 返回借用的元素类型（Array/Waveform），其他类型返回 `NULL` | Python `LVArray.element` / `LVWaveform.element` |
| `uint16_t csm_arg_type_ndims(const csm_arg_type_t *type)` | 返回数组维数，非数组返回 0 | Python `LVArray.ndims` |
| `size_t csm_arg_type_field_count(const csm_arg_type_t *type)` | 返回簇字段数，非簇返回 0 | Python `LVCluster.fields` 长度 |
| `csm_arg_str_view_t csm_arg_type_field_name(const csm_arg_type_t *type, size_t index)` | 返回借用字段名视图；非簇或越界返回空视图 | Python `LVCluster.fields[index][0]` |
| `const csm_arg_type_t *csm_arg_type_field_type(const csm_arg_type_t *type, size_t index)` | 返回借用字段类型；非簇或越界返回 `NULL` | Python `LVCluster.fields[index][1]` |
| `size_t csm_arg_type_enum_item_count(const csm_arg_type_t *type)` | 返回枚举项数，非枚举返回 0 | Python `LVEnum.items` 长度 |
| `csm_arg_str_view_t csm_arg_type_enum_item(const csm_arg_type_t *type, size_t index)` | 返回借用枚举项名视图；非枚举或越界返回空视图 | Python `LVEnum.items[index]` |
| `int csm_arg_type_equal(const csm_arg_type_t *left, const csm_arg_type_t *right)` | 结构等价比较，返回 1/0；指针相同视为相等，允许传入 `NULL`（两者都 `NULL` 则相等） | Python `LVType.__eq__` |

**类型推导与形状检查**

| 函数 | 参数、返回值与错误条件 | 对应 |
| --- | --- | --- |
| `csm_arg_status_t csm_arg_type_infer(const csm_arg_value_t *value, csm_arg_type_t **type)` | 按值推导类型并返回拥有引用（`csm_arg_type_release()` 释放）。`value == NULL` 或 Null 值推导出 `CSM_ARG_TYPE_NULL`；`BOOL -> Boolean`、`FLOAT -> DBL`、`COMPLEX -> CDB`、`STRING -> String`、`BYTES -> Variant`、`TIMESTAMP -> Timestamp`、`WAVEFORM -> Waveform`（元素类型取首个样本的推导类型，空样本为 `DBL`）；有符号整数恒推导为 `I32`（即使超出 I32 范围也不改推 `I64`，编码时按目标类型范围拒绝），无符号整数不超过 `UINT32_MAX` 推导为 `U32`、否则 `U64`；数组按首分支的嵌套层数确定 `ndims`（空数组 1 维、`[[],[]]` 2 维），最内层元素按值递归推导（空为 `DBL`）并校验矩形性（非矩形返回 `FORMAT`）；簇按字段名与各字段值递归推导，空字段名按位置命名为 `f0`、`f1`…。`type == NULL` 或分配失败按错误处理；不能推导的复合值返回 `FORMAT` 并由调用方释放已分配结果 | Python `lv_variant.infer` |
| `csm_arg_status_t csm_arg_checked_array_shape(const csm_arg_value_t *value, uint16_t ndims, int64_t *shape_out)` | 校验数组值的形状并写入各维尺寸。`ndims == 0` 直接返回 `OK` 且不写 `shape_out`（可为 `NULL`）；`ndims >= 1` 时 `shape_out` 为 `NULL` 返回 `INVALID_ARGUMENT`。`value`/`NULL` 值按各维尺寸 0 处理；标量（非数组）在 `ndims == 1` 时尺寸为 1、`ndims > 1` 返回 `FORMAT`；数组在 `ndims == 1` 时尺寸为元素个数，`ndims > 1` 时要求各分支维度尺寸一致（非矩形返回 `FORMAT`），空数组各维尺寸为 0；递归超过 64 层返回 `FORMAT` | Python `lv_variant.checked_array_shape` |

**值构造、追加与生命周期**

所有值构造器返回调用方持有的引用，使用 `csm_arg_value_release()` 释放；分配失败返回
`NULL` 并写入 `NO_MEMORY` 或相应错误消息。

| 函数 | 参数、返回值与错误条件 | 对应 |
| --- | --- | --- |
| `csm_arg_value_t *csm_arg_value_null(void)` | 构造 Null 值 | Python `None`（Null 变体） |
| `csm_arg_value_t *csm_arg_value_bool(int value)` | 以 `value != 0` 构造布尔值 | Python `bool` |
| `csm_arg_value_t *csm_arg_value_int(int64_t value)` | 构造有符号整数值（`is_unsigned == 0`） | Python 有符号 `int` |
| `csm_arg_value_t *csm_arg_value_uint(uint64_t value)` | 构造无符号整数值（`is_unsigned == 1`） | Python 无符号 `int` |
| `csm_arg_value_t *csm_arg_value_float(double value)` | 构造浮点值 | Python `float` |
| `csm_arg_value_t *csm_arg_value_complex(double real, double imaginary)` | 构造复数（实部、虚部） | Python `complex` |
| `csm_arg_value_t *csm_arg_value_string(const char *data, size_t len)` | 复制 `len` 字节构造字符串值；`data == NULL && len != 0` 返回 `NULL` 并设置 `INVALID_ARGUMENT` | Python `str` |
| `csm_arg_value_t *csm_arg_value_bytes(const uint8_t *data, size_t len)` | 复制 `len` 字节构造字节值；`data == NULL && len != 0` 返回 `NULL` 并设置 `INVALID_ARGUMENT` | Python `bytes`（Variant blob） |
| `csm_arg_value_t *csm_arg_value_array(void)` | 构造空数组值 | Python `list` |
| `csm_arg_value_t *csm_arg_value_cluster(void)` | 构造空簇值 | Python `NamedTuple` / `dict` / 序列的簇表示 |
| `csm_arg_value_t *csm_arg_value_timestamp(int64_t seconds, uint64_t fraction)` | 构造时间戳值 | Python `datatypes.LVTimestamp(seconds, fraction)` |
| `csm_arg_value_t *csm_arg_value_error(int status, int32_t code, csm_arg_str_view_t source)` | 构造错误簇值（`status`、`code`、`source` 三个字段的 `CLUSTER`）；复制 `source`，视图非法返回 `NULL` | Python `datatypes.LVError` |
| `csm_arg_value_t *csm_arg_value_waveform(const csm_arg_timestamp_t *t0, double dt, const csm_arg_value_t *samples, int error_status, int32_t error_code, csm_arg_str_view_t error_source, const uint8_t *attributes, size_t attributes_len)` | 构造波形值：`t0 == NULL` 时使用零时间戳（1904 纪元）；`samples` 应为 `ARRAY` 值并被 retain，`samples == NULL` 时创建空数组，非 `ARRAY` 返回 `NULL` 并设置 `FORMAT`；`error_status` 归一为 0/1，`error_source` 被复制且视图非法返回 `NULL`；`attributes` 被复制为字节，`attributes == NULL && attributes_len != 0` 返回 `NULL` 并设置 `INVALID_ARGUMENT`，`attributes == NULL` 或长度为 0 时写入 20 字节空 variant blob；分配失败返回 `NULL` | Python `datatypes.LVWaveform` |
| `csm_arg_status_t csm_arg_value_array_append(csm_arg_value_t *array, const csm_arg_value_t *item)` | 向 `ARRAY` 追加值并 retain `item`（允许追加后释放临时引用）；`array` 为 `NULL` 或非数组返回 `INVALID_ARGUMENT`；分配失败返回 `NO_MEMORY` | Python `list.append`（构建阶段可变） |
| `csm_arg_status_t csm_arg_value_cluster_append(csm_arg_value_t *cluster, csm_arg_str_view_t field_name, const csm_arg_value_t *field_value)` | 向 `CLUSTER` 追加字段，retain `field_value` 并复制字段名（空视图表示无名字段）；`cluster` 为 `NULL`/非簇或字段名视图非法（`data == NULL && len != 0`）返回 `INVALID_ARGUMENT`；分配失败返回 `NO_MEMORY` | Python 元组/簇字段构造 |
| `csm_arg_value_t *csm_arg_value_copy(const csm_arg_value_t *value)` | 深拷贝值对象（数组/簇递归复制），返回新引用；`value == NULL` 返回 `NULL` | C 侧约定 |
| `csm_arg_value_t *csm_arg_value_retain(const csm_arg_value_t *value)` | 增加引用计数并返回同一指针；`value == NULL` 返回 `NULL` | C 侧引用计数 |
| `void csm_arg_value_release(csm_arg_value_t *value)` | 减少引用计数，归零时释放其拥有的数据（波形值同时释放其 samples、error.source 与 attributes 副本）；`value == NULL` 安全 | C 侧引用计数 |

**值访问器**

访问器要求 `value` 的 kind 与访问器匹配；kind 不匹配或 `value == NULL` 时返回 0 / 空
视图 / `NULL`（不修改错误消息）。借用视图在 `value` 存活期间有效。

| 函数 | 参数、返回值与错误条件 | 对应 |
| --- | --- | --- |
| `csm_arg_value_kind_t csm_arg_value_kind(const csm_arg_value_t *value)` | 返回值的 kind；`NULL` 返回 `CSM_ARG_VALUE_NULL` | C 侧约定 |
| `int csm_arg_value_bool_get(const csm_arg_value_t *value)` | 读取 `BOOL` 值，返回 0 或 1 | Python `bool(value)` |
| `int csm_arg_value_is_unsigned(const csm_arg_value_t *value)` | 对 `INT` 值返回是否无符号；其他 kind 返回 0 | C 侧约定（区分有符号/无符号整数） |
| `int64_t csm_arg_value_int64(const csm_arg_value_t *value)` | 读取有符号 `INT` 值；非 `INT` 返回 0 | Python `int` |
| `uint64_t csm_arg_value_uint64(const csm_arg_value_t *value)` | 读取无符号 `INT` 值；非 `INT` 返回 0 | Python `int` |
| `double csm_arg_value_double(const csm_arg_value_t *value)` | 读取 `FLOAT` 值；非 `FLOAT` 返回 0.0 | Python `float` |
| `void csm_arg_value_complex_parts(const csm_arg_value_t *value, double *real, double *imaginary)` | 读取 `COMPLEX` 的实部与虚部；输出指针可为 `NULL`（忽略），非复数时写入 0.0 | Python `complex.real` / `imag` |
| `csm_arg_str_view_t csm_arg_value_string_get(const csm_arg_value_t *value)` | 返回借用的字符串视图；非字符串返回空视图 | Python `str` |
| `csm_arg_bytes_view_t csm_arg_value_bytes_get(const csm_arg_value_t *value)` | 返回借用的字节视图；非字节返回空视图 | Python `bytes` |
| `size_t csm_arg_value_array_count(const csm_arg_value_t *value)` | 返回数组元素数；非数组返回 0 | Python `len(list)` |
| `const csm_arg_value_t *csm_arg_value_array_at(const csm_arg_value_t *value, size_t index)` | 返回借用元素值；非数组或越界返回 `NULL` | Python `list[index]` |
| `size_t csm_arg_value_cluster_count(const csm_arg_value_t *value)` | 返回簇字段数；非簇返回 0 | Python 簇字段数 |
| `csm_arg_str_view_t csm_arg_value_cluster_field_name(const csm_arg_value_t *value, size_t index)` | 返回借用字段名视图；非簇、越界或无名字段返回空视图 | Python `NamedTuple._fields[index]` |
| `const csm_arg_value_t *csm_arg_value_cluster_at(const csm_arg_value_t *value, size_t index)` | 返回借用字段值；非簇或越界返回 `NULL` | Python 簇字段访问 |
| `const csm_arg_timestamp_t *csm_arg_value_timestamp_get(const csm_arg_value_t *value)` | 返回借用的 `csm_arg_timestamp_t *`；非时间戳返回 `NULL` | Python `datatypes.LVTimestamp` |
| `const csm_arg_waveform_t *csm_arg_value_waveform_get(const csm_arg_value_t *value)` | 返回借用的 `csm_arg_waveform_t *`；非波形返回 `NULL` | Python `datatypes.LVWaveform` |

### `include/csm_arguments/variant.h`

结构体：

```c
typedef struct csm_arg_variant_attribute_view {
    csm_arg_str_view_t name;
    csm_arg_bytes_view_t blob;
} csm_arg_variant_attribute_view_t;

typedef struct csm_arg_parsed_attribute {
    csm_arg_str_view_t name;  /* 借用输入 */
    csm_arg_bytes_view_t blob; /* 借用输入 */
} csm_arg_parsed_attribute_t;

typedef struct csm_arg_parsed_variant {
    csm_arg_type_t *type;              /* owned */
    csm_arg_bytes_view_t data;         /* 借用输入 */
    size_t data_offset;
    size_t size;                       /* blob 总字节数 */
    csm_arg_parsed_attribute_t *attributes; /* owned 数组，视图借用输入 */
    size_t attribute_count;
} csm_arg_parsed_variant_t;

typedef struct csm_arg_decoded_attribute {
    csm_arg_str_t name;     /* owned */
    csm_arg_value_t *value; /* owned */
    csm_arg_type_t *type;   /* owned */
} csm_arg_decoded_attribute_t;

typedef struct csm_arg_str_list {
    csm_arg_str_t *items;
    size_t count;
} csm_arg_str_list_t;
```

| 函数 | 参数、返回值与错误条件 | 对应 |
| --- | --- | --- |
| `csm_arg_status_t csm_arg_build_td(const csm_arg_type_t *type, csm_arg_bytes_t *td_bytes)` | 把类型编码为独立 TD 字节串（大端，含名字与偶数补齐）。`type == NULL` 或 `td_bytes == NULL` 返回 `INVALID_ARGUMENT`；不支持的类型码返回 `FORMAT`；分配失败返回 `NO_MEMORY` | Python `lv_variant.build_td` |
| `csm_arg_status_t csm_arg_parse_td(const uint8_t *data, size_t size, size_t offset, csm_arg_type_t **type, size_t *next_offset)` | 从 `offset` 解析独立 TD，返回拥有的类型并写入下一偏移 `next_offset`。`data == NULL`（`size != 0` 时）、`type` 或 `next_offset` 为 `NULL` 返回 `INVALID_ARGUMENT`；越界、截断、计数/深度/名字不合法返回 `FORMAT` | Python `lv_variant.parse_td` |
| `csm_arg_status_t csm_arg_build_blob(const csm_arg_value_t *value, const csm_arg_type_t *type, const csm_arg_variant_attribute_view_t *attributes, size_t attribute_count, csm_arg_bytes_t *blob)` | 把值与类型编码为完整 variant blob；`type == NULL` 时按 `value` 推导（`value == NULL` 推导为 Null 类型，可编码空 variant）；`attributes` 可空（`attribute_count == 0`），非空时每项 `blob` 必须是合法的完整 variant blob。类型/值不匹配、递归超过 64 层、属性数超过 65536、属性 blob 非法返回 `FORMAT`；`blob == NULL` 返回 `INVALID_ARGUMENT`；分配失败返回 `NO_MEMORY` | Python `lv_variant.build_blob` |
| `csm_arg_status_t csm_arg_parse_blob(const uint8_t *data, size_t size, size_t offset, csm_arg_parsed_variant_t *parsed)` | 解析 `offset` 处的完整 blob 为 `csm_arg_parsed_variant_t`：`type` 拥有、`data` 借用输入、`data_offset` 为数据区起始、`size` 为 blob 总长、`attributes` 为拥有的属性视图数组。结构不合法返回 `FORMAT`；输出须用 `csm_arg_parsed_variant_free()` 释放 | Python `lv_variant.parse_blob` |
| `void csm_arg_parsed_variant_free(csm_arg_parsed_variant_t *parsed)` | 释放 `type` 与 `attributes` 数组并清零；`parsed == NULL` 安全；不释放借用的输入 | C 侧约定 |
| `csm_arg_status_t csm_arg_blob_size(const uint8_t *data, size_t size, size_t offset, size_t *blob_size)` | 只量出 `offset` 处完整 blob 的总字节数，不构造值。非法/截断返回 `FORMAT`；`blob_size == NULL` 返回 `INVALID_ARGUMENT` | Python `lv_variant.blob_size` |
| `csm_arg_status_t csm_arg_decode_blob(const uint8_t *data, size_t size, size_t offset, csm_arg_value_t **value, csm_arg_type_t **type, csm_arg_decoded_attribute_t **attributes, size_t *attribute_count)` | 解析并解码完整 blob，写出拥有的值、类型、属性数组与属性个数。返回的 `value`/`type` 由调用方释放，属性数组用 `csm_arg_decoded_attributes_free()` 释放。解析或类型/值不匹配返回 `FORMAT`；分配失败返回 `NO_MEMORY` | Python `lv_variant.decode_blob` |
| `void csm_arg_decoded_attributes_free(csm_arg_decoded_attribute_t *attributes, size_t count)` | 释放每个属性的 `name`、`value`、`type` 与数组本身；`attributes == NULL` 安全 | C 侧约定 |
| `csm_arg_status_t csm_arg_split_blob(const uint8_t *data, size_t size, size_t offset, csm_arg_type_t **type, csm_arg_bytes_view_t *payload)` | 解析完整 blob 并拆出根类型与数据区视图（`payload` 借用输入）；`type` 拥有。结构不合法返回 `FORMAT` | Python `lv_variant.split_blob` |
| `csm_arg_status_t csm_arg_encode_data(const csm_arg_type_t *type, const csm_arg_value_t *value, csm_arg_bytes_t *data)` | 只编码数据区，输出拥有的字节串。类型与值不匹配、递归超过 64 层、variant 子 blob 非法返回 `FORMAT`；`type == NULL` 或 `data == NULL` 返回 `INVALID_ARGUMENT`；分配失败返回 `NO_MEMORY` | Python `lv_variant.encode_data` |
| `csm_arg_status_t csm_arg_decode_data(const csm_arg_type_t *type, const uint8_t *data, size_t size, size_t offset, csm_arg_value_t **value, size_t *next_offset)` | 从 `offset` 处按 `type` 解码数据区，返回拥有的值并写入下一偏移 `next_offset`。越界、截断、子 blob 非法、值/类型不匹配返回 `FORMAT`；分配失败返回 `NO_MEMORY` | Python `lv_variant.decode_data` |
| `csm_arg_status_t csm_arg_path_components(csm_arg_str_view_t text, csm_arg_str_list_t *components)` | 把路径文本拆为 LabVIEW 路径分量列表（Windows 盘符作为第一个不带冒号的分量），输出 `items`/`count` 用 `csm_arg_str_list_free()` 释放；空文本得到 0 个分量。`components == NULL` 或视图非法返回 `INVALID_ARGUMENT` | Python `lv_variant.path_components` |
| `csm_arg_status_t csm_arg_components_to_path(const csm_arg_str_view_t *components, size_t count, csm_arg_str_t *text)` | 把分量列表拼成路径文本并输出拥有字符串；`components == NULL && count != 0` 或 `text == NULL` 返回 `INVALID_ARGUMENT`；分配失败返回 `NO_MEMORY` | Python `lv_variant.components_to_path` |
| `void csm_arg_str_list_free(csm_arg_str_list_t *list)` | 释放每个 `items[i]` 与数组并清零；`list == NULL` 安全 | C 侧约定 |

### `include/csm_arguments/api_string.h`

| 函数 | 参数、返回值与错误条件 | 对应 |
| --- | --- | --- |
| `csm_arg_status_t csm_arg_convert_data_to_api_string_arguments(const csm_arg_value_t *data, const csm_arg_type_t *type, csm_arg_str_t *argument_string)` | 把值按 `type` 编码为 CSM API String 文本；`type == NULL` 时按 `csm_arg_type_infer()` 推导类型（`data == NULL` 视为 None，推导为 Null 类型后返回 `FORMAT`）。`data == NULL` 视为 None：Boolean 编码为 `FALSE`、字符串类编码为空串、Variant 编码为 `<HEXSTR>` 空内容，其他标量按各自转换规则处理或返回 `FORMAT`。整数超出声明类型范围、非法的簇/数组/波形结构、不支持的类型码（`EXT`/`CXT`/物理单位/Null 无 API String 等）返回 `FORMAT`；`argument_string == NULL` 返回 `INVALID_ARGUMENT`；分配失败返回 `NO_MEMORY`。值的 `VARIANT` 类型走 `<HEXSTR>` 文本（`CSM_ARG_VALUE_BYTES`） | Python `api_string.convert_data_to_api_string_arguments`；VI `Data To API String Arguments.vi` |
| `csm_arg_status_t csm_arg_convert_api_string_arguments_to_data(csm_arg_str_view_t string, const csm_arg_type_t *type, const csm_arg_value_t *prototype, csm_arg_value_t **data)` | 把 API String 文本按 `type` 解码为拥有的值。`type == NULL` 时必须给出非 `NULL` 的原型（`prototype == NULL` 或原型是 Null 值时返回 `FORMAT`）并从原型推导类型；`prototype` 可为 `NULL`，空串与缺失元素按目标类型转换或取类型默认值。文本不符合语法、类型不支持或形状不符返回 `FORMAT`；`data == NULL` 返回 `INVALID_ARGUMENT`。解码不校验整数是否落在声明类型的狭窄范围内，但超出 64 位可表示范围返回 `FORMAT` | Python `api_string.convert_api_string_arguments_to_data`；VI `Convert API String Arguments to Data(variant).vi` |

## 空串与原型语义

`csm_arg_convert_api_string_arguments_to_data()` 的 `prototype` 是 API String 解码的原型值；
`type == NULL` 时原型同时用于推导目标类型。规则与 Python 参考实现一致：

- 空串（去除两端 ASCII 空白后为空）对 Boolean、Integer、Float、Complex、Enum 把
  `prototype` 按该类型的转换规则规整后返回（对应 Python 的 `bool(prototype)` /
  `int(prototype)` / `float(prototype)` / `complex(prototype)` / `int(prototype)`）；
  `prototype` 为 `NULL` 时返回对应类型的默认值。例如整数原型可以是布尔、整数、整值浮点
  或数字文本，浮点原型按数值转换，转换失败返回 `CSM_ARG_ERROR_FORMAT`。
- 空串对 Array 直接返回 `prototype`；`prototype == NULL` 时返回空数组。
- 空串对 Cluster 直接返回 `prototype`；`prototype == NULL` 时按字段类型默认值构造簇。
- 空串对 String / Path / Picture / Refnum 返回空字符串，不读取原型。
- 空串对 Timestamp 返回当前时间（Linux/Windows 取系统当前 UTC 时刻换算成 1904 纪元秒与
  2^-64 秒小数），不读取原型。
- 空串对 Variant 返回 `prototype` 的拷贝；`prototype == NULL` 时返回空字节串。
- 数组元素缺失时：按元素位置从原型数组取对应元素（元素值再按元素类型转换）；原型不存在
  或长度不足时取该元素类型的默认值。
- 簇字段缺失时：按字段名从原型簇取对应字段值（字段值再按字段类型转换）；原型不存在时
  取字段类型默认值。Tag:Value 模式只覆盖文本中出现的字段，其余保持原型/默认值。
- 类型默认值：Boolean 为 `FALSE`；Integer/Enum/Refnum 为 `0`；Float 为 `0`；Complex 为
  `0+0i`；String/Path/Picture 为 `""`；Array 为空数组；Cluster 按字段类型递归构造；
  Variant 为 20 字节空 variant blob；Timestamp 为 `1904-01-01T00:00:00Z`；Waveform 的
  `t0` 为 1904 纪元、`dt` 为 0、`Y` 为空数组、`error` 为无错误簇、`attributes` 为空 variant blob。

`csm_arg_convert_data_to_api_string_arguments()` 的 `type == NULL` 时同样调用
`csm_arg_type_infer()` 推导类型；此时 `data` 必须非 `NULL`。

## 编码边界与输入校验清单

编码与解码都先校验输入，不满足时返回 `CSM_ARG_ERROR_FORMAT`（错误消息写入
`csm_arg_last_error()`）：

- **标量取值**：
  - 整数类型要求整数、布尔或整值浮点，且编码时落在声明类型码的取值范围内（例如 `U8`
    只接受 `0..255`、`I8` 只接受 `-128..127`）；解码不校验声明类型的狭窄范围，但文本必须
    能表示为 64 位有符号/无符号整数。
  - 浮点与复数类型要求实数或复数（不接受字符串、布尔等替代）。
  - 时间戳要求有限且秒数落在 `int64_t` 内；载荷往返需要超过毫秒精度时使用 `HEXSTR`。
- **簇值**：C 侧以 `CSM_ARG_VALUE_CLUSTER`（可带字段名）或 `CSM_ARG_VALUE_ARRAY`（按位置）
  表示簇；字段/元素个数必须与声明簇类型一致。缺字段、多字段、未知字段名与不受支持的值
  类型一律拒绝，不静默忽略多余的位置值；字段名匹配先精确再按 ASCII 大小写不敏感。
- **API String 数组**：值的嵌套层数必须等于数组维数，各分支维度尺寸必须一致（矩形）；
  只支持到二维，三维及以上返回 `FORMAT`；一维目标不接受行分隔符 `;`。
- **浮点数量级**：超出 SI 后缀范围（`y`..`Y`，即 10^-24..10^27）时改用科学计数法，不截断
  为 0。
- **单精度收窄**：`SGL` 与 `CSG` 按 IEEE754 收窄到单精度，编码与解码都如此；超出单精度
  范围的取值收窄为 `±inf`。
- **时间戳**：RFC3339 的时区偏移超出 `±23:59` 或偏移后超出可表示范围时拒绝；C 侧时间戳
  的秒数必须是有限 `int64_t`；带格式串的文本按本机时区解释，缺省 RFC3339 按自带偏移解释。
- **variant blob**：读取范围、长度、计数、记录引用顺序、链接出的类型深度、blob 头部
  不变量（cookie、`n_roots`、`n_links`）与 `0x54` 子类型全部校验，详见
  [`variant-binary-format.md`](variant-binary-format.md)。
- **MassData**：引用前缀与字段名区分大小写，`Start` / `Size` 为十进制 u64 且 `Start` 落在
  `[0, 当前缓存容量)`、`Size` 不超过缓存容量；`DataType` 不能含 NUL；数据长度不超过缓存
  容量；生成的参数（含结尾 NUL）不超过 256 字节，超长时拒绝且不写入。
- **枚举匹配**：内置正则子集解析失败（模式非法）时回退为不区分大小写子串匹配，不报错；
  枚举类型没有项或文本无法匹配任何项时返回 `FORMAT`。
- **字符串/文本边界**：所有文本按字节处理，只做 ASCII 大小写比较与 ASCII 空白裁剪
  （空格、制表、回车、换行、垂直制表、换页）；不执行 Unicode 大小写折叠，不改变 UTF-8
  字节内容。

任意类型码搭配不合适的值，以及真实样本被截断、翻转或随机化后，都只允许正常返回或返回
`CSM_ARG_ERROR_FORMAT`、`CSM_ARG_ERROR_INVALID_ARGUMENT`、`CSM_ARG_ERROR_NO_MEMORY`；
不会越界读、不会因声明超大计数而长时间循环或大块分配。相关回归测试在
`tests/test_robustness.c`、`tests/test_variant.c`、`tests/test_api_string.c` 等文件中。

## 与 Python API 的映射

| C 函数 | Python | LabVIEW |
| --- | --- | --- |
| `csm_arg_argument_type` | `protocol.argument_type` | `CSM - Argument Type.vi` |
| `csm_arg_split_argument_type` | 内部 `protocol._split_argument_type` | 同上 |
| `csm_arg_make_string_arguments_safe` | `SafeStr.make_string_arguments_safe` | `CSM - Make String Arguments Safe.vi` |
| `csm_arg_revert_arguments_safe_string` | `SafeStr.revert_arguments_safe_string` | `CSM - Revert Arguments-Safe String.vi` |
| `csm_arg_convert_error_to_argument` | `ErrorStr.convert_error_to_argument` | `CSM - Convert Error to Argument.vi` |
| `csm_arg_convert_argument_to_error` | `ErrorStr.convert_argument_to_error` | `CSM - Convert Argument to Error.vi` |
| `csm_arg_convert_data_to_hexstr` | `HexStr.convert_data_to_hexstr` | `CSM - Convert Data to HexStr.vi` |
| `csm_arg_convert_hexstr_to_data` | `HexStr.convert_hexstr_to_data` | `CSM - Convert HexStr to Data.vi` |
| `csm_arg_convert_massdata_to_argument` | `MassData.convert_massdata_to_argument` | `CSM - Convert MassData to Argument.vim` |
| `csm_arg_convert_massdata_to_argument_with_datatype` | `MassData.convert_massdata_to_argument_with_datatype` | `CSM - Convert MassData to Argument With DataType.vim` |
| `csm_arg_convert_argument_to_massdata` | `MassData.convert_argument_to_massdata` | `CSM - Convert Argument to MassData.vim` |
| `csm_arg_massdata_data_type_string` | `MassData.massdata_data_type_string` | `CSM - MassData Data Type String.vi` |
| `csm_arg_config_massdata_parameter_cache_size` | `MassData.config_massdata_parameter_cache_size` | `CSM - Config MassData Parameter Cache Size.vi` |
| `csm_arg_massdata_parameter_status` | `MassData.massdata_parameter_status` | `CSM - MassData Parameter Status.vi` |
| `csm_arg_convert_data_to_api_string_arguments` | `api_string.convert_data_to_api_string_arguments` | `Data To API String Arguments.vi` |
| `csm_arg_convert_api_string_arguments_to_data` | `api_string.convert_api_string_arguments_to_data` | `Convert API String Arguments to Data(variant).vi` |
| `csm_arg_build_td` / `csm_arg_parse_td` | `lv_variant.build_td` / `lv_variant.parse_td` | 类型字符串（`Variant To Flattened String` 等） |
| `csm_arg_build_blob` / `csm_arg_parse_blob` / `csm_arg_decode_blob` | `lv_variant.build_blob` / `parse_blob` / `decode_blob` | `Flatten To String` / `Variant To Flattened String` |
| `csm_arg_blob_size` / `csm_arg_split_blob` | `lv_variant.blob_size` / `split_blob` | 同上 |
| `csm_arg_encode_data` / `csm_arg_decode_data` | `lv_variant.encode_data` / `decode_data` | variant 数据区字节 |
| `csm_arg_path_components` / `csm_arg_components_to_path` | `lv_variant.path_components` / `components_to_path` | Path 数据区 |
| `csm_arg_type_infer` | `lv_variant.infer` | 按值推断类型 |
| `csm_arg_checked_array_shape` | `lv_variant.checked_array_shape` | 数组成员数/形状校验 |
| `csm_arg_type_*` 构造与查询 | `lv_variant` 类型单例与 `array_of` / `cluster_of` / `enum_of` / `waveform_of` / `named` | variant 类型信息 |
| `csm_arg_value_*` 构造、追加、访问 | `datatypes.LVError` / `LVTimestamp` / `LVWaveform` 与 Python 原生值 | 各类型 LabVIEW 值 |
| `csm_arg_empty_variant_blob` | `datatypes.EMPTY_VARIANT_BLOB` | 空 variant（20 字节） |
| 状态码、`csm_arg_last_error`、`*_free` / `*_release` | 异常 `ArgumentFormatError` 与 Python 垃圾回收 | `error in` / `error out` 端子 |
