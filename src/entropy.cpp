/*
 * entropy.cpp - entropy source implementations.
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 */

#include "trng/entropy.hpp"

#include <cstring>

/* ---- Platform includes ------------------------------------------------ */
#if defined(__linux__)
#include <errno.h>
#include <fcntl.h>
#include <sys/syscall.h>
#include <unistd.h>
#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || \
    defined(__NetBSD__)
#include <errno.h>
#include <unistd.h>
#elif defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#endif

#if defined(__x86_64__) || defined(__i386__)
#include <cstdint>
#endif

namespace trng {

/* ===================================================================== */
/* os_entropy                                                            */
/* ===================================================================== */

#if defined(__linux__)
namespace {
/* Direct syscall: works on all kernels >= 3.17 regardless of libc version. */
ssize_t linux_getrandom(void* buf, size_t len, unsigned flags) noexcept {
  return static_cast<ssize_t>(::syscall(SYS_getrandom, buf, len, flags));
}

/* Fallback: /dev/urandom (pre-3.17 kernels, or if getrandom is blocked). */
status urandom_fill(void* out, size_t n) noexcept {
  const int fd = ::open("/dev/urandom", O_RDONLY | O_CLOEXEC);
  if (fd < 0) return status::resource;
  uint8_t* p = static_cast<uint8_t*>(out);
  size_t done = 0;
  while (done < n) {
    const ssize_t r = ::read(fd, p + done, n - done);
    if (r > 0) {
      done += static_cast<size_t>(r);
    } else if (r < 0 && errno == EINTR) {
      continue;
    } else {
      (void)::close(fd);
      return status::os_error;
    }
  }
  (void)::close(fd);
  return status::ok;
}
} /* anonymous namespace */
#endif /* __linux__ */

status os_entropy::fill(void* out, size_t n) noexcept {
  if (out == nullptr && n > 0) return status::invalid_argument;
  if (n == 0) return status::ok;

#if defined(__linux__)
  uint8_t* p = static_cast<uint8_t*>(out);
  size_t done = 0;
  bool fallback = false;
  while (done < n) {
    const ssize_t r = linux_getrandom(p + done, n - done, 0 /* blocking */);
    if (r > 0) {
      done += static_cast<size_t>(r);
      continue;
    }
    if (r < 0) {
      if (errno == EINTR) continue;              /* retry interrupted call */
      if (errno == ENOSYS) { fallback = true; break; } /* syscall missing */
      return status::os_error;                   /* EAGAIN etc. */
    }
  }
  if (fallback) return urandom_fill(out, n);
  return status::ok;

#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || \
    defined(__NetBSD__)
  /* getentropy(3): max 256 bytes per call (OpenBSD) or 256 (macOS 10.12+). */
  uint8_t* p = static_cast<uint8_t*>(out);
  size_t done = 0;
  const size_t chunk = 256;
  while (done < n) {
    const size_t take = (n - done < chunk) ? (n - done) : chunk;
    if (::getentropy(p + done, take) != 0) return status::os_error;
    done += take;
  }
  return status::ok;

#elif defined(_WIN32)
  /* BCryptGenRandom (CNG): the documented Windows CSPRNG interface. */
  if (BCryptGenRandom(nullptr, static_cast<PUCHAR>(out),
                      static_cast<ULONG>(n), BCRYPT_USE_SYSTEM_PREFERRED_RNG) !=
      STATUS_SUCCESS) {
    return status::os_error;
  }
  return status::ok;

#else
#error "trng: unsupported platform (need getrandom/getentropy/BCryptGenRandom)"
#endif
}

/* ===================================================================== */
/* RDRAND                                                                */
/* ===================================================================== */

namespace {

#if defined(__x86_64__) || defined(__i386__)
/* Feature detection via CPUID leaf 1, ECX bit 30 (RDRAND).
 * Portable across GCC and Clang (clang rejects "rdrnd" as a
 * __builtin_cpu_supports string). */
#include <cpuid.h>
bool cpu_has_rdrand() noexcept {
  unsigned eax = 0, ebx = 0, ecx = 0, edx = 0;
  if (__get_cpuid(1, &eax, &ebx, &ecx, &edx) == 0) return false;
  return (ecx & (1u << 30)) != 0; /* CPUID.01H:ECX.RDRAND[bit 30] */
}

/*
 * Single 64-bit RDRAND read with hardware retry.
 *
 * Inline assembly (rather than the <immintrin.h> intrinsic) so the file
 * compiles without -mrdrnd; the runtime feature check in
 * rdrand_supported() guarantees the instruction is only executed on
 * CPUs that implement it. "setc" captures the CF flag: RDRAND sets CF=1
 * on success and CF=0 when the hardware detected a fault.
 */
bool rdrand_read(uint64_t& out) noexcept {
  for (int attempt = 0; attempt < 10; ++attempt) {
    uint64_t v = 0;
    unsigned char ok = 0;
    __asm__ __volatile__("rdrand %0; setc %1"
                         : "=r"(v), "=qm"(ok)
                         :
                         : "cc");
    if (ok != 0) {
      /* Health check: reject degenerate all-zero / all-one words. */
      if (v != 0 && v != UINT64_MAX) {
        out = v;
        return true;
      }
    }
  }
  return false;
}
#endif /* x86 */

} /* anonymous namespace */

bool rdrand_supported() noexcept {
#if defined(__x86_64__) || defined(__i386__)
#if defined(TRNG_DISABLE_RDRAND)
  return false;
#else
  return cpu_has_rdrand();
#endif
#else
  return false;
#endif
}

status rdrand_entropy::fill(void* out, size_t n) noexcept {
#if defined(__x86_64__) || defined(__i386__)
  if (out == nullptr && n > 0) return status::invalid_argument;
  if (!rdrand_supported()) return status::rdrand_unavailable;

  uint8_t* p = static_cast<uint8_t*>(out);
  size_t done = 0;
  while (done < n) {
    uint64_t w;
    if (!rdrand_read(w)) return status::rdrand_unavailable;
    const size_t take = (n - done < sizeof(w)) ? (n - done) : sizeof(w);
    std::memcpy(p + done, &w, take);
    done += take;
  }
  return status::ok;
#else
  (void)out;
  (void)n;
  return status::rdrand_unavailable;
#endif
}

/* ===================================================================== */
/* composite_entropy                                                     */
/* ===================================================================== */

composite_entropy::composite_entropy() noexcept : use_rdrand_(false), name_("os-csprng") {
#if !defined(TRNG_DISABLE_RDRAND)
#if defined(__x86_64__) || defined(__i386__)
  if (rdrand_supported()) {
    use_rdrand_ = true;
    name_ = "os-csprng+rdrand";
  }
#endif
#endif
}

status composite_entropy::fill(void* out, size_t n) noexcept {
  if (out == nullptr && n > 0) return status::invalid_argument;
  if (n == 0) return status::ok;

  /* Fill the full buffer from the OS CSPRNG first. */
  status s = os_.fill(out, n);
  if (failed(s)) return s;

  /* XOR-mix hardware entropy over the whole output (and slack bytes). */
#if defined(__x86_64__) || defined(__i386__)
  if (use_rdrand_) {
    uint8_t* p = static_cast<uint8_t*>(out);
    size_t done = 0;
    while (done < n) {
      uint64_t w;
      if (!rdrand_read(w)) break; /* RDRAND failed: OS entropy still stands. */
      const size_t take = (n - done < sizeof(w)) ? (n - done) : sizeof(w);
      for (size_t i = 0; i < take; ++i) {
        p[done + i] ^= static_cast<uint8_t>((w >> (8 * i)) & 0xff);
      }
      done += take;
    }
  }
#endif
  return status::ok;
}

/* ===================================================================== */
/* Factory                                                               */
/* ===================================================================== */

std::unique_ptr<entropy_source> make_default_entropy() noexcept {
  return std::unique_ptr<entropy_source>(new (std::nothrow) composite_entropy());
}

} /* namespace trng */
