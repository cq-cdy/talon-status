// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

#include "talon/status_macros.h"
#include "stress.h"
#include "test.h"

namespace {

// No copy or move of the argument or the destination can hide a lost reference.
struct Input {
  Input() = default;
  Input(const Input&) = delete;
  Input(Input&&) = delete;
};

enum class Kind { kMutable, kConst, kRvalue, kConstRvalue };

struct Route {
  explicit Route(Input& x) noexcept : input(&x), kind(Kind::kMutable) {}
  explicit Route(const Input& x) : input(&x), kind(Kind::kConst) {}
  explicit Route(Input&& x) noexcept : input(&x), kind(Kind::kRvalue) {}
  explicit Route(const Input&& x) : input(&x), kind(Kind::kConstRvalue) {}
  Route(const Route&) = delete;
  Route(Route&&) = delete;

  Route& operator=(Input& x) { return Record(x, Kind::kMutable); }
  Route& operator=(const Input& x) { return Record(x, Kind::kConst); }
  Route& operator=(Input&& x) { return Record(x, Kind::kRvalue); }
  Route& operator=(const Input&& x) { return Record(x, Kind::kConstRvalue); }

  Route& Record(const Input& x, Kind k) {
    input = &x;
    kind = k;
    ++assignments;
    return *this;
  }

  const Input* input;
  Kind kind;
  int assignments = 0;
};

using Result = talon::StatusOr<Route>;
static_assert(std::is_nothrow_constructible<Result, Input&&>::value,
              "mutable rvalue selects the noexcept overload");
static_assert(!std::is_nothrow_constructible<Result, const Input&&>::value,
              "const rvalue selects the potentially throwing overload");
static_assert(!std::is_convertible<Input&, Result>::value,
              "explicit value construction must stay explicit");

template <typename T>
void CheckForwarding(T&& input, Kind kind) {
  Result direct(std::forward<T>(input));
  Result placed(talon::in_place, std::forward<T>(input));
  Result assigned(talon::NotFoundError());
  assigned = std::forward<T>(input);
  for (const Result* result : {&direct, &placed, &assigned}) {
    CHECK_EQ(result->value().kind, kind);
    CHECK_EQ(result->value().input, &input);
    CHECK_EQ(result->value().assignments, 0);
  }
  Input other;
  assigned = other;
  CHECK_EQ(assigned->input, &other);
  assigned = std::forward<T>(input);
  CHECK_EQ(assigned->kind, kind);
  CHECK_EQ(assigned->input, &input);
  CHECK_EQ(assigned->assignments, 2);
}

struct Resource {
  explicit Resource(int& releases) : releases(releases) {}
  ~Resource() { ++releases; }
  Resource(const Resource&) = delete;
  int& releases;
  bool reject = false;
};
using Owner = std::unique_ptr<Resource>;
struct Rejected {};

// The array and function must not decay. The owner must arrive as an rvalue.
struct Job {
  Job(Owner&& source, char (&buffer)[4], int (&transform)(int), int& value)
      : owner(std::move(source)) {
    buffer[1] = 'x';
    value = transform(value);
  }
  explicit Job(Owner&& source) : owner(std::move(source)) {
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
    if (owner->reject) throw Rejected();
#endif
  }
  Job& operator=(Owner&& source) {
    owner = std::move(source);
    return *this;
  }
  Owner owner;
};

int Increment(int value) { return value + 1; }

template <typename... Args>
talon::StatusOr<Job> Build(Args&&... args) {
  return talon::StatusOr<Job>(talon::in_place, std::forward<Args>(args)...);
}

template <typename... Args>
talon::StatusOr<Owner> Dispatch(const talon::Status& gate, Args&&... args) {
  TALON_RETURN_IF_ERROR(gate);
  auto result = Build(std::forward<Args>(args)...);
  Resource* address = result->owner.get();
  TALON_RETURN_IF_ERROR(std::move(result));
  CHECK_EQ(result->owner.get(), address);
  TALON_ASSIGN_OR_RETURN(Job job, std::move(result));
  CHECK(result.ok() && !result->owner);
  CHECK_EQ(job.owner.get(), address);
  return std::move(job.owner);
}

void CheckOwnership(int iteration) {
  int releases = 0;
  const auto error = talon::DataLossError(std::string("x\0y", 3));
  talon::StatusOr<Job> state(error);
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
  Owner owner(new Resource(releases));
  owner->reject = true;
  // Construction takes ownership and then throws. The source is consumed,
  // the partial object releases it, and the original error must survive.
  talon_test::CheckThrows<Rejected>([&] { state = std::move(owner); });
  CHECK(!owner);
  CHECK_EQ(releases, 1);
  CHECK_EQ(state.status(), error);
#else
  state = Owner(new Resource(releases));
  state = error;
  CHECK_EQ(releases, 1);
  CHECK_EQ(state.status(), error);
#endif

  state = Owner(new Resource(releases));
  Resource* address = state->owner.get();
  char buffer[4] = {};
  int value = iteration;
  auto failed =
      Dispatch(error, std::move(state->owner), buffer, Increment, value);
  CHECK_EQ(failed.status(), error);
  CHECK_EQ(state->owner.get(), address);
  CHECK_EQ(buffer[1], '\0');
  CHECK_EQ(value, iteration);
  auto result = Dispatch(talon::OkStatus(), std::move(state->owner), buffer,
                         Increment, value);
  CHECK(!state->owner);
  CHECK_EQ(result->get(), address);
  CHECK_EQ(buffer[1], 'x');
  CHECK_EQ(value, iteration + 1);
  CHECK_EQ(releases, 1);
  result = error;
  CHECK_EQ(releases, 2);
}

}  // namespace

int main(int argc, char** argv) {
  const int iterations = talon_test::StressRequested(argc, argv) ? 65536 : 1;
  for (int i = 0; i < iterations; ++i) {
    Input input;
    const Input constant{};
    CheckForwarding(input, Kind::kMutable);
    CheckForwarding(constant, Kind::kConst);
    CheckForwarding(std::move(input), Kind::kRvalue);
    CheckForwarding(std::move(constant), Kind::kConstRvalue);
    CheckOwnership(i);
  }
}
