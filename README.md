# Early Rejection for Post-Quantum Signatures in Single-Packet Authorization Gateways

English | [简体中文](README.zh-CN.md)

This repository evaluates four signature verification policies: full verification, deterministic SIMD early rejection, precomputed secret projections, and cost-based adaptive switching. Early checks can only reject packets; every accepted candidate must still pass full verification. UOV includes multi-core UDP loopback gateway benchmarks, while MAYO, SNOVA, ML-DSA, Falcon, Ed25519, and HMAC compare in-memory verification cost only.

[ARM Experiments & Algorithm Comparison](docs/overview.md) · [Linux x86-64 Re-evaluation](docs/x86.md) · [Gateway & Thresholds](docs/uov.md) · [Early UOV Classic Prototype](docs/classic.md)

*Note: Detailed notes under `docs/`, `environment/`, `results/`, `scripts/`, and `third_party/` are written in Chinese.*

**Paper & Citation.** No public paper link is available yet. In the meantime, see the [experiment report](docs/overview.md) and related work ([Boschini et al., 2024](https://doi.org/10.1007/s13389-024-00358-0)). If you use the code or archived measurements, please cite [CITATION.cff](CITATION.cff). The [MIT License](LICENSE) applies to original code in this repository; third-party dependencies remain under their respective licenses.

![Median throughput and 3-run ranges across four verification policies on both platforms with a 100,000-key directory](figures/01-throughput.svg)

[Cross-Platform Throughput (PDF)](figures/01-throughput.pdf) · [x86-64 Paired Re-evaluation (SVG)](figures/02-paired.svg) · [Environment & Compiler Flags](environment/README.md) · [Dependency Pins](third_party/README.md)

## 1. Offline Verification of Archived Data

Run from the repository root. Requires only Python 3.10+ and a writable system temporary directory—no network access, extra Python packages, compilation, or UDP port binding.

```sh
python3 -B validate.py
```

Exits with status `0` on success; any missing file, checksum mismatch, or summary discrepancy fails the command. The verifier checks the [SHA-256 manifest of 31 raw files](SHA256SUMS) as well as the [19-file manifest](results/raw/x86_64/sha256sums) returned from the x86-64 test host (the two manifests overlap). Raw records are stored in [results/raw](results/raw) and processed summaries in [results/processed](results/processed). All recomputations run inside a temporary directory.

| Expected Output | ARM | x86-64 |
|---|---:|---:|
| UDP trial rows, including warm-up | 277 | 345 |
| Packets processed | 2,361,024 | 2,918,080 |
| Valid positions total | 25,934 | 30,286 |
| 3-run median throughput (100,000 keys, spread traffic, 4 workers, adaptive) | 124,531 pkt/s | 398,362 pkt/s |

Verification covers per-run gateway CSV counts, quantile ordering, main matrix, same-key grouping, rotation, and x86-64 interleaved repeat summaries, 9-round medians of the four reference-library controls, correctness markers, and [small-field exhaustive checks](scripts/check_batch_filter.py). It also distinguishes full verification counts from accepted authorizations per round. Checksums detect file modifications; they do not prove how the measurements were originally generated.

**Raw data granularity is limited.** UDP logs retain per-run summary statistics only, so per-run P99 cannot be recomputed from per-packet timestamps. UOV microbenchmarks, MAYO, SNOVA, and classic primarily record program-reported medians and functional checks, so individual timing rounds cannot be reconstructed from the archives. To re-verify signatures, index mappings, or upstream library behavior, re-run the experiments. Positive and negative regression tests for the verifier can be executed with `python3 -B scripts/test_release.py`.

## 2. Re-running the Experiments

### Quick Start

On a supported platform, start with the standalone UOV microbenchmark using the commands below. Only `fetch` downloads source archives; `run` operates exclusively on locally verified archives. First-time execution requires the native build toolchain; the scripts do not install system software.

```sh
python3 -B scripts/reproduce.py fetch --suite micro
python3 -B scripts/reproduce.py run --suite micro --out runs/my-micro
python3 -B validate.py --run runs/my-micro
```

The full experiment suite downloads ~58 MiB of source archives; at least 6 GiB of free local disk space is recommended. Execution generates ~4.68 GB of temporary public keys and signed test packets inside the output directory and opens two mutually connected `127.0.0.1` UDP sockets. Run on a dedicated, low-load machine. Environments that disallow UDP loopback can run the non-gateway suites only.

```sh
python3 -B scripts/reproduce.py fetch
python3 -B scripts/reproduce.py run --suite all --out runs/my-all
python3 -B validate.py --run runs/my-all
```

Run separately on each platform. To match the historical Linux CPU affinity configuration, verify that logical CPUs 0–7 are available and replace the second command with `taskset -c 0-7 python3 -B scripts/reproduce.py run --suite all --out runs/linux-all`, adjusting the validation path accordingly. macOS does not pin CPU affinity. Pre-downloaded archives can be supplied via `--archives /path/to/archives` (see [sources.json](third_party/sources.json) for filenames); the default cache directory is `.cache/archives`.

| `--suite` | Contents |
|---|---|
| `micro` | Default. UOV-Ip-pkc cost calibration, full verification, fixed row, secret row, adaptive, and no-threshold control. x86-64 also runs 10,176 row checks |
| `gateway` | Includes `micro`, enrollment of 100,000 independent keys, UDP main matrix, full-directory sweep, rotation, and same-key grouping. Linux also runs the interleaved repeat benchmark |
| `mayo` | MAYO-1 and MAYO-2 official test vectors, triangular-index regression, timing benchmarks, and a separate ASan/UBSan check |
| `snova` | SNOVA `I_K`, `I_B`, and `I_S` official test vectors and first-block early-rejection benchmarks |
| `controls` | ML-DSA-44, Falcon-512 padded, Ed25519, and HMAC-SHA256 |
| `classic` | Apple silicon only. Standalone early UOV-Ip classic prototype |
| `all` | All suites supported on the host platform (Linux skips `classic`) |

Each run writes to a fresh directory. When `--out` is omitted, `runs/<UTC timestamp>` is used automatically; existing directories are never overwritten. Output directories retain `environment.json`, `build.log`, CSV/text outputs for the selected suites, and `sha256sums`. Temporary build trees and key fixtures are cleaned up on normal completion or handled exceptions. `environment.json` is marked `complete` only after full validation passes. On failure, inspect the logs and retry with a new output directory. Fresh runs are not expected to reproduce identical randomness, thresholds, or latencies.

## 3. Reference Machines, OS, and Compiler Flags

| Item | macOS arm64 | Linux x86-64 |
|---|---|---|
| CPU | Apple M5, 10 cores | Intel Core Ultra 7 270K Plus, 24 logical CPUs (benchmark process pinned to CPUs 0–7) |
| ISA & implementation path | AArch64, NEON/ASIMD, AES, PMULL | x86-64, AVX2, AES-NI, GFNI, no AVX-512; UOV uses GFNI, MAYO upstream uses AVX2 and filter uses GFNI |
| Operating system | macOS 27.4, build 26D5036g, Darwin 27.4.0 | Ubuntu 26.04.1 LTS, re-verification kernel Linux 7.0.0-48-generic |
| Compiler | Apple clang 21.0.0, clang-2100.5.3.3 | GCC 15.2.0, Ubuntu 15.2.0-16ubuntu1 |
| Runtime environment | Python 3.13.18, CMake 4.5.1, OpenSSL 3.5.10, libdispatch | Python 3.14.4, OpenSSL 3.5.5, GNU OpenMP, `OMP_DYNAMIC=false` |
| UOV | `-O3 -std=c11 -flax-vector-conversions` (benchmark programs also pass `-Wall -Wextra -Werror`) | `-O3 -std=gnu11 -march=native` (benchmark programs also pass `-Wall -Wextra -fopenmp -pthread`) |
| MAYO performance build | `-O3 -std=gnu11 -mcpu=apple-m1 -funroll-loops`, CMake NEON, AESNEON, static params | `-O3 -std=gnu11 -march=native -funroll-loops`, AVX2, AESNI, static params |
| SNOVA & four controls | `-O3 -std=c11` | `-O3 -std=gnu11` |

The M5 hardware, macOS build number, and toolchain versions were confirmed during packaging by on-machine re-inspection and a full rerun; earlier ARM runs did not capture per-round machine snapshots. Linux kernel and distribution package revisions come from post-reboot inspection on the same host, as the original run did not record those details. At inspection time, `libssl-dev` and `libssl3t64` were both `3.5.5-1ubuntu3.8`, `libgomp1` was `16-20260322-1ubuntu1.1`, and `libc6` was `2.43-2ubuntu2.8`.

`-mcpu=apple-m1` for MAYO is a code-generation flag; the physical machine is an Apple M5. The MAYO sanitizer build uses `-O1 -fsanitize=address,undefined -fno-sanitize-recover=all` and is excluded from performance comparisons. Not all external static libraries on macOS are instrumented. OpenSSL uses prebuilt platform libraries whose full historical build options were not recorded.

Prerequisites include Python 3.10+, the platform compiler and SDK, and OpenSSL 3.5 headers and `libcrypto`. On macOS, MAYO also requires CMake; the default OpenSSL prefix is `/opt/homebrew/opt/openssl@3` and can be overridden with `OPENSSL_PREFIX`. On Linux, Bash, GCC, `libgomp`, `unzip`, `sha256sum`, system OpenSSL, and sanitizer runtimes (when checks are enabled) are required. Downloading archives requires `curl`. No third-party Python packages are required to run the benchmarks.

## 4. Third-Party Versions and Upstream Git Sources

Actual build inputs are pinned by [filename, download URL, and full SHA-256](third_party/sources.json). The first three schemes use [NIST Round 3 additional signature submissions](https://csrc.nist.gov/projects/pqc-dig-sig/round-3-additional-signatures). Original experiments built directly from the official ZIPs; the Git commits below were identified via source comparison and are not claimed to be the only commits capable of producing those archives.

| Dependency | Version & Usage | Upstream Git Commit |
|---|---|---|
| UOV | Round 3 v3.0, `Ip` and `Ip-pkc`, `round3` tag | [fac2ec1fe6d8ea508eab4b98eb5341e1eed930a4](https://github.com/pqov/pqov/commit/fac2ec1fe6d8ea508eab4b98eb5341e1eed930a4) |
| MAYO-C | Round 3 MAYO-1/2, NEON and AVX2 | [805d5705581810f0529f6ae0c398e3d83c3fec29](https://github.com/PQCMayo/MAYO-C/commit/805d5705581810f0529f6ae0c398e3d83c3fec29) |
| SNOVA | Round 3 v3.0, `Optimized_Implementation` (`I_K`, `I_B`, `I_S`) | [d88ef38bfa28587372f29f10482aa208c703f1aa](https://github.com/PQCLAB-SNOVA/SNOVA/commit/d88ef38bfa28587372f29f10482aa208c703f1aa) |
| Falcon | [Official C reference implementation 2021-11-01](https://falcon-sign.info/Falcon-impl-20211101.zip), Falcon-512 padded | Official ZIP carries no verifiable Git commit hash. SHA-256: `d9f982bd825b9903b57b686d6d26018dac173a1dff09f224cc39302f9d85a595` |
| OpenSSL ARM | Upstream `openssl-3.5.10`, Homebrew `libcrypto` | [938b2b47eb2a7c2d12fd0f23aa14b560249883ca](https://github.com/openssl/openssl/commit/938b2b47eb2a7c2d12fd0f23aa14b560249883ca) |
| OpenSSL x86 | Upstream `openssl-3.5.5`, Ubuntu `libcrypto` | [67b5686b4419b4cb8caa502711c41815f5279751](https://github.com/openssl/openssl/commit/67b5686b4419b4cb8caa502711c41815f5279751) |

The OpenSSL commits are dereferenced upstream release tags and do not exclude distribution patches. ML-DSA, Ed25519, and HMAC share `libcrypto`. System dispatch/OpenMP runtimes come from the platform SDK or compiler and are not separately checked out from Git. Third-party source archives are not redistributed in this repository and remain subject to their upstream licenses.

<details>
<summary>How to independently verify the correspondence between commits and ZIP archives</summary>

Check out each of the three upstream repositories at the exact commit above in a clean temporary workspace. For UOV, run `python3 -B create_nist_project.py` in the checkout root; for SNOVA, run `python3 -B submission.py` inside `nist/`. Both generator scripts rebuild directories—do not run them in a dirty worktree. MAYO-C uses the checked-out files directly. Then run from this repository's root:

```sh
python3 -B scripts/check_upstream.py .cache/archives \
  --uov /path/to/pqov/pqov_nist_submission \
  --mayo /path/to/MAYO-C \
  --snova /path/to/SNOVA/nist/opt
```

This matches byte-for-byte 183 C/H files for UOV, 43 source files plus test vector entries per architecture for MAYO, and 45 C/H files for SNOVA. Comparison takes place before this repository's experimental filtering logic is layered on top and excludes unrelated upstream documentation and parameter sets.

</details>

## 5. Experimental Rounds and Warm-Up

| Experiment | Repetitions & Samples | Warm-Up & Timing Boundaries |
|---|---|---|
| UOV cost calibration | 9 rounds; per round: 256 full verifications, 128 row builds, 4,096 incremental checks | Uses expanded public keys and valid samples; takes medians per operation with no discarded warm-up round |
| UOV microbenchmark | 5 paths in rotated order, 9 rounds total; 128 groups/round for group size < 16, else 16 groups/round | Calibrates and verifies correctness first; prebuilt rows excluded from timing, ephemeral row builds included; counters retain the last group |
| UDP main matrix | 1k, 10k, and 100k independent public keys; 1 or 4 workers; 64-key hotspot or spread traffic; 3 rounds per config, 8,192 packets/round (64 valid) | First rows built upfront. Expanded-key cache tags cleared each round while first rows are retained. First round is not discarded |
| Full directory & special scenarios | Single full-directory sweep of 100,032 packets touching all 100k keys; all-invalid and 25 ms burst-expiry scenarios run 3 rounds each | Shared directory snapshot with first-row initialization timed separately; full-directory sweep has no repeat error estimate |
| Same-key grouping | 512 keys, 5 methods, 3 rounds each; 64-packet window split into 4 groups of 16 packets, with 1 or 4 valid packets per window | Prebuilt rows; includes ephemeral table builds and confirmations; no separate warm-up round |
| Rotation schedules | 2 schedules, 3 cycles each, 16 slots/cycle, 8,192 packets/slot | Builds first rows for active identities at cycle start and retains across slots; refreshes at most 4 rows per window |
| x86-64 interleaved repeat | 1 warm-up round + 16 measured rounds per method in interleaved order, fixed 8,186-key working set | Excludes `rep=-1` warm-up timings. OpenMP runs with `OMP_PROC_BIND=close` and `OMP_PLACES=cores` |
| MAYO | 9 rounds, 1,024 iterations/method/round; table build 16 iterations/round | Verifies official vectors and test samples first; rotates method order; reports table build separately |
| SNOVA | 9 rounds, 128 iterations/method/round; key expansion 32 iterations/round | Verifies vectors first and rotates method order. Uses `snova.txt` as the primary ARM dataset |
| Four library controls | 9 rounds, 1,024 iterations/method/round cycling across 128 messages | Validates all three sample classes before timing and rotates method order |
| Early classic | 9 rounds; 8,192-packet single-key scan plus multi-key runs; enrollment cost reported as a single batch mean | Runs vector and mixed-batch checks first; reuses warm tables; independent of the main study |

UDP benchmarks operate in closed-loop windows of 64 packets. Throughput includes sending, receiving, grouping, synchronization, caching, and verification; latency is measured from just before sending each packet to authorization decision completion, excluding reply packets. No physical NIC or active evasion traffic is involved. Benchmarks reuse test fixtures and reset authorization state between rounds. In same-key grouping, applying identical edits to the same payload creates duplicate invalid packets—43.75% of positions for 1 valid packet/window and 40.625% for 4 valid packets/window—which must not be treated as statistically independent samples.

## 6. Statistical Methodology and Expected Variance

- Standalone microbenchmarks report the median of per-round mean times. UDP P50, P95, P99, and P99.9 are computed via nearest-rank within each round and summarized as the median across rounds. With 64 valid requests per round, valid P99 equals the round maximum; empty valid batches record `0` as a placeholder.
- The main matrix reports the 3-run throughput median together with min and max. Rotation cycle throughput is total packets divided by the sum of slot durations; slot P99 median and maximum are reported separately. The x86-64 paired repeat uses Python's `statistics.quantiles(method="exclusive")` for quartiles. The ratio of two medians and the median of per-round paired ratios are computed separately.
- Raw UDP throughput is recorded to integer packets/s and latency to two decimal places (µs). Standalone timings typically keep four decimal places (µs). For a given archive, checksums and saved summary tables must match exactly. Across different machines or regenerated samples, there is no fixed tolerance threshold for runtime performance.

The table below lists historical variance for **100,000 keys, 4 workers, spread traffic** as an order-of-magnitude reference for reruns. Neither 3-run ranges nor interquartile ranges are confidence intervals or pass/fail criteria.

| Policy | Median Throughput (pkt/s) | Throughput Spread (pkt/s) | P99 Spread (µs) |
|---|---:|---:|---:|
| ARM full, 3-run min–max | 58,502 | 56,019–61,419 | 812–1,006 |
| ARM adaptive, 3-run min–max | 124,531 | 115,646–124,768 | 499–655 |
| x86-64 full, 3-run min–max | 84,306 | 78,869–86,111 | 662.39–1,620.33 |
| x86-64 adaptive, 3-run min–max | 398,362 | 293,456–486,663 | 198.08–253.91 |
| x86-64 adaptive, 16-round IQR | 560,889 | 508,716–584,784 | 164.72–194.28 |

Historically, 3-run adaptive throughput ranged from −7.1% to +0.2% around the median on ARM and from −26.3% to +22.2% on x86-64. CPU frequency scaling, OS scheduling, page cache state, generated keys, and random projections all affect measurements. Because the x86-64 interleaved repeat changes both thread affinity and warm-up conditions, it should not be pooled directly with the main matrix. For fine-grained comparisons, compare multi-round distributions under matched host, load, and cache conditions.

## 7. Directory Layout, Plotting, and Export

- [src](src) contains verification policies, data structures, and platform SIMD kernels. [benchmarks](benchmarks) contains the gateway, test drivers, and per-scheme timing harnesses.
- [scripts](scripts) contains build, execution, aggregation, verification, and plotting scripts. Raw logs and processed summaries are stored per architecture. `validate.py` recomputes summaries in a temporary directory and compares every table. Raw data can also be verified directly via `shasum -a 256 -c SHA256SUMS`.
- [figures](figures) provides both embeddable SVG and publication-ready PDF outputs. Figure 1 plots the 3-run main matrix statistics; Figure 2 plots the standalone x86-64 paired re-evaluation without merging the two workloads.

To regenerate only the figures in an environment with Matplotlib installed, run the commands below. Reference figures were generated with Matplotlib 3.11.2; fonts, plotting dependencies, and library versions may alter output bytes.

```sh
python3 -B validate.py
python3 -B scripts/plot.py
python3 -B scripts/test_release.py
```

To export committed files as a clean archive, run `git archive --format=zip --prefix=pqc-spa-artifact/ -o pqc-spa-artifact.zip HEAD`. Local reruns, private drafts, source caches, and local build outputs are excluded from commits.
