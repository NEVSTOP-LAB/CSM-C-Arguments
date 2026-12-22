# CSM 参数编码方案与文本格式

CSM 中参数与返回值统一以字符串承载。字符串的第一段可以是 `<Argument Type>` 形式的前缀，
声明该串使用的编码方案；未带前缀时按 CSM API String 处理。本库以长度限定字节串接收与
输出文本：输入是 `csm_arg_str_view_t`（指针 + 长度，不要求 NUL 结尾），输出是调用方拥有、
额外以 NUL 结尾的 `csm_arg_str_t`（NUL 不计入 `len`）。

所有数据与格式校验失败返回 `CSM_ARG_ERROR_FORMAT`，错误详情从 `csm_arg_last_error()`
读取；空指针等调用错误返回
`CSM_ARG_ERROR_INVALID_ARGUMENT`，分配失败返回 `CSM_ARG_ERROR_NO_MEMORY`。C 侧不抛异常。

## 编码方案

### SAFESTR（安全字符串）

C 入口：`csm_arg_make_string_arguments_safe()` / `csm_arg_revert_arguments_safe_string()`
（对应 `CSM - Make String Arguments Safe.vi` / `CSM - Revert Arguments-Safe String.vi`）。

参数字符串中出现 CSM 关键字会破坏消息解析，因此把关键字替换为 `%Hex` 转义序列。

**关键字表**（来自 `CSM - Keywords.vi`，替换时先长后短）：

| 关键字 | `%Hex` | 关键字 | `%Hex` |
| --- | --- | --- | --- |
| `->\|` | `%2D%3E%7C` | `//` | `%2F%2F` |
| `->` | `%2D%3E` | `>>>>` | `%3E%3E%3E%3E` |
| `-@` | `%2D%40` | `>>>` | `%3E%3E%3E` |
| `-&` | `%2D%26` | `>>` | `%3E%3E` |
| `<-` | `%3C%2D` | `;` | `%3B` |
| 回车 `\r` | `%0D` | `,` | `%2C` |
| 换行 `\n` | `%0A` | | |
| 制表 `\t` | `%09` | | |

转换规则：

1. 先把 `%` 替换为 `%25`。
2. `%` 本身不是关键字，不触发类型标记。
3. 再按“先长后短”的顺序替换关键字（每次替换作用于当前文本，后一项不会命中前面已替换
   生成的 `%Hex` 文本）。
4. 仅当第 3 步实际发生关键字替换且 `ignore_argument_type` 为 0 时，为结果加上
   `<SafeStr>` 前缀；`ignore_argument_type` 非 0 时不加前缀。

还原规则：

- 识别开头紧邻的 `<...>` 标记（不区分大小写）。标记为 `SafeStr` 时去掉该标记（只去一个）
  再还原，无论 `force_convert` 是否为 0；无标记或标记为其他文本时：
  - `force_convert` 为 0：把输入原样复制到输出返回，不做任何替换；
  - `force_convert` 非 0：对整段输入（含可能存在的其他标记）执行关键字还原。
- 还原先按关键字表把关键字的 `%Hex` 形式原样换回（顺序同表），最后把 `%25` 换回 `%`，
  因此 `%252C` 还原为 `%2C` 而不是 `,`。
- 还原只作用于关键字表与 `%25`，不做逐字节百分号解码：`%41`、`%C3%A9`、`%E4%B8%AD`、
  小写的 `%2c`、坏转义 `%zz` 都原样保留。
- 还原不裁剪两端空白；匹配大小写严格按 `%Hex` 表（大写十六进制字母）。

### ERRSTR（错误参数）

C 入口：`csm_arg_convert_error_to_argument()` / `csm_arg_convert_argument_to_error()`
（对应 `CSM - Convert Error to Argument.vi` / `CSM - Convert Argument to Error.vi`）。

LabVIEW 错误簇是 `{status: Boolean, code: I32, source: String}`（C 侧为 `csm_arg_error_t`）。
`source` 常含回车换行，不能直接作为参数，因此把 code 与 source 编码为可读字符串：

