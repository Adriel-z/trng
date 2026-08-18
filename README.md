# trng — True Random Number Generator Library

[![CI](https://github.com/Adriel-z/trng/actions/workflows/ci.yml/badge.svg)](https://github.com/Adriel-z/trng/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-brightgreen.svg)](CMakeLists.txt)
[![Release](https://img.shields.io/github/v/release/Adriel-z/trng)](https://github.com/Adriel-z/trng/releases)

**trng** is an industry-grade true random number generator library for
C++17 (and C99 via its C API). It draws entropy from the operating
system's kernel CSPRNG, mixes in hardware RDRAND when available, and
expands it through a **ChaCha20 DRBG (RFC 8439)** — the same
construction used by the Linux kernel (`/dev/urandom`), OpenSSL's
default DRBG, and Rust's `rand` crate.

- **True randomness chain**: hardware/OS entropy → kernel CSPRNG
  (`getrandom(2)`) → ChaCha20 DRBG in user space.
- **High concurrency**: per-thread generators (`thread_local`) — a
  lock-free hot path with no shared state; throughput scales linearly
  with cores.
- **Fast**: ~0.44 GB/s bulk generation per thread (scalar ChaCha20),
  ~1.9 GB/s aggregate on 8 threads; see [Benchmarks](#benchmarks).
- **Unbiased sampling**: Lemire's multiply-shift rejection sampling
  (ACM TOMS 2019) — no `%` bias, no division on the hot path.
- **Dual API**: a stable C API (`trng.h`, C99-compatible, thread-safe,
  error codes) and a modern C++ API (`trng/random.hpp`).
- **Security hygiene**: secure zeroization, auto-reseed every 1 MiB
  (backward secrecy), constant-time core, built-in self-test with the
  normative RFC 8439 test vectors, fork-safety guidance.
- **Extensible**: plug in your own entropy source (hardware TRNG, TPM,
  network service) via the `entropy_source` interface — see the
  [Secondary Development Guide](docs/DEVELOPMENT_GUIDE.md).

> 🇨🇳 中文说明见 [README.zh-CN.md](README.zh-CN.md)。

---

## Table of Contents

- [Why "true random"?](#why-true-random)
- [Features](#features)
- [Building](#building)
- [Quick start](#quick-start)
- [CLI tools](#cli-tools)
- [Test data](#test-data)
- [Benchmarks](#benchmarks)
- [Security properties](#security-properties)
- [Project layout](#project-layout)
- [Documentation](#documentation)
- [License](#license)

## Why "true random"?

Software alone can never be truly random — only physical processes
provide genuine non-determinism. trng therefore builds the
industry-standard chain:

1. **Entropy acquisition**: the OS kernel CSPRNG, which is seeded from
   hardware entropy (CPU jitter, interrupt timing, hardware RNGs),
   provides unpredictability.
2. **Hardware mixing**: when the CPU supports RDRAND, its words are
   XOR-mixed into every seed as defense-in-depth (the same practice as
   OpenSSL's DRBG seeding). RDRAND is **never** the sole source.
3. **Expansion**: a ChaCha20 DRBG turns a small, high-quality seed into
   arbitrarily large amounts of cryptographically secure output at
   memory bandwidth.

This is how `/dev/urandom`, OpenSSL `RAND_bytes`, and the Rust
`getrandom` crate behave. trng brings the same guarantees to C/C++
projects with an ergonomic, high-concurrency API.

## Features

| Area | Detail |
|---|---|
| Entropy sources | `os_entropy` (Linux `getrandom(2)` + `/dev/urandom` fallback, macOS/BSD `getentropy(3)`, Windows `BCryptGenRandom`), `rdrand_entropy` (hardware, health-checked), `composite_entropy` (default: OS + RDRAND mixing) |
| DRBG | ChaCha20 (RFC 8439), 256-bit key / 96-bit nonce / 32-bit block counter, auto-reseed every 1 MiB |
| Sampling | `bounded()` — Lemire 2019 unbiased rejection; `uniform01()` — 53-bit doubles; floats; `uniform_int`; `bernoulli`; Fisher-Yates `shuffle` |
| Concurrency | `thread_local` generators; zero locks on the generation path |
| C API | 18 functions in `trng.h`; error codes, no exceptions, C99-clean (verified by a pure-C test) |
| C++ API | `trng::generator`, `trng::engine`, `trng::chacha20`, `trng::entropy_source`, uniform templates, free functions in `trng::random` |
| Security | `secure_wipe` (compiler-proof zeroization), `trng_self_test()` (RFC 8439 vectors + DRBG round-trip + RDRAND sanity), constant-time core |
| Tooling | `trng-demo`, `trng-bench`, `trng-stats`, `trng-gen` |
| Packaging | CMake `find_package(trng)`, pkg-config, static + shared, install rules |

## Building

Requirements: CMake ≥ 3.20, C++17 compiler, C99 compiler.

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure   # 5 test executables, all pass
```

Common options (see `CMakeLists.txt`): `TRNG_BUILD_SHARED`,
`TRNG_BUILD_STATIC`, `TRNG_BUILD_TOOLS`, `TRNG_BUILD_TESTS`,
`TRNG_ENABLE_RDRAND` (default ON, runtime-detected),
`TRNG_ENABLE_SANITIZERS`.

Install and consume:

```sh
cmake --install build --prefix /usr/local
# CMake:
find_package(trng 1.0 REQUIRED)
target_link_libraries(app PRIVATE trng::trng)
# pkg-config:
g++ app.cpp $(pkg-config --cflags --libs trng) -o app
```

## Quick start

### C

```c
#include <trng/trng.h>
#include <stdio.h>

int main(void) {
    if (trng_self_test() != TRNG_OK) return 1;

    unsigned char key[32];
    if (trng_generate(key, sizeof key) != TRNG_OK) return 1;

    uint64_t die;
    trng_rand_bounded(6, &die);          /* unbiased 0..5 */
    printf("d6 = %llu\n", (unsigned long long)(die + 1));

    trng_secure_wipe(key, sizeof key);
    return 0;
}
```

### C++

```cpp
#include <trng/random.hpp>
#include <trng/uniform.hpp>
#include <vector>
#include <numeric>

int main() {
    std::vector<uint8_t> token = trng::random_vector(32); /* key/token */

    uint64_t lucky = trng::rand_bounded(100);  /* [0, 100) */
    double   x     = trng::rand_uniform();     /* [0, 1) */

    std::vector<int> deck(52);
    std::iota(deck.begin(), deck.end(), 0);
    trng::shuffle(deck);                       /* unbiased */

    trng::wipe(token.data(), token.size());    /* scrub */
}
```

Full API reference: [docs/DEVELOPMENT_GUIDE.md](docs/DEVELOPMENT_GUIDE.md).

## CLI tools

| Tool | Purpose | Example |
|---|---|---|
| `trng-demo` | Interactive demo (hex / u64 / csv / json output, self-test) | `trng-demo --count 8 --format u64` |
| `trng-bench` | Throughput benchmark incl. multi-thread scaling | `trng-bench --json out.json` |
| `trng-stats` | Statistical sanity checks on a data file | `trng-stats --file data/rand_1MiB.bin` |
| `trng-gen` | Deterministic test-data generator (raw/hex/csv/text) | `trng-gen --bytes 1048576 --out out.bin --format raw` |

```sh
$ ./build/trng-demo --count 4 --format u64
trng 1.0.0 - true random number generator
  cpu rdrand      : yes
  rdrand mixing   : active
  engine          : ChaCha20 DRBG (OS entropy + RDRAND mixing)
  entropy source  : os-csprng+rdrand

self-test: PASS

6 random uint64 values:
  [00] 08621399493952318391  0x77a55d295fc2abb7
  [01] 15102099659389313272  0xd1956fa03872a0f8
  ...
```

## Test data

`scripts/gen_testdata.sh` generates sample files into `data/` (also
shipped in the release): raw bytes, hex, u64/double CSV, binary doubles,
printable text — each with a SHA-256 manifest (`data/manifest.json`).

```sh
bash scripts/gen_testdata.sh build
./build/trng-stats --file data/rand_1MiB.bin
```

Example output (1 MiB sample):

```
trng-stats: 1048576 bytes (data/rand_1MiB.bin)
  chi-square (255 dof) : 283.02   (accept [180, 330])
  entropy (bits/byte)  : 7.999805 (ideal 8.0)
  bit balance (1-bits) : 0.499947 (ideal 0.5)
  longest bit run      : 23 bits
  longest byte run     : 4 bytes
  max |autocorr| lag1-8: 0.001660
  verdict              : PASS
```

> Statistical tests are necessary but not sufficient to prove
> randomness; the security guarantee comes from the construction
> (ChaCha20 DRBG seeded from OS entropy), which is verified by
> `trng_self_test()`.

## Benchmarks

Measured on this project's CI/dev host — Intel Core i7-7700HQ (Kaby
Lake, 4 cores / 8 threads), Ubuntu 26.04, gcc 15.2, `-O3` scalar build
(no AVX2). Run `trng-bench` on your own machine for local numbers.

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

Notes:

- The DRBG is ChaCha20-bound: bulk throughput (~0.44 GB/s/thread)
  matches raw keystream speed; buffer size barely matters (64 B → 1 MiB
  is within 6%).
- Direct `getrandom(2)` reaches ~345 MB/s — use the DRBG for bulk.
- RDRAND is 3.4 MB/s on this host (0.4 Mops/s): this particular Kaby
  Lake sample is unusually slow at RDRAND. trng uses RDRAND only for
  seed mixing, so this does not affect generation throughput.
- **Multi-thread scaling is near-linear** (2.03x, 4.02x, 4.76x on a
  4-core/8-thread part) — the lock-free thread-local design delivers.
- An AVX2 ChaCha20 path is planned; expect ~2-4x single-thread
  improvement on AVX2-capable CPUs.

## Security properties

| Property | Mechanism |
|---|---|
| Forward secrecy | ChaCha20 keystream cannot reveal the key or past/future output |
| Backward secrecy | Auto-reseed from OS entropy every 1 MiB of output |
| No deterministic seeds | There is intentionally no seeded API |
| Constant time | Branch-free ChaCha core; no secret-dependent control flow |
| Zeroization | `trng_secure_wipe()` / `trng::wipe()` — stores cannot be elided |
| Self-test | RFC 8439 §2.3.2 / §2.4.2 vectors + DRBG round-trip + RDRAND sanity |
| Concurrency safety | Per-thread state; no shared secrets; documented fork() rule |

Operational rules: call `trng_reseed()` after `fork()` in the child;
never share one `generator` across threads (use the thread-local API);
see [SECURITY.md](SECURITY.md) and the
[hardening checklist](docs/DEVELOPMENT_GUIDE.md#10-security-properties--hardening-checklist).

## Project layout

```
include/trng/    public headers (trng.h C API, random.hpp C++ API, ...)
src/             implementation
tools/           trng-demo / trng-bench / trng-stats / trng-gen
tests/           5 test executables (RFC vectors, statistics, C API, concurrency, pure-C)
scripts/         gen_testdata.sh
data/            generated sample data + SHA-256 manifest
docs/            DEVELOPMENT_GUIDE.md (secondary development manual)
```

## Documentation

- **README.zh-CN.md** — 中文详细说明（含设计原理、算法依据、性能解读、FAQ）。
- **docs/DEVELOPMENT_GUIDE.md** — the complete secondary-development
  manual: full C/C++ API reference, architecture, concurrency model,
  extension guide (custom entropy sources), performance tuning,
  hardening checklist, testing, FAQ.
- **CHANGELOG.md**, **SECURITY.md**.

## License

MIT © 2026 Adriel-z. See [LICENSE](LICENSE).
