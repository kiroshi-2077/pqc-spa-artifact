# SNOVA 第三轮首块检查

选用 [NIST 第三轮 SNOVA 规范](https://csrc.nist.gov/csrc/media/Projects/pqc-dig-sig/documents/SNOVA_specifications.pdf)与[提交包](https://csrc.nist.gov/csrc/media/Projects/pqc-dig-sig/documents/SNOVA_Round3.zip)的三个一级参数集。详见[本轮可比数据](../results/raw/arm64/snova.txt)和[较早的重复记录](../results/raw/arm64/snova-early.txt)。汇总只采用包含普通消息不一致样本的本轮数据。

[run.py](../scripts/snova/run.py) 在临时目录中从同一份优化实现复制一个局部验证函数，只求第一个输出块并比较该块，原完整验证函数保留。通过首块的签名全部重新走原版完整验证。每组 100 份官方有效签名加 200 份普通改动样本，原库、预展开全验、筛选加全验共三条路径逐一核对。基准另用 128 份 96 字节消息，三种方法轮换顺序跑九轮，报告每轮平均耗时的中位数。

| 参数 | 公钥 / 签名 B | 已展开公钥 B | 检查的 GF(16) 分量 | 消息不一致，直接全验 / 首块后复验 µs | 合法，直接全验 / 首块后复验 µs |
|---|---:|---:|---:|---:|---:|
| I_K | 376 / 528 | 163,904 | 32 / 96 | 88.40 / 79.90 | 87.73 / 160.48 |
| I_B | 656 / 388 | 153,824 | 24 / 96 | 70.62 / 65.77 | 69.48 / 138.48 |
| I_S | 1,016 / 272 | 163,904 | 16 / 80 | 29.16 / 27.17 | 28.66 / 55.55 |

表中两种方法都使用已展开公钥。首块需要先完成一部分共享计算，只少算后续块的收益有限。命中时重复完整验签代价明显。这一版测的是确定性首块检查，未实现 SNOVA 的秘密投影或多核网关。

在仓库根目录使用 Python 3 和 Apple clang 执行 `python3 -B scripts/snova/run.py /path/to/SNOVA_Round3.zip`。脚本固定源码包哈希，测试用随机源和密钥只用于实验。
