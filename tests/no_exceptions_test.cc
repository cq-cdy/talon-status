// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <ostream>
#include <string>
#include <utility>

#include "talon/status_macros_short.h"

#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS || defined(__cpp_exceptions) || \
    defined(__EXCEPTIONS) || defined(_CPPUNWIND)
#error "This consumer must actually compile without exceptions"
#endif

namespace {
struct Value {
  explicit Value(int size) : size(size) {}
  int size;
};

using Owner = std::unique_ptr<Value>;

talon::StatusOr<Owner> Read(int n) {
  if (n < 0) return talon::DataLossError("invalid", '\0', n);
  return Owner(new Value(n));
}

talon::StatusOr<int> Process(int n) {
  auto result = Read(n);
  RETURN_IF_ERROR(result);
  ASSIGN_OR_RETURN(Owner value, std::move(result));
  return value->size;
}

struct BadFormat {
  std::ios_base::iostate state;
};
std::ostream& operator<<(std::ostream& out, BadFormat arg) {
  out.setstate(arg.state);
  return out;
}

struct AfterFailure {
  bool* inserted;
};
std::ostream& operator<<(std::ostream& out, AfterFailure arg) {
  *arg.inserted = true;
  out.clear();
  return out << "unreachable";
}

bool NormalPaths() {
  int total = 0;
  for (int n = -2; n <= 3; ++n) {
    const auto result = Process(n);
    CONTINUE_IF_ERROR(result);
    total += *result;
  }
  if (total != 6) return false;
  const auto error = Process(-1);
  if (error.ok() || error.status().code() != talon::StatusCode::kDataLoss ||
      error.status().message() != std::string("invalid\0-1", 10)) {
    return false;
  }
  auto value = Read(3);
  value = error.status();
  if (value.ok() || value.status() != error.status()) return false;
  value = Owner(new Value(7));
  if (!value.ok() || value.value()->size != 7) return false;
  for (auto state : {std::ios::badbit, std::ios::failbit}) {
    bool inserted = false;
    const auto status = talon::InternalError("prefix", BadFormat{state},
                                             AfterFailure{&inserted}, 42);
    if (inserted || status.code() != talon::StatusCode::kInternal ||
        status.message() != "(format error)") {
      return false;
    }
  }
  return talon::NotFoundError("item ", 2.5).message() == "item 2.5";
}
}  // namespace

int main(int argc, char** argv) {
  if (argc == 1) return NormalPaths() ? EXIT_SUCCESS : EXIT_FAILURE;
  if (argc != 2) return EXIT_FAILURE;

  // Each misuse runs in a separate process. Only SIGABRT reaching
  // this handler counts as success. A crash or a normal return fails.
  talon::StatusOr<Value> error = talon::NotFoundError("missing");
  talon::StatusOr<Value> value(talon::in_place, 1);
  const auto ok = talon::OkStatus();
  if (std::signal(SIGABRT, [](int) { std::_Exit(EXIT_SUCCESS); }) == SIG_ERR) {
    return EXIT_FAILURE;
  }
  if (std::strcmp(argv[1], "construct_ok") == 0) {
    (void)talon::StatusOr<Value>(ok);
  } else if (std::strcmp(argv[1], "assign_ok") == 0) {
    value = ok;
  } else if (std::strcmp(argv[1], "replace_error") == 0) {
    error = talon::OkStatus();
  } else if (std::strcmp(argv[1], "value") == 0) {
    (void)error.value();
  } else if (std::strcmp(argv[1], "deref") == 0) {
    (void)*std::move(error);
  } else if (std::strcmp(argv[1], "arrow") == 0) {
    const auto& ref = error;
    (void)ref->size;
  }
  return EXIT_FAILURE;
}