```text
错误：<ErrStr>[Error: error-code] error-description
警告：<ErrStr>[Warning: error-code] warning-description
```

编码规则：

- `status` 非 0 时写 `Error`，为 0 时写 `Warning`。
- `code` 必须落在 I32 范围 `[-2147483648, 2147483647]`，否则返回 `CSM_ARG_ERROR_FORMAT`。
- `code` 为 0 时编码结果为空串（`data == NULL` 或空内容、`len == 0`），与 `status` 和
  `source` 无关。
- `error-description` 按 SAFESTR 规则转义，但不再嵌套 `<SafeStr>` 标记
  （相当于 `ignore_argument_type` 非 0）。
- 编码不裁描述两端空白；`error-code` 为十进制 I32。
- `source` 为空时结果为 `<ErrStr>[Error: code]`（或 `[Warning: code]`）。

解码规则（对应 `CSM - Convert Argument to Error.vi`，不因文本不合法而失败）：

- 空串与只有 ASCII 空白的文本 → 无错误的空错误簇：`status = 0`、`code = 0`、`source` 为空。
- 否则拆分开头紧邻的 `<...>` 标记（不区分大小写）：
  - 标记为 `SafeStr`：去掉标记并在 `force_convert` 非 0 下还原整段内容，结果只去尾部
    空白作为 `source`，`status = 1`、`code = 0`；不再解析 `[Kind: code]` 头部。
  - 标记为 `ErrStr`：`source` 候选为标记之后的正文。
  - 无标记或为其他标记：不剥离标记，`source` 候选为整段文本。
- 对 `source` 候选执行 SAFESTR 还原（强制还原，仅关键字表与 `%25`）并去掉两端 ASCII
  空白，然后把结果按开头匹配 `[Kind: code]` 头部：
  - `Kind` 是纯 ASCII 字母词，不区分大小写；`Kind` 不是 `Warning`（不区分大小写）时
    `status = 1`，否则 `status = 0`。
  - `:` 后的 `code` 前可有空白（空格、制表），可带 `+` 号，`]` 必须紧跟数字。
  - `code` 为十进制整数，超出 I32 范围时按 I32 边界饱和（`INT32_MIN` / `INT32_MAX`）。
  - 头部之后剩余文本去掉两端 ASCII 空白作为 `source`。
- 头部缺失或不合法时，`status = 1`、`code = 0`，整段还原并裁剪后的文本作为 `source`。

### HEXSTR（任意数据）

C 入口：`csm_arg_convert_data_to_hexstr()` / `csm_arg_convert_hexstr_to_data()`
（对应 `CSM - Convert Data to HexStr.vi` / `CSM - Convert HexStr to Data.vi`）。

编码过程：

1. 把 C 值按类型（未给类型时按 `csm_arg_type_infer()` 推导）编码为完整 variant blob；
   可附带 `csm_arg_variant_attribute_view_t` 属性列表。
2. 把 variant 的完整内存映像（完整 blob）序列化为大写十六进制字符串。
3. 得到 `<HEXSTR>` 加十六进制字符串。

解码过程：

- 输入可省略 `<HEXSTR>` 标记；文本先去掉两端 ASCII 空白。
- 若存在开头的 `<...>` 标记，标记必须为 `HEXSTR`（不区分大小写），否则返回
  `CSM_ARG_ERROR_FORMAT`；标记之后的内容再裁剪空白。
- 内容为空返回 `CSM_ARG_ERROR_FORMAT`。其余文本必须是合法十六进制串（大小写数字均可），
  解析出的字节必须是合法 variant blob，否则返回 `CSM_ARG_ERROR_FORMAT`。
- `with_type` 为 0 时只输出 `value`；非 0 时同时输出解析出的 `type` 与属性列表。
  `csm_arg_hexstr_result_t` 用 `csm_arg_hexstr_result_free()` 释放。

二进制结构见 [`variant-binary-format.md`](variant-binary-format.md)。

### MassData（共享缓冲区引用）

