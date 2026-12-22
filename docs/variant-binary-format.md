# LabVIEW variant 二进制结构

`HEXSTR` 参数的载荷是 LabVIEW variant 的完整内存映像。本文描述该结构以及 C 侧读写入口。
格式由 LabVIEW 2026 (64-bit) 实测得到，验证来源见
[`labview-verification.md`](labview-verification.md)。

字节序一律为**大端**（network order）。

## C API 入口

二进制格式层由 `include/csm_arguments/variant.h` 声明，值模型由
`include/csm_arguments/value.h` 声明：

| 函数 | 作用 |
| --- | --- |
| `csm_arg_build_td(type, td_bytes)` | 把类型描述符编码为独立 TD 字节串（输出用 `csm_arg_bytes_free()` 释放） |
| `csm_arg_parse_td(data, size, offset, type, next_offset)` | 从字节串 `offset` 处解析独立 TD，返回拥有的类型（用 `csm_arg_type_release()` 释放）与下一偏移 |
| `csm_arg_build_record_table(type, records, record_count, root_index)` | 把类型展开为 blob 中的后序 TD 记录表 |
| `csm_arg_parse_record_table(data, size, offset, record_count, root, next_offset)` | 解析 `record_count` 条记录并链接为根类型 |
| `csm_arg_build_record(type, child_indices, child_count, record)` | 编码单条记录，子记录由下标引用 |
| `csm_arg_build_blob(value, type, attributes, attribute_count, blob)` | 把值编码为完整 variant blob；`type` 可为 `NULL`（按值推导），`attributes` 为可选属性列表 |
| `csm_arg_parse_blob(data, size, offset, parsed)` | 解析完整 blob 为 `csm_arg_parsed_variant_t`（类型、数据区视图、属性视图）；用 `csm_arg_parsed_variant_free()` 释放 |
| `csm_arg_blob_size(data, size, offset, blob_size)` | 量出 `offset` 处完整 blob 的字节数 |
| `csm_arg_decode_blob(data, size, offset, value, type, attributes, attribute_count)` | 解析并解码完整 blob 为值、类型与属性；值/类型用 `csm_arg_value_release()` / `csm_arg_type_release()`，属性数组用 `csm_arg_decoded_attributes_free()` |
| `csm_arg_split_blob(data, size, offset, type, payload)` | 取出根类型与数据区视图（`type` 拥有，`payload` 指向输入缓冲区） |
| `csm_arg_encode_data(type, value, data)` | 只编码数据区为字节串 |
| `csm_arg_decode_data(type, data, size, offset, value, next_offset)` | 只从 `offset` 处解码数据区为值，返回下一偏移 |
| `csm_arg_path_components(text, components)` / `csm_arg_components_to_path(components, count, text)` | 路径文本与 LabVIEW 路径分量互转；`csm_arg_str_list_free()` 释放分量列表 |
| `csm_arg_empty_variant_blob()` | 返回 20 字节空 variant blob 的借用只读视图 |

`csm_arg_convert_data_to_hexstr()` / `csm_arg_convert_hexstr_to_data()` 在完整 blob 外包装
`<HEXSTR>` 十六进制文本，见 [`argument-encoding.md`](argument-encoding.md)。所有解析与编码
校验失败返回 `CSM_ARG_ERROR_FORMAT`，错误信息写入 `csm_arg_last_error()`。

## 完整 blob

```text
FlattenedVariant :=
    u32  cookie            ; 恒为 26 00 80 00
    u32  n_records         ; TD 记录条数
    TDRecord[n_records]    ; 记录表：子记录在前，根记录最后
    u16  n_roots           ; 恒为 1
    u16  n_links           ; 恒为 n_records - 1
    <data>                 ; 数据区，长度由根 TD 推算
    u32  n_attributes
    Attribute[n_attributes]
```

```text
Attribute := u32 name_length | name_bytes | FlattenedVariant
```

属性值本身又是一个完整 blob，可以再带属性。数据区之后即使没有属性也必须有
`n_attributes` 字段（4 字节 0）。

空 variant blob 为 20 字节：

```text
26 00 80 00 | 00 00 00 01 | 00 04 00 00 | 00 01 | 00 00 | 00 00 00 00
cookie        n_records     根记录 Null    n_roots n_links  n_attributes
```

C 侧 `csm_arg_empty_variant_blob()` 返回该字节序列的借用视图；`CSM_ARG_VALUE_BYTES` /
`csm_arg_type_variant()` 携带嵌套变体时，其值就是一个完整 blob。

## 类型码

