# 构建选项与兼容范围

代码要求 C++11 或更高版本，异常可开可关。下表区分本地实际验证与 CI 维护目标；CI 配置本身不代表对应平台已经运行成功。

## 接入与升级

C++11 至 C++23 使用同一套随库内联存储。头文件通过 `_MSVC_LANG` 或 `__cplusplus` 判断语言模式。核心目标 `talon::status` 要求至少 C++11，只对 MSVC 的 C++ 编译传递 `/Zc:preprocessor`。宿主自行选择语言标准。直接使用头文件无需 CMake，使用宏的 MSVC 用户需自行开启合规预处理器。

### 从 v0.1.0 升级

替换整套头文件并重新编译全部使用者，避免内联定义混用。重点检查以下调用。

- 将直接传给消息工厂的有符号或无符号字节数组、指针改成显式长度的字符串。定长 `char[N]` 可以直接传入，读取范围止于首个 NUL 或数组末尾。
- 左值 `message()` 仍借用原字符串。非 const 右值现在移出消息，const 右值复制消息。保存指向 `Status::message` 的成员函数指针时需要指定重载类型。
- 同时具备文本转换和流插入器的类型应核对实际输出。直接文本构造和工厂都会使用匹配的插入器。只支持非 const 转换的对象可先显式转换为有效文本。
- 返回 `absl::StatusOr<absl::Status>` 的调用应先检查外层 `ok()`，再按业务需要检查值本身。传播宏和显式适配器现在会保留外层失败。

### 宿主关闭异常

核心目标不设置 `-fexceptions`、`-fno-exceptions` 或 `/EH`，也不修改标准库的异常设置。项目已有编译策略时无需再做配置。GCC/Clang 示例可直接加 `-fno-exceptions`。MSVC 在关闭编译器展开的同时，应使用与之匹配的标准库设置。项目对独立无异常测试目标使用 `/EHs-c-` 和 `_HAS_EXCEPTIONS=0`，不会传播给应用。

异常模式取自编译器及标准库配置。不要手动覆盖内部探测宏。由于部分内联函数会按异常模式选择实现，同一程序中使用这些头文件的翻译单元必须统一设置，避免违反 C++ 单一定义规则。Abseil 等可选依赖也应使用匹配的配置。只关闭异常不要求关闭 RTTI。

以下命令用于从零验证一个无异常构建，包括测试、示例、基准和嵌套消费工程。

```sh
cmake -S . -B build-noexcept -DCMAKE_CXX_COMPILER=g++-12 \
  -DCMAKE_CXX_FLAGS="-fno-exceptions -fno-rtti" -DCMAKE_BUILD_TYPE=Release \
  -DTALON_STATUS_CXX_STANDARD=11 -DTALON_STATUS_BUILD_TESTS=ON \
  -DTALON_STATUS_BUILD_EXAMPLES=ON -DTALON_STATUS_BUILD_BENCHMARKS=ON \
  -DTALON_STATUS_STRICT_WARNINGS=ON
cmake --build build-noexcept --parallel 4
ctest --test-dir build-noexcept --output-on-failure --parallel 4
```

普通测试构建也会独立编译一个无异常消费程序，验证正常返回、格式化失败和六个独立进程中的误用终止。全局关闭异常时，专门注入 throw 的测试仅在对应的开启异常配置运行。正常路径、状态切换、错误传播、并发、容器和消费工程仍然运行。错误访问的行为见[接口契约](contracts.md)。

### 从双实现版本升级

1. 删除旧的 `TALON_STATUS_BACKEND` 配置和预处理定义，移除对 `TALON_STATUS_HAS_STD_EXPECTED`、`TALON_STATUS_USE_STD_EXPECTED` 的条件判断。新版不提供这些开关，也不会自动把消费项目提升到 C++23。
2. 用干净的安装前缀和构建目录重新生成包、预编译头、静态库、动态库、插件与应用。即使源码接口相同，旧头与新头生成的结果对象也不能跨模块混用。大量存放结果对象时请检查[对象尺寸](performance.md)。
3. 请显式包含业务代码所需的标准头，例如智能指针所需的 `<memory>`。项目自身使用 `std::expected` 时也要自行引入相应标准头。这些标准库结果、错误包装及其专用标记现在按普通值类型处理。若 T 接受这些对象，构造或赋值可产生一个成功的 Talon 结果，内部对象本身可能仍表示错误。需要传播错误时请先显式检查并转换。Talon 自己的 Status、StatusOr 和原位构造标记仍受[接口契约](contracts.md)约束。
4. 将 Talon 作为源码子目录并需要联动安装时，在 `add_subdirectory` 前显式设置 `TALON_STATUS_INSTALL` 为 `ON`。仅调用 `find_package` 的消费方无需设置此选项。独立安装包只分发头文件、许可证和 CMake 元数据。

