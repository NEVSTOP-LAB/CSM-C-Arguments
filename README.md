# CSM-C-Arguments

CSM（Communicable State Machine）参数字符串的 C 语言核心实现。

CSM 中所有参数与返回值都以字符串承载，背后可以是任意 LabVIEW 数据类型。本库使用 C11
提供与 LabVIEW 侧一致的编解码能力：既能把 C 值编码成 CSM 参数字符串，也能把 LabVIEW
产生的参数字符串还原为 C 值。库以动态库导出 C 接口，MassData 动态链接随仓分发的
`csm_massdata` 库，与 LabVIEW 等使用同一共享库的进程读写同一份共享缓冲区。

> [!IMPORTANT]
> 本库是 CSM 参数编解码的核心实现。其他语言模块不重新实现编码规则，而是封装本库的
> 动态库（`csm_arguments.<arch>.dll` / `libcsm_arguments.<arch>.so`），以保证各语言的
> 功能与行为统一。封装约定见 [`docs/wrapper-guide.md`](docs/wrapper-guide.md)。

## 支持范围

| 编码方案 | 说明 |
| --- | --- |
| `SAFESTR` | 安全字符串：把 CSM 关键字转义为 `%Hex`，避免破坏消息解析 |
| `ERRSTR` | LabVIEW 错误簇：`<ErrStr>[Error: code] description` |
| `HEXSTR` | 任意数据：variant 内存映像的十六进制串 |
| `MassData` | 共享缓冲区引用：`<MassData>Start:<N>;Size:<N>[;DataType:<T>]`，载荷为 LabVIEW 扁平化数据字节 |
| CSM API String | 无标记的纯文本参数：全部基本类型、数组、簇、枚举、时间戳与波形 |

类型覆盖：Boolean、Integer（`I8`…`I64` / `U8`…`U64`）、Float（`SGL` / `DBL`）、
Complex（`CSG` / `CDB`）、String、Path、Picture、Refnum、Enum、Timestamp、Array（多维）、
Cluster、Error、Variant blob、Waveform，以及经 `HEXSTR` 承载的其他类型（含嵌套 variant）。
具体对应关系见「数据类型对应」。

variant blob 记录表中的 `0xF1` typedef 记录（如 Image data 簇 `imagedata.ctl`）在解析时
保留控件名与标识信息；重新编码 blob 可逐字节还原，独立 TD 输出解开 typedef 后的簇。

不在支持范围：扩展精度浮点 `EXT`（`0x0B`）、扩展精度复数 `CXT`（`0x0E`）与带物理单位的
数值（`0x19..0x1E`）。CSM API String 的 Float / Complex 只定义 `SGL` / `DBL` 与
`CSG` / `CDB`。这些类型码可被类型表识别，编码与解码都返回 `CSM_ARG_ERROR_FORMAT`，
variant 层同样不实现。类型码 `0x37`（DAQ）与 `0x54` 的未知子类型同样拒绝。

Refnum（`0x70`）与 `uint64` 枚举（`0x18`）可以在本库内编解码，但无法与 LabVIEW 2026
经 `HEXSTR` 互操作，实测证据见 [`docs/labview-verification.md`](docs/labview-verification.md)。

> [!NOTE]
> `MassData` 的载荷是 LabVIEW 扁平化后的数据字节，`DataType` 只是可选类型标签，共享核心
> 不解释载荷内容。一维数组以 4 字节大端 U32 元素数（array Size）开头，后接大端元素；
> 例如 `1D DBL` 的 `[1.5, -2.5]` 为 `00 00 00 02` + 两个大端 DBL。本库动态链接
> `src/third_party/csm_massdata/` 中的共享库（ABI v2），与 LabVIEW 等使用同一共享库的
> 进程共享同一份区域；默认缓存容量 `50000000` 字节，上限 `1073741824` 字节。C 库只提供
> 共享核心路径，没有进程内回退，也不读取环境变量切换后端。

## 数据类型对应

同一份对应关系在 API String 与 HEXSTR 两层都成立，类型码与二进制布局见
[`docs/variant-binary-format.md`](docs/variant-binary-format.md)。

