# trng — 真随机数生成器库（C++17 / C API）

[![CI](https://github.com/Adriel-z/trng/actions/workflows/ci.yml/badge.svg)](https://github.com/Adriel-z/trng/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-brightgreen.svg)](CMakeLists.txt)
[![Release](https://img.shields.io/github/v/release/Adriel-z/trng)](https://github.com/Adriel-z/trng/releases)

> English version: [README.md](README.md)

**trng** 是一个达到业内一线水准的**真随机数生成器（TRNG）库**，使用 C++17
编写，同时提供 C99 兼容的 C API。它不是"软件假装随机"：它的随机性来源是
**操作系统内核 CSPRNG + 硬件 RDRAND**，再通过 **ChaCha20 DRBG（RFC 8439）**
高速扩展——这正是 Linux 内核 `/dev/urandom`、OpenSSL 默认 DRBG、
Rust `rand` crate 采用的同一套行业标准构造。

一句话概括本项目：**把内核级真随机熵，安全、高速、无锁并发地变成你程序里
的密钥、令牌、盐、洗牌、抽样。** 全部代码注释与文档使用标准计算机英语，
本文件是唯一的中文说明，对项目做详细讲解。

---

## 目录

1. [项目定位与设计思想](#1-项目定位与设计思想)
2. [为什么是"真随机"：熵的来源与信任链](#2-为什么是真随机熵的来源与信任链)
3. [架构总览](#3-架构总览)
4. [核心算法与行业依据](#4-核心算法与行业依据)
5. [高并发设计](#5-高并发设计)
6. [API 一览（C 与 C++）](#6-api-一览c-与-c)
7. [构建与集成](#7-构建与集成)
8. [命令行工具](#8-命令行工具)
9. [测试数据](#9-测试数据)
10. [性能实测与解读](#10-性能实测与解读)
11. [安全性说明](#11-安全性说明)
12. [二次开发指南](#12-二次开发指南)
13. [常见问题 FAQ](#13-常见问题-faq)
14. [目录结构与文档](#14-目录结构与文档)
15. [许可证](#15-许可证)

---

## 1. 项目定位与设计思想

trng 解决的核心问题是：**如何让 C/C++ 程序获得"可证明来源可靠"的随机数**。

很多程序用 `rand()`、`mt19937`、`time(NULL)` 当种子——这些都是**确定性
伪随机**，攻击者一旦猜到种子就能预测全部输出。而 trng 走的是另一条路：

| 层面 | trng 的做法 | 行业对照 |
|---|---|---|
| 熵来源 | 操作系统内核 CSPRNG（Linux `getrandom(2)`） | OpenSSL `RAND_bytes`、Rust `getrandom` crate |
| 硬件混合 | CPU RDRAND 异或混入种子（纵深防御） | OpenSSL DRBG seeding |
| 高速扩展 | ChaCha20 DRBG，自动每 1 MiB 重新播种 | Linux `/dev/urandom` 内部构造 |
| 无偏抽样 | Lemire 乘移拒绝采样（2019） | Rust rand、Abseil |
| 并发模型 | 每线程独立生成器（thread_local），热路径零锁 | OpenSSL per-thread DRBG |

设计原则：

- **绝不提供"可种子化"的 API**。trng 无法被强制成确定性输出，这是特性，
  不是缺失——需要可复现序列请用 xoshiro 等专用 PRNG（不是同一类工具）。
- **软件不产生熵，只搬运和扩展熵**。真随机性的根基在物理世界（硬件噪声、
  中断时序），trng 负责安全地把它们变成可用输出。
- **每个接口都返回错误码，C API 无异常**，跨语言边界干净、可预测。
- **热路径零锁、零原子、零共享状态**，多线程吞吐随核数线性增长。

## 2. 为什么是"真随机"：熵的来源与信任链

"真随机"在业界（NIST SP 800-90B/C）的定义是：输出不可由任何确定性算法
预测，其不可预测性来自非确定性的物理源。trng 的信任链如下：

```
物理熵（CPU 抖动 / 中断时序 / 硬件 RNG）
   │  内核收集、去偏、混合（crng 池）
   ▼
内核 CSPRNG：Linux getrandom(2) / /dev/urandom
   │  （macOS/BSD: getentropy(3)；Windows: BCryptGenRandom）
   ▼
用户态 ChaCha20 DRBG（RFC 8439）—— trng
   ▼
密钥 / 令牌 / 盐 / 抽样 / 洗牌
```

为什么不在用户态"直接读硬件"就完事？

1. **getrandom(2) 是 POSIX/业界推荐的权威接口**（man getrandom 明确建议
   用它生成密钥材料），内核做了去偏与健康检查，我们不必重复造轮子。
2. **RDRAND 单独不可信**（历史上存在 erratum，且在不同平台上速度差异巨大，
   本项目实测机器上仅 0.4 Mops/s）。所以 trng 只把 RDRAND 当作**种子混合**
   的纵深防御（异或进种子），绝不作为唯一来源——与 OpenSSL 的实践一致。
3. **DRBG 扩展**让"少量高质量熵"变成"海量安全输出"，且 ChaCha20 提供
   前向保密：泄露某段输出不会反推密钥与前后输出。

## 3. 架构总览

```
include/trng/trng.h         C API（C99 兼容，18 个函数）
include/trng/error.h        错误码枚举（C/C++ 共用，数值一致）
include/trng/version.h      版本宏（TRNG_VERSION_MAJOR 等）
include/trng/chacha20.hpp   ChaCha20 密钥流核心（RFC 8439）
include/trng/entropy.hpp    熵源抽象 + 三种实现
include/trng/engine.hpp     ChaCha20 DRBG 引擎（每 1 MiB 自动重播种）
include/trng/generator.hpp  每线程生成器门面（thread_local 默认实例）
include/trng/uniform.hpp    Lemire 无偏采样模板
include/trng/random.hpp     C++ 便捷自由函数 API
include/trng/wipe.hpp       防编译器优化的安全清零
src/*.cpp                   实现（不对外）
tools/                      四个 CLI 工具
tests/                      五个测试可执行文件
scripts/gen_testdata.sh     测试数据生成脚本
data/                       样例测试数据 + SHA-256 manifest
docs/DEVELOPMENT_GUIDE.md   二次开发手册（英文，完整 API 参考）
```

数据流（一次 `trng_generate(buf, n)` 调用）：

1. 首次调用时，每线程生成器懒加载：`composite_entropy`（getrandom +
   RDRAND 混合）产出 44 字节种子（32 字节密钥 + 12 字节 nonce）。
2. ChaCha20 DRBG 以 64 字节块高速产出密钥流，填入 `buf`。
3. 每产出 1 MiB（或显式 `trng_reseed()`）自动重播种，保证后向保密。
4. 统计计数（总字节数、重播种次数）仅在本线程内维护，零原子开销。

## 4. 核心算法与行业依据

### 4.1 ChaCha20（RFC 8439）

- 256 位密钥、96 位 nonce、32 位块计数器；每 64 字节一块，20 轮
  （10 轮列 + 10 轮对角）。
- 实现为**无分支、恒定时间**核心（无秘密相关分支）。
- 自检使用 RFC 8439 §2.3.2（块函数密钥流向量）与 §2.4.2（加密向量），
  这是**规范性（normative）测试向量**，不是自造数据。
- 选 ChaCha20 而非 AES-CTR 的理由（业界共识）：软件实现更快、更简单、
  无查表侧信道；Linux 内核与 OpenSSL 均已采用。

### 4.2 DRBG 重播种策略

- 每 **1 MiB** 输出自动从熵源重播种（`engine::kMaxBytesBetweenReseeds`）。
- 密钥/种子在用后立即 `secure_wipe` 清零，析构时同样清零。
- ChaCha20 单 (key, nonce) 上限 256 GiB，但自动重播种使其永远达不到。

### 4.3 无偏均匀采样（Lemire 2019）

`bounded(g, bound)` 使用 Lemire 的乘移+拒绝算法
（"Fast Random Integer Generation in an Interval", ACM TOMS, DOI
10.1145/3230636）：128 位乘法取高位，低 64 位小于阈值时拒绝重试。
- 比 `rand() % bound` 快（无除法）且**可证明无偏**。
- 浮点 `[0,1)` 用高 53 位（double 精确可表示的最大均匀网格），
  语义与 `std::uniform_real_distribution` 一致但更快。

### 4.4 熵源实现细节

| 熵源 | 平台实现 | 说明 |
|---|---|---|
| `os_entropy` | Linux：直接 `syscall(SYS_getrandom)`（不依赖 libc 版本），`ENOSYS` 时回退 `/dev/urandom`；macOS/BSD：`getentropy(3)`（每调用 ≤256 字节循环）；Windows：`BCryptGenRandom` | 主熵源，始终可用 |
| `rdrand_entropy` | 内联汇编 `rdrand %0; setc %1`，10 次重试 + 拒绝全 0/全 1 | 运行时特性检测（GCC `__builtin_cpu_supports("rdrnd")`） |
| `composite_entropy` | 先 getrandom 填满，再把 RDRAND 词按字节异或进去 | **默认熵源**，纵深防御 |

## 5. 高并发设计

trng 的并发模型是"**结构性免锁**"，而非"锁 + 原子"：

- `trng::thread_generator()` 返回 `thread_local` 生成器；C API 同样路由到
  线程本地状态。每个线程拥有**独立的** ChaCha20 密钥与计数器。
- 生成热路径上：没有锁、没有原子操作、没有共享可变内存、没有伪共享。
  实测 4 线程 4.02 倍、8 线程 4.76 倍（4 核 8 线程 CPU）——**近线性扩展**。
- 唯一的系统调用发生在（重）播种时；`getrandom(2)` 内核态本身线程安全。
- 使用纪律：
  - ❌ 不要把单个 `trng::engine` / `trng::generator` 实例跨线程共享。
  - ✅ 用 `trng_generate()` / `trng::thread_generator()`（自动每线程一份）。
  - ⚠️ `fork()` 后子进程必须先 `trng_reseed()` 再生成，否则可能产出与
    父进程相关的序列。

## 6. API 一览（C 与 C++）

### C API（`#include <trng/trng.h>`）

| 函数 | 作用 |
|---|---|
| `trng_generate(void*, size_t)` | 填充 n 字节 CSPRNG 输出 |
| `trng_rand_u64(uint64_t*)` | 一个 64 位随机值 |
| `trng_rand_bounded(uint64_t, uint64_t*)` | 无偏 `[0, bound)`（bound==0 报错） |
| `trng_rand_uniform(double*)` / `trng_fill_uniform_double/float` | `[0,1)` 批量 |
| `trng_reseed()` | 强制重播种 |
| `trng_system_entropy(void*, size_t)` | 绕过 DRBG 直接读 OS 熵（慢，用于给外部 RNG 播种） |
| `trng_self_test()` | 内建自检（RFC 向量 + DRBG 往返 + RDRAND 健康检查） |
| `trng_rdrand_supported()` / `trng_rdrand_active()` | RDRAND 能力/启用状态 |
| `trng_total_bytes_generated()` / `trng_reseed_count()` | 本线程统计 |
| `trng_secure_wipe(void*, size_t)` | 安全清零 |
| `trng_version_string()` / `trng_strerror(int)` | 版本 / 错误描述 |

错误码：`TRNG_OK`(0) / `TRNG_ERR_INVALID_ARGUMENT`(1) /
`TRNG_ERR_ENTROPY_UNAVAILABLE`(2) / `TRNG_ERR_RDRAND_UNAVAILABLE`(3) /
`TRNG_ERR_RESOURCE`(4) / `TRNG_ERR_INTERNAL`(5) / `TRNG_ERR_OS`(6)。

### C++ API（`#include <trng/random.hpp>`）

```cpp
trng::random_bytes(buf, n);          // status
std::vector<uint8_t> v = trng::random_vector(n);
uint64_t a = trng::rand_u64();
uint64_t b = trng::rand_bounded(100);      // [0,100) 无偏
uint64_t c = trng::rand_range(10, 20);     // [10,20] 闭区间
double   d = trng::rand_uniform();         // [0,1)
double   e = trng::rand_real(0.0, 1.0);
bool     f = trng::rand_bool(0.25);
trng::shuffle(deck);                       // Fisher-Yates 无偏洗牌
trng::wipe(buf, n);                        // 安全清零

trng::generator g;                         // 自定义实例（可换熵源）
g.fill(buf, n);  g.next_u64();  g.next_bounded(b, &out);  g.reseed();

// 熵源扩展点：实现 trng::entropy_source 接口即可接入硬件 TRNG/TPM
class my_source final : public trng::entropy_source { /* fill()/name() */ };
trng::generator g(std::make_unique<my_source>());
```

完整签名、线程安全说明与示例见
[docs/DEVELOPMENT_GUIDE.md](docs/DEVELOPMENT_GUIDE.md)（英文，逐函数）。

## 7. 构建与集成

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure   # 5 个测试全部通过
cmake --install build --prefix /usr/local
```

常用 CMake 选项：`TRNG_BUILD_SHARED` / `TRNG_BUILD_STATIC` /
`TRNG_BUILD_TOOLS` / `TRNG_BUILD_TESTS` / `TRNG_ENABLE_RDRAND`（默认 ON，
运行时检测）/ `TRNG_ENABLE_SANITIZERS`（Debug 下 ASan+UBSan）。

消费方式（三选一）：

```cmake
# CMake: 子目录或 find_package
find_package(trng 1.0 REQUIRED)
target_link_libraries(app PRIVATE trng::trng)
```

```sh
# pkg-config
g++ app.cpp $(pkg-config --cflags --libs trng) -o app
# 纯 g++（无构建系统）
g++ -std=c++17 -Iinclude app.cpp build/libtrng.a -o app
```

## 8. 命令行工具

| 工具 | 用途 | 示例 |
|---|---|---|
| `trng-demo` | 演示：hex/u64/csv/json 输出 + 自检 | `trng-demo --count 8 --format u64` |
| `trng-bench` | 性能基准（含多线程扩展曲线） | `trng-bench --json out.json` |
| `trng-stats` | 统计健全性检查（卡方/熵/游程/自相关） | `trng-stats --file data/rand_1MiB.bin` |
| `trng-gen` | 测试数据生成器（raw/hex/csv/text） | `trng-gen --bytes 1048576 --out o.bin` |

## 9. 测试数据

`bash scripts/gen_testdata.sh build` 生成（仓库 `data/` 与 Release 资产均含）：

| 文件 | 内容 |
|---|---|
| `rand_1MiB.bin` | 1 MiB 原始随机字节 |
| `rand_64KiB.hex` | 64 KiB 的十六进制文本 |
| `rand_100k_u64.csv` / `rand_100k_double.csv` | 10 万行 u64 / [0,1) double |
| `rand_1M_doubles.bin` | 100 万个小端 u64（可 reinterpret 为 double 位模式） |
| `rand_passphrase.txt` | 可打印 ASCII 文本 |
| `manifest.json` | 每个文件的 SHA-256 + 大小 + 生成时间 |

实测（`trng-stats --file data/rand_1MiB.bin`）：卡方 283.02（255 自由度，
接受区间 [180, 330]）、香农熵 7.9998 比特/字节、位平衡 0.4999、
最大滞后自相关 0.0017 —— 全部 PASS。

> 声明：统计测试是"必要不充分"的冒烟测试，不能证明随机性；安全性由
> 构造本身（ChaCha20 DRBG + 内核熵）保证，由 `trng_self_test()` 验证。

## 10. 性能实测与解读

实测环境：Intel Core i7-7700HQ（Kaby Lake，4 核 8 线程），Ubuntu 26.04，
gcc 15.2，`-O3` 标量构建（未开 AVX2）。`trng-bench` 输出：

```
benchmark                              throughput       unit
------------------------------------------------------------
chacha20 raw keystream                       0.46       GB/s
drbg bulk (buf=64 B)                       428.66       MB/s
drbg bulk (buf=1024 B)                     431.63       MB/s
drbg bulk (buf=65536 B)                    439.58       MB/s
drbg bulk (buf=1048576 B)                  454.10       MB/s
os entropy direct (getrandom)              344.95       MB/s
rdrand entropy                               3.40       MB/s
lemire bounded_u64                           7.08     Mops/s
------------------------------------------------------------
mt scaling threads=1                         0.39       GB/s   (speedup 1.00x)
mt scaling threads=2                         0.79       GB/s   (speedup 2.03x)
mt scaling threads=4                         1.57       GB/s   (speedup 4.02x)
mt scaling threads=8                         1.86       GB/s   (speedup 4.76x)
```

解读：

1. **DRBG 吞吐≈ChaCha20 裸速**：说明 DRBG 几乎没有额外开销，瓶颈在标量
   ChaCha20（~460 MB/s）。缓冲区从 64 B 到 1 MiB 仅差 6%，**无需为大
   请求纠结缓冲大小**。
2. **getrandom 直读 ~345 MB/s**：批量场景请走 DRBG，把系统调用频率降
   到每 1 MiB 一次。
3. **RDRAND 仅 3.4 MB/s**：这台机器的 RDRAND 异常慢（0.4 Mops/s，约
   2.3 µs/次，Kaby Lake 家族已知现象）。trng 只在播种时混合 RDRAND，
   **完全不影响生成吞吐**——这正是"RDRAND 只做混合、不做主源"设计的
   价值证明。
4. **多线程近线性扩展**（2.03x / 4.02x / 4.76x）：4 核 8 线程 CPU 的
   理论极限就在 4-5x 区间，线程本地无锁设计达标。
5. **提升空间**：AVX2 4 路 ChaCha20 可将单线程吞吐提升 2-4 倍（计划中）。

## 11. 安全性说明

| 性质 | 机制 |
|---|---|
| 前向保密 | 泄露某段密钥流推不出密钥与其它输出 |
| 后向保密 | 每 1 MiB 自动重播种 |
| 无确定性种子 | 故意不提供 seeded API |
| 恒定时间 | ChaCha 核心无秘密相关分支 |
| 安全清零 | `secure_wipe`（volatile 写 + 编译屏障，防优化掉） |
| 自检 | RFC 8439 规范性向量 + DRBG 往返 + RDRAND 健康检查 |
| 并发安全 | 线程本地状态、无共享秘密；文档明确 fork 规则 |

运维守则：`fork()` 后子进程先 `trng_reseed()`；不要把生成器实例跨线程
共享；密钥材料用完即 `trng_secure_wipe`；FIPS 类策略可 `-DTRNG_ENABLE_RDRAND=OFF`
彻底关闭 RDRAND。详见 [SECURITY.md](SECURITY.md)。

## 12. 二次开发指南

**完整、逐函数的中英文对照材料在 [docs/DEVELOPMENT_GUIDE.md](docs/DEVELOPMENT_GUIDE.md)**，
涵盖：

- 架构图与模块职责、并发模型、错误码表；
- C API 18 个函数与 C++ API 全部类/模板的签名、参数、返回值、线程安全说明；
- **扩展点**：自定义熵源（硬件 TRNG / TPM / 网络熵服务）的分步示例；
- 性能调优（缓冲大小、重播种间隔、RDRAND 取舍）；
- 安全加固清单、测试编写指南、FAQ 与故障排查。

最常用的二次开发场景——接入自己的熵源：

```cpp
#include <trng/generator.hpp>
#include <trng/entropy.hpp>

class my_hw_trng final : public trng::entropy_source {
public:
  trng::status fill(void* out, size_t n) noexcept override {
    if (out == nullptr && n > 0) return trng::status::invalid_argument;
    /* ... 从你的硬件读出 n 字节写入 out ... */
    return trng::status::ok;
  }
  const char* name() const noexcept override { return "my-hw-trng"; }
};

trng::generator g(std::make_unique<my_hw_trng>());
uint8_t key[32];
g.fill(key, sizeof key);   // DRBG 将用你的熵源播种/重播种
```

## 13. 常见问题 FAQ

**Q: trng_generate 返回 TRNG_ERR_ENTROPY_UNAVAILABLE？**
A: 内核 CSPRNG 失败。Linux 上几乎不可能，请检查沙箱是否拦截了
`getrandom(2)` 以及 `dmesg` 中 RNG 相关错误。

**Q: 两个线程产生了相同序列？**
A: 一定是共享了同一个生成器实例。改用 `trng_generate()` /
`thread_generator()`（每线程独立）。

**Q: 能强制 trng 变成确定性输出做测试吗？**
A: 不能，这是特性。测试时请 mock 熵源（见 §12），DRBG 会确定性展开它。

**Q: trng 适合做科学计算的蒙特卡洛吗？**
A: 不适合——那是可复现 PRNG（xoshiro/mt19937）的领域。trng 面向
**密钥、令牌、盐、非ce、洗牌、抽样**等安全场景。

**Q: 这台机器 RDRAND 这么慢，换台机器会怎样？**
A: RDRAND 只参与播种混合，不影响生成吞吐；且不支持 RDRAND 的 CPU 上
trng 自动退化为纯 getrandom。

## 14. 目录结构与文档

```
trng/
├── README.md                 # 英文说明
├── README.zh-CN.md           # 本文件（中文详细说明）
├── docs/DEVELOPMENT_GUIDE.md # 二次开发手册（英文，完整 API 参考）
├── CHANGELOG.md / SECURITY.md / LICENSE
├── include/trng/  src/       # 头文件与实现
├── tools/  tests/  scripts/  data/
└── .github/workflows/ci.yml  # GitHub Actions CI（gcc/clang + ASan）
```

## 15. 许可证

MIT © 2026 Adriel-z。详见 [LICENSE](LICENSE)。
