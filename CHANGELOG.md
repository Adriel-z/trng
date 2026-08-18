# Changelog

All notable changes to trng are documented here.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/);
this project adheres to [Semantic Versioning](https://semver.org/).

## [1.0.0] - 2026-08-19

Initial release.

### Added

- **ChaCha20 DRBG engine** (RFC 8439): 256-bit key / 96-bit nonce / 32-bit
  block counter; constant-time core; RFC 8439 test vectors in the self-test.
- **Entropy sources**:
  - `os_entropy`: Linux `getrandom(2)` with `/dev/urandom` fallback,
    macOS/BSD `getentropy(3)`, Windows `BCryptGenRandom`.
  - `rdrand_entropy`: hardware RDRAND with retry + health checks.
  - `composite_entropy`: OS entropy XOR-mixed with RDRAND (OpenSSL-style
    defense-in-depth).
- **High-concurrency design**: per-thread generators via `thread_local` —
  lock-free hot path, no shared mutable state.
- **Unbiased sampling** (Lemire 2019 multiply-shift rejection) for bounded
  integers; 53-bit uniform doubles/floats in [0, 1).
- **Dual API**:
  - C API `trng.h` (C99-compatible, thread-safe, error codes).
  - C++ API `trng/random.hpp`, `generator`, `engine`, `chacha20`,
    `uniform.hpp` templates.
- **Security hygiene**: secure zeroization (`secure_wipe`), auto-reseed every
  1 MiB (backward secrecy), fork-safety guidance, self-test
  (`trng_self_test`).
- **CLI tools**: `trng-demo`, `trng-bench`, `trng-stats`, `trng-gen`.
- **Packaging**: CMake `find_package(trng)` support, pkg-config file,
  static + shared builds, install rules.

[1.0.0]: https://github.com/Adriel-z/trng/releases/tag/v1.0.0