| LabVIEW 类型 | 类型码 | C 值模型 | API String 文本 |
| --- | --- | --- | --- |
| `Null`（空 variant） | `0x00` | `csm_arg_value_null()`，`CSM_ARG_VALUE_NULL` | 无（只经 `HEXSTR`） |
| `Boolean` | `0x21` | `csm_arg_value_bool()`，`CSM_ARG_VALUE_BOOL` | `TRUE` / `FALSE` |
| `I8` / `I16` / `I32` / `I64` | `0x01`…`0x04` | `csm_arg_value_int()`，`CSM_ARG_VALUE_INT`（有符号 `int64_t`） | `-128` |
| `U8` / `U16` / `U32` / `U64` | `0x05`…`0x08` | `csm_arg_value_uint()`，`CSM_ARG_VALUE_INT`（无符号 `uint64_t`） | `255` |
| `SGL` / `DBL` | `0x09` / `0x0A` | `csm_arg_value_float()`，`CSM_ARG_VALUE_FLOAT` | `1.5` |
| `CSG` / `CDB` | `0x0C` / `0x0D` | `csm_arg_value_complex()`，`CSM_ARG_VALUE_COMPLEX` | `1.5 -2.5i` |
| `String` | `0x30` | `csm_arg_value_string()`，`CSM_ARG_VALUE_STRING` | `a%2Cb%3Bc` |
| `Path` | `0x32` | `CSM_ARG_VALUE_STRING`，类型 `csm_arg_type_path()` | `C:\temp\a.txt` |
| `Picture` | `0x33` | `CSM_ARG_VALUE_STRING`，类型 `csm_arg_type_picture()` | `AB` |
| `Refnum` | `0x70` | `CSM_ARG_VALUE_INT`（variant 引用号）或 `CSM_ARG_VALUE_STRING`（API String 设备名文本） | `VISA::INSTR` |
| `Enum` | `0x15`…`0x18` | `CSM_ARG_VALUE_INT`（项下标），类型 `csm_arg_type_enum()` | 项名或 `[序号][--\|__\|==][项名]` |
| `Timestamp` | `0x54` + 子类型 `0x0006` | `csm_arg_value_timestamp()`，`CSM_ARG_VALUE_TIMESTAMP`，`csm_arg_timestamp_t` | `1904-01-01T00:00:01.000Z` |
| `Array` | `0x40` | `csm_arg_value_array()`，`CSM_ARG_VALUE_ARRAY` | `[1,2;3,4]` |
| `Cluster` | `0x50` | `csm_arg_value_cluster()`，`CSM_ARG_VALUE_CLUSTER`（可带字段名） | `{x:1;y:2}` |
| `Error` | 簇（`Boolean` + `I32` + `String`） | `csm_arg_value_error()` / `csm_arg_error_t`，`CSM_ARG_VALUE_CLUSTER` | `{status:TRUE;code:-1;source:boom}` |
| `Variant` | `0x53` | `csm_arg_value_bytes()`，`CSM_ARG_VALUE_BYTES`（完整 blob 字节） | 无（只经 `HEXSTR`） |
| `Waveform` | `0x54` + 子类型 `0x0003` | `csm_arg_value_waveform()`，`CSM_ARG_VALUE_WAVEFORM`，`csm_arg_waveform_t` | `{t0:...;dt:...;Y:[...];error:...}` |

相关结构体与枚举：

- `csm_arg_value_kind_t`：`CSM_ARG_VALUE_NULL`、`CSM_ARG_VALUE_BOOL`、`CSM_ARG_VALUE_INT`、
  `CSM_ARG_VALUE_FLOAT`、`CSM_ARG_VALUE_COMPLEX`、`CSM_ARG_VALUE_STRING`、
  `CSM_ARG_VALUE_BYTES`、`CSM_ARG_VALUE_ARRAY`、`CSM_ARG_VALUE_CLUSTER`、
  `CSM_ARG_VALUE_TIMESTAMP`、`CSM_ARG_VALUE_WAVEFORM`。
- `csm_arg_type_t`：不可变、引用计数的类型描述符；`csm_arg_type_code()` 取类型码，
  `csm_arg_type_subtype()` 取 `0x54` 的子类型，`csm_arg_type_element()`、
  `csm_arg_type_field_count()`、`csm_arg_type_field_name()`、`csm_arg_type_field_type()`、
  `csm_arg_type_enum_item_count()`、`csm_arg_type_enum_item()` 取复合结构信息。
