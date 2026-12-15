// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#ifndef TALON_TESTS_STRESS_H_
#define TALON_TESTS_STRESS_H_

#include <cstring>

#include "test.h"

namespace talon_test {

// Deep recursion needs a deliberately sized stack. Keep the normal CTest
// depths unchanged on platforms with small stacks.
inline bool StressRequested(int argc, char** argv) {
  if (argc == 1) return false;
  CHECK(argc == 2 && std::strcmp(argv[1], "--stress") == 0);
  return true;
}

// Check every failure position through 1,024 nodes. For larger graphs cover
// all four roles on both sides of each quarter boundary, including both ends.
inline bool InjectAt(int depth, int level) {
  if (depth < 1024) return true;
  const int quarter = (depth + 1) / 4;
  const int offset = level % quarter;
  return offset < 4 || offset >= quarter - 4;
}

}  // namespace talon_test
#endif  // TALON_TESTS_STRESS_H_
