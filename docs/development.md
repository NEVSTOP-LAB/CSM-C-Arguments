# 开发说明

## 仓库布局

| 路径 | 内容 |
| --- | --- |
| `include/csm_arguments.h` | 公共总头文件，一次包含全部公共头 |
| `include/csm_arguments/*.h` | 公共接口声明：`base.h`、`datatypes.h`、`protocol.h`、`safe_str.h`、`error_str.h`、`mass_data.h`、`value.h`、`variant.h`、`hex_str.h`、`api_string.h` |
| `src/internal.h`、`src/internal.c` | 内部约定：动态缓冲区、错误消息、ASCII 比较/空白裁剪、视图与内存辅助、公共值转换辅助 |
| `src/type.c`、`src/value.c` | 类型描述符与值对象的构造、查询、引用计数与类型推导 |
| `src/protocol.c` | 参数类型标记提取与拆分 |
| `src/safe_str.c`、`src/error_str.c` | SAFESTR 与 ERRSTR 编解码 |
| `src/hex_str.c` | HEXSTR 编解码 |
| `src/mass_data.c` | MassData 引用参数、缓存配置与状态（封装 MassData 共享核心） |
| `src/variant_td.c`、`src/variant_data.c`、`src/variant_blob.c` | variant 的 TD、数据区、完整 blob 编解码与路径转换 |
| `src/api_string.c`、`src/api_string_compound.c`、`src/api_string_internal.h` | CSM API String 分派与各类型文本编解码 |
| `src/third_party/csm_massdata/` | MassData 共享核心源码：`include/`、`src/` 对应上游 `core/include/`、`core/src/`，`README.md` 记录上游提交，另含 MIT 许可 |
| `lib/` | 四平台可分发动态库，由各分支 push 的 CI 提交 |
| `tests/CMakeLists.txt` | 测试目标定义与 CTest 注册 |
| `tests/test_*.c` | 10 个 C 测试可执行程序 |
| `tests/test_util.h` | 测试断言宏与十六进制/字符串比较辅助 |
| `tests/labview_case_builders.h` | 按样本键构造公共类型与值的共享构造器 |
| `tests/samples/` | LabVIEW 实测样本 C 头文件（仓库自有、手工维护的基线） |
| `tools/update_massdata_source.py` | 从上游同一提交同步 MassData 共享核心源码与许可 |
| `scripts/` | `zig-cc.sh`（glibc 2.17 目标编译包装）、`check_linux_glibc.sh`、`check_linux_runtime_deps.sh`、`check_windows_runtime_deps.ps1` |
| `docs/` | 编码格式、variant 格式、C 接口、多语言封装、开发与 LabVIEW 验证文档 |
| `.github/workflows/` | `ci.yml`（构建、测试与提交 `lib/`）与 `update-massdata-source.yml`（MassData 源码同步） |
| `CMakeLists.txt` | 顶层构建定义（CMake 3.16+、C11） |
| `README.md`、`CONTRIBUTING.md`、`LICENSE` | 项目说明、贡献指南与 MIT 许可 |

## 构建方式

前置条件：

- CMake 3.16 及以上。
- C11 编译器：Windows 上支持 MSVC 或 MinGW-w64（w64devkit / MSYS2），Linux 上支持 GCC 或 Clang。
- 需要线程库（`find_package(Threads REQUIRED)`）；非 Windows 平台链接数学库 `m`。

顶层 `CMakeLists.txt` 的固定行为：

- `CMAKE_C_STANDARD=11`、`CMAKE_C_STANDARD_REQUIRED=ON`、`CMAKE_C_EXTENSIONS=OFF`。
- MSVC：`CMAKE_MSVC_RUNTIME_LIBRARY` 设为 `MultiThreaded$<$<CONFIG:Debug>:Debug>`
  即静态 CRT（`/MT`，Debug 为 `/MTd`），并添加 `/utf-8` 编译选项；库目标附加 `/W4`。
- 非 MSVC：库目标附加 `-Wall -Wextra -Wpedantic`（MassData 源文件 `csm_massdata.c` 改为
  `-Wno-pedantic`），测试目标附加 `-Wall -Wextra`。
