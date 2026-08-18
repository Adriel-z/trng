/*
 * test_framework.hpp - minimal assertion framework for trng unit tests.
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 *
 * Deliberately dependency-free (no gtest/gmock): a single test binary
 * links all test_*.cpp translation units and reports pass/fail counts.
 */

#ifndef TRNG_TEST_FRAMEWORK_HPP_
#define TRNG_TEST_FRAMEWORK_HPP_

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ttest {

inline int& failures() {
  static int f = 0;
  return f;
}
inline int& checks() {
  static int c = 0;
  return c;
}

inline void report_failure(const char* file, int line, const char* expr) {
  std::fprintf(stderr, "  [FAIL] %s:%d: %s\n", file, line, expr);
  ++failures();
}

} /* namespace ttest */

#define CHECK(cond)                                                       \
  do {                                                                    \
    ++ttest::checks();                                                    \
    if (!(cond)) ttest::report_failure(__FILE__, __LINE__, #cond);        \
  } while (0)

#define CHECK_EQ(a, b)                                                    \
  do {                                                                    \
    ++ttest::checks();                                                    \
    const auto va_ = (a);                                                 \
    const auto vb_ = (b);                                                 \
    if (!(va_ == vb_)) {                                                  \
      ttest::report_failure(__FILE__, __LINE__, #a " == " #b);            \
      std::fprintf(stderr, "      lhs=%lld rhs=%lld\n",                   \
                   static_cast<long long>(va_), static_cast<long long>(vb_)); \
    }                                                                     \
  } while (0)

#define CHECK_NEAR(a, b, eps)                                             \
  do {                                                                    \
    ++ttest::checks();                                                    \
    const double va_ = static_cast<double>(a);                            \
    const double vb_ = static_cast<double>(b);                            \
    if (std::fabs(va_ - vb_) > (eps)) {                                   \
      ttest::report_failure(__FILE__, __LINE__, #a " ~= " #b);            \
      std::fprintf(stderr, "      lhs=%.9f rhs=%.9f eps=%.9f\n", va_, vb_, \
                   static_cast<double>(eps));                             \
    }                                                                     \
  } while (0)

#define TEST_MAIN()                                                       \
  int main() {                                                            \
    std::printf("trng unit tests\n");                                     \
    run_all_tests();                                                      \
    const int f = ttest::failures();                                      \
    std::printf("\n%d checks, %d failures -> %s\n", ttest::checks(), f,   \
                f == 0 ? "PASS" : "FAIL");                                \
    return f == 0 ? 0 : 1;                                                \
  }

#endif /* TRNG_TEST_FRAMEWORK_HPP_ */
