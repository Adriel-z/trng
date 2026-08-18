/*
 * test_concurrency.cpp - high-concurrency safety test.
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 *
 * Spawns 8 threads that each generate 4 MiB from their thread-local
 * generator and verifies:
 *   - every thread produces non-trivial output,
 *   - per-thread outputs are mutually distinct (independence smoke test),
 *   - throughput is reported (informational; correctness is the assert).
 *
 * The design guarantees lock-freedom by construction: thread_local
 * generators share no mutable state on the hot path.
 */

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <vector>

#include "trng/trng.h"
#include "test_framework.hpp"

namespace {

void test_parallel_generation() {
  constexpr int kThreads = 8;
  constexpr size_t kBytesPerThread = 4u << 20; /* 4 MiB */

  std::vector<std::vector<uint8_t>> outputs(
      static_cast<size_t>(kThreads));
  std::vector<int> errors(static_cast<size_t>(kThreads), -1);

  const auto t0 = std::chrono::steady_clock::now();
  std::vector<std::thread> pool;
  for (int t = 0; t < kThreads; ++t) {
    pool.emplace_back([&, t]() {
      outputs[static_cast<size_t>(t)].resize(kBytesPerThread);
      errors[static_cast<size_t>(t)] =
          trng_generate(outputs[static_cast<size_t>(t)].data(),
                        outputs[static_cast<size_t>(t)].size());
    });
  }
  for (auto& th : pool) th.join();
  const double dt =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - t0)
          .count();

  for (int t = 0; t < kThreads; ++t) {
    CHECK_EQ(errors[static_cast<size_t>(t)], TRNG_OK);
    uint64_t acc = 0;
    for (uint8_t b : outputs[static_cast<size_t>(t)]) acc |= b;
    CHECK(acc != 0); /* thread t produced non-trivial output */
  }

  /* Pairwise distinctness: compare 256-byte prefixes (equality of full
   * 4 MiB outputs would have probability ~2^-32768 per pair). */
  for (int a = 0; a < kThreads; ++a) {
    for (int b = a + 1; b < kThreads; ++b) {
      bool same = true;
      for (size_t i = 0; i < 256; ++i) {
        if (outputs[static_cast<size_t>(a)][i] !=
            outputs[static_cast<size_t>(b)][i]) {
          same = false;
          break;
        }
      }
      CHECK(!same);
    }
  }

  std::printf("  [info] %d threads x %zu MiB in %.3f s (%.2f MiB/s aggregate)\n",
              kThreads, kBytesPerThread / (1u << 20), dt,
              static_cast<double>(kThreads) * kBytesPerThread / dt / (1u << 20));
}

void run_all_tests() { test_parallel_generation(); }

} /* anonymous namespace */

TEST_MAIN()