- `csm_arg_timestamp_t`：`int64_t seconds`（1904-01-01T00:00:00Z 起算秒数）与
  `uint64_t fraction`（单位 2^-64 秒）。
- `csm_arg_error_t`：`int status`、`int32_t code`、`csm_arg_str_t source`（`source` 由
  调用方用 `csm_arg_error_free()` 释放）。
- `csm_arg_waveform_t`：`t0`、`dt`、`samples`（借用的 `ARRAY` 值）、`error`（`source`
  借用自波形值）、`attributes`（借用的原始 variant blob 字节）。

`csm_arg_value_t` 是不可变或仅在构建阶段可变的引用计数值对象：`csm_arg_type_*` 构造的类型
与 `csm_arg_value_*` 构造的值都返回调用方持有的引用，使用 `csm_arg_type_release()` /
`csm_arg_value_release()` 释放。类型和值构造器会 retain 传入的子类型与子值，调用方可在
构造后立即释放临时对象。

## 快速开始

头文件入口为 `#include <csm_arguments.h>`，链接 `csm_arguments` 动态库。以下示例都基于
`include/csm_arguments.h` 的公开声明，统一用下面的错误检查辅助函数：

```c
#include <csm_arguments.h>

#include <stdio.h>
#include <stdlib.h>

static void check(csm_arg_status_t status)
{
    if (status != CSM_ARG_OK) {
        fprintf(stderr, "%s: %s\n", csm_arg_status_name(status), csm_arg_last_error());
        exit(EXIT_FAILURE);
    }
}
```

### SAFESTR：安全字符串

```c
int main(void)
{
    csm_arg_str_t safe = {0};
    csm_arg_str_t origin = {0};

    check(csm_arg_make_string_arguments_safe(
        csm_arg_str_view_cstr("a,b;c"), 0, &safe));
    printf("%.*s\n", (int)safe.len, safe.data); /* <SafeStr>a%2Cb%3Bc */

    check(csm_arg_revert_arguments_safe_string(
        csm_arg_str_view_of(safe.data, safe.len), 0, &origin));
    printf("%.*s\n", (int)origin.len, origin.data); /* a,b;c */

    csm_arg_str_free(&origin);
    csm_arg_str_free(&safe);
    return 0;
}
```

### ERRSTR：错误簇

```c
int main(void)
{
    csm_arg_str_t argument = {0};
    csm_arg_error_t error = {0};

    check(csm_arg_convert_error_to_argument(
        1, -1, csm_arg_str_view_cstr("文件未找到"), &argument));
    printf("%.*s\n", (int)argument.len, argument.data);
    /* <ErrStr>[Error: -1]文件未找到 */

    check(csm_arg_convert_argument_to_error(
        csm_arg_str_view_of(argument.data, argument.len), &error));
    printf("status=%d code=%d source=%.*s\n",
           error.status, (int)error.code,
           (int)error.source.len, error.source.data);

    csm_arg_error_free(&error);
    csm_arg_str_free(&argument);
    return 0;
}
```

### HEXSTR：variant 十六进制串

```c
int main(void)
{
    csm_arg_value_t *value = csm_arg_value_error(1, -1, csm_arg_str_view_cstr("boom"));
    csm_arg_str_t hex = {0};
    csm_arg_hexstr_result_t result = {0};

    check(csm_arg_convert_data_to_hexstr(value, NULL, NULL, 0, &hex));
    printf("%.*s\n", (int)hex.len, hex.data);

    check(csm_arg_convert_hexstr_to_data(
        csm_arg_str_view_of(hex.data, hex.len), 1, &result));
    printf("type=0x%02X attrs=%zu\n",
           (unsigned)csm_arg_type_code(result.type), result.attribute_count);

    csm_arg_hexstr_result_free(&result);
    csm_arg_str_free(&hex);
    csm_arg_value_release(value);
    return 0;
}
```

### API String：按类型编解码数组、枚举与簇

