# LabVIEW 侧验证

C 实现是核心实现，其他语言的模块通过封装其动态库复用同一套编解码（见
[`wrapper-guide.md`](wrapper-guide.md)），因此 C 实现的正确性基线只有一份：LabVIEW 2026
(64-bit) 上的实测样本。

验证方式：

- 用探针 VI 在 LabVIEW 2026 (64-bit) 上运行，把结果读回后固化为 `tests/samples/*.h`。
- C 测试把 C 实现的输出与这些固定基线逐字节/逐字符比对，不需要安装 LabVIEW。
- 基线文件是仓库自有、手工维护的 C 头文件；本仓库不包含 LabVIEW 探针 VI。

新增或调整样本的方法见 [`development.md`](development.md)。

## C 侧基线文件

| 文件 | 内容与样本数 |
| --- | --- |
| `tests/samples/variant_samples.h` | 24 个 LabVIEW variant 样本：`blob_hex`、`data_hex`、`td_hex` |
| `tests/samples/poc_variant_samples.h` | 40 个 LabVIEW variant blob，逐字取自 `NEVSTOP-LAB/poc-variant-binary-inspector` README §6（LabVIEW 2026 64-bit 实测），按该清单编号 |
| `tests/samples/type_cases.h` | 43 个类型用例键（其中 35 个可用 AIXML 常量表达）；HEXSTR 编码样本 35 个、解码样本 43 个、`Convert Data to HexStr.vi` 样本 3 个；API String 编码样本 35 个、格式样本 140 个、往返样本 34 个、逐值编码样本 12 个；浮点编码样本 10 个；枚举匹配样本 7 个；差异清单 `LV_API_ENCODE_DIVERGENCES`（4）、`LV_API_FORMAT_DIVERGENCES`（26）、`LV_API_ROUNDTRIP_DIVERGENCES`（2） |
| `tests/samples/safestr_samples.h` | 关键字表与 `%Hex` 表各 14 项；编码样本 29 个、还原样本 36 个、字节级还原样本 6 个、编码还原往返样本 25 个；类型标记提取样本 8 个 |
| `tests/samples/errstr_samples.h` | 错误簇编码样本 22 个、解码样本 37 个、字节级解码样本 14 个、编码解码往返样本 21 个 |

`tests/labview_case_builders.h` 按这些样本的键构造公共类型与值（`lv_type(key)` /
`lv_value(key)`）；`tests/test_interop_samples.c`、`tests/test_poc_samples.c` 与
`tests/test_type_coverage.c` 直接以基线断言。

## 验证结果

### 1. variant 二进制格式（24 个数据类型样本）

覆盖：

| 分组 | 样本 |
| --- | --- |
| 定长数值 | I8 / I16 / I32 / I64 / U8 / U16 / U32 / U64 / SGL / DBL |
| 其他标量 | Boolean、String、Path、枚举 `uint8{alpha,beta,gamma}` |
| 容器 | 1D Array（I32 / U8 / Boolean / String）、2D Array(I32)、Cluster ×3、错误簇 |
| 扩展类型 | Timestamp、Waveform |

比对内容与结果：

| 比对项 | 结果 |
| --- | --- |
| `csm_arg_build_blob` 与 LabVIEW `Flatten To String` 的完整 blob | 24/24 字节一致 |
| `csm_arg_build_td` 与 `Variant To Flattened String` 的 type string | 24/24 字节一致 |
| `csm_arg_encode_data` / `csm_arg_parse_blob` 切分与 LabVIEW 的 data string | 24/24 字节一致 |
| `csm_arg_decode_blob` 解析 LabVIEW 的 blob 还原出原值与类型，再编码回原 blob | 24/24 一致 |

#### poc-variant-binary-inspector 实测 blob（40 个）

`tests/test_poc_samples.c` 用 `poc_variant_samples.h` 做编码、解码两个方向的校验：

