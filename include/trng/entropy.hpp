/*
 * trng/entropy.hpp
 *
 * trng - True Random Number Generator library
 *
 * Entropy source abstraction.
 *
 * A "true random" system ultimately depends on non-deterministic entropy:
 *  - OS-level CSPRNGs (Linux getrandom(2) / /dev/urandom, macOS/BSD
 *    getentropy(3), Windows BCryptGenRandom) — the industry-recommended
 *    primary source (see getrandom(2) man page; NIST SP 800-90B/C).
 *  - CPU hardware RDRAND/RDSEED — a hardware non-deterministic source,
 *    mixed into seeds as defense-in-depth (mirrors OpenSSL's DRBG
 *    seeding practice and the Linux kernel's own mixing).
 *
 * trng composes these: os_entropy (always available) mixed with
 * rdrand_entropy (when the CPU supports it) via composite_entropy.
 *
 * The entropy_source interface is the primary extension point for
 * secondary development: implement your own source (e.g. a hardware
 * TRNG board, a network entropy service, a TPM) and hand it to
 * trng::generator.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef TRNG_ENTROPY_HPP_
#define TRNG_ENTROPY_HPP_

#include <cstddef>
#include <cstdint>
#include <memory>

#include "trng/error.h"

namespace trng {

/*
 * Abstract entropy source. Implementations must be thread-safe (they are
 * only used from the engine during seeding, but treat them as shared).
 *
 * fill() must not be called with out == NULL and n > 0.
 */
class entropy_source {
 public:
  virtual ~entropy_source() = default;

  /* Fill out with n bytes of entropy. Returns ok on full success. */
  virtual status fill(void* out, size_t n) noexcept = 0;

  /* Short human-readable source name, e.g. "getrandom+rdrand". */
  virtual const char* name() const noexcept = 0;
};

/*
 * OS CSPRNG entropy source.
 *
 * Linux:    getrandom(2) syscall (preferred), falling back to /dev/urandom.
 * macOS/BSD: getentropy(3) (looped; it accepts up to 256 bytes per call).
 * Windows:  BCryptGenRandom (CNG).
 *
 * This is the primary entropy source of trng and is always available
 * on supported platforms.
 */
class os_entropy final : public entropy_source {
 public:
  status fill(void* out, size_t n) noexcept override;
  const char* name() const noexcept override { return "os-csprng"; }
};

/*
 * CPU RDRAND entropy source.
 *
 * Reads 64-bit words from the RDRAND instruction with retry-on-failure
 * (the hardware sets CF=0 when a fault is detected) and a health check
 * that rejects all-zero / all-one words. RDRAND alone is NOT used as the
 * sole source of key material; see composite_entropy.
 */
class rdrand_entropy final : public entropy_source {
 public:
  status fill(void* out, size_t n) noexcept override;
  const char* name() const noexcept override { return "rdrand"; }
};

/*
 * Composite entropy source: fills from os_entropy and XOR-mixes RDRAND
 * words into the output (and into any slack bytes). Defense-in-depth:
 * an attacker who compromises either source still cannot predict the
 * combined output unless they compromise both.
 *
 * If RDRAND is unsupported, behaves exactly like os_entropy.
 */
class composite_entropy final : public entropy_source {
 public:
  composite_entropy() noexcept;

  status fill(void* out, size_t n) noexcept override;
  const char* name() const noexcept override { return name_; }

  /* True iff RDRAND is present on this CPU and mixing is enabled. */
  bool uses_rdrand() const noexcept { return use_rdrand_; }

 private:
  os_entropy os_;
  bool use_rdrand_;
  const char* name_;
};

/* Feature detection: does this CPU support the RDRAND instruction? */
bool rdrand_supported() noexcept;

/*
 * Default entropy source for trng::generator:
 * composite (OS + RDRAND mixing) when RDRAND is available, else pure OS.
 * Never returns nullptr.
 */
std::unique_ptr<entropy_source> make_default_entropy() noexcept;

} /* namespace trng */

#endif /* TRNG_ENTROPY_HPP_ */