C 入口：`csm_arg_convert_massdata_to_argument()`、
`csm_arg_convert_massdata_to_argument_with_datatype()`、
`csm_arg_convert_argument_to_massdata()`、`csm_arg_massdata_data_type_string()`、
`csm_arg_config_massdata_parameter_cache_size()`、`csm_arg_massdata_parameter_status()`
（对应 `CSM - Convert MassData to Argument.vim`、
`CSM - Convert MassData to Argument With DataType.vim`、
`CSM - Convert Argument to MassData.vim`、`CSM - MassData Data Type String.vi`、
`CSM - Config MassData Parameter Cache Size.vi`、`CSM - MassData Parameter Status.vi`）。

MassData 参数只保存数据在环形缓冲区中的位置、长度与可选类型标签，载荷是 LabVIEW 扁平化
后的数据字节：

```text
<MassData>Start:<N>;Size:<N>[;DataType:<T>]
```

- 一维数组的扁平化格式以 4 字节大端 U32 元素数（array Size）开头，后接大端元素；例如
  `1D DBL` 的 `[1.5, -2.5]` 为 `00 00 00 02` + `3F F8 00 00 00 00 00 00` +
  `C0 04 00 00 00 00 00 00`。
- `Start` 是环形缓冲区位置，范围 `[0, 缓存容量)`，十进制无符号 64 位整数。
- `Size` 是数据字节数，不超过缓存容量，十进制无符号 64 位整数。
- `DataType` 是可选标签，共享核心不解释内容；`DataType` 标签本身不按
  `MAX_DATATYPE_LEN` 截断或拒绝，但必须是不含 NUL 的文本，允许 `;`、`<`、`>`。
- 前缀与字段名区分大小写；`Size` 数字之后的内容不参与解析。空参数还原为空字节。
  缺少字段、前缀不符、数字不是无符号十进制或超出 u64 都返回 `CSM_ARG_ERROR_FORMAT`。
- 编码把数据写入缓冲区并返回当前位置；参数总长按字节计（含结尾 NUL）不超过 256 字节，
  超长时返回 `CSM_ARG_ERROR_FORMAT` 且不写入。
- `csm_arg_massdata_data_type_string()` 返回第一个 `DataType:` 之后、下一个 `;` 之前的
  文本；找不到 `DataType:` 时返回空串，不校验参数是否完整。
- 缓存容量范围 `1 .. 1073741824` 字节，默认 `50000000` 字节。`reset` 为 0 且容量与当前
  值相同时不切换数据区；容量不同时重建数据区并从旧写游标之后继续；`reset` 非 0 时重建
  数据区并把写游标与最近读写状态归零。旧参数读取当前位置的数据，不检测覆盖。
- `csm_arg_massdata_parameter_status()` 返回最近一次读/写操作（`start`、`size`、`total`）
  与当前缓存容量。

> [!NOTE]
> 本库编入 MassData 共享核心源码（ABI v2，见 `src/third_party/csm_massdata/`），与 LabVIEW
> 等加载 MassData 共享库的进程共享同一份区域。C 侧不提供
> 进程内环形缓冲区回退，也不读取环境变量切换后端；共享核心返回失败时
> 统一映射为 `CSM_ARG_ERROR_FORMAT`，并在 `csm_arg_last_error()` 消息中注明核心状态名与
> 编号。

## CSM API String 文本格式

C 入口：`csm_arg_convert_data_to_api_string_arguments()` /
`csm_arg_convert_api_string_arguments_to_data()`（对应
`Data To API String Arguments.vi` / `Convert API String Arguments to Data(variant).vi`）。
无类型标记前缀，纯文本。支持类型与其文本形式：