- Windows 库目标定义 `_WIN32_WINNT=0x0600`、`WINVER=0x0600`（Vista API 基线）。
- Linux/Unix 非 Windows 平台链接 `m` 并添加 `-Wl,-z,nodelete`，库使用隐藏默认可见性
  （`C_VISIBILITY_PRESET hidden`），通过 `CSM_ARGUMENTS_API` 导出公共符号；MinGW 添加
  `-static-libgcc`，并把 PE 子系统与 OS 版本设为 6.00（Windows Vista 基线）。
- 动态库输出名为 `csm_arguments.<架构标签>`，架构标签按目标位宽与处理器确定：32 位为
  `x86`，64 位 ARM 为 `arm64`，其余 64 位为 `x64`。Windows 生成 `csm_arguments.x64.dll`
  等，Linux 生成 `libcsm_arguments.x64.so` 等。
- 目标输出目录：运行时/库文件写入构建目录的 `bin/`，静态归档/导入库写入 `lib/`。单配置
  生成器（Unix Makefiles、Ninja）直接写入 `build/bin` 与 `build/lib`；多配置生成器（MSVC
  Visual Studio）写入 `build/bin/<Config>` 与 `build/lib/<Config>`。
- 每次构建 `csm_arguments` 时，将共享库与平台链接库文件复制到仓库根目录 `lib/`，作为
  可分发产物；`lib/` 中跟踪 CI 提交到各分支的四平台产物，本地构建会覆盖同名文件。
- `src/third_party/csm_massdata/src/csm_massdata.c` 直接编进 `csm_arguments`。配置阶段读取
  `include/csm_massdata.h`，把 `CSM_MASSDATA_API` 的定义替换为空，生成到构建目录
  `csm_massdata_private/include/` 并置于包含路径首位，`CSM_*` MassData 符号因此不导出；
  找不到该定义时配置失败。`CSM_ARGUMENTS_MASSDATA_DIR` 可指定相同目录结构的其他源码。
- 测试由 CTest 的 `BUILD_TESTING` 选项控制（`include(CTest)` 默认开启）；设置
  `-DBUILD_TESTING=OFF` 可只构建库。
- `include(GNUInstallDirs)` 安装规则：库目标安装到 `bin`/`lib`，公共头安装到 `include/`。

常用命令：

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Windows MSVC 示例（多配置，产物位于 `build/bin/Release`）：

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

MinGW / Linux 可用 Ninja 或 Unix Makefiles；32 位 MinGW 构建时指定 32 位编译器：

```bash
cmake -S . -B build-x86 -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=i686-w64-mingw32-gcc
cmake --build build-x86
ctest --test-dir build-x86 --output-on-failure
```

安装到指定前缀：

```bash
cmake --install build --prefix build/install
```

## 测试

`tests/CMakeLists.txt` 为下列目标各自创建可执行文件、链接 `csm_arguments`，非 Windows
测试额外链接 `m` 与线程库；测试包含 `tests/` 与 `src/`，并注册为 CTest 用例：

| 测试目标 | 覆盖内容 | CTest 标签 |
| --- | --- | --- |
| `test_core_text` | 类型标记提取、SAFESTR、ERRSTR 的行为与边界 | `unit` |
| `test_mass_data` | MassData 解析/格式化、环形回绕、覆盖读取、容量配置、读写状态、线程安全与随机参数 | `massdata` |
| `test_variant` | 类型描述符、值对象、TD/blob/数据区编解码、路径转换与解析/编码边界 | `unit` |
| `test_hexstr` | HEXSTR 编解码与 `with_type`、属性、错误路径 | `unit` |
| `test_api_string` | API String 全类型行为、文本格式、原型/默认值、枚举匹配、时间戳格式与时区、数组/簇/波形、畸形文本与边界 | `unit` |
| `test_interop_samples` | `tests/samples/` 中的 LabVIEW 实测样本（variant、SAFESTR、ERRSTR、HEXSTR、API String） | `interop` |
| `test_poc_samples` | `poc_variant_samples.h` 中实测 blob/TD 的编码、解码双向校验，以及不支持类型的拒绝 | `interop` |
| `test_type_coverage` | 类型用例表的全类型编解码覆盖与差异清单 | `interop` |
| `test_robustness` | 畸形、截断、随机化输入与类型/值不匹配的健壮性 | `robustness` |
| `test_thread_safety` | `csm_arg_last_error()` 线程局部隔离、共享类型/值原子引用计数、并发编解码与本地时间转换 | `unit`、`thread` |

