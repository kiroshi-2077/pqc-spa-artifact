# 参考机器、操作系统和编译选项

| 项目 | macOS arm64 | Linux x86-64 |
|---|---|---|
| CPU | Apple M5，10 核 | Intel Core Ultra 7 270K Plus，24 个逻辑 CPU，试验进程限定在 0–7 |
| 指令集与实现路径 | AArch64，NEON/ASIMD、AES、PMULL | x86-64，AVX2、AES-NI、GFNI，无 AVX-512。UOV 用 GFNI，MAYO 原库用 AVX2、筛选用 GFNI |
| 操作系统 | macOS 27.4，构建 26D5036g，Darwin 27.4.0 | Ubuntu 26.04.1 LTS，复测内核 Linux 7.0.0-48-generic |
| 编译器 | Apple clang 21.0.0，clang-2100.5.3.3 | GCC 15.2.0，Ubuntu 15.2.0-16ubuntu1 |
| 运行环境 | Python 3.13.18，CMake 4.5.1，OpenSSL 3.5.10，libdispatch | Python 3.14.4，OpenSSL 3.5.5，GNU OpenMP，`OMP_DYNAMIC=false` |
| UOV | `-O3 -std=c11 -flax-vector-conversions`，实验程序另启用 `-Wall -Wextra -Werror` | `-O3 -std=gnu11 -march=native`，实验程序另用 `-Wall -Wextra -fopenmp -pthread` |
| MAYO 性能构建 | `-O3 -std=gnu11 -mcpu=apple-m1 -funroll-loops`，CMake NEON、AESNEON、静态参数 | `-O3 -std=gnu11 -march=native -funroll-loops`，AVX2、AESNI、静态参数 |
| SNOVA 和四种对照 | `-O3 -std=c11` | `-O3 -std=gnu11` |

M5、macOS 构建号及工具环境由整理时同机复查和全套重跑确认，早期 ARM 数据未逐轮保存机器快照。Linux 的内核和发行包修订号来自同机重启后的复查，原实验没有保存这些细节。复查时 `libssl-dev` 与 `libssl3t64` 均为 `3.5.5-1ubuntu3.8`，`libgomp1` 为 `16-20260322-1ubuntu1.1`，`libc6` 为 `2.43-2ubuntu2.8`。

MAYO 的 `-mcpu=apple-m1` 是代码生成选项，实际机器为 M5。MAYO 检查构建使用 `-O1 -fsanitize=address,undefined -fno-sanitize-recover=all`，不纳入性能比较。macOS 的外部静态库没有全部插桩。OpenSSL 使用平台预编译库，历史库自身的完整构建选项未记录。

依赖包括 Python 3.10+、对应平台编译器和 SDK、OpenSSL 3.5 系列头文件及 libcrypto。macOS 的 MAYO 还需 CMake，默认 OpenSSL 路径 `/opt/homebrew/opt/openssl@3`，可设置 `OPENSSL_PREFIX`。Linux 需 Bash、GCC、libgomp、unzip、sha256sum 和启用检查时的 sanitizer 运行库，使用系统 OpenSSL。联网获取归档需 curl。基准中不需要额外的 Python 包。

[运行轮次与统计口径](../README.md)
