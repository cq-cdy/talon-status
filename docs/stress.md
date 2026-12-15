# 压测与故障定位

压力用例只属于开发构建。安装包不含测试文件。Linux 下可在源码根目录执行：

```sh
cmake -S . -B build-stress -DCMAKE_CXX_COMPILER=g++-12 \
  -DCMAKE_BUILD_TYPE=Release -DTALON_STATUS_CXX_STANDARD=23 \
  -DTALON_STATUS_BUILD_TESTS=ON -DTALON_STATUS_STRICT_WARNINGS=ON
cmake --build build-stress --parallel 4
ctest --test-dir build-stress --output-on-failure --parallel 4
(
  set -e
  ulimit -s 262144
  ./build-stress/talon_status_test --stress
  ./build-stress/talon_call_chain_test --stress
  ./build-stress/talon_call_chain_line_test --stress
  ./build-stress/talon_propagation_test --stress
  ./build-stress/talon_forwarding_test --stress
  ./build-stress/talon_concurrency_test --stress
)
```

子 shell 将主线程栈上限设为 256 MiB，退出后不改变父 shell。请先确认环境允许这个上限。真实栈消耗依赖优化、插桩、平台和每层局部对象。生产线程可能只有几 MiB 栈，长流程宜使用迭代或分段执行。库不保证用户代码能递归到指定层数。

## 核对内容

- **消息边界**。每轮覆盖 1、15、16、23、24、256 和 4,096 字节的字符数组。对每一种长度穷举第一个 NUL 的位置，并测试没有 NUL 的情况。前六种长度各运行 128 轮，4,096 字节运行 16 轮，共 109,200 个场景。每次比较直接拼接、带宽度和填充字符的流输出、显式二进制字符串及临时消息，核实脱敏插入器调用一次、原文转换调用零次。
- **嵌套 Abseil 状态**。构建适配测试后运行 `./build-stress/talon_absl_test --stress`。16 个非 OK 码各执行 65,536 轮，交替使用两种返回宏，同时传递外层失败与成功携带错误值的结果。对每轮的副本做跨库复制或移动，核实错误码、内嵌 NUL、payload、成功路径执行次数和临时消息寿命。
- **真实递归**。常规 CTest 保留最多 257 个逻辑节点的原始用例。额外模式加入 1,024、4,096、16,384、65,536 个节点。不超过 1,024 节点的图逐层注入故障。更大图的每个四分之一区间各取首尾四个位置，每图共 32 个位置。每个位置分别触发入口失败、出口失败、出口异常，另测每种深度的全成功路径。开启异常时共核对 4,283 个场景，关闭异常时保留全部成功和入口、出口错误注入，共 2,859 个场景。宏、lambda、模板、移动专用所有权、循环、switch 和审计对象交叉调用，独立计算各角色的执行次数和析构次数，并比对含 NUL 的消息。逻辑节点数由同时存活的 Frame 计数验证，编译器可内联物理栈帧。
- **跨库递归**。有匹配的 Abseil 安装时，配置阶段加上 `-DTALON_STATUS_ABSL_TESTS=ON -Dabsl_DIR=...`，构建后在同一栈设置下运行 `./build-stress/talon_absl_chain_test --stress`。四种入口交替跨库，另有纯 Abseil 对照，共 14,090 个场景。核对两类故障、成功值、消息、payload 去留及资源平衡。
- **连续传递**。测试先测出当前编译配置实际执行的移动次数。开启异常时逐次让对应移动抛异常，检查所有权只释放一次。额外模式连续传递 1,048,576 步，分别在第一个、第二个、中间和最后一个位置注入带 NUL 的 1 MiB 错误，另跑全成功路径。每步消费上一步结果，失败后继续传递并检查首个错误没有被后续错误覆盖。
- **完美转发与移动**。用不可复制和不可移动的输入验证四种 cv/ref 类别、构造和赋值选择及异常规格。跨模板和宏传递数组引用、函数引用与独占资源。分别验证提前失败时保留所有权、成功后保持资源地址不变、开启异常时接管资源后构造抛异常仍能保持原错误。无异常模式下，额外检查资源从值切换回错误时只释放一次。压力模式重复 65,536 轮。
- **并发**。32 个线程同步起跑，共执行 1,048,576 轮。每轮读取同一个成功结果和同一个错误结果，并切换线程独有的目标。同步起跑前未在进程内调用成功结果的 `status()`。同一对象的并发写入、移动与销毁仍须调用方同步。
- **内存不足**。独立进程在强制分配失败时检查错误复制、别名赋值、异常构造、左值传播和右值转移。对旧版 libstdc++ 字符串 ABI，先对每份输入执行可写访问再移动，避免写时复制绕开分配故障。

