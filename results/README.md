# 数据字典

每个架构各有一份原始输出和对应汇总。原始输出指实验程序直接写出的文件，部分微基准仅保存了程序内计算的中位数。数据版本由根目录 SHA256SUMS 固定。

| 原始文件 | 派生文件 | 口径 |
|---|---|---|
| gateway.csv | summary.csv | 每种配置三轮，sweep 单轮 |
| groups.csv | groups_summary.csv | 同钥分组，每种组合三轮 |
| cohorts.csv | rotation_summary.csv | 每周期 16 个时段，集中与错峰各三周期 |
| repeat.csv | repeat_summary.csv | 仅 x86，排除每种方法 rep=-1 的预热轮 |

pps 表示每秒处理的包数。p99_us 与 valid_p99_us 分别是所有报文和合法报文的轮内 P99，单位微秒。full_calls 统计完整验签次数，new_rows 统计本组追加的临时行，refreshed 单列过期首行的重建次数。expanded_hits 和 expanded_misses 统计软件缓存，不能解释为 CPU 硬件计数器。

micro.csv 为 UOV 内存微基准，controls.csv 保存四项原库对照的逐轮时间。mayo.txt 和 snova.txt 为各方案验证输出，*.check 保存校准值和检查记录。ARM 的 snova-early.txt 与 classic.txt 保留早期独立实验。x86_64/sha256sums 保留最初回传清单中的文件名，根目录校验程序会映射到新的汇总位置。