常用测试命令：

```bash
ctest --test-dir build -C Release --output-on-failure
ctest --test-dir build -C Release -L interop --output-on-failure
ctest --test-dir build -C Release -R test_variant --output-on-failure
```

测试使用 `tests/test_util.h` 中的断言宏（`TEST_CHECK`、`TEST_OK`、`TEST_FORMAT_ERROR`、
`TEST_INT_EQ`、`TEST_U64_EQ`、`TEST_DOUBLE_NEAR`、`TEST_STR_EQ`、`TEST_HEXSTR_EQ` 等），
每个可执行文件以检查数与失败数打印摘要，全部通过返回 0。

## 测试矩阵与 CI

CI 定义在 `.github/workflows/ci.yml`，由 GitHub-hosted runner 运行，设置
`CTEST_OUTPUT_ON_FAILURE=1`、按事件与分支并发取消；任意分支 push、PR 与手动 `workflow_dispatch`
都会触发，仅改动 `lib/` 的 push 除外。job：

| Job | runner | 构建配置 | 测试、检查与产物 |
| --- | --- | --- | --- |
| `build-test` / `linux-x64` | `ubuntu-24.04` | Zig 自带 clang 以 `x86_64-linux-gnu.2.17` 为目标（`scripts/zig-cc.sh`），Unix Makefiles，`Release`，构建目录 `build/linux-x64` | 全部 CTest；检查共享库的 glibc 符号上限和运行时依赖；上传 `lib/` 中的 `libcsm_arguments.x64.so` 为 `csm-arguments-linux-x64` |
| `build-test` / `linux-arm64` | `ubuntu-24.04-arm` | `quay.io/pypa/manylinux2014_aarch64` 容器内 Unix Makefiles，`Release`，构建目录 `build/linux-arm64` | 全部 CTest；检查共享库的 glibc 符号上限与 `NEEDED` 白名单；上传 `lib/` 中的 `libcsm_arguments.arm64.so` 为 `csm-arguments-linux-arm64` |
| `build-test` / `windows-x64` | `windows-2022` | w64devkit MinGW-w64 x86_64（自带 gcc、CMake、Ninja），`Release`，构建时 `SOURCE_DATE_EPOCH=0`，构建目录 `build/windows-x64` | 全部 CTest；检查本平台 DLL 的导入表与 PE 基线；上传 `lib/` 中的 `libcsm_arguments.x64.dll`、`libcsm_arguments.x64.dll.a` 为 `csm-arguments-windows-x64` |
| `build-test` / `windows-x86` | `windows-2022` | 同一 w64devkit 的 `i686-w64-mingw32-gcc`，`Release`，构建时 `SOURCE_DATE_EPOCH=0`，构建目录 `build/windows-x86` | 全部 CTest；同样的运行时依赖与 PE 检查；上传 `lib/` 中的 `libcsm_arguments.x86.dll`、`libcsm_arguments.x86.dll.a` 为 `csm-arguments-windows-x86` |
| `commit-lib` | `ubuntu-24.04` | 无构建；任意分支 push 或手动触发且 `build-test` 通过后运行，PR 运行跳过 | 下载四个 `csm-arguments-*` artifact，有同名文件时失败，否则把全部文件以 `chore: 更新 lib 动态库` 提交到触发分支的 `lib/`；触发分支有 open PR 时批准该提交的 `action_required` pull_request 运行，批准失败输出 warning |
| `linux-x64-gcc` | `ubuntu-24.04` | 主机 GCC / Unix Makefiles，`Release`，`BUILD_TESTING=ON`，构建目录 `build/linux-x64-gcc` | 全部 CTest（验证标准 GCC 工具链，不上传产物） |
| `linux-x64-asan-ubsan` | `ubuntu-24.04` | GCC / Unix Makefiles，`Debug`，`CMAKE_C_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"`，可执行文件与共享库链接同一组 sanitizer，构建目录 `build/linux-x64-asan` | `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`、`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1` 下运行全部 CTest |

