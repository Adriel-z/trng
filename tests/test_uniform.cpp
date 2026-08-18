/*
 * test_uniform.cpp - unbiased sampling correctness tests.
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 *
 * Distribution checks are statistical: with millions of samples the
 * empirical mean must fall within a tight band of the theoretical mean
 * (p < 1e-6 false-failure probability for these band widths).
 */

#include <cstdint>

#include "trng/generator.hpp"
#include "trng/uniform.hpp"
#include "test_framework.hpp"

namespace {

void test_bounded_edges() {
  trng::generator g;
  /* bound == 0 is documented to return 0. */
  CHECK_EQ(trng::bounded(g, 0), 0u);
  /* bound == 1 must always be 0. */
  for (int i = 0; i < 100; ++i) CHECK_EQ(trng::bounded(g, 1), 0u);
  /* bound == 2^k: values must stay in range. */
  for (int i = 0; i < 1000; ++i) CHECK(trng::bounded(g, 256) < 256);
}

void test_bounded_distribution_mean() {
  trng::generator g;
  constexpr uint64_t kBound = 1000;
  constexpr uint64_t kSamples = 4'000'000;
  uint64_t sum = 0;
  for (uint64_t i = 0; i < kSamples; ++i) {
    sum += trng::bounded(g, kBound);
  }
  const double mean = static_cast<double>(sum) / static_cast<double>(kSamples);
  /* Expected mean = (kBound - 1) / 2 = 499.5. Sample-mean sigma for 4M
   * samples is ~0.144; 6 sigma ~= 0.87 -> eps 1.0. */
  CHECK_NEAR(mean, 499.5, 1.0);
}

void test_bounded_prime_bound() {
  /* Prime bounds exercise the rejection path (non-power-of-two).
   * Tolerance: 6 sigma of the sample mean for 2M samples of
   * U[0, 1e9+7): sigma ~= 2.0e5, so 6 sigma ~= 1.2e6. */
  trng::generator g;
  constexpr uint64_t kBound = 1'000'000'007ULL;
  constexpr uint64_t kSamples = 2'000'000;
  uint64_t sum = 0;
  for (uint64_t i = 0; i < kSamples; ++i) {
    sum += trng::bounded(g, kBound);
  }
  const double mean = static_cast<double>(sum) / static_cast<double>(kSamples);
  CHECK_NEAR(mean, (static_cast<double>(kBound) - 1.0) / 2.0, 1'300'000.0);
}

void test_uniform01_range_and_mean() {
  trng::generator g;
  constexpr uint64_t kSamples = 4'000'000;
  double min_v = 1.0, max_v = 0.0, sum = 0.0;
  for (uint64_t i = 0; i < kSamples; ++i) {
    const double v = trng::uniform01(g);
    CHECK(v >= 0.0 && v < 1.0);
    if (v < min_v) min_v = v;
    if (v > max_v) max_v = v;
    sum += v;
  }
  CHECK_NEAR(sum / static_cast<double>(kSamples), 0.5, 0.001);
  /* The full [0, 1) range must be reachable with 53-bit resolution. */
  CHECK(min_v < 1e-6);
  CHECK(max_v > 1.0 - 1e-6);
}

void test_uniform_int_range() {
  trng::generator g;
  for (int i = 0; i < 10000; ++i) {
    const uint64_t v = trng::uniform_int(g, 100, 200);
    CHECK(v >= 100 && v <= 200);
  }
  /* Degenerate range returns the single value. */
  CHECK_EQ(trng::uniform_int(g, 42, 42), 42u);
  /* Inverted range returns lo (documented). */
  CHECK_EQ(trng::uniform_int(g, 5, 1), 5u);
}

void test_bernoulli() {
  trng::generator g;
  CHECK(!trng::bernoulli(g, 0.0));
  CHECK(trng::bernoulli(g, 1.0));
  int yes = 0;
  constexpr int kTrials = 100000;
  for (int i = 0; i < kTrials; ++i) yes += trng::bernoulli(g, 0.25) ? 1 : 0;
  /* Expected 25000, sigma ~= 137; accept +/-5.8 sigma (p < 1e-8). */
  CHECK(yes > 24200 && yes < 25800);
}

void run_all_tests() {
  test_bounded_edges();
  test_bounded_distribution_mean();
  test_bounded_prime_bound();
  test_uniform01_range_and_mean();
  test_uniform_int_range();
  test_bernoulli();
}

} /* anonymous namespace */

TEST_MAIN()