```c
static void push_array(csm_arg_value_t *array, csm_arg_value_t *item)
{
    check(csm_arg_value_array_append(array, item));
    csm_arg_value_release(item);
}

static void push_field(csm_arg_value_t *cluster, const char *name,
                       csm_arg_value_t *value)
{
    check(csm_arg_value_cluster_append(cluster, csm_arg_str_view_cstr(name), value));
    csm_arg_value_release(value);
}

static csm_arg_type_t *make_record_type(void)
{
    csm_arg_str_view_t items[2];
    csm_arg_type_t *dbl = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
    csm_arg_type_t *values_type = csm_arg_type_array(dbl, 1);
    csm_arg_type_t *mode_type;
    csm_arg_type_t *record_type;
    csm_arg_field_t fields[2];

    items[0] = csm_arg_str_view_cstr("alpha");
    items[1] = csm_arg_str_view_cstr("beta");
    mode_type = csm_arg_type_enum(CSM_ARG_TYPE_ENUM_U8, items, 2);

    fields[0].name = csm_arg_str_view_cstr("mode");
    fields[0].type = mode_type;
    fields[1].name = csm_arg_str_view_cstr("values");
    fields[1].type = values_type;
    record_type = csm_arg_type_cluster(fields, 2);

    csm_arg_type_release(mode_type);
    csm_arg_type_release(values_type);
    csm_arg_type_release(dbl);
    return record_type;
}

int main(void)
{
    csm_arg_type_t *record_type = make_record_type();
    csm_arg_value_t *record = csm_arg_value_cluster();
    csm_arg_value_t *values = csm_arg_value_array();
    csm_arg_str_t text = {0};
    csm_arg_value_t *decoded = NULL;

    push_array(values, csm_arg_value_float(1.5));
    push_array(values, csm_arg_value_float(2.5));
    push_field(record, "mode", csm_arg_value_int(1));
    push_field(record, "values", values);

    check(csm_arg_convert_data_to_api_string_arguments(record, record_type, &text));
    printf("%.*s\n", (int)text.len, text.data); /* {mode:beta;values:[1.5,2.5]} */

    check(csm_arg_convert_api_string_arguments_to_data(
        csm_arg_str_view_of(text.data, text.len), record_type, record, &decoded));

    csm_arg_value_release(decoded);
    csm_arg_str_free(&text);
    csm_arg_value_release(record);
    csm_arg_type_release(record_type);
    return 0;
}
```

### MassData：共享缓冲区引用

```c
int main(void)
{
    /* LabVIEW 扁平化 1D DBL：大端 U32 元素数（array Size） + 大端 DBL 元素 */
    static const uint8_t payload[] = {
        0x00, 0x00, 0x00, 0x02,
        0x3F, 0xF8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, /* 1.5 */
        0xC0, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00  /* -2.5 */
    };
    csm_arg_str_t argument = {0};
    csm_arg_bytes_t data = {0};
    csm_arg_str_t data_type = {0};

    check(csm_arg_convert_massdata_to_argument_with_datatype(
        payload, sizeof(payload), csm_arg_str_view_cstr("1D DBL"), &argument));
    printf("%.*s\n", (int)argument.len, argument.data);
    /* <MassData>Start:0;Size:20;DataType:1D DBL */

    check(csm_arg_convert_argument_to_massdata(
        csm_arg_str_view_of(argument.data, argument.len), &data));
    check(csm_arg_massdata_data_type_string(
        csm_arg_str_view_of(argument.data, argument.len), &data_type));
    printf("size=%zu data_type=%.*s\n",
           data.len, (int)data_type.len, data_type.data);

    csm_arg_str_free(&data_type);
    csm_arg_bytes_free(&data);
    csm_arg_str_free(&argument);
    return 0;
}
```

## 与 LabVIEW VI 的对应

编解码函数按 LabVIEW VI 命名，一一对应，没有别名：