| 类型 | 文本形式 |
| --- | --- |
| String / Path / Tag / Refnum | 按 SAFESTR 规则转义的安全字符串（不加 `<SafeStr>` 标记） |
| Boolean | 真假对：`T/F`、`True/False`、`On/Off`、`Enable/Disable`、`Active/Inactive`、`valid/Invalid`、`1/0`、`Open/Close`、`Non-null/null`，不区分大小写；编码输出 `TRUE` / `FALSE` |
| Integer | 十进制，及 `0d`/`0x`/`0b`/`0o` 前缀、`H`/`O`/`B`/`D` 后缀、`k`/`M` 数量级；值必须落在 64 位有符号/无符号整数可表示范围内 |
| Integer（范围） | 解码不校验取值是否落在声明类型的狭窄范围内（如 `256` 配 `U8`、`-1` 配 `U8` 均可解析），与 `Convert API String Arguments to Data` 的实测行为一致；编码会校验并拒绝越界值 |
| Float | 普通小数、科学计数法、工程数量级后缀 `Y Z E P T G M k m u n p f a z y`、特殊值 `e` `-e` `pi` `-pi` `inf` `+inf` `-inf` `NaN`；不区分大小写 |
| Float（数量级） | 数量级超出 SI 后缀范围（`y`..`Y`，即 10^-24..10^27）时改用科学计数法（最短往返表示），保证往返不丢值 |
| Float（精度） | 通用编码的尾数保留 6 位小数并去掉末尾 0；`csm_arg_convert_float_to_api_string_arguments()` 可指定 0..32 位，科学计数法输出不受影响 |
| Float（范围） | 仅 `SGL` / `DBL`；扩展精度 `EXT` 与带物理单位的数值（`0x19..0x1E`）不在支持范围 |
| Float（单精度） | `SGL` 的编码与解码都按 IEEE754 收窄到单精度：`1/3` 编码为 `333.333343m`（`DBL` 为 `333.333333m`）、`0.1` 为 `100.000001m`（`DBL` 为 `100m`）；超出单精度范围的取值收窄为 `±inf` |
| Complex | `a +bi` / `a -bi`（虚部符号前有一个空格，与 LabVIEW 输出一致）；解码同时接受无空格的 `a+bi` / `a-bi`；实部虚部遵循 Float 格式 |
| Complex（范围） | 仅 `CSG` / `CDB`；扩展精度 `CXT` 与带物理单位的复数不在支持范围 |
| Complex（单精度） | `CSG` 的实部与虚部各自收窄到单精度，编码与解码都如此（LabVIEW 实测编码逐分量收窄，与 `SGL` 一致） |
| Timestamp | 通用编码输出缺省 RFC3339（`YYYY-MM-DDTHH:MM:SS.mmmZ`，毫秒精度）；`csm_arg_convert_timestamp_to_api_string_arguments()` 按格式串输出 `TimeStamp_String(Format_String)`；解码接受这两种文本，返回 `CSM_ARG_VALUE_TIMESTAMP` 值 |
| Timestamp（时区） | RFC3339 按自带的偏移解释；带格式串的文本按**本机时区**的墙钟时间解释与写出（与 `Text to Timestamp` 一致，时区取自 CRT，修改 `TZ` 后调用 `_tzset()` / `tzset()`） |
| Timestamp（精度） | 缺省 RFC3339 只输出毫秒，往返丢失亚毫秒精度；HEXSTR 保留完整的 2^-64 秒 |
| Timestamp（格式串） | 支持常用 `strftime` / `strptime` 指令子集：`%Y` `%y` `%m` `%d` `%H` `%I` `%M` `%S` `%f` `%p` `%j` `%a` `%A` `%b` `%B` `%z` `%Z` `%%` 等 |
| Enum | 枚举项文本，或 `[number][--\|__\|==][enum string]`；匹配不区分大小写，按项顺序先完整匹配、再正则匹配、模式非法时子串匹配 |
| Array | `,` 分隔元素、`;` 分隔行，`[]` 为可选边界；编码时校验矩形性与嵌套层数，与二进制编码一致 |
| Array（维数） | 只支持到二维；更高维 LabVIEW 的编解码都报错，C 同样返回 `CSM_ARG_ERROR_FORMAT` |
| Cluster | `Tag:Value` 模式（`:` 分隔标签与值、`;` 分隔元素、`{}` 可选边界、嵌套用 `ParentTag.ChildTag`）或无标签模式（按 `;` 顺序映射元素） |

