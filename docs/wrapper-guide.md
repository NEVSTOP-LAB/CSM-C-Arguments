# 多语言封装指南

> [!IMPORTANT]
> `CSM-C-Arguments` 是 CSM 参数编解码的核心实现。LabVIEW、Python、C# 等语言的模块通过
> 封装本库的动态库（`csm_arguments.<arch>.dll` / `libcsm_arguments.<arch>.so`）提供功能，
> 不重新实现编码规则，以保证各语言的行为一致。

本文描述封装层与动态库之间的约定。函数签名、字段与逐函数契约以
`include/csm_arguments/*.h` 和 [`c-api.md`](c-api.md) 为准。

## 职责划分

| 层 | 职责 |
| --- | --- |
| C 核心库 | SAFESTR、ERRSTR、HEXSTR、API String、variant 二进制格式、MassData 引用参数的全部编解码与校验 |
| 语言封装 | 加载动态库、把调用转成 C 调用、管理内存所有权、把状态码转成本语言的错误、提供本语言习惯的类型表示 |

- 封装层不复刻编码规则、关键字表、类型码或文本语法。
- 封装层不修改库输出的字节串与文本，也不在库外重新规整输入。

## 动态库

- 文件名为 `csm_arguments.<arch>`，`<arch>` 取 `x86`、`arm64` 或 `x64`。
- 各平台产物名为：
  - Linux：`libcsm_arguments.<arch>.so`
  - Windows（MinGW）：`libcsm_arguments.<arch>.dll`
  - Windows（MSVC）：`csm_arguments.<arch>.dll`
- 平台基线与运行时依赖见 [`../README.md`](../README.md) 的“兼容性”。
- 库没有初始化与反初始化函数，加载后即可调用。
- 库没有运行时版本查询函数；接口版本只以头文件中的
  `CSM_ARGUMENTS_VERSION_MAJOR` / `CSM_ARGUMENTS_VERSION_MINOR` /
  `CSM_ARGUMENTS_VERSION_PATCH` 宏给出。

## 导出与调用约定

- 全部公共符号以 `csm_arg_` 为前缀，使用 C 链接（无名字修饰）与 C 默认调用约定（不是
  `stdcall`）。
- 公共符号通过 `CSM_ARGUMENTS_API` 导出；非 Windows 构建使用隐藏可见性，只导出这些符号。
- 返回状态的函数返回 `csm_arg_status_t`，结果通过输出参数返回。
- 对象构造函数（`csm_arg_type_*`、`csm_arg_value_*`）返回对象指针，失败返回 `NULL`。
- `csm_arg_strlen()` 与 `csm_arg_strcpy()` 遵循同一导出约定，供 LabVIEW 经 CLN 直接调用。

## 数据传递

| C 类型 | 布局 | 传递方式 |
| --- | --- | --- |
| `csm_arg_str_view_t` | `{ const char *data; size_t len; }` | 输入，按值传递 |
| `csm_arg_bytes_view_t` | `{ const uint8_t *data; size_t len; }` | 输入，按值传递 |
| `csm_arg_str_t` | `{ char *data; size_t len; }`，额外以 NUL 结尾（不计入 `len`） | 输出，由调用方提供结构体并以指针传入 |
| `csm_arg_bytes_t` | `{ uint8_t *data; size_t len; }` | 输出，由调用方提供结构体并以指针传入 |
| `csm_arg_timestamp_t` | `{ int64_t seconds; uint64_t fraction; }`：`seconds` 自 1904-01-01T00:00:00Z，`fraction` 单位 2^-64 秒 | 随值传递 |
| `csm_arg_error_t` | `{ int status; int32_t code; csm_arg_str_t source; }` | 输出，`source` 归调用方 |

- 文本按长度限定的字节串处理，可以含内嵌 NUL，不依赖 NUL 结尾；库按字节处理文本，只做 ASCII
  大小写比较与 ASCII 空白裁剪。
- 视图允许 `data == NULL` 且 `len == 0` 表示空串；`data == NULL` 且 `len != 0` 返回
  `CSM_ARG_ERROR_INVALID_ARGUMENT`。
- 整数为 64 位（有符号或无符号），浮点为 `double`，复数为两个 `double`。
- 封装层把宿主语言的字符串转成视图时，需要提供字节长度而不是字符数。

## 所有权

- 输出的 `csm_arg_str_t`、`csm_arg_bytes_t`、`csm_arg_error_t` 及其他结果结构归调用方，用对应的
  `*_free` 释放；完整清单见 [`c-api.md`](c-api.md) 的“视图、拥有对象与释放”。
- 失败后输出参数仍处于可安全释放的状态，对其调用 `*_free` 是安全的。
- 所有 `*_free` 与 `*_release` 接受 `NULL`。
- 类型与值对象（`csm_arg_type_t`、`csm_arg_value_t`）使用原子引用计数：
  - 构造器与追加函数会 retain 传入的子对象，调用方可以立即释放自己的临时引用。
  - 访问器返回的指针与视图是借用的，生命周期跟随所属对象。
  - 对象需要脱离原作用域时，用 `csm_arg_value_retain()` / `csm_arg_type_retain()` 取得自己的
    引用。
