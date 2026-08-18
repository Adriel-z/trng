/*
 * trng-gen.cpp - deterministic test-data generator.
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 *
 * Generates sample random data files used for testing, demos and the
 * GitHub release assets. Output formats:
 *   raw        raw binary bytes
 *   hex        hex-encoded text (2 chars per byte, \n every 32 bytes)
 *   csv-u64    one uint64 decimal per line (index,value)
 *   csv-double one double in [0,1) per line (index,value,17 sig digits)
 *   text       printable ASCII text (bytes mapped into [0x20, 0x7e])
 *   u64-binary little-endian uint64 values as raw binary
 *
 * Prints a summary with size, an FNV-1a 64-bit digest, and the byte
 * Shannon entropy of the output.
 *
 * Usage:
 *   trng-gen --bytes N --out FILE --format raw|hex|csv-u64|csv-double|text|u64-binary
 */

#include <cinttypes>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "trng/trng.h"

namespace {

uint64_t fnv1a64(const uint8_t* p, size_t n) {
  uint64_t h = 1469598103934665603ULL;
  for (size_t i = 0; i < n; ++i) {
    h ^= p[i];
    h *= 1099511628211ULL;
  }
  return h;
}

double byte_entropy(const uint8_t* p, size_t n) {
  uint64_t hist[256] = {0};
  for (size_t i = 0; i < n; ++i) hist[p[i]]++;
  double h = 0.0;
  for (size_t i = 0; i < 256; ++i) {
    if (hist[i] == 0) continue;
    const double pr = static_cast<double>(hist[i]) / static_cast<double>(n);
    h -= pr * std::log2(pr);
  }
  return h;
}

int write_hex(const uint8_t* p, size_t n, FILE* f) {
  for (size_t i = 0; i < n; ++i) {
    std::fprintf(f, "%02x", p[i]);
    if (i % 32 == 31) std::fputc('\n', f);
  }
  if (n % 32 != 0) std::fputc('\n', f);
  return 0;
}

} /* anonymous namespace */

int main(int argc, char** argv) {
  size_t bytes = 0;
  std::string out = "rand.bin";
  std::string format = "raw";

  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--bytes" && i + 1 < argc) {
      bytes = static_cast<size_t>(std::strtoull(argv[++i], nullptr, 10));
    } else if (a == "--out" && i + 1 < argc) {
      out = argv[++i];
    } else if (a == "--format" && i + 1 < argc) {
      format = argv[++i];
    } else if (a == "--help") {
      std::printf(
          "usage: trng-gen --bytes N --out FILE --format "
          "raw|hex|csv-u64|csv-double|text|u64-binary\n");
      return 0;
    } else {
      std::fprintf(stderr, "unknown option: %s\n", a.c_str());
      return 2;
    }
  }
  if (bytes == 0) {
    std::fprintf(stderr, "error: --bytes must be > 0\n");
    return 2;
  }

  const bool is_text = format == "text";
  const bool is_csv = format == "csv-u64" || format == "csv-double";
  const size_t nbytes = (is_csv || format == "u64-binary" || is_text)
                            ? bytes * 8
                            : bytes;

  std::vector<uint8_t> buf(nbytes);
  const int rc = trng_generate(buf.data(), buf.size());
  if (rc != TRNG_OK) {
    std::fprintf(stderr, "error: generation failed: %s\n", trng_strerror(rc));
    return 1;
  }

  FILE* f = std::fopen(out.c_str(), "wb");
  if (!f) {
    std::fprintf(stderr, "error: cannot open %s for writing\n", out.c_str());
    return 1;
  }

  int wrc = 0;
  if (format == "raw" || format == "u64-binary") {
    wrc = (std::fwrite(buf.data(), 1, buf.size(), f) == buf.size()) ? 0 : 1;
  } else if (format == "hex") {
    wrc = write_hex(buf.data(), buf.size(), f);
  } else if (format == "text") {
    for (size_t i = 0; i < nbytes; ++i) {
      std::fputc(static_cast<int>(0x20 + (buf[i] % 0x5f)), f);
    }
  } else if (format == "csv-u64") {
    std::fprintf(f, "index,value\n");
    for (size_t i = 0; i < bytes; ++i) {
      uint64_t v;
      std::memcpy(&v, buf.data() + i * 8, sizeof(v));
      std::fprintf(f, "%zu,%" PRIu64 "\n", i, v);
    }
  } else if (format == "csv-double") {
    std::fprintf(f, "index,value\n");
    for (size_t i = 0; i < bytes; ++i) {
      uint64_t v;
      std::memcpy(&v, buf.data() + i * 8, sizeof(v));
      const double d = static_cast<double>(v >> 11) * (1.0 / 9007199254740992.0);
      std::fprintf(f, "%zu,%.17g\n", i, d);
    }
  } else {
    std::fprintf(stderr, "error: unknown format '%s'\n", format.c_str());
    wrc = 1;
  }
  std::fclose(f);
  if (wrc != 0) {
    std::fprintf(stderr, "error: write failed\n");
    return 1;
  }

  std::printf("wrote %s (%zu bytes, format=%s)\n", out.c_str(), nbytes,
              format.c_str());
  std::printf("  fnv1a64 digest : %016" PRIx64 "\n", fnv1a64(buf.data(), nbytes));
  std::printf("  byte entropy   : %.6f bits/byte (max 8.0)\n",
              byte_entropy(buf.data(), nbytes));
  return 0;
}
