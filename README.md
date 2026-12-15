# talon-status

[![C++ contracts](https://github.com/cq-cdy/talon-status/actions/workflows/ci.yml/badge.svg)](https://github.com/cq-cdy/talon-status/actions/workflows/ci.yml)
[![C++](https://img.shields.io/badge/C%2B%2B-11%20to%2023-00599C.svg)](docs/compatibility.md)
[![Header only](https://img.shields.io/badge/library-header--only-success.svg)](include/talon)
[![License](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)

`talon-status` 是一个只需头文件的 C++ 错误处理库。只关心操作是否成功时返回 `talon::Status`，成功后还需要一个值时返回 `talon::StatusOr<T>`。三个可选的宏负责提前返回错误、提取值或跳过失败的循环项。

**要求 C++11 或更高版本，支持开启或关闭 C++ 异常。** 核心库只依赖标准库，无需链接额外二进制文件。C++11 至 C++23 使用同一套内联存储，不依赖 `std::expected`。Abseil 互操作、短宏、测试、示例和基准均需显式启用。

[快速试跑](#快速试跑) · [安装与接入](#安装与接入) · [使用示例](#使用示例) · [无异常构建](#无异常构建) · [测试环境与结果](#测试环境与结果) · [性能实测](#性能实测) · [复现测试](#复现测试)

## 快速试跑

在装有 Git 和 C++ 编译器的 Linux 或 macOS 终端执行以下命令，无需安装 CMake。

```sh
git clone --depth 1 https://github.com/cq-cdy/talon-status.git
cd talon-status
mkdir -p build-quick
c++ -std=c++11 -O2 -Iinclude examples/basic.cc -o build-quick/basic
./build-quick/basic
```

[示例程序](examples/basic.cc)创建一个值，并跳过批处理中编号为 `-1` 的失败项。终端会显示以下三行。

```text
Built value: 42
Processed: 1
Processed: 3
```

## 安装与接入

生产接入可以从 [v0.1.1 发布页](https://github.com/cq-cdy/talon-status/releases/tag/v0.1.1) 下载 `talon-status-0.1.1.zip` 和同名的 `.sha256` 文件。精简包中只有头文件、CMake 配置和许可证。升级用户请先阅读[接口变动](docs/compatibility.md#从-v010-升级)。

在两个下载文件所在的目录运行以下命令。macOS 可用 `shasum -a 256 -c talon-status-0.1.1.zip.sha256` 执行校验。

```sh
sha256sum -c talon-status-0.1.1.zip.sha256
unzip talon-status-0.1.1.zip -d talon-install
```

直接编译时添加 `-I"$PWD/talon-install/include"`。使用 CMake 时把 `"$PWD/talon-install"` 加入 `CMAKE_PREFIX_PATH`，再通过 `find_package(talon-status 0.1.1 CONFIG REQUIRED)` 获取 `talon::status`。

| 需求 | 推荐方式 | 应用依赖 |
|---|---|---|
| 只拷贝库文件，使用自有构建系统 | [直接包含头文件](#直接包含头文件) | 将 `include/` 加入搜索路径 |
| 多个项目共享一个安装前缀 | [CMake 安装包](#cmake-安装包) | `find_package` 和 `talon::status` |
| 依赖源码已放入工程 | [源码子目录](#源码子目录) | `add_subdirectory` 和 `talon::status` |
| 配置时自动拉取固定版本 | [FetchContent](#fetchcontent) | `FetchContent_MakeAvailable` 和 `talon::status` |

### 直接包含头文件

将完整的 `include/talon/` 复制到项目的头文件目录，保留 `internal/` 和 [LICENSE](LICENSE)。例如复制后文件位于 `third_party/include/talon/status.h`，编译时使用 `-Ithird_party/include`。使用宏的 MSVC 源文件需要合规预处理器 `/Zc:preprocessor`，通过 CMake 目标接入时会自动传递这个选项。

### CMake 安装包

使用 CMake 3.16 或更新版本。在上面克隆的仓库根目录执行下列命令，安装到项目内的独立目录，不需要管理员权限。

```sh
cmake -S . -B build-install -DCMAKE_INSTALL_PREFIX="$PWD/install"
cmake --install build-install
```

默认安装只包含 **11 个头文件、3 个 CMake 包文件和许可证**。默认配置注册零项测试，不下载测试框架，也不查找 Abseil。只需向下游分发安装目录即可。

在仓库旁新建 `talon-demo/`，把[完整示例](#使用示例)保存为 `talon-demo/main.cc`，再创建 `talon-demo/CMakeLists.txt`。

```cmake
cmake_minimum_required(VERSION 3.16)
project(talon_demo LANGUAGES CXX)

find_package(talon-status CONFIG REQUIRED)
add_executable(app main.cc)
target_link_libraries(app PRIVATE talon::status)
```

继续在 `talon-status/` 根目录执行。以下命令使用单配置生成器。

```sh
cmake -S ../talon-demo -B ../talon-demo/build -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build ../talon-demo/build --parallel 4
../talon-demo/build/app
```

### 源码子目录

若已将库放到 `third_party/talon-status/`，保留上例的 `cmake_minimum_required` 和 `project`，将其余三行替换为以下内容。

```cmake
add_subdirectory(third_party/talon-status)
add_executable(app main.cc)
target_link_libraries(app PRIVATE talon::status)
```

默认子目录接入只需库的 `CMakeLists.txt` 和 `include/`。宿主的 `BUILD_TESTING=ON` 不会启用 Talon 测试。子目录默认不注册安装规则。如需随宿主一起安装，在引入完整源码前设置 `set(TALON_STATUS_INSTALL ON)`。

### FetchContent

也可以保留安装包示例的前两行，将其余三行替换为下方代码。这里固定到本页测试所用的[源码提交](https://github.com/cq-cdy/talon-status/commit/9064b3053fdd85c65645fe7c343a8248a7fc7d6e)。首次配置需要 Git 和网络。拉取源码会下载仓库中的测试文件，默认不会编译它们。需要精简分发时优先使用安装包。

```cmake
include(FetchContent)
FetchContent_Declare(
  talon_status
  GIT_REPOSITORY https://github.com/cq-cdy/talon-status.git
  GIT_TAG 9064b3053fdd85c65645fe7c343a8248a7fc7d6e
)
FetchContent_MakeAvailable(talon_status)
add_executable(app main.cc)
target_link_libraries(app PRIVATE talon::status)
```

以上三个 CMake 例子均假设 `app` 自己使用 Talon。如果公开头文件暴露了 Talon 类型，库目标通常应使用 `PUBLIC`，纯头文件目标使用 `INTERFACE`，让下游也能获得头文件搜索路径和最低语言标准。

## 使用示例

下面是完整的 `main.cc`。函数先判断条目数是否合法，再检查容量上限。调用者可以读取成功值，也可以按错误码处理失败。

```cpp
#include <iostream>

#include "talon/status_macros.h"

talon::StatusOr<int> PositiveCount(int count) {
  if (count <= 0) {
    return talon::InvalidArgumentError("count must be positive, got ", count);
  }
  return count;
}

talon::Status CheckCapacity(int count) {
  if (count > 1024) return talon::OutOfRangeError("count exceeds 1024");
  return talon::OkStatus();
}

talon::StatusOr<int> BatchBytes(int count) {
  TALON_ASSIGN_OR_RETURN(int n, PositiveCount(count));
  TALON_RETURN_IF_ERROR(CheckCapacity(n));
  return n * 4;
}

int main() {
  const int counts[] = {8, 0, 1025};
  for (int count : counts) {
    auto result = BatchBytes(count);
    if (result.ok()) {
      std::cout << *result << " bytes\n";
    } else {
      std::cout << result.status() << '\n';
    }
  }
}
```

运行后会看到一个成功值和两种不同的错误。

```text
32 bytes
INVALID_ARGUMENT: count must be positive, got 0
OUT_OF_RANGE: count exceeds 1024
```

### 按需选择头文件

| 头文件 | 功能 |
|---|---|
| `talon/status_fwd.h` | 只声明函数签名、指针或引用，无标准库头依赖 |
| `talon/status.h` | 17 个状态码、`Status`、`OkStatus()` 和错误工厂 |
| `talon/status_or.h` | 上述类型及 `StatusOr<T>`、`talon::in_place`、`BadStatusOrAccess` |
| `talon/status_macros.h` | 状态类型和三个带 `TALON_` 前缀的宏 |
| `talon/status_macros_short.h` | 额外启用去掉前缀的短宏，遇到同名宏时报错 |
| `talon/absl_adapter.h` | Abseil 显式转换和跨库错误传播 |

公共头只声明 `talon::StatusOr<int> ReadId();` 时可使用前向声明头。定义函数、按值调用或访问结果成员的文件需要完整类型。

### 错误传播与对象寿命

| 宏 | 成功时 | 失败时 |
|---|---|---|
| `TALON_ASSIGN_OR_RETURN(lhs, expr)` | 提取值，声明或赋值给 `lhs` | 返回错误，不求值 `lhs` |
| `TALON_RETURN_IF_ERROR(expr)` | 继续执行，不移动成功结果中的值 | 从当前函数返回错误 |
| `TALON_CONTINUE_IF_ERROR(expr)` | 继续当前迭代 | 丢弃错误并跳到最近一层循环的下一次迭代 |

三个宏对 `expr` 都只求值一次。使用时注意以下边界。

- `ASSIGN_OR_RETURN` 展开成多条语句。在条件、循环和 `switch` 分支里使用花括号。含逗号的声明需要整体加括号，例如 `TALON_ASSIGN_OR_RETURN((std::pair<int, int> pair), MakePair());`。
- 赋值宏按值保存结果。移动专用的左值结果需要显式传入 `std::move(result)`。提取的引用不能逃出结果对象的生命周期。
- 先检查 `ok()` 再访问值。成功的指针结果仍可能为空。仅将非 OK 的 `Status` 用作 `StatusOr<T>` 的错误来源，误用行为见下表。
- `status.message()` 在左值上返回只读引用，在临时对象上返回自有字符串。跨语句保存消息可以写 `std::string text = Lookup().status().message();`。从临时字符串取得的 `string_view` 或裸指针不能延长其寿命。
- 已知长度的 `char[N]` 在数组末尾或首个 NUL 处停止。裸 `char*` 必须正确终止。对 `signed char`、`unsigned char` 等字节缓冲区，先按有效长度构造字符串或编码再传给错误工厂。
- 同一个对象可并发只读，前提是 `T` 也支持并发只读。写入、移动和析构需要调用方同步。跨模块交换对象时应统一头文件版本、编译器、语言模式和标准库 ABI。
- 在共享头的 inline 函数或模板中使用宏时，要保证各翻译单元展开一致。需要时统一定义 `TALON_STATUS_USE_LINE_COUNTER=1`，并将每个赋值宏放在不同的行。

更多细节见[公共接口与安全契约](docs/contracts.md)，包括类型约束、临时对象、异常保证和预处理器限制。

### 无异常构建

Talon 自动跟随编译单元的异常设置。`talon::status` 不添加异常编译选项，无需额外定义宏。使用 GCC 或 Clang 的工程可以直接试跑以下命令。

```sh
mkdir -p build-quick
c++ -std=c++11 -O2 -fno-exceptions -fno-rtti -Iinclude examples/basic.cc -o build-quick/basic-noexcept
./build-quick/basic-noexcept
```

上面的 `BatchBytes` 在两种模式下得到相同的结果。正常业务错误通过状态码和消息返回，调用者无需编写 `try/catch`。只有以下边界行为随异常模式改变。

| 场景 | 开启异常 | 关闭异常 |
|---|---|---|
| 误将 OK 状态作为错误构造或赋值 | 抛出 `std::invalid_argument` | 调用 `std::abort()` |
| 在失败结果上调用 `value()`、`*` 或 `->` | 抛出 `talon::BadStatusOrAccess` | 调用 `std::abort()` |
| 工厂流式拼接时出现 failbit 或 badbit | 默认抛出 `std::ios_base::failure` | 保留错误码，丢弃残缺消息并返回 `(format error)` |

这些检查在 Release 下仍生效。关闭异常不会消除标准库分配，也不保证内存耗尽时能够恢复。请确保参与同一程序的 Talon 头文件使用者保持一致的异常设置，且用户类型、插入器和第三方库不会向无异常代码抛出异常。MSVC 及完整工程的配置见[构建说明](docs/compatibility.md)。

### 可选 Abseil 互操作

已安装 Abseil 的项目可显式请求适配组件，并在源文件中包含 `talon/absl_adapter.h`。

```cmake
find_package(talon-status CONFIG REQUIRED COMPONENTS absl)
target_link_libraries(app PRIVATE talon::status_absl)
```

源码集成时，在引入前设置 `set(TALON_STATUS_WITH_ABSL ON)`。如果宿主已提供 `absl::status` 和 `absl::statusor`，会直接复用。安装包还支持 `OPTIONAL_COMPONENTS absl`，可通过 `if(TARGET talon::status_absl)` 判断是否可用。

`ToTalonStatus`、`ToAbslStatus`、`ToTalonStatusOr` 和 `ToAbslStatusOr` 用于显式转换。跨库转换保留标准错误码和完整消息。Abseil 的 payload 仅在同体系传播时保留。

对 `absl::StatusOr<absl::Status>`，应先判断外层操作是否成功，再检查内层业务值。Talon 宏与显式转换保留外层失败。成功值携带的 `absl::Status` 可独立表示错误并保留其 payload。

## 测试环境与结果

以下为提交 [`9064b30`](https://github.com/cq-cdy/talon-status/commit/9064b3053fdd85c65645fe7c343a8248a7fc7d6e) 对应源码的本地验证记录。不同配置会重复运行相同用例，各行的计数不能相加作为独立测试数。

| 项目 | 实测环境 |
|---|---|
| 主机 | Intel Core i5-13500H，x86_64，WSL2，Ubuntu 22.04.3，Linux 5.15.167.4 |
| 构建工具 | CMake 3.16.8、3.26.5，Ninja 和 Unix Makefiles |
| 编译器 | GCC 11.4、12.3、13.4、14.3、15.2，Clang 12.0.1、18.1.8、20.1.8 |
| 标准库 | libstdc++、libc++ 18/20。GCC 13～15 使用各自版本头及共享运行库 `libstdc++.so.6.0.35` |
| 语言与优化 | C++11/14/17/20/23，`-O0`、`-Og`、`-O1`、`-O2`、`-O3`、`-Os`、`-Oz` |
| 额外配置 | 开启异常、关闭异常、LTO、关闭 RTTI、禁用可选复制消除、栈保护、FORTIFY、libstdc++ 调试迭代器和新旧字符串 ABI |
| Abseil | 20211102.0 配合 C++11，20250127.1 配合 C++17/23 |

| 检查 | 结果和范围 |
|---|---|
| CMake / CTest | 36 组配置通过，32 组各 53 项，4 组含 Abseil 各 56 项，共 1,920 次执行。10 组全局关闭异常，其余配置另建无异常测试目标。Clang 18 动态 libc++ 开启异常的 ASan 组使用下文所述的隔离修复 |
| 安装包直接编译 | 两种异常模式各 124 组，分别运行递归、连续传递、完美转发和消息边界压测，共 992 次通过 |
| 消息与寿命 | 每次 109,200 个定长字段场景，另测流脱敏、临时状态取消息、分配失败回滚和字节缓冲区误用的编译期诊断 |
| 嵌套 Abseil 状态 | 每次 16 个错误码各 65,536 轮，逐轮比较内外层状态、消息与 payload。Clang 20 的开启和关闭异常构建还运行了 ASan 与 UBSan |
| 核心递归 | 开启异常时每次 4,283 个场景，关闭时 2,859 个。1,024 个节点以内逐层注入入口和出口错误，开启异常时额外逐层抛出异常。更深图各抽 32 个位置，最深 65,536 个活跃节点 |
| GCC 12 系统 ASan/UBSan | 额外 46 组深链通过。两种异常模式各测 22 组，开启异常时再测两组禁用内联的 C++11 构建 |
| 跨库递归 | 每组 14,090 个场景，检查四种入口、消息、payload 和析构平衡 |
| 转发与所有权 | 65,536 轮，覆盖四种引用类别、数组和函数引用、提前返回、独占资源及异常回滚 |
| 连续传递 | 5 条各 1,048,576 步的路径，检查 1 MiB 二进制错误消息和首个错误的保留 |
| 并发与线程检测 | 每次 32 线程共 1,048,576 轮，C++11/23 分别在两种异常模式下通过独立 ThreadSanitizer 检查 |
| 模糊测试 | Clang 20、libFuzzer、ASan 和 UBSan，每种异常模式 4 个种子各 250,000 次，合计 200 万次，未报告断言或检测器错误 |
| 覆盖率 | GCC 12、C++11、gcov，核心头文件 327/329 行命中（99.39%）。两行终止路径由进程测试独立验证，未计入命中数 |
| ARM 模拟 | 交叉 GCC 11.2，Linux QEMU 用户态 ARM32 硬浮点和 AArch64，开异常 60 项、关异常 66 项通过 |

每种异常模式的 124 组直接编译测试按编译器选取 C++11 和一个较新标准。GCC 11 选 C++20，Clang 12 选 C++17，其他选 C++23。Clang 18 分测两种标准库。GCC 11 使用六档优化，其余加入 `-Oz`。并非每个编译器都测试了每个标准和选项的全部组合。

### 已知限制

- **Clang 18 动态 libc++ 与 ASan**。本机原始 libc++abi 在标准异常析构时存在分配与释放函数的绑定问题。开启异常时使用[隔离启动器](tests/toolchain/clang18_libcxx_asan.sh)修正测试进程的动态绑定，53 项通过。关闭异常和 RTTI 时使用原版运行库，53 项和 6 组压力程序通过。安装 Talon 不会修改系统运行库。
- **GCC 12 的超深异常展开**。本机系统 libasan 的单次栈清理上限为 64 MiB。C++11 下禁用可选复制消除时，调整压测程序的临时对象寿命后，65,536 个活跃节点的栈占用在 `-O1` 下从 142.50 MiB 降到 55.25 MiB，在 `-O2` 下从 148.25 MiB 降到 59.00 MiB。两组都已在原版运行库上通过。
- 深链测试单独将主线程栈上限设为 256 MiB。生产线程的栈预算需要单独验证。上述本地结果不覆盖真实 ARM 设备、原生 Windows/MSVC、macOS 或业务生产负载。

工具链诊断和重放命令见[压测说明](docs/stress.md)。远端各平台的最新状态见 [GitHub Actions](https://github.com/cq-cdy/talon-status/actions/workflows/ci.yml)。

## 性能实测

以下是 v0.1.1 精简包的结果。使用上述主机的 GCC 12.3、libstdc++ 12，固定 CPU 0，交替运行 v0.1.0 和 v0.1.1 的两种异常模式。完整对照见[性能报告](docs/performance.md)。本机微基准不能推断生产吞吐量和尾延迟。

### 头文件编译耗时

每个翻译单元只含一条 `#include`，使用 `-O3 -DNDEBUG`，预热后独立编译 9 次取中位数。无预编译头、编译缓存或链接步骤。单位为毫秒。

| 用例 | C++11 开异常 | C++11 关异常 | C++23 开异常 | C++23 关异常 |
|---|---:|---:|---:|---:|
| `status_fwd.h` | 7.7 | 8.3 | 7.5 | 7.7 |
| `status.h` | 177.6 | 173.3 | 260.9 | 264.9 |
| `status_or.h` | 163.3 | 164.9 | 254.9 | 252.2 |
| `status_macros.h` | 169.7 | 164.8 | 268.5 | 264.2 |

公共接口只需声明结果类型时，优先引入 `status_fwd.h`。实际增量构建收益取决于头文件依赖、模板实例化和缓存策略。

### 运行耗时与对象大小

运行基准使用 `-O3 -DNDEBUG`，关闭 LTO。每个进程先预热，每项执行 7 轮，每轮 100,000 次，再取 6 个进程中位数的中位数。结果由另一翻译单元消费，两个版本及两种异常模式的各项校验和一致。单位为纳秒/操作。

| 用例 | C++11 开异常 | C++11 关异常 | C++23 开异常 | C++23 关异常 |
|---|---:|---:|---:|---:|
| 整数结果成功 | 1.13 | 1.08 | 1.03 | 1.07 |
| 短文本消息 | 13.61 | 14.63 | 6.46 | 6.76 |
| 字符串与整数消息 | 47.47 | 46.68 | 26.54 | 28.96 |
| 4,096 字节消息 | 49.84 | 49.71 | 47.78 | 47.61 |
| 自定义类型与浮点数 | 326.57 | 322.90 | 314.02 | 311.04 |
| 64 层成功传播 | 118.80 | 107.09 | 100.22 | 94.51 |
| 64 层失败传播 | 905.09 | 900.20 | 902.87 | 899.10 |

C++23 下，64 层错误传播在开异常时从 900.08 变为 902.87 纳秒，关异常时从 890.33 变为 899.10 纳秒，耗时增幅均小于 1%。C++11 开异常时，整数成功路径从 1.045 变为 1.130 纳秒。短用例受计时和调度波动影响较大，本次未计算置信区间。

本机上，`sizeof(Status)` 为 40 字节，`sizeof(StatusOr<int>)` 为 56 字节，`sizeof(StatusOr<std::string>)` 为 80 字节。值与错误各自保留内联空间，从原错误消息构造新值时可先构造再提交。对象尺寸依赖实际类型、对齐和工具链，不能作为跨版本 ABI 保证。

## 复现测试

在仓库根目录运行以下命令。CMake 3.20+ 可配置本例的 C++23 开发目标。使用其他标准时，将 `TALON_STATUS_CXX_STANDARD` 改为 11、14、17 或 20，并为不同配置使用独立构建目录。该选项只影响库自身的测试、示例和基准。

```sh
cmake -S . -B build-tests -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=g++-12 -DTALON_STATUS_CXX_STANDARD=23 \
  -DTALON_STATUS_BUILD_TESTS=ON -DTALON_STATUS_BUILD_EXAMPLES=ON \
  -DTALON_STATUS_BUILD_BENCHMARKS=ON -DTALON_STATUS_STRICT_WARNINGS=ON
cmake --build build-tests --parallel 4
ctest --test-dir build-tests --parallel 4 --output-on-failure
./build-tests/talon_status_test --stress
./build-tests/talon_status_benchmark 100000 7
```

上述命令执行一次基准进程。复现表格时需按[基准方法](docs/performance.md)重复采样。常规 CTest 最多运行 257 个递归节点。超深递归、完整转发压测、ASan/UBSan、TSan 和模糊测试的命令见[压测说明](docs/stress.md)和[构建选项](docs/compatibility.md)。

## 许可证

[Apache License 2.0](LICENSE) · [第三方来源与授权](THIRD_PARTY.md)