| 码 | 类型 | 数据区长度 |
| --- | --- | --- |
| `00` | Null（空 variant） | 0 |
| `01` / `02` / `03` / `04` | I8 / I16 / I32 / I64 | 1 / 2 / 4 / 8 |
| `05` / `06` / `07` / `08` | U8 / U16 / U32 / U64 | 1 / 2 / 4 / 8 |
| `09` / `0A` / `0B` | SGL / DBL / EXT | 4 / 8 / 16 |
| `0C` / `0D` / `0E` | CSG / CDB / CXT | 8 / 16 / 32 |
| `15` / `16` / `17` / `18` | 枚举 U8 / U16 / U32 / U64 | 1 / 2 / 4 / 8 |
| `19`–`1E` | 带物理单位的 SGL / DBL / EXT / CSG / CDB / CXT（未实现，编码解码都拒绝） | — |
| `21` | Boolean | 1 |
| `30` / `32` / `33` | String / Path / Pict | 变长 |
| `37` | DAQ（公开资料与 openG 枚举，本机未实测；未实现，编码解码都拒绝） | — |
| `40` | Array | 变长 |
| `50` | Cluster | 变长 |
| `53` | Variant（嵌套 blob） | 变长 |
| `54` | Waveform / Timestamp（由子类型区分） | 见下 |
| `70` | Refnum | 4 |
| `F1` | Typedef 记录（仅出现在 blob 记录表中，如 Image data 簇 `imagedata.ctl`；见下文） | 同内层簇 |

类型码 `≤ 0x1F` 属于数值族。未列出的类型码不属于支持范围，遇到时返回
`CSM_ARG_ERROR_FORMAT`。`EXT`（`0x0B`）、`CXT`（`0x0E`）与 `0x19..0x1E`、`0x37` 可被
类型表识别但编码与解码都拒绝；Refnum 与 `uint64` 枚举无法与 LabVIEW 2026 互操作。

## 类型描述符（TD）

独立形式：

```text
TD :=
    u16  total_size        ; 本 TD 的总字节数（含本字段），恒为偶数
    u8   flags             ; bit6(0x40) 置位表示带名字
    u8   type_code
    <type_specific>
    [name]
```

`type_specific` 取值：

| 类型 | 内容 |
| --- | --- |
| 数值族、Boolean、Refnum | 无 |
| String / Path / Pict | `i32 size`，实测为 `FF FF FF FF`（变长） |
| 枚举 | `u16 item_count` + `item_count` 个 pstring 项名 |
| Array | `u16 ndims` + `ndims × i32 维度尺寸`（实测 `-1`）+ 元素 TD |
| Cluster | `u16 field_count` + `field_count` 个字段 TD |
| Variant | 无 |
| Waveform / Timestamp | `u16 sub_type` + 内层簇 TD |

名字为 pstring（`u8` 长度 + 内容，无结束符）。补齐规则：

- 名字 pstring 落在 TD 内的**偶数偏移**上，必要时在名字前插 1 个 `00`。
- `total_size` 恒为偶数，必要时在末尾补 1 个 `00`。

两条规则各自独立，可能同时出现。

C 侧类型描述符构造与查询函数都在 `value.h`：`csm_arg_type_numeric()`、
`csm_arg_type_boolean()`、`csm_arg_type_string()`、`csm_arg_type_path()`、
`csm_arg_type_picture()`、`csm_arg_type_refnum()`、`csm_arg_type_variant()`、
`csm_arg_type_timestamp()`、`csm_arg_type_error_cluster()`、`csm_arg_type_array()`、
`csm_arg_type_cluster()`、`csm_arg_type_enum()`、`csm_arg_type_waveform()`、
`csm_arg_type_named()`、`csm_arg_type_copy()`、`csm_arg_type_retain()`。类型对象不可变、
引用计数，创建与解析返回调用方持有的引用，用 `csm_arg_type_release()` 释放。

### 子类型 0x54

| 子类型 | 含义 | 内层簇 TD |
| --- | --- | --- |
| `0x0003` | Waveform | `{t0: Timestamp, dt: DBL, Y: Array{DBL}, error: {status Boolean, code I32, source String}, attributes: Variant}`；实测独立 TD 134 字节 |
| `0x0006` | Timestamp | 4 个无名 I32 |

子类型既不是 `0x0003` 也不是 `0x0006` 时返回 `CSM_ARG_ERROR_FORMAT`。

## blob 记录

blob 记录与独立 TD 有两条差别：

1. **数值族（`0x01..0x1F`）在 `type_specific` 之后插入 1 个 `00` 字节**，`size` 相应 +1。
   名字与补齐的位置相对独立 TD 整体后移 1 字节，因此记录长度可能为奇数。
   例：命名 I32 的独立 TD 为 `00 0A 40 03 04 6B 69 33 32 00`，记录为
   `00 0B 40 03 00 04 6B 69 33 32 00`。