| C 函数 | LabVIEW VI |
| --- | --- |
| `csm_arg_make_string_arguments_safe` | `CSM - Make String Arguments Safe.vi` |
| `csm_arg_revert_arguments_safe_string` | `CSM - Revert Arguments-Safe String.vi` |
| `csm_arg_convert_error_to_argument` | `CSM - Convert Error to Argument.vi` |
| `csm_arg_convert_argument_to_error` | `CSM - Convert Argument to Error.vi` |
| `csm_arg_convert_data_to_hexstr` | `CSM - Convert Data to HexStr.vi` |
| `csm_arg_convert_hexstr_to_data` | `CSM - Convert HexStr to Data.vi` |
| `csm_arg_convert_massdata_to_argument` | `CSM - Convert MassData to Argument.vim` |
| `csm_arg_convert_massdata_to_argument_with_datatype` | `CSM - Convert MassData to Argument With DataType.vim` |
| `csm_arg_convert_argument_to_massdata` | `CSM - Convert Argument to MassData.vim` |
| `csm_arg_massdata_data_type_string` | `CSM - MassData Data Type String.vi` |
| `csm_arg_config_massdata_parameter_cache_size` | `CSM - Config MassData Parameter Cache Size.vi` |
| `csm_arg_massdata_parameter_status` | `CSM - MassData Parameter Status.vi` |
| `csm_arg_argument_type` | `CSM - Argument Type.vi` |
| `csm_arg_convert_data_to_api_string_arguments` | `Data To API String Arguments.vi` |
| `csm_arg_convert_api_string_arguments_to_data` | `Convert API String Arguments to Data(variant).vi` |

VI 的 `error in` / `error out` 由返回码 `csm_arg_status_t` 与 `csm_arg_last_error()` 承载；
类型、值与 variant 格式层因 C 没有内置动态类型与异常，另提供显式类型描述符、值对象与
variant 编解码入口，见 [`docs/c-api.md`](docs/c-api.md)。

## C 接口约定

本库受 C 语言与类型系统约束，对外接口遵循以下约定；各语言封装直接继承这些行为：

- **错误处理没有异常**：C 接口统一返回 `csm_arg_status_t`。所有数据与格式错误返回
  `CSM_ARG_ERROR_FORMAT`，空指针等调用错误返回 `CSM_ARG_ERROR_INVALID_ARGUMENT`，
  分配失败返回 `CSM_ARG_ERROR_NO_MEMORY`，MassData 共享核心故障返回
  `CSM_ARG_ERROR_FORMAT` 并在消息中注明核心状态；错误详情从 `csm_arg_last_error()` 读取。
- **长度限定字节串**：输入是以 `csm_arg_str_view_t` / `csm_arg_bytes_view_t` 表示的
  指针加长度视图，不做 NUL 结尾假设，也可包含内嵌 NUL；输出是调用方拥有的
  `csm_arg_str_t` / `csm_arg_bytes_t`（内容额外以 NUL 结尾但不计入 `len`），用
  `csm_arg_str_free()` / `csm_arg_bytes_free()` 释放。大小写与空白语义只按 ASCII 处理：
  关键字比较仅 ASCII 大小写不敏感，裁剪仅 ASCII 空白（空格、制表、回车、换行、垂直制表、
  换页），不做 Unicode 大小写折叠或 Unicode 空白裁剪，非 ASCII 字节按原样保留。
- **整数为 64 位**：值模型只有有符号 `int64_t` 与无符号 `uint64_t` 两种，用
  `csm_arg_value_is_unsigned()` 区分。API String 整数文本按 64 位范围解析，超出 64 位
  可表示范围的文本与超出无符号 64 位上界的值按 `CSM_ARG_ERROR_FORMAT` 拒绝，`U64`
  最大值以无符号值承载。
- **时间戳是 128 位结构**：使用 `csm_arg_timestamp_t`（1904-01-01T00:00:00Z 起算的秒数
  与 2^-64 秒小数）；API String 解码返回 `CSM_ARG_VALUE_TIMESTAMP` 值；空串取当前时间。
- **簇的值模型**：簇用 `CSM_ARG_VALUE_CLUSTER`（可携带字段名）或
  `CSM_ARG_VALUE_ARRAY`（按位置）表达；解码簇返回带字段名的 `CSM_ARG_VALUE_CLUSTER`。
- **枚举正则匹配为内置子集**：枚举匹配使用库内置的正则子集，支持字面量、`.`、字符类、
  `*` `+` `?` `{m,n}`、分组、分支、锚点与转义；不支持的正则语法按「模式非法」处理，
  回退为不区分大小写的子串匹配。
- **时间格式串支持常用指令子集**：支持常用 `strftime` / `strptime` 指令（`%Y`、`%y`、
  `%m`、`%d`、`%H`、`%I`、`%M`、`%S`、`%f`、`%p`、`%j`、`%a`、`%A`、`%b`、`%B`、
  `%z`、`%Z`、`%%` 等），无时区信息的自定义格式文本按本机时区解释与写出。
