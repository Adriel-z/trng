/*
 * test_api.cpp - public C API round-trip tests.
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 */

#include <cstdint>
#include <cstring>

#include "trng/trng.h"
#include "test_framework.hpp"

namespace {

void test_version() {
  CHECK(std::strcmp(trng_version_string(), TRNG_VERSION_STRING) == 0);
  CHECK(TRNG_VERSION_MAJOR == 1);
}

void test_generate() {
  uint8_t buf[128];
  CHECK(trng_generate(buf, sizeof(buf)) == TRNG_OK);
  /* 128 bytes all-zero has probability 2^-1024: effectively impossible. */
  uint64_t acc = 0;
  for (size_t i = 0; i < sizeof(buf); ++i) acc |= buf[i];
  CHECK(acc != 0);

  /* Error handling. */
  CHECK(trng_generate(nullptr, 16) == TRNG_ERR_INVALID_ARGUMENT);
  CHECK(trng_generate(nullptr, 0) == TRNG_OK); /* zero-length no-op */

  /* Two batches must differ (probability of equality is 2^-1024). */
  uint8_t buf2[128];
  CHECK(trng_generate(buf2, sizeof(buf2)) == TRNG_OK);
  CHECK(std::memcmp(buf, buf2, sizeof(buf)) != 0);
}

void test_bounded() {
  uint64_t v = 0;
  CHECK(trng_rand_bounded(0, &v) == TRNG_ERR_INVALID_ARGUMENT);
  CHECK(trng_rand_bounded(10, &v) == TRNG_OK);
  CHECK(v < 10);
  for (int i = 0; i < 1000; ++i) {
    CHECK(trng_rand_bounded(1'000'000'007ULL, &v) == TRNG_OK);
    CHECK(v < 1'000'000'007ULL);
  }
  CHECK(trng_rand_bounded(7, nullptr) == TRNG_ERR_INVALID_ARGUMENT);
}

void test_uniform_double() {
  double d = -1.0;
  CHECK(trng_rand_uniform(&d) == TRNG_OK);
  CHECK(d >= 0.0 && d < 1.0);
  CHECK(trng_rand_uniform(nullptr) == TRNG_ERR_INVALID_ARGUMENT);

  double arr[1024];
  CHECK(trng_fill_uniform_double(arr, 1024) == TRNG_OK);
  for (size_t i = 0; i < 1024; ++i) CHECK(arr[i] >= 0.0 && arr[i] < 1.0);
  CHECK(trng_fill_uniform_double(nullptr, 4) == TRNG_ERR_INVALID_ARGUMENT);

  float farr[1024];
  CHECK(trng_fill_uniform_float(farr, 1024) == TRNG_OK);
  for (size_t i = 0; i < 1024; ++i) CHECK(farr[i] >= 0.0f && farr[i] < 1.0f);
}

void test_reseed_and_stats() {
  CHECK(trng_reseed() == TRNG_OK);
  const uint64_t before = trng_total_bytes_generated();
  uint8_t buf[256];
  CHECK(trng_generate(buf, sizeof(buf)) == TRNG_OK);
  CHECK(trng_total_bytes_generated() >= before + 256);
  CHECK(trng_reseed_count() >= 1);
}

void test_system_entropy() {
  uint8_t buf[64];
  CHECK(trng_system_entropy(buf, sizeof(buf)) == TRNG_OK);
  uint64_t acc = 0;
  for (size_t i = 0; i < sizeof(buf); ++i) acc |= buf[i];
  CHECK(acc != 0);
  CHECK(trng_system_entropy(nullptr, 8) == TRNG_ERR_INVALID_ARGUMENT);
}

void test_rdrand_report() {
  /* Never fails; reports 0 or 1. */
  const int sup = trng_rdrand_supported();
  CHECK(sup == 0 || sup == 1);
  const int act = trng_rdrand_active();
  CHECK(act == 0 || act == 1);
  /* If advertised, mixing must be active in the default generator. */
  if (sup) CHECK(act == 1);
}

void test_wipe() {
  uint8_t buf[32];
  std::memset(buf, 0xAB, sizeof(buf));
  CHECK(trng_secure_wipe(buf, sizeof(buf)) == TRNG_OK);
  for (size_t i = 0; i < sizeof(buf); ++i) CHECK(buf[i] == 0);
  CHECK(trng_secure_wipe(nullptr, 0) == TRNG_OK);
  CHECK(trng_secure_wipe(nullptr, 4) == TRNG_ERR_INVALID_ARGUMENT);
}

void test_self_test() {
  CHECK(trng_self_test() == TRNG_OK);
}

void test_strerror() {
  CHECK(std::strcmp(trng_strerror(TRNG_OK), "success") == 0);
  CHECK(trng_strerror(-1) != nullptr); /* unknown code: safe fallback */
}

void run_all_tests() {
  test_version();
  test_generate();
  test_bounded();
  test_uniform_double();
  test_reseed_and_stats();
  test_system_entropy();
  test_rdrand_report();
  test_wipe();
  test_self_test();
  test_strerror();
}

} /* anonymous namespace */

TEST_MAIN()