## 选项

| 选项 | 默认 | 说明 |
|---|---|---|
| TALON_STATUS_CXX_STANDARD | 11 | 只控制 Talon 测试、示例和基准，可选 11/14/17/20/23 |
| TALON_STATUS_INSTALL | 顶层 ON，子目录 OFF | 生成安装规则与包文件，开启时测试安装包消费 |
| TALON_STATUS_BUILD_TESTS | OFF | 内置断言框架，无下载，并发测试使用系统线程库 |
| TALON_STATUS_BUILD_EXAMPLES | OFF | 构建 basic 示例 |
| TALON_STATUS_BUILD_BENCHMARKS | OFF | 两个翻译单元的无依赖微基准；与测试同时开启时增加 smoke 测试 |
| TALON_STATUS_WITH_ABSL | OFF | 复用已有 Abseil 目标或查找安装包，提供 talon::status_absl |
| TALON_STATUS_ABSL_TESTS | OFF | 必须开启核心测试；自动启用适配目标 |
| TALON_STATUS_STRICT_WARNINGS | OFF | 仅项目自身目标启用严格警告及 Werror/WX |
| TALON_STATUS_SANITIZERS | OFF | GCC/Clang 测试目标 ASan+UBSan，不传播消费端 |
| TALON_STATUS_COVERAGE | OFF | GCC/gcov 测试插桩，不传播消费端 |

分配失败注入测试替换全局 new/delete，必须与 ASan 的分配器拦截分开：sanitizer 配置下该测试仍完整运行，但不加 ASan/UBSan；其他生命周期测试照常插桩。覆盖率仍包含分配失败测试。Clang12 使用实测支持的 LLVM 选项开启返回后栈检测插桩。GCC12/libasan.so.8 的 fake-stack 会破坏 128 字节超对齐对象的对齐，仓库在 `tests/toolchain/gcc12_asan_alignment.cc` 保留了不依赖 Talon 的最小复现。CI 通过 Clang 执行返回后栈访问检查（UAR），GCC 运行其余 ASan/UBSan 检查并关闭 UAR。

在 Linux GCC 12 / libstdc++ 12 上，安装关闭 RTTI 编译的自定义 `std::numpunct` 可能在标准库的 `__dynamic_cast` 中崩溃。测试将自定义 locale 的构造隔离在 `tests/grouped_locale.cc`，仅该文件显式开启 RTTI。核心库不创建这种自定义 facet，也不向用户传播 RTTI 编译选项。

`TALON_STATUS_USE_LINE_COUNTER` 是预处理器宏，不是 CMake 缓存选项。需要时使用 `target_compile_definitions(app PRIVATE TALON_STATUS_USE_LINE_COUNTER=1)`，相关 TU 都保持一致。

## 支持依据

| 工具链 | 语言范围 | 证据性质 |
|---|---|---|
| Linux GCC 11.4 / libstdc++11 | C++11 | 本地编译、运行，含 Abseil 20211102.0 |
| Linux GCC 12.3 / libstdc++12 | C++11/14/17/20/23 | 本地编译与运行，17 和 23 另测 Abseil 20250127.1 |
| Linux Clang 12.0.1 / 本机 libstdc++ | C++11 | 本地编译与运行 |
| Linux GCC 13.4 / 14.3 / 15.2 | C++11/23 | 本地安装包压测，使用各版本头文件及共享运行库 libstdc++.so.6.0.35 |
| Linux Clang 18.1.8 / libc++ 18、Clang 20.1.8 / libc++ 20 | C++11/23 | 本地安装包压测，ASan 组合限制见[压测说明](stress.md) |
| macOS Intel 与 Apple Silicon / AppleClang + libc++ | C++11/23 | GitHub Actions 构建 x86_64 与 arm64，在运行器原生架构上执行 CTest |
| Windows VS2022 / MSVC STL | C++17/23 | CI 配置，CMake 选择可用的标准选项 |