- **MassData 只链接共享核心**：动态链接随仓分发的 `csm_massdata` 库（ABI v2），
  与 LabVIEW 等使用同一共享库的进程共享区域；没有进程内环形缓冲区回退，也没有后端
  切换环境变量。
- **类型推导规则**：`csm_arg_type_infer()` 对有符号整数推导为 `I32`，对无符号整数推导为
  `U32`（值不超过 `UINT32_MAX`）或 `U64`（超过 `UINT32_MAX`）。

各编码方案的细节（关键字表、SAFESTR 还原只处理关键字与 `%25`、ERRSTR 不报错规则、
HEXSTR 完整 blob、API String 各类型文本语法、MassData 引用解析与缓存语义）见
[`docs/argument-encoding.md`](docs/argument-encoding.md)、
[`docs/variant-binary-format.md`](docs/variant-binary-format.md) 与
[`docs/c-api.md`](docs/c-api.md)。

## 线程安全

- 库内没有可变的进程级全局状态；`csm_arg_last_error()` 使用线程局部缓冲区，每个线程只读写自己的消息。
- 类型对象不可变、值对象在构建完成后只读；两者的引用计数为原子操作，可跨线程共享并并发
  `csm_arg_type_retain()` / `csm_arg_type_release()` 与 `csm_arg_value_retain()` /
  `csm_arg_value_release()`。
- `csm_arg_value_array_append()` 与 `csm_arg_value_cluster_append()` 修改集合本身；同一对象上的追加须单线程或由调用方加锁。
- MassData 共享核心自带进程内与跨进程锁；API String 的本地时间转换依赖 CRT 时区状态，修改 `TZ` 后按平台调用 `_tzset()` 或 `tzset()`，不要在其他线程转换本地时间时并发修改 `TZ`。
- 完整契约见 [`docs/c-api.md`](docs/c-api.md)；`tests/test_thread_safety.c` 覆盖错误消息隔离、共享对象引用计数与并发编解码。

## 兼容性

CI 构建并提交到 `lib/` 的共享库按较低的系统基线构建，并在构建阶段自动检查，避免把新系统库依赖带入
下游进程：

| 平台 | 产物 | 最低环境 | 运行时加载依赖 |
| --- | --- | --- | --- |
| Linux x64 | `libcsm_arguments.x64.so` | glibc 2.17 及以上（RHEL 7+、Debian 8+、Ubuntu 13.10+，含 Ubuntu 22.04、Debian 12、RHEL 8/9、Alibaba Cloud Linux 3） | `libcsm_massdata.x64.so.1` 及系统库 `libc.so.6`、`libm.so.6`、`libpthread.so.0`、`ld-linux-x86-64.so.2` |
| NILRT x64 | `libcsm_arguments.nilrt-x64.so` | NI Linux Real-Time 2017 x64 SDK ABI | 同目录的 `libcsm_massdata.nilrt-x64.so.1` 及目标系统库 |
| Windows x64 / x86 | `libcsm_arguments.x64.dll` / `libcsm_arguments.x86.dll`（MinGW 产物；MSVC 构建为 `csm_arguments.*.dll`） | Windows Vista 及以上（PE 子系统与 OS 版本 6.00） | 对应架构的 `csm_massdata.*.dll`、系统库 `KERNEL32.dll` 和 `msvcrt.dll` |

- Linux 产物由 `scripts/zig-cc.sh` 驱动 Zig 自带 clang，以 `x86_64-linux-gnu.2.17` 为目标
  编译；`scripts/check_linux_glibc.sh 2.17 <库>` 检查 `GLIBC_*` 符号版本上限，
  `scripts/check_linux_runtime_deps.sh <库>` 限制 `NEEDED` 为上表依赖。
