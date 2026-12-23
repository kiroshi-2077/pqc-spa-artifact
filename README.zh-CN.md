# 后量子单包授权网关的快速拒绝实验

[English](README.md) | 简体中文

本仓库比较完整验签、SIMD 确定性早停、预计算秘密投影和按成本切换的验证策略。提前检查只能拒绝报文，任何要接受的候选都须通过完整验证。UOV 包含多核 UDP 回环测试，MAYO、SNOVA、ML-DSA、Falcon、Ed25519 和 HMAC 只比较内存内验证成本。

[ARM 实验与算法对照](docs/overview.md) · [Linux x86-64 复测](docs/x86.md) · [网关与阈值](docs/uov.md) · [早期 UOV classic 试验](docs/classic.md)

**论文与引用**　尚无公开论文链接。现阶段可阅读[实验报告](docs/overview.md)和[相关研究 Boschini 等，2024](https://doi.org/10.1007/s13389-024-00358-0)。如使用代码或归档数据，请引用 [CITATION.cff](CITATION.cff)。[MIT 许可证](LICENSE)适用于本项目原创代码，第三方依赖沿用各自许可。

![十万公钥目录下，两平台四种验证策略的吞吐中位数和三轮范围](figures/01-throughput.svg)

[跨平台吞吐图 PDF](figures/01-throughput.pdf) · [x86 配对复测图](figures/02-paired.svg) · [环境与编译参数](environment/README.md) · [依赖锁定](third_party/README.md)

## 1. 离线复核已有实验数据

在仓库根目录运行。只需 Python 3.10 以上版本和可写的系统临时目录。无需联网、安装依赖、编译或绑定 UDP 端口。

```sh
python3 -B validate.py
```

成功返回 0，任何缺失、摘要不符或汇总差异都会令命令失败。复核器读取 [31 个原始文件的 SHA-256](SHA256SUMS)，另核对 x86 试验机回传的 [19 个文件](results/raw/x86_64/sha256sums)，两份清单存在重叠。原始记录在 [results/raw](results/raw)，统计汇总在 [results/processed](results/processed)。所有重算在临时目录中完成。

| 应看到的结果 | ARM | x86-64 |
|---|---:|---:|
| UDP 记录行数，含预热 | 277 | 345 |
| 报文处理次数 | 2,361,024 | 2,918,080 |
| 合法位置总计 | 25,934 | 30,286 |
| 10 万把公钥、分散访问、四分片、动态方案的三轮吞吐中位数 | 124,531 包/秒 | 398,362 包/秒 |

复核范围包括逐轮网关 CSV 的计数、分位数顺序、主矩阵、同钥分组、轮换和 x86 交替复测汇总、四种原库对照的九轮中位数、验证标志与[小规模有限域穷举](scripts/check_batch_filter.py)。它还区分每轮的完整验签数和授权数。哈希用于检测文件变化，不能证明数据最初如何产生。

**原始数据的粒度有限。** UDP 只留存逐轮统计，无法从逐包时间戳重算每轮 P99。UOV 微基准、MAYO、SNOVA 和 classic 主要保留程序报告的中位数与功能检查结果，无法从归档恢复全部计时轮次。要重新验证签名、索引映射或原库行为，请实际重跑。复核代码的正反例测试可用 `python3 -B scripts/test_release.py` 执行。

## 2. 重新运行实验

### 快速开始

在支持的平台上，用下面两条命令先运行 UOV 单机微基准。只有 `fetch` 下载源码，`run` 只使用本地已校验的归档。首次运行需要相应编译环境，脚本不安装软件。

```sh
python3 -B scripts/reproduce.py fetch --suite micro
python3 -B scripts/reproduce.py run --suite micro --out runs/my-micro
python3 -B validate.py --run runs/my-micro
```

完整实验需约 58 MiB 源码归档，建议在本地磁盘预留至少 6 GiB 空间。运行过程中会在输出目录内生成约 4.68 GB 临时公钥和已签名测试报文，建立两个仅互连的 127.0.0.1 UDP 端口。请在独立、低负载的机器上运行。禁止 UDP 回环的环境可以仅跑非网关套件。

```sh
python3 -B scripts/reproduce.py fetch
python3 -B scripts/reproduce.py run --suite all --out runs/my-all
python3 -B validate.py --run runs/my-all
```

两个平台分别执行。若要匹配历史 Linux CPU 亲和设置，先确认逻辑 CPU 0–7 可用，再将第二条替换为 `taskset -c 0-7 python3 -B scripts/reproduce.py run --suite all --out runs/linux-all`，相应地调整复核路径。macOS 不设置亲和性。已有压缩包可直接用 `--archives /path/to/archives` 指定目录，文件名见 [sources.json](third_party/sources.json)。默认缓存路径为 `.cache/archives`。

| `--suite` | 内容 |
|---|---|
| `micro` | 默认。UOV-Ip-pkc 成本校准、全验、固定行、秘密行、自适应和无阈值对照。x86 另含 10,176 次行核对 |
| `gateway` | 包含 micro、10 万把独立密钥登记、UDP 主矩阵、全目录、轮换和分组。Linux 另跑交替复测 |
| `mayo` | MAYO-1、MAYO-2 官方向量、三角索引回归、性能和独立的 ASan/UBSan 检查 |
| `snova` | SNOVA I_K、I_B、I_S 的官方向量与首块检查 |
| `controls` | ML-DSA-44、Falcon-512 padded、Ed25519、HMAC-SHA256 |
| `classic` | 仅 Apple silicon。独立的早期 UOV-Ip classic 原型 |
| `all` | 本机支持的全部套件，Linux 跳过 classic |

每次运行创建新目录。省略 `--out` 时自动使用 `runs/<UTC 时间戳>`，已有目录不会被覆盖。保留 `environment.json`、`build.log`、所选套件的 CSV 或文本结果和 `sha256sums`。临时构建目录和密钥夹具在正常完成或可处理异常时清理。只有完整通过校验后环境记录才标为 `complete`。失败时查日志，重试请换新目录。新运行不要求复现同一随机数、相同阈值或相同延迟。

## 3. 参考机器、操作系统和编译选项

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

## 4. 第三方版本和 Git 来源

实际构建输入由[文件名、下载地址与完整 SHA-256](third_party/sources.json)锁定。前三个算法使用 [NIST 第三轮提交材料](https://csrc.nist.gov/projects/pqc-dig-sig/round-3-additional-signatures)。原实验直接使用 ZIP，下表的 Git 提交是经源码比对找到的对应版本，不声称它是唯一可产生该包的提交。

| 依赖 | 版本与用途 | 上游 Git commit |
|---|---|---|
| UOV | 第三轮 v3.0，Ip 与 Ip-pkc，`round3` 标签 | [fac2ec1fe6d8ea508eab4b98eb5341e1eed930a4](https://github.com/pqov/pqov/commit/fac2ec1fe6d8ea508eab4b98eb5341e1eed930a4) |
| MAYO-C | 第三轮 MAYO-1/2，NEON 和 AVX2 | [805d5705581810f0529f6ae0c398e3d83c3fec29](https://github.com/PQCMayo/MAYO-C/commit/805d5705581810f0529f6ae0c398e3d83c3fec29) |
| SNOVA | 第三轮 v3.0，Optimized_Implementation 的 I_K、I_B、I_S | [d88ef38bfa28587372f29f10482aa208c703f1aa](https://github.com/PQCLAB-SNOVA/SNOVA/commit/d88ef38bfa28587372f29f10482aa208c703f1aa) |
| Falcon | [官方 C 参考实现 2021-11-01](https://falcon-sign.info/Falcon-impl-20211101.zip)，Falcon-512 padded | 官方 ZIP 未携带可核实的 Git 提交号。SHA-256 为 `d9f982bd825b9903b57b686d6d26018dac173a1dff09f224cc39302f9d85a595` |
| OpenSSL ARM | 上游 `openssl-3.5.10`，Homebrew libcrypto | [938b2b47eb2a7c2d12fd0f23aa14b560249883ca](https://github.com/openssl/openssl/commit/938b2b47eb2a7c2d12fd0f23aa14b560249883ca) |
| OpenSSL x86 | 上游 `openssl-3.5.5`，Ubuntu libcrypto | [67b5686b4419b4cb8caa502711c41815f5279751](https://github.com/openssl/openssl/commit/67b5686b4419b4cb8caa502711c41815f5279751) |

OpenSSL 提交号为官方发布标签解引用后的上游版本，不能据此排除发行版补丁。ML-DSA、Ed25519 和 HMAC 共用 libcrypto。系统调度运行库随 SDK 或编译器提供，未另行检出 Git 版本。第三方源码包没有随本仓库分发，各自适用原项目的许可。

<details>
<summary>如何独立复查提交与 ZIP 之间的对应关系</summary>

分别将上表三个项目检出到对应的完整提交号，建议使用空的临时工作区。UOV 在检出根目录执行 `python3 -B create_nist_project.py`，SNOVA 在检出目录的 `nist/` 中执行 `python3 -B submission.py`。生成脚本会重建目录，请勿在有本地修改的工作树执行。MAYO-C 使用检出的原文件。然后在实验仓库根目录运行：

```sh
python3 -B scripts/check_upstream.py .cache/archives \
  --uov /path/to/pqov/pqov_nist_submission \
  --mayo /path/to/MAYO-C \
  --snova /path/to/SNOVA/nist/opt
```

本次逐字节匹配 UOV 的 183 个 C/H 文件、MAYO 两种架构各 43 个源文件和测试向量条目、SNOVA 的 45 个 C/H 文件。比较发生在本仓库加入实验筛选逻辑之前。范围不包括完整上游项目的文档与其他参数集。

</details>

## 5. 实验轮次与预热

| 实验 | 每项重复与样本 | 预热与计时边界 |
|---|---|---|
| UOV 成本校准 | 九轮，每轮完整验签 256 次、建行 128 次、增量检查 4,096 次 | 使用已展开公钥和合法样本，分别取中位数，无单独丢弃轮次 |
| UOV 微基准 | 五条路径轮换顺序，共九轮。组大小小于 16 时每轮 128 组，否则 16 组 | 先校准并核对功能，预建行不计时，临时建行计时。计数器保留最后一组 |
| UDP 主矩阵 | 1 千、1 万和 10 万把独立公钥，1 或 4 分片，64 把热点或分散访问。每个配置三轮，每轮 8,192 包，64 份有效 | 提前建立首行。每轮清空展开公钥缓存标记，首行保留。没有丢弃第一轮 |
| 全目录和特殊场景 | 全目录单次 100,032 包，访问 10 万把公钥。全无效与 25 ms 集中失效各三轮 | 同一目录快照，另计首行初始化；全目录没有重复误差估计 |
| 同钥分组 | 512 把密钥，五种方法，各三轮。64 包中四组各 16 包，每窗 1 或 4 个合法 | 预建行，计入临时建表和确认，不另设预热轮 |
| 轮换时序 | 两种时序各三周期，每周期 16 个时段，每时段 8,192 包 | 每周期开始为活跃身份建首行，跨时段保留。每窗最多刷新四行 |
| x86 交替复测 | 每方法 1 轮预热加 16 轮正式测量，顺序交替，固定工作集 8,186 把 | 排除 `rep=-1` 的预热计时。OpenMP 使用 `OMP_PROC_BIND=close` 和 `OMP_PLACES=cores` |
| MAYO | 九轮，每方法每轮 1,024 次；建表每轮 16 次 | 先核对官方向量和测试样本，方法轮换，建表单列 |
| SNOVA | 九轮，每方法每轮 128 次，展开公钥每轮 32 次 | 先核对向量，轮换方法顺序。以 `snova.txt` 为 ARM 主数据 |
| 四种原库对照 | 九轮，每方法每轮 1,024 次，循环 128 份消息 | 计时前逐一验证三类样本并轮换顺序 |
| 早期 classic | 九轮，单钥扫描 8,192 包，另测多钥；登记开销为单次批量均值 | 先做向量和混合组核对，复用热表，独立于主实验 |

UDP 每 64 包一个闭环窗口。吞吐含发送、接收、分组、同步、缓存和验证，时延从每包发送前到授权判定完成，不含返回报文。没有真实网卡或主动绕过流量。试验会复用测试夹具，并在轮次间重置授权状态。同钥分组里对同一正文的相同修改会产生重复无效包，1 或 4 份合法时分别有 43.75% 和 40.625% 的位置为重复项。不能将这些位置当成统计独立样本。

## 6. 统计方法和预期误差

- 单机基准报告每轮平均耗时的中位数。UDP 的 P50、P95、P99、P99.9 按轮内最近秩取值，汇总为各轮分位数的中位数。每轮 64 份合法请求的合法 P99 等于该轮最大值。空批的合法 P99 字段为占位零。
- 主矩阵按配置报告三轮吞吐中位数及最小、最大值。轮换周期以总包数除以时段耗时之和；时段 P99 的中位数和最大值单列。x86 复测使用 Python `statistics.quantiles(method="exclusive")` 计算四分位数。两个中位数之比和逐轮配对比值的中位数分开计算。
- 原始 UDP 吞吐记录到整数包/秒，延迟保留两位小数 µs。单机耗时通常保留四位小数 µs。对同一份归档，哈希和已保存表格应一致。不同机器或重新生成样本的性能没有固定的允许偏差。

以下是 **10 万把公钥、四分片、分散访问** 的历史波动，可作为判断重跑量级的参考。三轮范围与四分位区间均不是置信区间，也不作为程序通过条件。

| 方案 | 吞吐中位数（包/秒） | 吞吐波动（包/秒） | P99 波动（µs） |
|---|---:|---:|---:|
| ARM 全验，三轮极值 | 58,502 | 56,019–61,419 | 812–1,006 |
| ARM 动态，三轮极值 | 124,531 | 115,646–124,768 | 499–655 |
| x86 全验，三轮极值 | 84,306 | 78,869–86,111 | 662.39–1,620.33 |
| x86 动态，三轮极值 | 398,362 | 293,456–486,663 | 198.08–253.91 |
| x86 动态，16 轮四分位区间 | 560,889 | 508,716–584,784 | 164.72–194.28 |

ARM 动态吞吐历史三轮约为中位数的 −7.1% 至 +0.2%，x86 约为 −26.3% 至 +22.2%。CPU 调频、调度、文件页缓存、密钥和随机投影都会改变结果。x86 交替复测同时改变了线程亲和设置和预热条件，不宜与主矩阵直接合并。对细小差异应比较同机、同负载、同缓存条件下的多轮分布。

## 7. 目录、制图与导出

- [src](src) 包含验证策略、数据结构和平台 SIMD 内核。[benchmarks](benchmarks) 包含网关、测试驱动及各算法的计时程序。
- [scripts](scripts) 包含构建、运行、统计、校验和绘图脚本。各架构原始记录与汇总分开保存。`validate.py` 在临时目录重算汇总并逐表比对。原始数据还可以用 `shasum -a 256 -c SHA256SUMS` 单独校验。
- [figures](figures) 同时提供可嵌入的 SVG 和排版用 PDF。图 1 采用主矩阵三轮统计，图 2 使用独立的 x86 配对复测，不把两类负载合并。

只需绘图时，在已安装 Matplotlib 的环境运行以下命令。生成图使用 Matplotlib 3.11.2，字体、绘图依赖和版本可能影响文件字节。

```sh
python3 -B validate.py
python3 -B scripts/plot.py
python3 -B scripts/test_release.py
```

导出已提交文件可用 `git archive --format=zip --prefix=pqc-spa-artifact/ -o pqc-spa-artifact.zip HEAD`。独立重跑结果、私有草稿、源码缓存和本地构建产物不在提交内。
