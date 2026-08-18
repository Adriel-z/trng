/*
 * trng-demo.cpp - interactive demo of the trng library.
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 *
 * Usage:
 *   trng-demo [--format hex|u64|csv|json] [--bytes N] [--count N]
 *             [--engine drbg|os] [--self-test] [--version] [--help]
 *
 * Examples:
 *   trng-demo                                  # 64 bytes as hex
 *   trng-demo --count 10 --format u64         # 10 random uint64 values
 *   trng-demo --bytes 4096 --format hex       # 4 KiB of hex
 *   trng-demo --count 5 --format csv          # 5 (index,value) rows
 *   trng-demo --engine os --bytes 32          # direct OS entropy
 */

#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "trng/entropy.hpp"
#include "trng/generator.hpp"
#include "trng/trng.h"
#include "trng/version.h"

namespace {

void print_hex(const uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    if (i % 16 == 0) std::printf("%08zx  ", i);
    std::printf("%02x ", p[i]);
    if (i % 16 == 15 || i == n - 1) {
      std::printf("\n");
    }
  }
}

/* Shannon entropy (bits per byte) of a byte buffer; 8.0 = maximum. */
double byte_entropy(const uint8_t* p, size_t n) {
  uint64_t hist[256] = {0};
  for (size_t i = 0; i < n; ++i) hist[p[i]]++;
  double h = 0.0;
  for (size_t i = 0; i < 256; ++i) {
    if (hist[i] == 0) continue;
    const double pr = static_cast<double>(hist[i]) / static_cast<double>(n);
    h -= pr * (__builtin_log2(pr));
  }
  return h;
}

void print_usage(const char* prog) {
  std::printf(
      "trng-demo %s - true random number generator demo\n"
      "\n"
      "Usage: %s [options]\n"
      "\n"
      "Options:\n"
      "  --format FMT   output format: hex (default), u64, csv, json\n"
      "  --bytes N      generate N bytes (hex/json formats; default 64)\n"
      "  --count N      number of values for u64/csv formats (default 8)\n"
      "  --engine E     source: drbg (default, ChaCha20 DRBG) or os (direct OS entropy)\n"
      "  --self-test    run built-in self-tests and exit\n"
      "  --version      print version and exit\n"
      "  --help         show this help and exit\n",
      TRNG_VERSION_STRING, prog);
}

} /* anonymous namespace */

int main(int argc, char** argv) {
  std::string format = "hex";
  std::string engine = "drbg";
  size_t bytes = 64;
  size_t count = 8;
  bool self_test = false;

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    auto next = [&](const char* name) -> const char* {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "error: %s requires a value\n", name);
        std::exit(2);
      }
      return argv[++i];
    };
    if (arg == "--format") {
      format = next("--format");
    } else if (arg == "--bytes") {
      bytes = static_cast<size_t>(std::strtoull(next("--bytes"), nullptr, 10));
    } else if (arg == "--count") {
      count = static_cast<size_t>(std::strtoull(next("--count"), nullptr, 10));
    } else if (arg == "--engine") {
      engine = next("--engine");
    } else if (arg == "--self-test") {
      self_test = true;
    } else if (arg == "--version") {
      std::printf("trng %s (ABI %d)\n", TRNG_VERSION_STRING, TRNG_ABI_VERSION);
      return 0;
    } else if (arg == "--help") {
      print_usage(argv[0]);
      return 0;
    } else {
      std::fprintf(stderr, "error: unknown option '%s'\n", arg.c_str());
      print_usage(argv[0]);
      return 2;
    }
  }

  if (self_test) {
    const int rc = trng_self_test();
    std::printf("self-test: %s\n", rc == TRNG_OK ? "PASS" : "FAIL");
    return rc == TRNG_OK ? 0 : 1;
  }

  if (engine != "drbg" && engine != "os") {
    std::fprintf(stderr, "error: unknown engine '%s' (use drbg or os)\n",
                 engine.c_str());
    return 2;
  }

  /* Banner. */
  std::printf("trng %s - true random number generator\n", TRNG_VERSION_STRING);
  std::printf("  cpu rdrand      : %s\n", trng_rdrand_supported() ? "yes" : "no");
  std::printf("  rdrand mixing   : %s\n", trng_rdrand_active() ? "active" : "off");
  std::printf("  engine          : %s\n",
              engine == "drbg" ? "ChaCha20 DRBG (OS entropy + RDRAND mixing)"
                               : "direct OS entropy (getrandom)");
  std::printf("  entropy source  : %s\n",
              trng::thread_generator().entropy_source_name());
  std::printf("\n");

  const int selftest_rc = trng_self_test();
  std::printf("self-test: %s\n\n", selftest_rc == TRNG_OK ? "PASS" : "FAIL");
  if (selftest_rc != TRNG_OK) return 1;

  if (format == "u64") {
    std::printf("%zu random uint64 values:\n", count);
    for (size_t i = 0; i < count; ++i) {
      uint64_t v = 0;
      if (engine == "os") {
        if (trng_system_entropy(&v, sizeof(v)) != TRNG_OK) return 1;
      } else {
        if (trng_rand_u64(&v) != TRNG_OK) return 1;
      }
      std::printf("  [%02zu] %020" PRIu64 "  0x%016" PRIx64 "\n", i, v, v);
    }
  } else if (format == "csv") {
    std::printf("index,value\n");
    for (size_t i = 0; i < count; ++i) {
      uint64_t v = 0;
      if (engine == "os") {
        if (trng_system_entropy(&v, sizeof(v)) != TRNG_OK) return 1;
      } else {
        if (trng_rand_u64(&v) != TRNG_OK) return 1;
      }
      std::printf("%zu,%" PRIu64 "\n", i, v);
    }
  } else if (format == "json") {
    std::vector<uint8_t> buf(bytes);
    const int rc = engine == "os" ? trng_system_entropy(buf.data(), buf.size())
                                  : trng_generate(buf.data(), buf.size());
    if (rc != TRNG_OK) {
      std::fprintf(stderr, "error: generation failed: %s\n", trng_strerror(rc));
      return 1;
    }
    std::printf("{\n");
    std::printf("  \"version\": \"%s\",\n", TRNG_VERSION_STRING);
    std::printf("  \"engine\": \"%s\",\n", engine.c_str());
    std::printf("  \"bytes\": %zu,\n", buf.size());
    std::printf("  \"entropy_bits_per_byte\": %.6f,\n", byte_entropy(buf.data(), buf.size()));
    std::printf("  \"hex\": \"");
    for (uint8_t b : buf) std::printf("%02x", b);
    std::printf("\"\n}\n");
  } else { /* hex (default) */
    std::vector<uint8_t> buf(bytes);
    const int rc = engine == "os" ? trng_system_entropy(buf.data(), buf.size())
                                  : trng_generate(buf.data(), buf.size());
    if (rc != TRNG_OK) {
      std::fprintf(stderr, "error: generation failed: %s\n", trng_strerror(rc));
      return 1;
    }
    std::printf("%zu random bytes:\n", buf.size());
    print_hex(buf.data(), buf.size());
    std::printf("\n  byte entropy : %.6f bits/byte (max 8.0)\n",
                byte_entropy(buf.data(), buf.size()));
  }

  std::printf("\nthread stats  : %" PRIu64 " bytes generated, %" PRIu64
              " reseeds\n",
              trng_total_bytes_generated(), trng_reseed_count());
  return 0;
}
