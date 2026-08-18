/*
 * trng-bench.cpp - performance benchmark for the trng library.
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 *
 * Measures, with steady_clock timing and warmup:
 *   1. Raw ChaCha20 keystream throughput (GB/s)
 *   2. DRBG bulk generation at several buffer sizes (MB/s)
 *   3. Direct OS entropy (getrandom) throughput (MB/s)
 *   4. RDRAND throughput (MB/s, if supported)
 *   5. Lemire bounded-u64 sampling (Mops/s)
 *   6. Multi-thread scaling 1/2/4/8 threads (GB/s total, speedup)
 *
 * Usage:
 *   trng-bench [--json FILE] [--threads N] [--quick]
 */

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "trng/chacha20.hpp"
#include "trng/engine.hpp"
#include "trng/entropy.hpp"
#include "trng/generator.hpp"
#include "trng/uniform.hpp"
#include "trng/version.h"

namespace {

using clock_t = std::chrono::steady_clock;

struct bench_result {
  std::string name;
  double value; /* primary metric (MB/s, GB/s, Mops/s) */
  double detail; /* secondary metric (bytes, speedup) */
};

double seconds(clock_t::time_point a, clock_t::time_point b) {
  return std::chrono::duration<double>(b - a).count();
}

/* ---- 1. Raw ChaCha20 -------------------------------------------------- */
double bench_chacha20(size_t total_bytes) {
  trng::os_entropy os;
  uint8_t key[trng::chacha20::kKeyBytes];
  uint8_t nonce[trng::chacha20::kNonceBytes];
  if (trng::failed(os.fill(key, sizeof(key))) ||
      trng::failed(os.fill(nonce, sizeof(nonce)))) {
    return 0.0;
  }
  trng::chacha20 c;
  c.set_key(key);
  c.set_nonce(nonce);
  c.set_counter(0);

  constexpr size_t kBuf = 1u << 20;
  std::vector<uint8_t> buf(kBuf);
  size_t done = 0;
  /* Warmup. */
  c.generate(buf.data(), kBuf);
  done = kBuf;
  const auto t0 = clock_t::now();
  while (done < total_bytes) {
    c.generate(buf.data(), kBuf);
    done += kBuf;
  }
  const double dt = seconds(t0, clock_t::now());
  return static_cast<double>(done) / dt / 1e9; /* GB/s */
}

/* ---- 2. DRBG bulk ----------------------------------------------------- */
double bench_drbg(size_t buf_size, size_t total_bytes) {
  trng::os_entropy os;
  trng::engine e(os);
  std::vector<uint8_t> buf(buf_size);
  /* Warmup + seed. */
  if (trng::failed(e.generate(buf.data(), buf.size()))) return 0.0;
  size_t done = buf_size;
  const auto t0 = clock_t::now();
  while (done < total_bytes) {
    if (trng::failed(e.generate(buf.data(), buf.size()))) return 0.0;
    done += buf_size;
  }
  const double dt = seconds(t0, clock_t::now());
  return static_cast<double>(done) / dt / 1e6; /* MB/s */
}

/* ---- 3. Direct OS entropy --------------------------------------------- */
double bench_os_entropy(size_t total_bytes) {
  trng::os_entropy os;
  constexpr size_t kBuf = 1u << 16; /* 64 KiB per syscall batch */
  std::vector<uint8_t> buf(kBuf);
  if (trng::failed(os.fill(buf.data(), buf.size()))) return 0.0;
  size_t done = kBuf;
  const auto t0 = clock_t::now();
  while (done < total_bytes) {
    if (trng::failed(os.fill(buf.data(), buf.size()))) return 0.0;
    done += kBuf;
  }
  const double dt = seconds(t0, clock_t::now());
  return static_cast<double>(done) / dt / 1e6;
}

/* ---- 4. RDRAND -------------------------------------------------------- */
double bench_rdrand(size_t total_bytes) {
  trng::rdrand_entropy rd;
  constexpr size_t kBuf = 1u << 16;
  std::vector<uint8_t> buf(kBuf);
  if (trng::failed(rd.fill(buf.data(), buf.size()))) return 0.0;
  size_t done = kBuf;
  const auto t0 = clock_t::now();
  while (done < total_bytes) {
    if (trng::failed(rd.fill(buf.data(), buf.size()))) return 0.0;
    done += kBuf;
  }
  const double dt = seconds(t0, clock_t::now());
  return static_cast<double>(done) / dt / 1e6;
}

/* ---- 5. Lemire bounded ------------------------------------------------- */
double bench_bounded(uint64_t ops) {
  trng::generator g;
  uint64_t sink = 0;
  (void)g.next_u64(); /* seed + warmup */
  const auto t0 = clock_t::now();
  for (uint64_t i = 0; i < ops; ++i) {
    sink ^= trng::bounded(g, 1000);
  }
  const double dt = seconds(t0, clock_t::now());
  (void)sink;
  return static_cast<double>(ops) / dt / 1e6; /* Mops/s */
}

/* ---- 6. Multi-thread scaling ------------------------------------------- */
double mt_run(int nthreads, size_t per_thread_bytes) {
  std::atomic<uint64_t> sum{0};
  std::vector<std::thread> threads;
  threads.reserve(static_cast<size_t>(nthreads));
  const auto t0 = clock_t::now();
  for (int t = 0; t < nthreads; ++t) {
    threads.emplace_back([&sum, per_thread_bytes]() {
      /* Each thread uses its own thread-local generator: no locks. */
      uint8_t buf[1u << 16];
      size_t done = 0;
      uint64_t acc = 0;
      while (done < per_thread_bytes) {
        const size_t take = std::min(per_thread_bytes - done, sizeof(buf));
        trng::thread_generator().fill(buf, take);
        for (size_t i = 0; i < take; ++i) acc += buf[i];
        done += take;
      }
      sum.fetch_add(acc, std::memory_order_relaxed);
    });
  }
  for (auto& th : threads) th.join();
  const double dt = seconds(t0, clock_t::now());
  const double total = static_cast<double>(nthreads) * per_thread_bytes / dt / 1e9;
  return total; /* GB/s */
}

} /* anonymous namespace */