| 比对项 | 范围 | 结果 |
| --- | --- | --- |
| `csm_arg_blob_size` 等于 blob 长度；`csm_arg_decode_blob` 解出值、类型与属性后经 `csm_arg_build_blob` 编码回原 blob；`csm_arg_build_td` / `csm_arg_parse_td` 往返类型不变 | 39 个受支持样本：标量 #1–#11、数组 #14 / #18、簇 #20 / #22 / #29、空 variant #23、嵌套 variant #24、带属性 #25、Pict #27 / #28 / #37–#48、Image data typedef #30–#34 / #36 | 39/39 字节一致 |
| 解码结果等于独立构造的期望值与类型，期望值与类型经 `csm_arg_build_blob` 编码等于实测 blob，`csm_arg_build_td` 等于 §6 表的根 TD | #1–#11、#14、#18、#20、#22–#25、#27–#29 | 全部一致 |
| §3.4 与 §6 表的独立 TD 经 `csm_arg_parse_td` 解出期望类型，期望类型经 `csm_arg_build_td` 编码回原 TD | Path `kpa`、枚举 U16 `kemu`、Array(U8/Boolean/String)、Cluster `kcl1` / `kclu8` / `kclbg` | 全部一致 |
| §6 表 #28 根 TD（21 字节）：`csm_arg_parse_td` 只消费 `total_size` 的 20 字节；blob 中该记录为 20 字节，其后是 `n_roots` `00 01` 与根索引 `00 00` | #28 | 末尾 `00` 不属于 TD |
| §6 表 #29 根 TD：等于 blob 中第 4 条记录（偏移 29，字段索引 0 / 1 / 2）与 `csm_arg_build_record` 的输出；`csm_arg_parse_td` 返回 `FORMAT`；独立形式由 `csm_arg_build_td` 给出 | #29 | 表中是记录形式 |
| Image data typedef 记录表：`csm_arg_parse_record_table` / `csm_arg_build_record_table` 双向逐字节一致；共享的 `U8` 子记录下标保留；控件名与两个 `u32` 变化后仍可逐字节还原；独立 TD 为解开 typedef 的簇且往返一致 | #30–#34、#36（`0xF1`） | 6/6 一致 |
| 不支持的类型返回 `FORMAT` | 带物理单位的 DBL #26（`0x1A`） | 返回 `FORMAT` |

> [!NOTE]
> - Pict（`0x33`）的数据区按 `i32` 长度 + 不透明绘图指令字节处理，值为字符串；C 侧不解释绘图指令。
> - Image data 的 `0xF1` typedef 记录由类型对象内部保留控件名与两个 `u32`，数据区与字段查询按解开后的簇进行；`Variant To Flattened String` 输出的独立 TD 不含 `F1`。
> - §6 表中 #28、#29 的根 TD 与 blob 不一致（见上表），两向校验使用 blob 中的记录与独立形式 TD。
> - §6.2 的小端数据不在 C 侧支持范围内。

### 2. variant 数据被 LabVIEW 接受

`LV_HEXSTR_DECODE`（43 个类型）中的 HEXSTR 参数经 `CSM - Convert HexStr to Data.vi` 读取，
再 `Flatten To String`，得到与输入完全相同的字节。这说明 LabVIEW 接受并正确重建了该
variant 数据；C 实现按同一字节格式产出与解析。

### 3. CSM 编解码 VI 的行为一致性

| 被调用的 VI | 覆盖内容 | 基线表 | 结果 |
| --- | --- | --- | --- |
| `CSM - Keywords.vi` | 关键字表与 `%Hex` 形式 | `LV_SAFESTR_KEYWORDS`、`LV_SAFESTR_KEYWORDS_PERCENT`（各 14 项） | 一致 |
| `CSM - Argument Type.vi` | 类型标记提取（含大小写与空标记） | `LV_ARGUMENT_TYPES`（8） | 一致 |
| `CSM - Make String Arguments Safe.vi` | 安全编码（含 `Ignore Argument Type`） | `LV_SAFESTR_MAKE_CASES`（29） | 一致 |
| `CSM - Revert Arguments-Safe String.vi` | 安全还原（含 `Force Convert`） | `LV_SAFESTR_REVERT_CASES`（36）、`LV_SAFESTR_REVERT_BYTES`（6） | 一致 |
| `CSM - Convert Error to Argument.vi` | 错误簇编码（含 code 为 0、关键字、`%`） | `LV_ERROR_TO_ARGUMENT`（22） | 一致 |
| `CSM - Convert Argument to Error.vi` | 错误参数解码（头部写法、标记种类、空白、越界 code、source 还原） | `LV_ARGUMENT_TO_ERROR`（37）、`LV_ARGUMENT_TO_ERROR_BYTES`（14） | 一致 |
| `CSM - Convert Data to HexStr.vi` | HEXSTR 编码 | `LV_DATA_TO_HEXSTR_CASES`（3） | 一致 |
| `CSM - Convert HexStr to Data.vi` | HEXSTR 解码 | `LV_HEXSTR_DECODE`（43） | 往返字节一致 |

### 4. CSM API String 文本

| 比对项 | 基线表 | 结果 |
| --- | --- | --- |
| 编码（Boolean、整数、浮点、String、Path、数组、簇、错误簇、枚举、时间戳） | `LV_API_ENCODE`（35） | 与 LabVIEW 输出逐字符一致，差异清单中的 4 项除外 |
| 浮点工程计数法 | `LV_FLOAT_ENCODE_CASES`（10） | 一致 |
| 枚举匹配（完整、子串、含正则元字符的枚举项、序号） | `LV_ENUM_MATCH_CASES`（7） | 与 LabVIEW 结果一致 |
| 解码（布尔词、整数、浮点、时间戳、枚举、数组、簇、Tag 模式、空串与原型） | `LV_API_FORMATS`（140） | 与 LabVIEW 结果一致，差异清单中的 26 项除外 |