约定：

- Boolean、Integer、Float、Complex、Enum 的空串把原型值按目标类型的数值/真值转换规则规整
  后返回（未提供原型时为类型默认值）；Array、Cluster 的空串直接返回原型（未提供原型时
  按字段/元素默认值构造）；String / Path / Picture / Refnum 的空串返回空字符串，不读取
  原型；时间戳的空串表示当前时间；Variant 的空串返回原型（未提供时为空的字节串）。
- 缺少的元素/字段值：数组按位置、簇按字段名从原型取值，原型缺失时取该类型默认值。
- Integer/Float/Boolean 的值可以带前置标签（`Level:13`），标签仅用于可读性，解码时丢弃
  最后一个 `:` 及其之前的内容。
- Float 普通值可以带单位：`1.23mA` 解析为 `1.23e-3` 加单位 `A`，`1.23 mA` 解析为 `1.23`
  加单位 `mA`。
- 科学计数法下数字之后的内容一律视为单位。
- 特殊值不带单位。
- Enum 匹配顺序为：完整匹配（不区分大小写）→ 正则匹配 → 子串匹配（模式非法时）。`aut`
  命中 `Autumn`，枚举项文本自身含正则元字符（`A[B]`、`Run(1)`、`C++`）时仍按字面命中。
  C 侧正则引擎是内置子集，支持字面量、`.`、字符类、`*` `+` `?` `{m,n}`、分组、分支、
  锚点与转义；不支持的语法按「模式非法」回退为不区分大小写子串匹配。
- Cluster 的 Tag:Value 模式只写需要修改的元素，顺序无关；无标签模式按顺序映射，元素不足时
  其余保留原型、多余时忽略。标签匹配先精确后不区分大小写；嵌套字段可用完整路径或唯一
  可区分的后缀。
- 解码需要目标类型；C 侧类型由 `const csm_arg_type_t *type` 显式给出（为 NULL 时要求
  提供 `prototype` 并从原型推导类型）。空串与缺失元素取 `prototype`，未提供时将各字段/元素
  初始化为类型默认值（Boolean 为 false、数值为 0、字符串为空串、Array 为空数组、Cluster
  递归默认值、Variant 为空 variant blob、Timestamp 为 1904 纪元、Waveform 为默认波形）。
- C 侧整数统一为 64 位：API String 整数文本超出 64 位可表示范围时返回
  `CSM_ARG_ERROR_FORMAT`，`U64` 最大值以无符号值承载，时间戳解码返回 `csm_arg_timestamp_t`。

与 LabVIEW 实测不一致的地方（C 实现的校验更严格，详见
[`labview-verification.md`](labview-verification.md)）：

- 非零原型配空串时 LabVIEW 返回类型默认值，C 按原型值返回。
- 无法解析的标量文本 LabVIEW 返回 0 不报错，C 返回 `CSM_ARG_ERROR_FORMAT`。
- 一维目标配行分隔符、非数字元素等上游标为“不正确写法”的输入 LabVIEW 静默给出错误结果，
  C 返回 `CSM_ARG_ERROR_FORMAT`。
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

## 类型标记提取

C 入口：`csm_arg_argument_type()` / `csm_arg_split_argument_type()`
（对应 `CSM - Argument Type.vi`）。

提取开头 `<...>` 中的内容，保留大小写。无标记或 `<>` 时返回空串：

- 标记必须位于字符串开头；`<` 与 `>` 之间不得再出现 `<`，出现则视为无标记；找不到 `>`
  也视为无标记。
- `csm_arg_argument_type()` 只返回拥有的类型标记字符串；`csm_arg_split_argument_type()`
  同时返回标记字符串与正文视图。正文视图直接指向输入缓冲区，不复制，生命周期跟随输入。
- 输出为空时 `argument_type` 仍是拥有的空字符串（`data != NULL`、`len == 0`，以 NUL 结尾），
  用 `csm_arg_str_free()` 释放。