> [!NOTE]
> - `commit-lib` 以 `github-actions[bot]` 推送，该提交不触发 push 运行；在有 open PR 的分支上，
>   GitHub 为它创建的 pull_request 运行处于 `action_required`，由 `commit-lib` 批准，或由有写权限的
>   用户在 PR 页面选择 **Approve workflows to run**。
> - `lib/` 有变化时远端分支多出一个 `chore: 更新 lib 动态库` 提交，本地继续推送前先 `git pull --rebase`。
> - `SOURCE_DATE_EPOCH=0` 使 MinGW 导入库 `.dll.a` 的成员时间戳固定，源码不变时 `lib/` 不产生新提交。

Windows 工具链由 `.github/actions/setup-windows-w64devkit` 准备：把 w64devkit 自解压包
缓存到 `$env:RUNNER_TOOL_CACHE\w64devkit-csm-arguments`，缺失时依次尝试 GitHub 直连与
`gh-proxy.com` 镜像下载，校验固定 SHA256 后以 `-y -o<目录>` 解压；把 `CSM_W64DEVKIT`
写入 `GITHUB_ENV` 供构建步骤把 `\bin` 拼到 `PATH` 首位。

> [!NOTE]
> 修改测试矩阵或工具链时以 `.github/workflows/ci.yml` 与 `.github/actions/` 为准，并同步
> 更新本节。Linux x64 覆盖 Zig glibc 2.17 基线、GCC Release 与 ASan+UBSan 三种构建，
> Windows 覆盖 x64 与 x86 两种 MinGW 构建（交叉编译器来自同一 w64devkit）。并发用例在
> ASan+UBSan 与 Windows 构建中照常运行。

## 产物基线与兼容构建

目标基线：

- **Linux x64**：共享库只要求 glibc 2.17 及以下符号版本，`NEEDED`
  仅 `libc.so.6`、`libm.so.6`、`libpthread.so.0` 与 glibc 动态加载器 `ld-linux-x86-64.so.2`
  （均为系统库；Zig 产物会显式声明加载器，加载器也提供 `__tls_get_addr`），覆盖 RHEL 7+、
  Debian 8+、Ubuntu 13.10+（含 Ubuntu 22.04、Debian 12、RHEL 8/9、Alibaba Cloud Linux 3）。
- **Windows x64/x86**：`libcsm_arguments.x64.dll` / `libcsm_arguments.x86.dll` 的 PE 子系统
  与 OS 版本为 6.00（Windows Vista+），导入表仅 `KERNEL32.dll`、`msvcrt.dll`，
  静态链接 libgcc，不依赖 VC++ 可再发行组件、`libgcc` 或 `libwinpthread`。

Linux 兼容产物本地复现：

```bash
# 安装 Zig（Python 3.6+，装入用户目录；也可自行准备 zig 并设置 ZIG_BIN）
python3 -m pip install --user --disable-pip-version-check -i https://pypi.tuna.tsinghua.edu.cn/simple "ziglang==0.13.0"
chmod +x scripts/zig-cc.sh
cmake -S . -B build/linux-x64 -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
  -DCMAKE_C_COMPILER="$PWD/scripts/zig-cc.sh"
cmake --build build/linux-x64 --parallel
ctest --test-dir build/linux-x64 --output-on-failure
bash scripts/check_linux_glibc.sh 2.17 build/linux-x64/bin/libcsm_arguments.x64.so
bash scripts/check_linux_runtime_deps.sh build/linux-x64/bin/libcsm_arguments.x64.so
```

- `scripts/zig-cc.sh` 优先使用 `ZIG_BIN`，否则依次找 PATH 中的 `zig` 与 `ziglang` Python
  包；`ZIG_TARGET` 默认 `x86_64-linux-gnu.2.17`。
- `scripts/check_linux_glibc.sh` 读取 `readelf --version-info` 中的 `GLIBC_*` 版本并拒收
  高于基线的符号；`scripts/check_linux_runtime_deps.sh` 检查 `readelf -d` 的 `NEEDED`
  白名单。
