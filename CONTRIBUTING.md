# 贡献指南

## 环境要求

- CMake 3.16 及以上。
- 支持 C11 的编译器：Windows 上使用 MSVC 或 MinGW-w64（MSYS2），Linux 上使用 GCC
  或 Clang。
- 构建测试不需要第三方 C 库；MassData 共享核心源码随仓库提供，线程库与数学库由系统提供。
- 仅当需要同步 MassData 源码（`tools/update_massdata_source.py`）时，需要 Python 3
  （仅使用标准库）。

## 构建与测试

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Windows 多配置生成器（Visual Studio）下产物在 `build/bin/<Config>`，Linux 与 Ninja /
Unix Makefiles 单配置生成器下在 `build/bin`；导入库/静态归档在 `build/lib`。只构建库时
传 `-DBUILD_TESTING=OFF`。

按标签运行部分测试：

```bash
ctest --test-dir build -C Release -L unit --output-on-failure
ctest --test-dir build -C Release -L interop --output-on-failure
ctest --test-dir build -C Release -L massdata --output-on-failure
ctest --test-dir build -C Release -L robustness --output-on-failure
```

测试组织：

| 文件 | 内容 |
| --- | --- |
| `tests/test_core_text.c` | 类型标记提取、SAFESTR、ERRSTR |
| `tests/test_mass_data.c` | MassData 解析/格式化、环形缓冲区、容量配置与状态 |
| `tests/test_variant.c` | 类型/值模型、TD/blob/数据区编解码与边界 |
| `tests/test_hexstr.c` | HEXSTR 编解码、属性与错误路径 |
| `tests/test_api_string.c` | API String 全类型文本编解码、枚举匹配、时间戳、数组/簇/波形 |
| `tests/test_interop_samples.c` | `tests/samples/` 中 LabVIEW 实测样本回归 |
| `tests/test_poc_samples.c` | `poc-variant-binary-inspector` 实测 blob/TD 的编码、解码双向校验 |
| `tests/test_type_coverage.c` | 全类型覆盖与差异清单 |
| `tests/test_robustness.c` | 畸形、截断、随机输入与类型/值不匹配的健壮性 |
| `tests/test_thread_safety.c` | 线程局部错误消息、原子引用计数、并发编解码与本地时间转换 |
| `tests/test_util.h` | 断言与比较辅助宏 |
| `tests/labview_case_builders.h` | 按样本键构造类型/值的共享构造器 |

详细构建选项、测试标签与 CI 矩阵见 [`docs/development.md`](docs/development.md)。

### 产物兼容性检查

各语言封装模块（LabVIEW、Python、C# 等）会直接加载共享库，交付前按目标基线构建并检查：

```bash
# Linux x64：检查共享库的 glibc 和运行时依赖
bash scripts/check_linux_glibc.sh 2.17 lib/libcsm_arguments.*.so*
bash scripts/check_linux_runtime_deps.sh lib/libcsm_arguments.*.so*

# Windows：检查 DLL 的导入表和 PE 子系统/OS 6.00
./scripts/check_windows_runtime_deps.ps1 -Path lib/*.dll
```

## 代码与文档约定

- 本库是 CSM 参数编解码的核心实现；其他语言的模块通过封装本库的 dll/so 实现功能，不各自
  复刻编解码。文档与注释不得把其他语言的实现描述为“参考实现”；行为基线是 `tests/samples/`
  中的 LabVIEW 实测样本。
- 使用 C11，不开编译器扩展；保持 MSVC `/W4` 与 GCC/Clang `-Wall -Wextra -Wpedantic`
  下无警告（`src/third_party/` 的 MassData 源码按上游原样编译，GCC/Clang 下加
  `-Wno-pedantic`）。
- 公共接口、错误码、所有权与格式规则以 `include/csm_arguments/*.h` 为准；改动公共头时
  同步更新 `docs/c-api.md`、[`docs/wrapper-guide.md`](docs/wrapper-guide.md)、相关格式
  文档与测试。
- 注释只描述当前契约与行为事实（输入校验、所有权、边界、错误码），不写历史决策、变更
  记录或版本号；注释使用中文。
- 所有文本按长度限定字节串处理，只做 ASCII 大小写比较与 ASCII 空白裁剪；不要在实现中
  引入与平台区域设置相关的比较/裁剪。
- 所有数据/格式校验失败返回 `CSM_ARG_ERROR_FORMAT`，调用错误返回
  `CSM_ARG_ERROR_INVALID_ARGUMENT`，分配失败返回 `CSM_ARG_ERROR_NO_MEMORY`；错误详情写入
  `csm_arg__fail()` / `csm_arg_last_error()`。