2. **容器不再内联子 TD，改为 `u16` 子记录索引**：Array 为 1 个元素索引，
   Cluster 为 `field_count` 个字段索引。
3. **`0x54` 记录不含内层簇 TD**，`type_specific` 只有 `u16 sub_type`。

因此记录表按后序排列：子记录在前，根记录是最后一条。记录引用的下标必须小于当前记录
下标，违反时返回 `CSM_ARG_ERROR_FORMAT`。

### 0xF1 typedef 记录

`0xF1` 只出现在 blob 记录表中，包装一个内层簇记录：

```text
TypedefRecord :=
    u16  total_size       ; 本条 F1 记录的总字节数
    u8   flags            ; 实测为 00
    u8   type_code        ; F1
    u32  typedef_id0
    u32  typedef_id1
    u8   control_len
    control_len bytes control_name   ; pstring 控件名，无对齐补齐
    <inner cluster record>           ; 0x50 簇记录
```

内层簇记录自声明的 `size` 比物理长度多 4 字节，记录边界只按外层 `F1` 的 `total_size`
前进。内层簇的字段以 `u16` 子记录索引引用更早的记录，链接规则与普通 Cluster 记录相同。

解码后得到的值是该内层簇的值，类型是内层簇类型；类型对象在内部保留 typedef 元数据
（控件名与两个 `u32`）。用同一类型重新编码 blob 记录表时恢复 `F1` 记录，并逐字节还原
原始 blob。独立 TD（`csm_arg_build_td()` / `csm_arg_parse_td()`）始终表示解开 typedef
后的簇，不含 `F1`；独立 TD 解析遇到 `F1` 返回 `CSM_ARG_ERROR_FORMAT`。`csm_arg_type_equal()`
按解开 typedef 后的结构比较。

记录表允许共享子记录（例如 Image data 的 `image` 与 `mask` 两个数组引用同一条 `U8`
记录）。构建记录表时，同一类型对象重复出现会复用已输出的记录下标，从而保持 LabVIEW
原始记录的共享关系。

## 数据区

| 类型 | 布局 |
| --- | --- |
| Null | 无 |
| 定长数值 / Boolean / Refnum / 枚举 | 大端定长 |
| String | `i32 length` + 内容字节 |
| Path | `"PTH0"` + `u32 rest_size` + `u32 component_count` + 若干 `u8 length + 内容` |
| Array | `ndims × i32 该维元素个数` + 元素顺序排列（行优先） |
| Cluster | 各字段按 TD 顺序连续排列，无对齐填充 |
| Variant | 内层完整 blob |
| Timestamp | 大端 `i64` 秒（1904-01-01T00:00:00Z 起算）+ 大端 `u64` 小数（单位 2^-64 秒） |
| Waveform | `t0(16) + dt(8) + i32 元素个数 + Y 元素 + error(1+4+4+len) + attributes(内层 blob)` |

波形（含波形数组的元素）的数据区含变长字段（`error.source` 与 `attributes`），只能按字段
顺序解析，不能按固定长度步进到下一条。`error` 按 `{status Boolean, code I32, source
String}` 的字节布局出现；`attributes` 是完整 variant blob。

Path 的 `rest_size` 覆盖“段数 + 各段”，不含 `"PTH0"` 与自身。Windows 盘符作为第一个
分量且不带冒号（`C:\temp\a.txt` → `["C", "temp", "a.txt"]`）。

C 侧值模型与数据区的对应：`CSM_ARG_VALUE_NULL`、`CSM_ARG_VALUE_BOOL`、
`CSM_ARG_VALUE_INT`（有符号/无符号由 `csm_arg_value_is_unsigned()` 区分）、
`CSM_ARG_VALUE_FLOAT`、`CSM_ARG_VALUE_COMPLEX`、`CSM_ARG_VALUE_STRING`、
`CSM_ARG_VALUE_BYTES`、`CSM_ARG_VALUE_ARRAY`、`CSM_ARG_VALUE_CLUSTER`、
`CSM_ARG_VALUE_TIMESTAMP`、`CSM_ARG_VALUE_WAVEFORM`。错误簇是字段为
`status`、`code`、`source` 的 `CSM_ARG_VALUE_CLUSTER`；波形值是
`CSM_ARG_VALUE_WAVEFORM`，访问器 `csm_arg_value_waveform_get()` 返回
`const csm_arg_waveform_t *`。

## 解析边界

数据由 LabVIEW 经 CSM 参数送进来，可能被截断或被人为构造，解析侧对每一次读取都做校验：