- 封装对象的析构或终结器负责调用 `csm_arg_value_release()` / `csm_arg_type_release()`；
  托管运行时中避免在引用仍被借用视图使用时提前释放。

## 错误处理

| 状态码 | 含义 | 封装层建议 |
| --- | --- | --- |
| `CSM_ARG_OK` | 成功 | 返回结果 |
| `CSM_ARG_ERROR_FORMAT` | 数据或格式校验失败 | 映射为本语言的“数据/格式错误”异常或错误值 |
| `CSM_ARG_ERROR_INVALID_ARGUMENT` | 调用方式错误（空输出指针、非法视图等） | 视为封装层或调用方的编程错误 |
| `CSM_ARG_ERROR_NO_MEMORY` | 内存分配失败 | 映射为本语言的内存不足错误 |
| `CSM_ARG_ERROR_CORE` | 底层核心调用失败（保留） | 映射为通用运行时错误 |

- 失败后立即在同一线程调用 `csm_arg_last_error()`，把消息复制成本语言的字符串。该指针归库
  所有，在下一次本线程写入错误消息前有效。
- 线程局部缓冲区按线程隔离：线程池、协程或异步运行时可能在另一个线程恢复执行，读取消息
  的调用必须与失败的调用在同一线程、同一个不可中断的片段内完成。
- 成功调用不保证清空之前的消息，只在状态码非 `CSM_ARG_OK` 时读取。
- 返回对象指针的构造函数失败时返回 `NULL`，同样用 `csm_arg_last_error()` 读取原因。
- `csm_arg_status_name()` 返回状态码的静态名称，可用于日志。

## 线程安全

- 库内没有可变的进程级全局状态，编码、解码与查询函数可被多个线程同时调用。
- `csm_arg_type_t` 不可变，`csm_arg_value_t` 在构造完成后只读；引用计数为原子操作，可跨线程
  共享。
- `csm_arg_value_array_append()` 与 `csm_arg_value_cluster_append()` 不是线程安全的；构建
  阶段由单线程独占，或由封装层加锁。
- MassData 共享核心在内部加锁，相关函数可并发调用。
- 完整契约见 [`c-api.md`](c-api.md) 的“线程安全”。

## 值模型

`csm_arg_value_t` 的种类与宿主语言的常见表示：

| C 值种类 | 说明 | 宿主语言表示 |
| --- | --- | --- |
| `CSM_ARG_VALUE_NULL` | 空值 | 空值 / `None` / `null` |
| `CSM_ARG_VALUE_BOOL` | 布尔 | 布尔 |
| `CSM_ARG_VALUE_INT` | 64 位整数，带有符号标记 | 64 位有符号或无符号整数 |
| `CSM_ARG_VALUE_FLOAT` | 双精度浮点 | 双精度浮点 |
| `CSM_ARG_VALUE_COMPLEX` | 实部与虚部 | 复数或两个浮点 |
| `CSM_ARG_VALUE_STRING` | 字节串（文本） | 字符串 |
| `CSM_ARG_VALUE_BYTES` | 字节串（二进制，含 variant blob） | 字节数组 |
| `CSM_ARG_VALUE_ARRAY` | 同类型元素的数组 | 列表 / 数组 |
| `CSM_ARG_VALUE_CLUSTER` | 有序字段（字段名可为空） | 元组 / 记录 / 结构体 |
| `CSM_ARG_VALUE_TIMESTAMP` | `csm_arg_timestamp_t` | 时间戳（需保留 2^-64 秒小数） |
| `CSM_ARG_VALUE_WAVEFORM` | `csm_arg_waveform_t`：`t0`、`dt`、`samples`、`error`、`attributes` | 波形 |

- 类型由 `csm_arg_type_t` 描述；类型码、命名与形状规则见
  [`variant-binary-format.md`](variant-binary-format.md)。
- 值只有 64 位整数；8/16/32 位类型的范围校验发生在编码阶段，超出声明类型码取值范围返回
  `CSM_ARG_ERROR_FORMAT`。
- 簇值可用 `CSM_ARG_VALUE_CLUSTER`（带可选字段名）或 `CSM_ARG_VALUE_ARRAY`（按位置）表示，
  字段个数与顺序必须与声明的簇类型一致；宿主语言的记录类型在传入前先转成有序字段。
- 错误簇用 `csm_arg_value_error()` 构造，字段名固定为 `status`、`code`、`source`。
- 数组的维数与矩形性由 `csm_arg_checked_array_shape()` 校验。
- 载荷往返需要超过毫秒精度的时间戳时使用 HEXSTR。
- 各编码函数对输入的逐项校验规则见 [`c-api.md`](c-api.md) 的“编码边界与输入校验清单”。

## 校验

- 封装层以 [`labview-verification.md`](labview-verification.md) 描述的 LabVIEW 实测基线为
  行为依据，不以其他语言的实现为依据。
- `tests/samples/*.h` 是 C 头文件形式的 LabVIEW 实测样本（输入文本、十六进制字节与期望结果）；
  封装层的自测可以取用其中的数据，确认封装后的编码输出与解码结果和 C 库一致。
- 封装层与 C 库行为不一致时，以 C 库为准，问题在 C 核心库中修复，不在封装层补偿。
