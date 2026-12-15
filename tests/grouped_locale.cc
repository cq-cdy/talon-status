// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#include <locale>
#include <string>

namespace talon_test {
namespace {

struct GroupedNumbers : std::numpunct<char> {
  char do_thousands_sep() const override { return '_'; }
  std::string do_grouping() const override { return "\3"; }
};

}  // namespace

std::locale MakeGroupedLocale(const std::locale& base) {
  return std::locale(base, new GroupedNumbers);
}

}  // namespace talon_test