- `scripts/check_windows_runtime_deps.ps1` 解析 PE 导入表、子系统与 OS 版本，默认允许
  `kernel32.dll`、`msvcrt.dll`，要求版本不低于 6.0。

> [!NOTE]
> Linux x64 兼容产物用 Zig 自带 clang 指定 glibc 2.17 目标构建，Linux arm64 在
> manylinux2014 容器内构建，二者都以符号版本检查保证与 manylinux2014（glibc 2.17）等效的
> 基线。Windows 产物由 MinGW 构建，`msvcrt.dll` 是 Windows 自带系统库；若需要只导入
> `KERNEL32.dll`，可用 MSVC 静态 CRT（`/MT`）本地构建，同样通过运行时依赖检查。

## LabVIEW 实测样本

`tests/samples/*.h` 是仓库自有、手工维护的 LabVIEW 实测基线：

- `variant_samples.h` 含 24 个 LabVIEW variant 样本的 `blob_hex`、`data_hex`、`td_hex`。
- `poc_variant_samples.h` 逐字收录 `NEVSTOP-LAB/poc-variant-binary-inspector` README §6
  的 40 个实测 blob（按该清单编号）。
- `type_cases.h` 含 43 个类型用例键、可被 AIXML 常量表达的键、HEXSTR 编/解码样本、API
  String 编码/格式/往返/逐值编码样本、浮点编码样本、枚举匹配样本与差异清单。
- `safestr_samples.h` / `errstr_samples.h` 含对应编码方案的双向样本。

各表的样本数量与覆盖范围见 [`labview-verification.md`](labview-verification.md)。

测试通过 `tests/labview_case_builders.h` 按样本键构造公共类型与值：`lv_type(key)`、
`lv_value(key)` 支持 43 个类型用例键、`sample:<key>`（24 个 variant 样本的命名类型/值）、
`api:*` 与 `proto:*`（API String 用例与原型值）以及样本头文件中的少量别名。返回的每个
类型与值都由调用方拥有，使用 `csm_arg_type_release()` / `csm_arg_value_release()` 释放。
构造器还提供数组、簇、枚举、波形与命名类型辅助函数，测试不依赖 LabVIEW 运行时，仅对照
固定下来的实测基线断言。

### 新增或调整样本

样本必须来自 LabVIEW 的实测输出，不由 C 实现的输出反推。

1. 在 LabVIEW 中用探针 VI 取得实测结果（blob、HEXSTR、API String 文本、SAFESTR/ERRSTR 参数等）。
2. 把结果追加到对应头文件的样本表；头文件注释里的样本数量同步更新。
3. 新增类型用例键时：
   - 把键加入 `LV_TYPE_CASE_KEYS`（可用 AIXML 常量表达的再加入 `LV_TYPE_CASE_EXPRESSIBLE_KEYS`）。
   - 补齐 `LV_HEXSTR_DECODE`（以及可表达时的 `LV_HEXSTR_ENCODE`）与 API String 样本；
     测试断言这些表的数量与键集合互相一致。
   - 在 `tests/labview_case_builders.h` 增加该键的类型与值构造。
4. C 实现与实测行为刻意不同时，把键与原因写入 `LV_API_ENCODE_DIVERGENCES`、
   `LV_API_FORMAT_DIVERGENCES` 或 `LV_API_ROUNDTRIP_DIVERGENCES`，并在
   [`labview-verification.md`](labview-verification.md) 的差异清单中补充说明。
5. 运行 `ctest -L interop`（以及全部测试）确认通过。

## 同步 MassData 源码

`src/third_party/csm_massdata/` 是 `NEVSTOP-LAB/CSM-MassData-Parameter-Support` 中
`core/include/`、`core/src/` 与 MIT 许可的镜像，`README.md` 记录上游仓库、分支与提交。
同步命令：

```bash
python tools/update_massdata_source.py --ref Dev_2026Q4
```

脚本行为：

1. 通过 GitHub API 解析上游引用的 commit，再从 `codeload.github.com` 下载该提交；
   `--archive <tar.gz>` 改用本地归档，`--commit` 指定其记录的提交。
2. 校验许可、`core/include/csm_massdata.h`（ABI 版本 2）与 `core/src/csm_massdata.c`
   存在，全部有效后再写入。