整数越界的解码语义（`256` 配 U8、`-1` 配 U8、`128` 配 I8 等：解码不校验声明类型的取值范围）由
`tests/test_api_string.c` 固化。

### 5. SAFESTR / ERRSTR 双向覆盖

| 方向 | 覆盖 | 基线表 | 结果 |
| --- | --- | --- | --- |
| LabVIEW 产 → C 实现解 | Make String Arguments Safe：关键字各形态、`%`、CR/LF/Tab、路径、Tag、VISA/IVI、非 ASCII、`Ignore Argument Type` | `LV_SAFESTR_MAKE_CASES`（29） | 全部一致 |
| LabVIEW 产 → C 实现解 | Revert Arguments-Safe String：标记大小写与位置、关键字表、非关键字 `%XX`、`%25` 顺序、坏转义 | `LV_SAFESTR_REVERT_CASES`（36）、`LV_SAFESTR_REVERT_BYTES`（6） | 全部一致 |
| LabVIEW 产 → C 实现解 | Convert Error to Argument：code 边界、code=0、关键字与 `%`、非 ASCII、空描述 | `LV_ERROR_TO_ARGUMENT`（22） | 全部一致 |
| LabVIEW 产 → C 实现解 | Convert Argument to Error：头部写法、标记种类、空白、越界 code、source 还原 | `LV_ARGUMENT_TO_ERROR`（37）、`LV_ARGUMENT_TO_ERROR_BYTES`（14） | 全部一致 |
| C 实现产 → LabVIEW 解 | 安全串经 Revert（Force Convert）还原 | `LV_SAFESTR_ROUNDTRIP`（25） | 全部还原回原文本 |
| C 实现产 → LabVIEW 解 | 错误参数经 Convert Argument to Error 解析 | `LV_ARGUMENT_ERROR_ROUNDTRIP`（21） | 非零 code 全部解析回原错误簇 |

换行、制表符样本用 `Flatten To String` 读回字节，避免 XML 传输把 CR 归一为 LF。

### 6. HEXSTR 全类型双向覆盖

类型用例表共 43 个样本：

| 方向 | 覆盖 | 基线表 | 结果 |
| --- | --- | --- | --- |
| LabVIEW 产 → C 实现解 | 35 个可用 AIXML 常量表达的类型经 `Convert Data to HexStr.vi` | `LV_HEXSTR_ENCODE`（35） | 逐字节一致（`uint64` 枚举除外） |
| C 实现产 → LabVIEW 解 | 43 个类型的 HEXSTR 经 `Convert HexStr to Data.vi` 解出后展平 | `LV_HEXSTR_DECODE`（43） | 逐字节一致（`refnum`、`uint64` 枚举除外） |

复数的 AIXML `Constant` 写不出虚部（`complexsingle` / `complexdouble` 类型可用，`value`
只保留实部），HEXSTR 只在解码方向覆盖；API String 的复数编码方向由另一组探针覆盖。
`refnum`（`0x70`）与 `uint64` 枚举（`0x18`）无法经 `HEXSTR` 与 LabVIEW 2026 互操作：
LabVIEW 2026 对这两者报错，该结果已写入基线。本库可以在 C 侧编解码这两种类型，但跨
LabVIEW 互操作时需避开它们。

### 7. CSM API String 全类型双向覆盖

| 方向 | 覆盖 | 基线表 | 结果 |
| --- | --- | --- | --- |
| LabVIEW 产 → C 实现解 | 35 个类型的 `Data To API String Arguments.vi` 输出 | `LV_API_ENCODE`（35） | 31 个逐字符一致，4 个为已记录差异 |
| LabVIEW 产 → C 实现解 | 12 个典型取值的 `Data To API String Arguments.vi` 输出 | `LV_API_ENCODE_CASES`（12） | C 实现编码逐字符一致，按原型解回原值 |
| LabVIEW 产 → C 实现解 | 140 条上游演示文本形式的解码取值 | `LV_API_FORMATS`（140） | 差异清单中的 26 项为已记录差异，其余一致 |
| C 实现产 → LabVIEW 解 | 34 个类型的 C 实现文本交给 LabVIEW 解码 | `LV_API_ROUNDTRIP`（34） | 无报错，取值一致，差异清单中的 2 项除外 |

`Convert API String Arguments to Data(variant).vi` 会重建自己的变体类型（整数一律 U64、
数组元素是变体），因此解码方向只能比对取值。差异清单与原因存放在
`tests/samples/type_cases.h` 的 `LV_API_ENCODE_DIVERGENCES`、
`LV_API_FORMAT_DIVERGENCES`、`LV_API_ROUNDTRIP_DIVERGENCES` 表中；`tests/test_interop_samples.c`
要求差异清单中的每个键都存在于对应基线表且带有原因文本。