## 关闭异常时的检查

按[构建说明](compatibility.md)配置 `build-noexcept`，可以在相同的栈设置下运行上述压力程序。无异常构建验证正常错误传播、移动所有权与流失败标记。在禁止分配的作用域中，意外分配将终止测试。需要抛出 bad_alloc、测试值类型异常或捕获异常的用例在开启异常的构建中运行。

`talon_no_exceptions_test` 在编译时核实异常确实关闭。CTest 为 OK 误构造、OK 覆盖值或错误，以及失败结果的 value、解引用和箭头访问分别启动进程。只有目标调用发出 SIGABRT 并到达已注册的测试处理函数才计为通过。正常返回、其他崩溃或参数错误都算失败。生产库不安装信号处理函数。

## 模糊测试与线程检测

可用 Clang 的 libFuzzer 独立运行四个结果对象的状态模型。输入选择源、目标、二进制内容和操作。每步比较状态码与全部字节。输入至少有 32 字节时，还会把前 32 字节当作定长字段，用独立的有界扫描核对直接拼接和流插入。移动后的普通字符串内容没有固定值，测试在下一次比较前赋予已知值。编译使用与 libFuzzer 运行库匹配的标准库。将 `-Iinclude` 换为解压目录的 include 路径可直接检查安装包。

```sh
mkdir -p build-stress/corpus
clang++-20 -std=c++23 -stdlib=libstdc++ -O1 -g -Iinclude \
  -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer \
  tests/fuzz/transition_fuzz.cc -o build-stress/fuzz
ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 \
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ./build-stress/fuzz build-stress/corpus -seed=20261215 -runs=1000000 \
  -max_len=1024 -timeout=20 -print_final_stats=1

g++-12 -std=c++17 -O1 -g -pthread -Iinclude -fsanitize=thread \
  -fno-omit-frame-pointer tests/concurrency_test.cc -o build-stress/thread
TSAN_OPTIONS=halt_on_error=1 ./build-stress/thread --stress
```

初始语料、编译器和标准库版本会影响探索路径。出现崩溃时应保留输入和编译参数，使用同一可执行文件回放。通过有限轮次不保证不存在缺陷。

## Linux 上的两类 ASan 故障

### Clang 18 动态 libc++ 的异常析构