| 检查 | 触发条件 | 结果 |
| --- | --- | --- |
| 读取范围 | `offset + length` 超出输入字节串 | `CSM_ARG_ERROR_FORMAT` |
| 长度前缀 | 负数，或超过剩余字节 | `CSM_ARG_ERROR_FORMAT` |
| 计数（记录数、字段数、项数、元素个数、属性个数、路径分量数） | 负数，或按“每项至少占多少字节”折算后超出剩余字节 | `CSM_ARG_ERROR_FORMAT` |
| 数组与波形元素个数 | 元素的数据区长度可能为 0 且个数非零 | `CSM_ARG_ERROR_FORMAT` |
| 簇字段与元素个数 | 负数或超过剩余字节 | `CSM_ARG_ERROR_FORMAT` |
| 记录引用 | 子记录下标不小于自身下标（违反后序排列） | `CSM_ARG_ERROR_FORMAT` |
| 记录表链接出的类型深度 | 超过 64 层 | `CSM_ARG_ERROR_FORMAT` |
| blob 头部 | cookie 不匹配、记录数为 0、`n_roots` 不为 1、`n_links` 不等于「记录数 − 1」 | `CSM_ARG_ERROR_FORMAT` |
| `0x54` 子类型 | 不是 `0x0003`（Waveform）或 `0x0006`（Timestamp） | `CSM_ARG_ERROR_FORMAT` |
| 嵌套深度 | 超过 64 层 | `CSM_ARG_ERROR_FORMAT` |
| 属性个数 | 超过 65536 | `CSM_ARG_ERROR_FORMAT` |
| 类型码 | 不在类型表中 | `CSM_ARG_ERROR_FORMAT` |
| `F1` 出现位置 | 独立 TD 中出现 `F1` | `CSM_ARG_ERROR_FORMAT` |
| `F1` 内层记录 | 类型码不是 `0x50` 簇，或内层声明 `size` 不等于物理长度 + 4 | `CSM_ARG_ERROR_FORMAT` |
| `F1` 控件名 / 两个 `u32` | 越过外层记录的 `total_size` 边界 | `CSM_ARG_ERROR_FORMAT` |

计数按“每个元素至少占多少字节”折算，因此声明一个极大的计数不会变成长时间循环或大块
分配。嵌套深度按**链接出的类型**累计，而不是按递归深度。记录表用子记录下标表达嵌套。

`csm_arg_parse_blob()`、`csm_arg_blob_size()`、`csm_arg_decode_blob()`、
`csm_arg_parse_td()`、`csm_arg_parse_record_table()`、`csm_arg_decode_data()` 与 `csm_arg_split_blob()` 走同一套校验，
嵌套 variant、波形 attributes 与 variant attributes 都经过它。所有失败返回
`CSM_ARG_ERROR_FORMAT`，调用方无需区分具体拒绝原因即可统一处理。

## 编码边界

编码侧复用同一套上限，不产出解码器读不回来的字节：

| 检查 | 触发条件 | 结果 |
| --- | --- | --- |
| 嵌套深度 | `csm_arg_encode_data()` 与 `csm_arg_build_blob()` 的递归深度超过 64 层 | `CSM_ARG_ERROR_FORMAT` |
| variant 值 | 波形 `attributes`、变体类型值与变体属性收到的字节不是一个完整合法的 blob | `CSM_ARG_ERROR_FORMAT` |
| 取值 | 与声明类型不符的值（标量种类、簇字段个数、序列形状、整数范围等） | `CSM_ARG_ERROR_FORMAT` |
| 属性个数 | 属性列表个数超过 65536 | `CSM_ARG_ERROR_FORMAT` |

「编码成功」隐含「同一类型可以解码」。24 个 LabVIEW 实测样本的数据区都按原类型逐字节
还原。

## 参考样本

```text
I32 = 1（无名），25 字节
26 00 80 00 | 00 00 00 01 | 00 05 00 03 00 | 00 01 00 00 | 00 00 00 01 | 00 00 00 00

Cluster{String s, I32 n} = ("AB", 1)，59 字节
26 00 80 00 | 00 00 00 03
00 0A 40 30 FF FF FF FF 01 73            [0] String 名 "s"
00 07 40 03 00 01 6E                     [1] I32 名 "n"
00 10 40 50 00 02 00 00 00 01 05 6B 63 6C 73 74   [2] Cluster，2 个字段，名 "kclst"
00 01 00 02 | 00 00 00 02 41 42 00 00 00 01 | 00 00 00 00
```

仓库 `tests/samples/variant_samples.h` 中的 24 个样本（`blob_hex`、`data_hex`、`td_hex`）、
`tests/samples/poc_variant_samples.h` 中的 40 个 blob 与 `tests/samples/type_cases.h` 中的
HEXSTR 样本可直接用于字节级回归。
