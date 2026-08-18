# trng — Secondary Development Guide

> **Scope**: this manual documents every public interface of trng v1.0.0,
> the architecture, the concurrency model, extension points, and how to
> integrate, test and harden trng in your own project. It is written
> against the exact headers shipped in `include/trng/`. If a symbol is
> not listed here, it is internal and not part of the supported API.

---

## Table of Contents

1. [Overview & Architecture](#1-overview--architecture)
2. [Repository Layout](#2-repository-layout)
3. [Build & Integration](#3-build--integration)
4. [Concurrency Model](#4-concurrency-model)
5. [Error Handling](#5-error-handling)
6. [C API Reference](#6-c-api-reference)
7. [C++ API Reference](#7-c-api-reference)
8. [Extending trng](#8-extending-trng)
9. [Performance Tuning](#9-performance-tuning)
10. [Security Properties & Hardening Checklist](#10-security-properties--hardening-checklist)
11. [Testing](#11-testing)
12. [FAQ & Troubleshooting](#12-faq--troubleshooting)

---

## 1. Overview & Architecture

trng is a true-random-number-generator library. It does **not** invent
randomness in user space: it draws entropy from the operating system's
kernel CSPRNG (`getrandom(2)` on Linux, `getentropy(3)` on macOS/BSD,
`BCryptGenRandom` on Windows), optionally XOR-mixes hardware RDRAND
words, and expands that entropy through a ChaCha20 DRBG (RFC 8439) to
produce arbitrarily large amounts of cryptographically secure output at
high speed.

```
                       ┌─────────────────────────────┐
                       │        entropy sources      │
                       │  os_entropy   rdrand_entropy │
                       │  (getrandom)  (CPU RDRAND)   │
                       └───────┬───────────┬─────────┘
                               │           │  XOR-mix
                       ┌───────▼───────────▼─────────┐
                       │   composite_entropy          │  (default)
                       └───────────────┬─────────────┘
                                       │ 44-byte seed, every ≤1 MiB
                       ┌───────────────▼─────────────┐
                       │   engine (ChaCha20 DRBG)     │  per thread
                       │   key(32) nonce(12) ctr      │
                       └───────────────┬─────────────┘
                                       │ keystream
                       ┌───────────────▼─────────────┐
                       │ generator (thread_local)     │  high-level API
                       │   + uniform.hpp (Lemire)     │
                       └───────────────┬─────────────┘
                                       │
              ┌────────────────────────┼────────────────────────┐
              ▼                        ▼                        ▼
        C API (trng.h)          C++ API (random.hpp)     CLI tools
        trng_generate(...)      trng::rand_u64()         trng-demo/bench/...
```

Key design decisions:

| Decision | Rationale |
|---|---|
| ChaCha20 DRBG, not a user-space "true RNG" | Software cannot be truly random; the same construction is used by the Linux kernel, OpenSSL's default DRBG, and Rust's `rand` crate. It is fast and cryptographically sound. |
| `thread_local` generators | Zero locks on the hot path → throughput scales linearly with cores. |
| Auto-reseed every 1 MiB | Bounded exposure if internal state ever leaks (backward secrecy). |
| RDRAND mixed, never sole source | Defense-in-depth (OpenSSL practice). RDRAND alone is not trusted as a key source. |
| Error codes, no exceptions across C API | C compatibility; explicit error propagation. |

## 2. Repository Layout

```
trng/
├── CMakeLists.txt              # build system (see §3)
├── cmake/
│   ├── trngConfig.cmake.in     # find_package(trng) support
│   └── trng.pc.in              # pkg-config template
├── include/trng/               # PUBLIC headers (the API surface)
│   ├── trng.h                  # C API (C99-compatible)
│   ├── error.h                 # shared error codes + strings
│   ├── version.h               # version macros
│   ├── chacha20.hpp            # RFC 8439 keystream core
│   ├── entropy.hpp             # entropy_source abstraction + impls
│   ├── engine.hpp              # ChaCha20 DRBG engine
│   ├── generator.hpp           # per-thread generator facade
│   ├── uniform.hpp             # Lemire bounded / uniform templates
│   ├── random.hpp              # free-function convenience API
│   └── wipe.hpp                # secure zeroization
├── src/                        # implementation (not installed API)
├── tools/                      # trng-demo, trng-bench, trng-stats, trng-gen
├── tests/                      # unit tests (5 executables)
├── scripts/gen_testdata.sh     # test-data generation
├── data/                       # generated sample data + manifest.json
└── docs/DEVELOPMENT_GUIDE.md   # this manual
```

## 3. Build & Integration

### 3.1 Prerequisites

- CMake ≥ 3.20
- A C++17 compiler (GCC ≥ 7, Clang ≥ 6, MSVC ≥ 19.14) and a C99 compiler
- Linux (recommended), macOS, BSD, or Windows

### 3.2 Building

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure     # run the test suite
```

Configuration options:

| Option | Default | Meaning |
|---|---|---|
| `TRNG_BUILD_SHARED` | ON | Build `libtrng.so`/`.dylib`/`.dll` |
| `TRNG_BUILD_STATIC` | ON | Build `libtrng.a` |
| `TRNG_BUILD_TOOLS` | ON | Build the four CLI tools |
| `TRNG_BUILD_TESTS` | ON | Build unit tests |
| `TRNG_ENABLE_RDRAND` | ON | Compile RDRAND entropy support (runtime-detected) |
| `TRNG_ENABLE_SANITIZERS` | OFF | ASan+UBSan on all targets in Debug builds |
| `TRNG_INSTALL` | ON | Generate install targets |

### 3.3 Installing

```sh
cmake --install build --prefix /usr/local
```

This installs:
- headers → `include/trng/`
- `libtrng.a` / `libtrng.so`
- `lib/cmake/trng/trngConfig.cmake` + version file
- `lib/pkgconfig/trng.pc`
- docs (README*, CHANGELOG, SECURITY, this manual) → `share/doc/trng/`

### 3.4 Consuming in your CMake project

```cmake
# Option A: subdirectory (vendored)
add_subdirectory(third_party/trng)
target_link_libraries(myapp PRIVATE trng::trng)   # static
# target_link_libraries(myapp PRIVATE trng::trng_shared)  # shared

# Option B: installed package
find_package(trng 1.0 REQUIRED)
target_link_libraries(myapp PRIVATE trng::trng)
```

### 3.5 Consuming with pkg-config

```sh
g++ myapp.cpp $(pkg-config --cflags --libs trng) -o myapp
```

### 3.6 Consuming with plain g++ (no build system)

```sh
g++ -std=c++17 -Iinclude myapp.cpp build/libtrng.a -o myapp
# or with the shared library:
g++ -std=c++17 -Iinclude myapp.cpp -Lbuild -ltrng -Wl,-rpath,$PWD/build -o myapp
```

## 4. Concurrency Model

trng is **lock-free by construction** on the generation path:

- `trng::thread_generator()` returns a `thread_local generator`; the C API
  routes to it as well. Each thread therefore has its **own** engine,
  its **own** ChaCha20 key, and its **own** counters.
- No global locks, no atomics, no shared mutable state on the hot path.
  Multi-thread throughput scales linearly with cores (see §9).
- The OS entropy source is only touched during (re)seeding; `getrandom(2)`
  is thread-safe in the kernel.
- `trng::engine` / `trng::generator` instances are **not** thread-safe:
  do not share one instance across threads. Use the thread-local API, or
  guard a shared instance with your own mutex (which defeats the
  throughput design — don't).
- **fork()**: thread-local state is inherited by the child. Always call
  `trng_reseed()` (C) / `generator::reseed()` (C++) in the child before
  generating, or you may emit output correlated with the parent.
- **Thread exit**: the thread-local generator is destroyed automatically.

## 5. Error Handling

Every function returns an error code; `TRNG_OK` (`0`) is the only
success value.

| Code | Value | Meaning |
|---|---|---|
| `TRNG_OK` | 0 | Success |
| `TRNG_ERR_INVALID_ARGUMENT` | 1 | NULL buffer with n > 0, bound == 0, etc. |
| `TRNG_ERR_ENTROPY_UNAVAILABLE` | 2 | OS entropy source failed or exhausted |
| `TRNG_ERR_RDRAND_UNAVAILABLE` | 3 | RDRAND requested but unsupported/failed |
| `TRNG_ERR_RESOURCE` | 4 | System resource limit (e.g. `/dev/urandom` open) |
| `TRNG_ERR_INTERNAL` | 5 | Internal invariant violated (bug — report it) |
| `TRNG_ERR_OS` | 6 | Underlying OS call failed |

Get a human-readable description with `trng_strerror(code)` (C) or
`trng::status_string(status)` (C++). The C++ mirror enum is
`trng::status` with identical numeric values; `trng::succeeded(s)` and
`trng::failed(s)` are the idiomatic predicates.

## 6. C API Reference

Header: `#include <trng/trng.h>` (pulls in `error.h` and `version.h`).
All functions are thread-safe. All return `int` error codes unless noted.

### Version & diagnostics

| Function | Description |
|---|---|
| `const char* trng_version_string(void)` | Semantic version, e.g. `"1.0.0"`. Never NULL. |
| `int trng_rdrand_supported(void)` | `1` iff the CPU supports RDRAND. |
| `int trng_rdrand_active(void)` | `1` iff the calling thread's generator mixes RDRAND. |
| `int trng_self_test(void)` | Runs the RFC 8439 vector, a DRBG round-trip, and an RDRAND sanity check. Returns `TRNG_OK` iff all pass. |
| `uint64_t trng_total_bytes_generated(void)` | Bytes produced by the **calling thread's** generator. |
| `uint64_t trng_reseed_count(void)` | Reseeds performed by the calling thread's generator. |
| `const char* trng_strerror(int code)` | Static description string. |

### Generation

| Function | Description |
|---|---|
| `int trng_generate(void* buf, size_t n)` | Fill `buf` with `n` CSPRNG bytes. `buf == NULL && n > 0` → `TRNG_ERR_INVALID_ARGUMENT`. |
| `int trng_rand_u64(uint64_t* out)` | One full-width 64-bit value. |
| `int trng_rand_bounded(uint64_t bound, uint64_t* out)` | Unbiased value in `[0, bound)`. `bound == 0` → error. |
| `int trng_rand_uniform(double* out)` | Unbiased double in `[0, 1)` from 53 bits. |
| `int trng_fill_uniform_double(double* arr, size_t n)` | Fill `n` doubles in `[0, 1)`. |
| `int trng_fill_uniform_float(float* arr, size_t n)` | Fill `n` floats in `[0, 1)`. |
| `int trng_reseed(void)` | Force a reseed of the calling thread's generator. |

### Raw OS entropy

| Function | Description |
|---|---|
| `int trng_system_entropy(void* buf, size_t n)` | Fill from the OS entropy source **directly**, bypassing the DRBG. Slower; use for seeding external RNGs or key material. |

### Security helpers

| Function | Description |
|---|---|
| `int trng_secure_wipe(void* buf, size_t n)` | Zero `n` bytes; cannot be optimized away. |

### Example (C)

```c
#include <trng/trng.h>
#include <stdio.h>

int main(void) {
    if (trng_self_test() != TRNG_OK) return 1;

    unsigned char key[32];
    if (trng_generate(key, sizeof key) != TRNG_OK) return 1;

    uint64_t die;
    if (trng_rand_bounded(6, &die) != TRNG_OK) return 1;
    printf("d6 = %llu\n", (unsigned long long)(die + 1));

    double u;
    trng_rand_uniform(&u);            /* [0, 1) */
    trng_secure_wipe(key, sizeof key); /* scrub the key */
    return 0;
}
```

## 7. C++ API Reference

Header: `#include <trng/random.hpp>` covers the high-level API; the
lower-level headers are `trng/generator.hpp`, `trng/engine.hpp`,
`trng/entropy.hpp`, `trng/chacha20.hpp`, `trng/uniform.hpp`,
`trng/wipe.hpp`.

### 7.1 Free functions (`trng/random.hpp`)

All free functions use the calling thread's generator and are safe to
call from many threads concurrently.

| Function | Description |
|---|---|
| `status random_bytes(void* out, size_t n) noexcept` | CSPRNG bytes. |
| `std::vector<uint8_t> random_vector(size_t n)` | Bytes as a vector (may throw `std::bad_alloc`). |
| `uint64_t rand_u64() noexcept` | Full 64-bit value. |
| `uint32_t rand_u32() noexcept` | 32-bit value. |
| `uint64_t rand_bounded(uint64_t bound) noexcept` | Unbiased `[0, bound)`; `bound == 0` → 0. |
| `uint64_t rand_range(uint64_t lo, uint64_t hi) noexcept` | Unbiased `[lo, hi]` inclusive. |
| `double rand_uniform() noexcept` | `[0, 1)`. |
| `double rand_real(double lo, double hi) noexcept` | `[lo, hi)`. |
| `float rand_uniform_f() noexcept` | `[0, 1)` as float. |
| `status fill_uniform_double(double*, size_t) noexcept` | Batch fill. |
| `status fill_uniform_float(float*, size_t) noexcept` | Batch fill. |
| `bool rand_bool(double p = 0.5) noexcept` | True with probability `p` (clamped). |
| `template<class C> void shuffle(C&) noexcept` | Fisher-Yates shuffle. |
| `status reseed_thread_generator() noexcept` | Force reseed. |
| `void wipe(void*, size_t) noexcept` | `secure_wipe` alias. |

### 7.2 `trng::generator` (`trng/generator.hpp`)

A per-thread generator: owns an entropy source and a DRBG engine.

```cpp
generator g;                    // default entropy (OS + RDRAND mixing)
// or: generator g(std::make_unique<my_entropy_source>());

g.fill(buf, n);                 // status
g.reseed();                     // status, forced reseed
uint64_t v = g.next_u64();      // never fails
uint32_t w = g.next_u32();
g.next_bounded(bound, &out);    // status, unbiased [0, bound)
g.next_uniform(&d);             // status, [0, 1)
uint64_t x = g();               // URBG interface (uniform.hpp templates)
g.discard(n);                   // cheap bulk discard
g.entropy_source_name();        // e.g. "os-csprng+rdrand"
g.uses_rdrand();                // bool
g.total_bytes_generated();      // stats
g.reseed_count();
```

Process-wide accessor: `trng::generator& trng::thread_generator() noexcept`
returns the thread-local default generator (created lazily).
`trng::discard_thread_generator()` destroys it (mainly for tests).

### 7.3 `trng::engine` (`trng/engine.hpp`)

The DRBG. You normally don't need it directly — `generator` wraps it —
but it is public for advanced use (e.g. a shared engine guarded by an
external lock, or a child process that reseeds explicitly).

```cpp
trng::os_entropy os;            // or any entropy_source
trng::engine eng(os);
eng.generate(out, n);           // status; auto-reseeds every 1 MiB
eng.reseed();                   // status
eng.bytes_since_reseed();
eng.total_bytes_generated();
eng.reseed_count();
eng.is_seeded();
eng.entropy_source_name();
```

Constants: `engine::kSeedBytes` (44), `engine::kMaxBytesBetweenReseeds`
(1 MiB).

### 7.4 Entropy sources (`trng/entropy.hpp`)

```cpp
class entropy_source {          // abstract interface (extension point)
public:
  virtual ~entropy_source() = default;
  virtual status fill(void* out, size_t n) noexcept = 0;
  virtual const char* name() const noexcept = 0;
};
```

| Class | Behaviour |
|---|---|
| `os_entropy` | `getrandom(2)` (Linux) with `/dev/urandom` fallback; `getentropy(3)` (macOS/BSD); `BCryptGenRandom` (Windows). Always available on supported platforms. |
| `rdrand_entropy` | Hardware RDRAND with 10 retries per word and all-zero/all-ones rejection. Returns `TRNG_ERR_RDRAND_UNAVAILABLE` if unsupported. |
| `composite_entropy` | `os_entropy` output XOR-mixed with RDRAND words (defense-in-depth). **Default source.** |

Free functions: `bool rdrand_supported() noexcept`,
`std::unique_ptr<entropy_source> make_default_entropy() noexcept`.

### 7.5 `trng::chacha20` (`trng/chacha20.hpp`)

The raw RFC 8439 keystream generator, exposed for testing and for users
who need ChaCha20 directly.

```cpp
chacha20 c;
c.set_key(key32);               // 32 bytes
c.set_nonce(nonce12);           // 12 bytes
c.set_counter(1);               // 32-bit block counter
c.generate_block(out64);        // bool; false if counter would wrap
c.generate(out, len);           // bool; any length
c.reseed(seed44);               // key+nonce from 44 bytes, counter = 0
c.counter();                    // current block counter
c.zeroize();                    // scrub state
chacha20::self_test();          // static bool, RFC 8439 vector
```

Constants: `kKeyBytes` (32), `kNonceBytes` (12), `kBlockBytes` (64),
`kStateWords` (16), `kRounds` (20), `kMaxBlocks` (2^32).

### 7.6 Unbiased sampling (`trng/uniform.hpp`)

Templates over any URBG `g` with `uint64_t g() noexcept`:

| Template | Result |
|---|---|
| `bounded(g, bound)` | Unbiased `[0, bound)`; Lemire multiply-shift rejection. |
| `uniform_int(g, lo, hi)` | Unbiased `[lo, hi]`. |
| `uniform01(g)` | Double `[0, 1)` from top 53 bits. |
| `uniform01f(g)` | Float `[0, 1)` from top 24 bits. |
| `uniform_real(g, lo, hi)` | Double `[lo, hi)`. |
| `bernoulli(g, p)` | `true` with probability `p` (clamped to [0,1]). |

### 7.7 Secure wipe (`trng/wipe.hpp`)

`void secure_wipe(void* buf, size_t n) noexcept` — compiler-proof
zeroization (volatile store + memory barrier).

### 7.8 Example (C++)

```cpp
#include <trng/random.hpp>
#include <trng/uniform.hpp>
#include <vector>
#include <algorithm>
#include <cassert>

int main() {
    std::vector<uint8_t> token = trng::random_vector(32);

    uint64_t lucky = trng::rand_bounded(100);       // [0, 100)
    double   x     = trng::rand_uniform();          // [0, 1)
    bool     yes   = trng::rand_bool(0.25);         // 25% true

    std::vector<int> deck(52);
    std::iota(deck.begin(), deck.end(), 0);
    trng::shuffle(deck);                            // unbiased shuffle

    trng::generator g;                              // custom instance
    uint64_t v;
    assert(trng::succeeded(g.next_bounded(6, &v))); // d6 = v + 1
    trng::wipe(token.data(), token.size());         // scrub
    return 0;
}
```

## 8. Extending trng

### 8.1 Custom entropy source (primary extension point)

Implement `trng::entropy_source` and hand it to a `generator` — e.g. to
feed entropy from a hardware TRNG board, a TPM, or a network service.
The DRBG (re)seeds from your source every 1 MiB and on request.

```cpp
#include <trng/generator.hpp>
#include <trng/entropy.hpp>

class hardware_trng final : public trng::entropy_source {
public:
    trng::status fill(void* out, size_t n) noexcept override {
        if (out == nullptr && n > 0) return trng::status::invalid_argument;
        // ... read n bytes from your device into out ...
        return trng::status::ok;          // or an error code
    }
    const char* name() const noexcept override { return "my-hw-trng"; }
};

int main() {
    auto src = std::make_unique<hardware_trng>();
    trng::generator g(std::move(src));    // DRBG seeded from your device
    g.fill(buf, n);
}
```

Requirements for a correct source: `fill()` must return `status::ok`
only after writing exactly `n` bytes; it must be thread-safe (trng calls
it from the generator's thread only); it should be non-blocking or
block briefly (it is called during reseeds).

### 8.2 Custom generator plumbing

You can build the stack yourself instead of using `generator`:

```cpp
my_entropy_source src;
trng::engine eng(src);            // DRBG over your source
// use eng.generate(...) directly, or wrap it in your own URBG class
// and use trng::bounded / trng::uniform01 on it.
```

### 8.3 New CLI tools

Link against `trng::trng` and call the public API; see `tools/trng-demo.cpp`
for a complete argument-parsing + usage example.

### 8.4 Compile-time knobs

- `TRNG_DISABLE_RDRAND` (compile definition) — remove RDRAND entirely
  (e.g. for FIPS-style deployments that distrust RDRAND).
- `TRNG_ENABLE_RDRAND=OFF` — the CMake-side equivalent.
- `TRNG_ENABLE_SANITIZERS=ON` — ASan/UBSan everywhere in Debug.

## 9. Performance Tuning

### 9.1 What the numbers mean

`trng-bench` measures on the host machine (see README for the recorded
table). General guidance:

- **Bulk generation**: request large buffers (≥ 4 KiB, ideally 64 KiB+).
  ChaCha20 expands 64 bytes per round; per-call overhead is amortized
  better with bigger buffers. `trng_generate(buf, 64)` costs ~64 B of
  work; `trng_generate(buf, 64<<10)` costs the same overhead + 1024×
  the output.
- **Many small draws**: `rand_u64()`/`rand_bounded()` have negligible
  per-call cost because the DRBG state lives in the thread.
- **Threads**: one generator per thread (the default). Never share one
  generator; expect near-linear scaling up to the core count.
- **Reseed interval**: `engine::kMaxBytesBetweenReseeds` (1 MiB) is the
  default. Lower it for paranoid deployments, raise it (up to the
  ChaCha20 256 GiB per (key,nonce) limit) only if syscall cost per MiB
  matters — it doesn't in practice.
- **RDRAND**: used for seeding/mixing only. If you need hardware-rate
  output, call `rdrand_entropy` directly, but understand the security
  trade-off (no DRBG expansion, lower entropy per byte).

### 9.2 Benchmarking your machine

```sh
./build/trng-bench                 # full suite (~1-3 min)
./build/trng-bench --quick         # shorter run
./build/trng-bench --json out.json # machine-readable results
```

## 10. Security Properties & Hardening Checklist

Built-in properties:

- Forward secrecy (ChaCha20 keystream reveals nothing about key/past/future).
- Backward secrecy (auto-reseed every 1 MiB from OS entropy).
- Constant-time core (no secret-dependent branches).
- Secure zeroization of seeds and engine state.
- RDRAND health checks (all-zero/all-ones rejection, retry).
- Self-test with the normative RFC 8439 vector.

Operational checklist for deployers:

- [ ] Call `trng_self_test()` once at startup in debug builds.
- [ ] After `fork()`, call `trng_reseed()` in the child.
- [ ] Do not share `generator`/`engine` instances across threads.
- [ ] Wipe key material with `trng_secure_wipe()` / `trng::wipe()`.
- [ ] Never seed trng deterministically (there is no seeded API — by design).
- [ ] If RDRAND must be disabled (FIPS policies), build with `TRNG_ENABLE_RDRAND=OFF`.
- [ ] Treat statistical tests (`trng-stats`) as smoke tests, not proof.

## 11. Testing

```sh
ctest --test-dir build --output-on-failure
```

| Executable | Coverage |
|---|---|
| `test_chacha20` | RFC 8439 §2.3.2 keystream vector, §2.4.2 encryption vector, counter-wrap guard, reseed re-keying |
| `test_uniform` | Lemire bounded edge cases + distribution means (6σ), uniform01 range/mean, bernoulli |
| `test_api` | Full C API round-trips, error handling, wipe, self-test |
| `test_concurrency` | 8 threads × 4 MiB: distinct outputs, no crashes, throughput report |
| `test_c_api` | Pure C99 compile+link+run proof of `trng.h` |

To add a test: create `tests/test_foo.cpp` using the macros from
`tests/test_framework.hpp` (`CHECK`, `CHECK_EQ`, `CHECK_NEAR`,
`TEST_MAIN()`), then register it in `CMakeLists.txt` under the
`TRNG_BUILD_TESTS` block.

## 12. FAQ & Troubleshooting

**Q: `trng_generate` returns `TRNG_ERR_ENTROPY_UNAVAILABLE`.**
A: The OS CSPRNG failed. On Linux this is virtually impossible;
check `dmesg` for RNG failures and that you are not in a sandbox that
blocks `getrandom(2)`.

**Q: `trng_rand_bounded(0, &out)` returns an error — why not 0?**
A: `[0, 0)` is an empty set; a silent 0 would hide caller bugs. The C++
`trng::bounded(g, 0)` convenience template returns 0 (documented) for
generic-URBG ergonomics; the checked APIs report
`TRNG_ERR_INVALID_ARGUMENT`.

**Q: My two threads produce identical sequences.**
A: Only if you share one generator. Use `trng_generate` /
`thread_generator()` (per-thread) or construct separate instances.

**Q: Why is `trng_total_bytes_generated()` per-thread?**
A: Each thread owns its generator; there is deliberately no global
counter (it would need an atomic on the hot path).

**Q: Can I make trng deterministic for tests?**
A: No seeded API exists — by design. For tests, mock the entropy source
with a deterministic `entropy_source` (see §8.1); the DRBG will then
expand it deterministically.

**Q: Is trng suitable for cryptographic key generation?**
A: Yes — that is its primary use case: keys, tokens, nonces, salts,
shuffles, sampling. It is not a statistical-simulation generator (those
want a fast seeded PRNG like xoshiro — different tool).

**Q: The build fails on my platform.**
A: trng supports Linux, macOS/BSD and Windows. On other platforms
`os_entropy::fill` triggers a `#error` at compile time — add your
platform's entropy API there and open a PR.

---

*trng v1.0.0 — MIT License. See `CHANGELOG.md` for version history and
`SECURITY.md` for the vulnerability reporting policy.*