int main(int argc, char** argv) {
  std::string json_path;
  size_t total_mib = 512; /* per single-thread bench */
  size_t mt_mib = 256;    /* per thread in the MT scaling bench */
  bool quick = false;

  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--json" && i + 1 < argc) {
      json_path = argv[++i];
    } else if (a == "--quick") {
      quick = true;
    } else if (a == "--help") {
      std::printf("usage: trng-bench [--json FILE] [--quick] [--help]\n");
      return 0;
    } else {
      std::fprintf(stderr, "unknown option: %s\n", a.c_str());
      return 2;
    }
  }
  if (quick) {
    total_mib = 128;
    mt_mib = 64;
  }

  std::printf("trng-bench %s on %d logical CPUs\n",
              TRNG_VERSION_STRING,
              static_cast<int>(std::thread::hardware_concurrency()));
  std::printf("rdrand: %s | avx2: %s\n\n",
              trng::rdrand_supported() ? "yes" : "no",
#if defined(__AVX2__)
              "yes"
#else
              "build without -mavx2"
#endif
  );

  std::vector<bench_result> results;

  results.push_back({"chacha20 raw keystream",
                     bench_chacha20(total_mib << 20), 0.0});

  const size_t sizes[] = {64, 1024, 1u << 16, 1u << 20};
  for (size_t s : sizes) {
    results.push_back({"drbg bulk (buf=" + std::to_string(s) + " B)",
                       bench_drbg(s, total_mib << 20), 0.0});
  }

  results.push_back({"os entropy direct (getrandom)",
                     bench_os_entropy(total_mib << 20), 0.0});
  if (trng::rdrand_supported()) {
    results.push_back({"rdrand entropy",
                       bench_rdrand(total_mib << 20), 0.0});
  }

  results.push_back({"lemire bounded_u64",
                     bench_bounded(100000000), 0.0});

  /* Multi-thread scaling. */
  const int ncpus = static_cast<int>(std::thread::hardware_concurrency());
  std::vector<int> counts;
  for (int c : {1, 2, 4, 8}) {
    if (c <= ncpus) counts.push_back(c);
  }
  if (counts.empty()) counts.push_back(1);
  double single_gbs = 0.0;
  std::vector<double> mt_gbs;
  for (int c : counts) {
    const double gbs = mt_run(c, mt_mib << 20);
    mt_gbs.push_back(gbs);
    if (c == 1) single_gbs = gbs;
  }

  /* ---- Report --------------------------------------------------------- */
  std::printf("%-34s %14s %10s\n", "benchmark", "throughput", "unit");
  std::printf("%s\n", std::string(60, '-').c_str());
  for (const auto& r : results) {
    const char* unit = r.name.find("bounded") != std::string::npos
                           ? "Mops/s"
                           : (r.name.find("chacha") != std::string::npos ? "GB/s"
                                                                          : "MB/s");
    std::printf("%-34s %14.2f %10s\n", r.name.c_str(), r.value, unit);
  }
  std::printf("%s\n", std::string(60, '-').c_str());
  for (size_t i = 0; i < counts.size(); ++i) {
    std::printf("%-34s %14.2f %10s   (speedup %.2fx)\n",
                ("mt scaling threads=" + std::to_string(counts[i])).c_str(),
                mt_gbs[i], "GB/s", mt_gbs[i] / single_gbs);
  }

  if (!json_path.empty()) {
    FILE* f = std::fopen(json_path.c_str(), "w");
    if (f) {
      std::fprintf(f, "{\n  \"version\": \"%s\",\n  \"results\": [\n",
                   TRNG_VERSION_STRING);
      for (size_t i = 0; i < results.size(); ++i) {
        std::fprintf(f, "    {\"name\": \"%s\", \"value\": %.4f}%s\n",
                     results[i].name.c_str(), results[i].value,
                     (i + 1 < results.size()) ? "," : "");
      }
      std::fprintf(f, "  ],\n  \"multithread\": [\n");
      for (size_t i = 0; i < counts.size(); ++i) {
        std::fprintf(f,
                     "    {\"threads\": %d, \"gbs\": %.4f, \"speedup\": %.4f}%s\n",
                     counts[i], mt_gbs[i], mt_gbs[i] / single_gbs,
                     (i + 1 < counts.size()) ? "," : "");
      }
      std::fprintf(f, "  ]\n}\n");
      std::fclose(f);
      std::printf("\nwrote %s\n", json_path.c_str());
    }
  }
  return 0;
}
