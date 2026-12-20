# LabVIEW 侧验证

本仓库的正确性基线来自
[CSM-Python-Arguments](https://github.com/NEVSTOP-LAB/CSM-Python-Arguments) 在
LabVIEW 2026 (64-bit) 上的实测样本。验证方式：在参考仓库用 AIXML 生成探针 VI，
在 LabVIEW 2026 (64-bit) 上运行，把结果读回后与参考实现的输出逐字节/逐字符比对；样本
与实测值固化在参考仓库的 `tests/labview_*_samples.py` 与 `labview/specs/*.json` 中。

本仓库**不再包含 LabVIEW 探针**（没有 `labview/` 目录与生成探针脚本）；探针生成与在线
互检脚本、规格文件都在参考仓库的 `labview/` 目录中。本仓库通过
`tools/export_labview_samples.py` 把参考样本转换为 `tests/samples/*.h`，测试只对照这些
固定基线运行，不需要安装 LabVIEW。

## C 侧基线文件

| 文件 | 来源 | 内容 |
| --- | --- | --- |
| `tests/samples/variant_samples.h` | 参考仓库 `labview_samples.py` | 24 个 LabVIEW variant 样本：`blob_hex`、`data_hex`、`td_hex` |
| `tests/samples/type_cases.h` | 参考仓库 `labview_hexstr_samples.py`、`labview_api_string_samples.py`、`labview_codec_samples.py` 与用例表 | 43 个类型用例键、可被 AIXML 常量表达的键、HEXSTR 编/解码样本、API String 编码/格式/往返样本、浮点编码样本、枚举匹配样本与差异清单 |
| `tests/samples/safestr_samples.h` | 参考仓库 `labview_safestr_samples.py`、`labview_codec_samples.py` | 关键字表与 `%Hex` 表、SAFESTR 编码/还原样本、字节级还原样本、Python 产出还原样本、类型标记提取样本 |
| `tests/samples/errstr_samples.h` | 参考仓库 `labview_errstr_samples.py`、`labview_codec_samples.py` | 错误簇编码样本、解码样本、字节级样本、Python 产出参数解析样本 |

`tests/labview_case_builders.h` 按这些样本的键构造公共类型与值（`lv_type(key)` /
`lv_value(key)`）；`tests/test_interop_samples.c` 与 `tests/test_type_coverage.c` 直接以
基线断言。生成物头部标注来源与“不要手改”的说明；更新基线时重新运行导出脚本，方法见
[`development.md`](development.md)。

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
| `build_blob` 与 LabVIEW `Flatten To String` 的完整 blob | 24/24 字节一致 |
| `build_td` 与 `Variant To Flattened String` 的 type string | 24/24 字节一致 |
| 数据区切分与 LabVIEW 的 data string | 24/24 字节一致 |
| 解析 LabVIEW 的 blob 还原出原值 | 24/24 一致 |

### 2. variant 数据被 LabVIEW 接受

`CSM - Convert HexStr to Data.vi` 读取 Python 参考实现生成的 HEXSTR 参数，再
`Flatten To String`，得到与输入完全相同的字节。这说明 LabVIEW 接受并正确重建了该
variant 数据；C 实现按同一字节格式产出与解析。

### 3. CSM 编解码 VI 的行为一致性

| 被调用的 VI | 覆盖内容 | 结果 |
| --- | --- | --- |
| `CSM - Keywords.vi` | 关键字表与 `%Hex` 形式 | 与 `SafeStr.KEYWORDS` / `KEYWORDS_PERCENT` 完全一致 |
| `CSM - Argument Type.vi` | 类型标记提取（含大小写与空标记） | 8/8 一致 |
| `CSM - Make String Arguments Safe.vi` | 安全编码（含 `Ignore Argument Type`） | 9/9 一致 |
| `CSM - Revert Arguments-Safe String.vi` | 安全还原（含 `Force Convert`） | 3/3 一致 |
| `CSM - Convert Error to Argument.vi` | 错误簇编码（含 code 为 0、关键字、`%`） | 7/7 一致 |
| `CSM - Convert Data to HexStr.vi` | HEXSTR 编码 | 3/3 一致 |
| `CSM - Convert HexStr to Data.vi` | HEXSTR 解码 | 往返字节一致 |

### 4. CSM API String 文本

| 比对项 | 结果 |
| --- | --- |
| 编码（Boolean、整数、浮点、String、Path、1D/2D 数组、簇、错误簇、枚举） | 12/12 与 LabVIEW 输出逐字符一致 |
| 浮点工程计数法 | 10/10 一致 |
| 解码（布尔对、`0x` 整数、数量级浮点、安全字符串、数组、枚举） | 6/6 与 LabVIEW 结果一致 |
| LabVIEW 解码产出的 variant blob 交参考实现还原 | 4/4 一致 |
| 整数越界的解码语义（`256` 配 U8、`-1` 配 U8、`128` 配 I8、`abc` 配 U8 等 7 例） | 与实测一致 |

### 5. SAFESTR / ERRSTR 全样本双向覆盖

| 方向 | 覆盖 | 结果 |
| --- | --- | --- |
| LabVIEW 产 → 参考实现解 | Make String Arguments Safe（29 例：关键字各形态、`%`、CR/LF/Tab、路径、Tag、VISA/IVI、非 ASCII、`Ignore Argument Type`） | 全部一致 |
| LabVIEW 产 → 参考实现解 | Revert Arguments-Safe String（42 例：标记大小写与位置、关键字表、非关键字 `%XX`、`%25` 顺序、坏转义） | 全部一致 |
| LabVIEW 产 → 参考实现解 | Convert Error to Argument（22 例：code 边界、code=0、关键字与 `%`、非 ASCII、空描述） | 全部一致 |
| LabVIEW 产 → 参考实现解 | Convert Argument to Error（57 例：头部写法、标记种类、空白、越界 code、source 还原） | 全部一致 |
| 参考实现产 → LabVIEW 解 | 26 个安全串经 Revert（Force Convert）还原 | 全部还原回原文本 |
| 参考实现产 → LabVIEW 解 | 22 个错误参数经 Convert Argument to Error 解析 | 非零 code 全部解析回原错误簇 |

换行、制表符样本用 `Flatten To String` 读回字节，避免 XML 传输把 CR 归一为 LF。

### 6. HEXSTR 全类型双向覆盖

类型用例表共 43 个样本，两个方向的规格由同一张表生成：

| 方向 | 覆盖 | 结果 |
| --- | --- | --- |
| LabVIEW 产 → 参考实现解 | 34 个可用 AIXML 常量表达的类型经 `Convert Data to HexStr.vi` | 逐字节一致（`uint64` 枚举除外） |
| 参考实现产 → LabVIEW 解 | 43 个类型的 HEXSTR 经 `Convert HexStr to Data.vi` 解出后展平 | 逐字节一致（`refnum`、`uint64` 枚举除外） |

复数的 AIXML `Constant` 写不出虚部（`complexsingle` / `complexdouble` 类型可用，`value`
只保留实部），HEXSTR 只在解码方向覆盖；API String 的复数编码方向由另一组探针覆盖。
`refnum`（`0x70`）与 `uint64` 枚举（`0x18`）无法经 `HEXSTR` 与 LabVIEW 2026 互操作：
LabVIEW 2026 对这两者报错，该结果已写入基线。本库可以在 C 侧编解码这两种类型，但跨
LabVIEW 互操作时需避开它们。

### 7. CSM API String 全类型双向覆盖

| 方向 | 覆盖 | 结果 |
| --- | --- | --- |
| LabVIEW 产 → 参考实现解 | 35 个类型的 `Data To API String Arguments.vi` 输出 | 31 个逐字符一致，4 个为已记录差异 |
| LabVIEW 产 → 参考实现解 | 140 条上游演示文本形式的解码取值 | 105 条一致，其余为已记录差异 |
| 参考实现产 → LabVIEW 解 | 35 个类型的参考实现文本交给 LabVIEW 解码 | 无报错，取值一致 |

`Convert API String Arguments to Data(variant).vi` 会重建自己的变体类型（整数一律 U64、
数组元素是变体），因此解码方向只能比对取值。差异清单与原因存放在
`tests/samples/type_cases.h` 的 `LV_API_ENCODE_DIVERGENCES`、
`LV_API_FORMAT_DIVERGENCES`、`LV_API_ROUNDTRIP_DIVERGENCES` 表中（由参考仓库
`tests/test_api_string.py` 的 `*_DIVERGENCES` 导出）。

### 8. 按数据类型拆分的互检矩阵（参考仓库）

参考仓库的 `labview/interop/` 另有一套按“编码方案 × 数据类型”拆分的用例 VI，同一 VI
里接两个方向，由参考仓库的 Python 桥接与判定入口给出结果：

| 编码方案 | 用例数 | 每个用例对应 |
| --- | --- | --- |
| SAFESTR | 26 | 一种字符串形态 |
| ERRSTR | 22 | 一种错误簇形态 |
| HEXSTR | 43 | 一个数据类型 |
| API String | 35 | 一个数据类型 |

用例表与判定逻辑在参考仓库中维护；本仓库不在 CI 中运行 LabVIEW，也无对应探针文件。

### 9. 回归基线

| 编码方案 | LabVIEW 实测样本来源（参考仓库） | 本仓库生成文件 |
| --- | --- | --- |
| SAFESTR | `tests/labview_safestr_samples.py` | `tests/samples/safestr_samples.h` |
| ERRSTR | `tests/labview_errstr_samples.py` | `tests/samples/errstr_samples.h` |
| HEXSTR | `tests/labview_hexstr_samples.py`、`tests/labview_type_cases.py` | `tests/samples/type_cases.h` |
| CSM API String | `tests/labview_api_string_samples.py`、`tests/labview_api_string_cases.py`、`tests/labview_type_cases.py` | `tests/samples/type_cases.h` |
| variant 二进制格式 | `tests/labview_samples.py` | `tests/samples/variant_samples.h` |
| CSM 参数编解码 VI | `tests/labview_codec_samples.py` | `tests/samples/safestr_samples.h`、`tests/samples/errstr_samples.h`、`tests/samples/type_cases.h` |

## C 实现与实测不一致时的处理

C 实现以 Python 参考实现的文档化行为与更严格校验为准（与 Python 侧一致），因此当
LabVIEW 实测行为与上游文档不一致时，C 实现不复刻 LabVIEW 的静默容错：

- 非零原型配空串时 LabVIEW 返回类型默认值，C/Python 返回原型值。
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
  `Array Dim > 2`；C 与 Python 一致按类型表处理，三维数组拒绝。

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

## 参考仓库

- 参考实现与实测样本：
  [NEVSTOP-LAB/CSM-Python-Arguments](https://github.com/NEVSTOP-LAB/CSM-Python-Arguments)
- 探针生成脚本与规格：参考仓库的 `labview/` 目录（`gen_probe.py`、`gen_call_probe.py`、
  `gen_roundtrip_specs.py`、`interop/`、`specs/`、`templates/` 与 `labview/README.md`）
- 样本导出脚本：本仓库 `tools/export_labview_samples.py`