### 8. 回归基线

| 编码方案 | 基线文件 |
| --- | --- |
| SAFESTR | `tests/samples/safestr_samples.h` |
| ERRSTR | `tests/samples/errstr_samples.h` |
| HEXSTR | `tests/samples/type_cases.h` |
| CSM API String | `tests/samples/type_cases.h` |
| variant 二进制格式 | `tests/samples/variant_samples.h`、`tests/samples/poc_variant_samples.h` |

本仓库不在 CI 中运行 LabVIEW。LabVIEW 行为变化或新增覆盖类型时，按
[`development.md`](development.md) 的方法重新实测并更新基线。

## C 实现与实测不一致时的处理

C 实现以 CSM 上游文档化的行为与更严格的校验为准，因此当 LabVIEW 实测行为与上游文档不一致
时，C 实现不复刻 LabVIEW 的静默容错：

- 非零原型配空串时 LabVIEW 返回类型默认值，C 返回原型值。
- 无法解析的标量文本 LabVIEW 返回 0 不报错，C 返回 `CSM_ARG_ERROR_FORMAT`。
- 一维目标配行分隔符、非数字元素等上游标为“不正确写法”的输入 LabVIEW 静默给出错误
  结果，C 返回 `CSM_ARG_ERROR_FORMAT`。
- 未识别的布尔词 LabVIEW 返回原型值，C 返回 `CSM_ARG_ERROR_FORMAT`。
- 枚举的 `[序号][分隔符][枚举文本]` 写法 LabVIEW 不接受，C 接受。
- 无标签模式的嵌套簇 LabVIEW 按展开后的叶子顺序赋值，C 按簇结构逐字段映射。
- 空数组 LabVIEW 编码为空串，C 编码为 `[]`（LabVIEW 能正确解码 `[]`）。
- 时间戳的 `Data To API String` LabVIEW 一律输出当前时间，C 输出实际时间戳。
- 复数文本：LabVIEW 的 `Data To API String Arguments` 输出 `a +bi` / `a -bi`，其
  `Convert API String Arguments to Data` 也只在虚部符号前有空格时正确解析实部小数部分
  （无空格写法实测实部算错）；C 编码输出带空格的写法，解码两种写法都接受。
- `CSG` 解码：LabVIEW 的 `Convert API String Arguments to Data(variant).vi` 输出统一重建为
  `CDB`（双精度分量），不保留单精度类型；C 沿用 `SGL` 的解码规则收窄到单精度。
- `uint64` 枚举在 LabVIEW variant 中不可表达（常量被当作数值）；三维数组 LabVIEW 报
  `Array Dim > 2`；C 按类型表处理，三维数组拒绝。

## 实测发现的格式细节

以下细节与公开资料不一致，以 LabVIEW 实测为准（C 实现全部遵循）：

| 项 | 实测结论 |
| --- | --- |
| SAFESTR 类型标记 | CSM VI 写出的是 `<SafeStr>`，读取时对 `<SAFESTR>` 不区分大小写 |
| 关键字表 | 除文档列出的关键字外还包含制表符 `\t`（`%09`） |
| `%` 的处理 | `%` 先转义为 `%25`，且不算关键字、不触发类型标记 |
| 安全标记 | 仅在实际发生关键字替换时才添加 |
| ERRSTR 标记 | CSM VI 写出的是 `<ErrStr>` |
| ERRSTR 的 code = 0 | 无论 `status` 为何，编码结果为空串 |
| 数值族 blob 记录的插入字节 | 插入位置在 `type_specific` 之后，而非紧跟类型码 |
| Timestamp 与 Waveform | 共用类型码 `0x54`，由子类型 `0x0006` / `0x0003` 区分 |
| Waveform 数据区 | 除 `t0/dt/Y` 外还有 error 簇与 attributes 变体两个分量 |
| `0x54` 的 blob 记录 | 不含内层簇 TD |
| Boolean 的 API String | LabVIEW 编码为 `TRUE` / `FALSE`，不是 `T` / `F` |
| API String 的 String | 转义关键字但不加 `<SafeStr>` 标记 |
| API String 解码的簇字段名 | 解出的簇字段名是类型名（`Numeric` / `Boolean` / `Origin Argument String`），不是 `Type` 原型里的字段名 |
| 浮点 API String | 工程计数法 + SI 后缀，尾数 6 位小数去尾零（`0.1` → `100m`，`1e20` → `100E`） |
| 数组的 API String | 始终带 `[]` 边界，2D 用 `;` 分行（`[1,2;3,4]`） |
| 簇的 API String | 编码使用 Tag 模式并以 `{}` 包围（`{a:1;b:2}`） |