- NILRT 使用 [`build-nilrt`](https://github.com/NEVSTOP-LAB/build-nilrt) 的工具链交叉编译
  `csm_arguments`，与随仓分发的 Linux x64 MassData 一起打包。两个共享库均放在 `lib/`
  根目录，部署时保持原文件名并放在同一目录。
- Windows 产物用 w64devkit MinGW 构建并静态链接 libgcc，PE 子系统/OS 版本固定为 6.00；
  `scripts/check_windows_runtime_deps.ps1 -Path <dll...>` 检查导入表与 PE 版本。
- 复现命令、构建环境与 CI 矩阵见 [`docs/development.md`](docs/development.md)。

> [!NOTE]
> 运行时需同时部署匹配平台与架构的 MassData 库和 `csm_arguments` 库。
> 各平台均使用随仓分发的预编译 MassData。

## 构建与测试

需要 CMake 3.16 及以上、C11 编译器（Windows MSVC 或 MinGW-w64，Linux GCC/Clang）：
源码使用 MSVC 时自动设置 `/utf-8` 与静态 CRT（`/MT`、Debug 下 `/MTd`）。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

构建产物位于 `build/bin`（动态库与测试可执行文件）和 `build/lib`（Windows 导入库）；
可分发的 `csm_arguments` 动态库、导入库及匹配的 MassData 运行库会复制到仓库根目录
`lib/`。`lib/` 中跟踪 CI 提交到 `main` 的五组产物，本地构建会覆盖同名文件。
测试默认随 `BUILD_TESTING` 开启，可用 `-DBUILD_TESTING=OFF` 关闭。
各平台与 CI 矩阵见 [`docs/development.md`](docs/development.md)。

## 文件布局

| 路径 | 职责 |
| --- | --- |
| `include/csm_arguments.h` | 公共总头，包含 `include/csm_arguments/*.h` |
| `include/csm_arguments/base.h` | 状态码、错误查询、字节串与字符串视图/所有权 |
| `include/csm_arguments/protocol.h` | 参数类型标记提取与拆分 |
| `include/csm_arguments/safe_str.h` | SAFESTR 安全字符串编解码 |
| `include/csm_arguments/error_str.h` | ERRSTR 错误簇参数字符串编解码 |
| `include/csm_arguments/hex_str.h` | HEXSTR variant 十六进制串编解码 |
| `include/csm_arguments/mass_data.h` | MassData 共享缓冲区引用与状态接口 |
| `include/csm_arguments/datatypes.h` | `csm_arg_timestamp_t`、`csm_arg_error_t` |
| `include/csm_arguments/value.h` | 类型描述符、值对象与类型推导 |
| `include/csm_arguments/variant.h` | variant 二进制 TD、blob、数据区与路径编解码 |
| `include/csm_arguments/api_string.h` | CSM API String 编解码入口 |
| `src/` | 实现文件，`src/internal.h` 为内部契约 |
| `src/third_party/csm_massdata/` | MassData 头文件、各平台预编译库与许可 |
| `lib/` | Linux、Windows、NILRT 可分发动态库，由 `main` 的 CI 提交 |
| `tests/` | C 单元测试、边界测试、LabVIEW 实测样本（`tests/samples/`）与测试构造器 |
| `tools/` | MassData 二进制更新脚本 |
| `scripts/` | 兼容性构建与产物检查脚本（Zig glibc 2.17、glibc/PE 基线、运行时依赖） |
| `docs/` | 格式说明、C 接口文档、多语言封装指南、开发与验证记录 |
| `.github/workflows/` | CI 构建与测试矩阵、MassData 自动更新 |

## 文档索引

| 文档 | 内容 |
| --- | --- |
| [`docs/argument-encoding.md`](docs/argument-encoding.md) | 编码方案与 CSM API String 文本格式 |
| [`docs/variant-binary-format.md`](docs/variant-binary-format.md) | LabVIEW variant 二进制结构与 C API 入口 |
| [`docs/c-api.md`](docs/c-api.md) | C 接口详细说明、所有权、校验清单与 LabVIEW VI 映射 |
| [`docs/wrapper-guide.md`](docs/wrapper-guide.md) | 其他语言封装动态库的约定：导出、调用、所有权、错误与线程 |
| [`docs/development.md`](docs/development.md) | 仓库布局、构建、测试矩阵、扩展与核心更新 |
| [`docs/labview-verification.md`](docs/labview-verification.md) | LabVIEW 实测基线、结论与差异 |
| [`CONTRIBUTING.md`](CONTRIBUTING.md) | 环境、构建测试、提交约定与扩展流程 |

## 许可

MIT，见 [`LICENSE`](LICENSE)。