- 输出参数使用拥有的 `csm_arg_str_t` / `csm_arg_bytes_t` 等类型并在入口处初始化为空值；
  失败路径不泄漏已分配内存。
- 文档使用中文，不写绝对路径；路径写仓库内相对路径或环境变量形式。文档只描述当前
  现状，不记录版本号或演进过程。

## 分支、提交与 PR

- 在 feature 分支上开发，不直接向 `main` 提交；通过 Pull Request 合并。
- 提交信息与 PR 说明使用中文；每个独立功能点或修复单独提交。
- 提交前先在本地把编译与全部测试跑到通过（`ctest --test-dir build -C Release
  --output-on-failure` 全绿）；不要在测试未通过时提交。
- 涉及格式、接口、样本或构建矩阵的改动，同一提交中同步更新 `docs/`、`README.md` 与
  相关测试；PR 说明写清背景、改动、关键决策与验证结果。
- `tests/samples/*.h` 是手工维护的 LabVIEW 实测基线；只记录 LabVIEW 的实测输出，不用 C
  实现的输出反推样本。

## 新增类型或编码方案

1. 先读 `include/csm_arguments/*.h` 与 [`docs/c-api.md`](docs/c-api.md)，确认新类型的
   类型码、值模型、错误码与所有权。
2. 类型/值支持：更新 `include/csm_arguments/value.h`（如需）、`src/type.c`、
   `src/value.c`、`src/variant_td.c`、`src/variant_data.c`，必要时更新
   `src/variant_blob.c`。
3. API String 支持：更新 `src/api_string.c`、`src/api_string_compound.c` 及其分派。
4. 新编码方案：在 `include/csm_arguments/protocol.h` 定义类型标记宏，新增公共头与
   `src/<方案>.c`，在 `CMakeLists.txt` 的 `CSM_ARGUMENTS_SOURCES` 注册源文件，并使
   `include/csm_arguments.h` 包含新公共头。
5. 测试：在 `tests/labview_case_builders.h` 增加样本键或构造器，在对应
   `tests/test_*.c` 增加正向、边界与畸形输入用例；在 `tests/CMakeLists.txt` 注册（如新增
   测试目标）。
6. 文档：同步 `README.md`、`docs/argument-encoding.md`、`docs/variant-binary-format.md`、
   `docs/c-api.md`、`docs/wrapper-guide.md`，必要时更新 `docs/labview-verification.md`。
   若需要 LabVIEW 实测基线，按下面的“维护 LabVIEW 实测样本”更新 `tests/samples/`。

完整步骤与文件职责见 [`docs/development.md`](docs/development.md)。

## 维护 LabVIEW 实测样本

`tests/samples/` 下的头文件是仓库自有的 LabVIEW 实测基线，直接编辑：

- `tests/samples/variant_samples.h`
- `tests/samples/poc_variant_samples.h`
- `tests/samples/type_cases.h`
- `tests/samples/safestr_samples.h`
- `tests/samples/errstr_samples.h`

流程：

1. 在 LabVIEW 中取得实测结果，追加到对应样本表，并同步头文件注释中的样本数量。
2. 新增类型用例键时，同步键表、HEXSTR / API String 样本与 `tests/labview_case_builders.h`
   的构造。
3. C 实现与实测行为刻意不同时，写入差异清单并在 `docs/labview-verification.md` 说明。
4. 重新构建并运行 `ctest --test-dir build -C Release --output-on-failure`（重点
   `test_interop_samples` 与 `test_type_coverage`）。
5. 将样本与必要的测试/文档修改一起提交。

详细说明见 [`docs/development.md`](docs/development.md) 的“LabVIEW 实测样本”。

## 同步 MassData 源码

共享核心来自 `NEVSTOP-LAB/CSM-MassData-Parameter-Support` 的 `core/`，使用脚本同步，不手工修改
`src/third_party/csm_massdata/`：

```bash
python tools/update_massdata_source.py --repo NEVSTOP-LAB/CSM-MassData-Parameter-Support --ref Dev_2026Q4
```

脚本从 `codeload.github.com` 下载 `<ref>` 对应提交的归档，校验 ABI 版本后镜像同步
`core/include/`、`core/src/` 与许可，并在 `README.md` 记录上游提交。定时工作流
`update-massdata-source.yml` 发现源码变化时递增补丁版本、构建测试并提交到 `main`。同步后：

1. 核对 `csm_massdata.h` 的 `CSM_MASSDATA_ABI_VERSION` 仍为 2，并检查核心状态码/参数上限
   是否有变化。
2. 重新构建并运行全部测试，尤其是 `ctest -L massdata` 与 `tests/test_mass_data.c`。
3. 如行为或上限变化影响公开文档，同步更新 `docs/argument-encoding.md` 与
   `docs/c-api.md` 的 MassData 章节。
