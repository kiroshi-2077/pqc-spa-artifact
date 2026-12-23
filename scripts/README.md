# 运行入口

请从仓库根目录使用 [复现指南](../README.md)。`reproduce.py` 负责选择平台和创建独立输出目录。各子目录中的低层脚本由它调用。统计脚本使用临时副本，防止覆盖已归档结果。

- `audit.py` 核对数据哈希并在临时目录比较派生表。
- `uov/summarize.py` 处理主矩阵及同钥分组，`uov/compare_rotation.py` 处理轮换。
- `x86/validate.py` 处理 Linux 额外复测。复核历史数据时请使用根目录的 `validate.py`。
- `plot.py` 根据主矩阵汇总和 x86 复测逐轮记录绘制 SVG 和 PDF。
- `test_release.py` 运行离线回归测试，`check_upstream.py` 对照官方发布包与源码树。