GitHub Actions 在 Intel 运行器上构建两种架构并执行原生 x86_64 测试。C++23 任务还以 `CMAKE_OSX_ARCHITECTURES=arm64;x86_64` 配置嵌套消费工程，通过 `lipo` 核对同一个二进制同时包含两种架构。独立的 `macos-arm64` 任务确认主机为 Apple Silicon，检查二进制架构，再在同一运行器上依次执行 C++11 与 C++23 原生测试。默认使用 `macos-26`，手动触发时可通过 `macos_arm64_runner` 选择 `macos-15`。交叉编译或未获得运行器的任务不算原生测试通过。

Abseil 适配的 CI 配置使用 20250127.1 和 C++17/23。第三方库可能要求更高的语言标准。同版本 Abseil 的 `ABSL_OPTION_USE_STD_STRING_VIEW`、编译模式或标准库配置也可能造成 ABI 差异，应使用匹配的构建配置，并在存在多个安装时指定 `absl_DIR`。

## 补充验证命令

```sh
# Release、严格警告
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release \
  -DTALON_STATUS_BUILD_TESTS=ON -DTALON_STATUS_STRICT_WARNINGS=ON
cmake --build build-release --parallel 4
ctest --test-dir build-release --output-on-failure --parallel 4

# GCC 12，关闭 RTTI、禁用可选复制消除，链接时也将诊断视为错误
cmake -S . -B build-lto -DCMAKE_CXX_COMPILER=g++-12 \
  -DCMAKE_BUILD_TYPE=Release -DTALON_STATUS_CXX_STANDARD=23 \
  -DTALON_STATUS_BUILD_TESTS=ON -DTALON_STATUS_STRICT_WARNINGS=ON \
  '-DCMAKE_CXX_FLAGS=-fno-rtti -flto -fno-elide-constructors -D_GLIBCXX_ASSERTIONS -Wodr' \
  -DCMAKE_EXE_LINKER_FLAGS=-Werror
cmake --build build-lto --parallel 4
ctest --test-dir build-lto --output-on-failure

# GCC 12，ASan 与 UBSan
cmake -S . -B build-asan -DCMAKE_CXX_COMPILER=g++-12 \
  -DCMAKE_BUILD_TYPE=Debug -DTALON_STATUS_CXX_STANDARD=23 \
  -DTALON_STATUS_BUILD_TESTS=ON \
  -DTALON_STATUS_SANITIZERS=ON
cmake --build build-asan --parallel 4
ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=0 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
  ctest --test-dir build-asan --output-on-failure

# 独立执行线程检测，避免与 ASan 混用
g++-12 -std=c++17 -O1 -g -fsanitize=thread -fno-omit-frame-pointer -pthread \
  -Iinclude tests/concurrency_test.cc -o build-asan/talon-thread-test
TSAN_OPTIONS=halt_on_error=1 build-asan/talon-thread-test

# GCC覆盖率，gcovr是可选的开发工具，并非库依赖
cmake -S . -B build-coverage -DCMAKE_CXX_COMPILER=g++-12 \
  -DCMAKE_BUILD_TYPE=Debug -DTALON_STATUS_CXX_STANDARD=11 \
  -DTALON_STATUS_BUILD_TESTS=ON \
  -DTALON_STATUS_COVERAGE=ON
cmake --build build-coverage --parallel 4
ctest --test-dir build-coverage --output-on-failure
gcovr --gcov-executable gcov-12 --root . --filter include/talon/ \
  --exclude-unreachable-branches --print-summary --html-details coverage.html
```

CI 默认核心构建禁用 Abseil 查找；适配 job 显式下载固定的真实版本到独立目录。GitLab macOS/Windows job 需要带指定 tag 的自有 runner，并通过 `TALON_ENABLE_MACOS_RUNNER=1` / `TALON_ENABLE_WINDOWS_RUNNER=1` 启用，不能把未调度作通过。跨平台共享的库配置、CI runner 可用性和未来编译器升级仍需维护者验证。