3. 与 `--reference` 指定的 Git 引用（默认 `HEAD`）逐字节比较；有差异时写入全部上游文件、
   删除上游已不存在的文件并重写 `README.md`，无差异时不改动文件。
4. `--bump-version` 在有差异时同时递增 `CMakeLists.txt` 的项目补丁版本与
   `include/csm_arguments/base.h` 的 `CSM_ARGUMENTS_VERSION_PATCH`。
5. 在 GitHub Actions 中向 `GITHUB_OUTPUT` 写入 `changed` 与 `commit`。

`.github/workflows/update-massdata-source.yml` 每日及手动运行：先运行
`tools/test_update_massdata_source.py`，再以 `--bump-version` 检查 `Dev_2026Q4`；源码有变化时
在 Linux 构建并运行全部测试，以 `chore: 同步 MassData 源码 <上游短提交>` 直接提交到 `main`，
随后触发 `main` 的 CI；CI 构建通过后由 `commit-lib` 同步 `lib/`。
同步后需要：

- 核对 `csm_massdata.h` 中的 `CSM_MASSDATA_ABI_VERSION` 仍为 2（`src/mass_data.c` 与
  文档按 ABI v2 适配）。
- 重新构建并运行全部测试，尤其是 `ctest -L massdata`。
- 如核心状态码或参数上限有变化，同步调整 `src/mass_data.c` 的状态映射与
  `docs/argument-encoding.md`、`docs/c-api.md` 中的 MassData 说明。
- 上游 `core/src/` 新增 `.c` 文件时，在 `CMakeLists.txt` 中加入编译。

## 新增类型或编码方案

### 新增 LabVIEW 基本类型或数据类型

1. 在 `include/csm_arguments/value.h` 增加类型码宏与对应的类型/值接口（如确实需要）。
2. 在 `src/type.c` 增加类型描述符构造、访问与相等性支持；在 `src/value.c` 增加值构造、
   复制、释放与访问器支持；需要推导时同步 `csm_arg_type_infer()` 与
   `csm_arg_checked_array_shape()`。
3. 在 `src/variant_td.c` 增加 TD 编解码与记录规则，在 `src/variant_data.c` 增加数据区
   编解码，必要时在 `src/variant_blob.c` 处理完整 blob 的特殊规则（如 `0x54` 子类型）。
4. 在 `src/api_string.c` / `src/api_string_compound.c` 增加 API String 编码、解码与分派，
   以及该类型自己的文本语法校验。
5. 补充测试：更新 `tests/labview_case_builders.h` 的样本键与构造，新增/更新
   `tests/test_variant.c`、`tests/test_api_string.c`、`tests/test_type_coverage.c`、
   `tests/test_robustness.c`；如需 LabVIEW 实测基线，按上文“新增或调整样本”更新
   `tests/samples/`。
6. 同步文档：`README.md` 的支持范围与数据类型对应、`docs/argument-encoding.md` 的文本
   格式、`docs/variant-binary-format.md` 的类型码/数据区/边界、`docs/c-api.md` 的接口与
   映射、`docs/labview-verification.md` 的实测结论（如有变化）。

### 新增编码方案

1. 在 `include/csm_arguments/protocol.h` 定义方案的类型标记宏，并视需要新增公共头。
2. 新增 `include/csm_arguments/<方案>.h` 与 `src/<方案>.c`，实现编解码入口与释放函数；
   公共函数遵循本库约定：返回 `csm_arg_status_t`、输出拥有对象、失败写入
   `csm_arg_last_error()`、所有格式错误返回 `CSM_ARG_ERROR_FORMAT`。
3. 在顶层 `CMakeLists.txt` 的 `CSM_ARGUMENTS_SOURCES` 注册新源文件；如新增公共头，
   确认 `include/csm_arguments.h` 包含它。
4. 在 `tests/` 新增该方案的测试目标（在 `tests/CMakeLists.txt` 添加）或并入合适测试文件，
   并在需要时把 LabVIEW 实测样本加入 `tests/samples/`。
5. 更新 `README.md` 支持范围与 VI 对应表、`docs/argument-encoding.md`、`docs/c-api.md`；
   若涉及新的二进制格式，新增或扩展 `docs/variant-binary-format.md`。