在本机 LLVM 18.1.8 的 Jammy 软件包上，只用标准库抛出并捕获 `std::invalid_argument` 就能触发 `alloc-dealloc-mismatch`。[LLVM 的异常消息实现](https://github.com/llvm/llvm-project/blob/llvmorg-18.1.8/libcxx/src/include/refstring.h#L71-L105)使用配对的全局 new/delete。构造位于 libc++，析构位于 [libc++abi](https://github.com/llvm/llvm-project/blob/llvmorg-18.1.8/libcxxabi/src/stdlib_stdexcept.cpp)。本地反汇编和动态链接日志显示，前者经由动态符号调用了 ASan 的 new，后者直接调用库内的 delete，最终进入 ASan 的 free。检测器因此看到了不成对的调用。

在同一组 LLVM 18 对象文件上复现了两种结果。仅使用 `-Bsymbolic-functions` 会失败，额外使用 GNU ld 的 [`--dynamic-list-cpp-new`](https://sourceware.org/binutils/docs/ld/Options.html#index-_002d_002ddynamic_002dlist_002dcpp_002dnew) 为 C++ 分配函数保留动态绑定后通过。修正应在构建 libc++abi 时完成。只向应用的链接器添加此选项不会重写已生成的共享库。

如果本机出现完全相同的异常路径，可显式运行下列 Linux 测试启动器。它要求 Clang 18、同版本 libc++ 和 libc++abi 的开发文件、可用于共享库的 libc++abi 归档对象、libunwind、GNU ld.bfd 和 nm。它生成临时的动态 libc++abi，核对导出符号名称，限定到命令及子进程，退出后清理。原有 libc++ 仍动态加载。符号名称相同不能证明任意工具链的完整 ABI 兼容性，请使用匹配的 LLVM 18 软件包。

```sh
cmake -S . -B build-clang18 -DCMAKE_CXX_COMPILER=clang++-18 \
  -DCMAKE_CXX_FLAGS=-stdlib=libc++ -DCMAKE_BUILD_TYPE=Release \
  '-DCMAKE_CXX_FLAGS_RELEASE=-O1 -g' -DTALON_STATUS_CXX_STANDARD=23 \
  -DTALON_STATUS_BUILD_TESTS=ON -DTALON_STATUS_SANITIZERS=ON \
  -DTALON_STATUS_STRICT_WARNINGS=ON
cmake --build build-clang18 --parallel 4
(
  set -e
  ulimit -s 262144
  export CXX=clang++-18
  export ASAN_OPTIONS=alloc_dealloc_mismatch=1:detect_leaks=1:detect_stack_use_after_return=1:max_uar_stack_size_log=26
  export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
  tests/toolchain/clang18_libcxx_asan.sh ctest --test-dir build-clang18 --output-on-failure
  tests/toolchain/clang18_libcxx_asan.sh ./build-clang18/talon_call_chain_test --stress
)
```

正常工具链无需启动器。该脚本仅用于验证，未加入消费端或安装包。不要把临时运行库安装到系统。带有自定义 RPATH 的程序应使用 `ldd` 确认进程实际加载的 libc++abi。

### GCC 12 深层异常展开

本机 GCC 12.3 实际加载 Ubuntu 的 libasan.so.8（13.1.0）。[对应的栈清理实现](https://github.com/gcc-mirror/gcc/blob/releases/gcc-13.1.0/libsanitizer/asan/asan_rtl.cpp#L530-L567)在待清理区间超过 64 MiB 时会发出警告并返回。异常展开可能留下未清除的影子内存标记，后续在 `sigaltstack` 等位置触发报告。该限制按字节生效，单独提高进程的栈上限不能解除它。

在 GCC 12.3、C++11、行号计数、`-fno-elide-constructors` 和 ASan/UBSan 同时开启时，旧压测程序在所有等待返回的栈帧中都为错误代理、移动后的结果和插桩保留空间。仅禁用编译器内联也会超过清理上限。

v0.1.1 将子调用返回后的处理放入独立函数，并在 GCC ASan 构建中阻止编译器将这些函数重新内联到递归路径。测试保留原有四种角色、深度、故障注入位置和析构检查。新增计数器在宏参数中统计子结果消费次数，要求正常返回的值或错误恰好被消费一次，抛出异常的子调用不产生结果。此调整只作用于测试程序，用户代码的内联和检测器配置保持不变。

下表为同一份候选头文件、同一台机器上两版压测程序的实测值。GDB 在 `main` 处记录栈指针，在最深的 `Leaf` 处计算差值，并核对 `context.frames_live == 65536`。

| C++11、ASan/UBSan | 调整前 | 调整后 |
|---|---:|---:|
| O1，行号计数和禁用可选复制消除 | 142.50 MiB | 55.25 MiB |
| O2，行号计数和禁用可选复制消除 | 148.25 MiB | 59.00 MiB |

可用以下命令在系统 libasan 上复测。把 `-O2` 改为 `-O1` 可复现另一组编译选项。

```sh
cmake -S . -B build-gcc-asan -DCMAKE_CXX_COMPILER=g++-12 \
  -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS_RELEASE=-O2 -g' \
  -DTALON_STATUS_CXX_STANDARD=11 -DTALON_STATUS_BUILD_TESTS=ON \
  -DTALON_STATUS_SANITIZERS=ON -DTALON_STATUS_STRICT_WARNINGS=ON
cmake --build build-gcc-asan --parallel 4
(
  set -e
  ulimit -s 262144
  export ASAN_OPTIONS=alloc_dealloc_mismatch=1:detect_leaks=1:detect_stack_use_after_return=0
  export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
  ./build-gcc-asan/talon_call_chain_test --stress
  ./build-gcc-asan/talon_call_chain_line_test --stress
  ./build-gcc-asan/talon_forwarding_test --stress
)
```

`talon_call_chain_line_test` 在 GCC 下自动加上行号计数和 `-fno-elide-constructors`。两组原先失败的配置均已在系统 libasan 上通过，未更换运行库，也未减少故障注入。业务代码有自己的局部对象、优化和线程栈配置，应独立测量，不能据此推断任意递归深度都安全。

上述结论只覆盖实测二进制。Linux 用户态 QEMU 不能替代在真实 ARM 机器上对调度、性能与线程栈预算的验证。
