# 第三方版本和 Git 来源

实际构建输入由[文件名、下载地址与完整 SHA-256](sources.json)锁定。前三个算法使用 [NIST 第三轮提交材料](https://csrc.nist.gov/projects/pqc-dig-sig/round-3-additional-signatures)。原实验直接使用 ZIP，下表的 Git 提交是经源码比对找到的对应版本，不声称它是唯一可产生该包的提交。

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


从仓库根目录运行 `python3 -B scripts/reproduce.py fetch` 获取依赖。下载内容不纳入版本控制。
