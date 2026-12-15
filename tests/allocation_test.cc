// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
// Allocation fault injection is confined to this single-threaded test process.
#include <cstdlib>
#include <new>
#include <string>
#include <utility>

#include "talon/status_macros.h"
#include "test.h"

namespace {
bool fail_allocations = false;
struct FailAllocations {
  FailAllocations() { fail_allocations = true; }
  ~FailAllocations() { fail_allocations = false; }
};
struct Counted {
  static int live;
  explicit Counted(int number) noexcept : number(number) { ++live; }
  Counted(const Counted& other) noexcept : number(other.number) { ++live; }
  Counted(Counted&& other) noexcept : number(other.number) { ++live; }
  Counted& operator=(const Counted&) = default;
  Counted& operator=(Counted&&) = default;
  ~Counted() { --live; }
  int number;
};
int Counted::live = 0;

talon::Status LongError() {
  std::string message(8192, 'x');
  // A mutable access makes the old libstdc++ copy-on-write ABI allocate on
  // the next copy as well. Move directly into each source under test.
  message[4096] = '\0';
  return talon::Status(talon::StatusCode::kNotFound, std::move(message));
}

talon::StatusOr<int> Borrow(const talon::StatusOr<int>& input) {
  TALON_RETURN_IF_ERROR(input);
  return *input;
}

talon::StatusOr<int> Consume(talon::StatusOr<int> input) {
  TALON_ASSIGN_OR_RETURN(int value, std::move(input));
  return value;
}
}  // namespace

void* operator new(std::size_t size) {
  void* memory = fail_allocations ? nullptr : std::malloc(size == 0 ? 1 : size);
  if (memory == nullptr) {
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
    throw std::bad_alloc();
#else
    std::abort();
#endif
  }
  return memory;
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete[](void* memory) noexcept { ::operator delete(memory); }
#if TALON_STATUS_INTERNAL_LANGUAGE >= 201402L
void operator delete(void* memory, std::size_t) noexcept {
  ::operator delete(memory);
}
void operator delete[](void* memory, std::size_t) noexcept {
  ::operator delete(memory);
}
#endif

int main() {
  talon::StatusOr<int> success(17);
  {
    FailAllocations fail;
    CHECK(success.status()
              .ok());  // First successful status() is allocation-free.
  }
  const talon::Status long_error = LongError();
  {
    talon::StatusOr<int> source = LongError();
    FailAllocations fail;
    // Extracting an owned message through two temporaries must only move.
    const auto& text = std::move(source).status().message();
    CHECK_EQ(text, long_error.message());
    CHECK_EQ(source.status().code(), long_error.code());
    CHECK(source.status().message().empty());
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
    // A const rvalue must copy. Failed allocation must leave it intact.
    talon_test::CheckThrows<std::bad_alloc>(
        [&] { (void)std::move(long_error).message(); });
    CHECK_EQ(long_error.message(), text);
#endif
  }
  talon::StatusOr<std::string> aliased_error(LongError());
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
  {
    FailAllocations fail;
    talon_test::CheckThrows<std::bad_alloc>(
        [&] { aliased_error = aliased_error.status().message(); });
    CHECK_EQ(aliased_error.status(), long_error);
  }
#endif
  aliased_error = aliased_error.status().message();
  CHECK_EQ(*aliased_error, long_error.message());

  talon::StatusOr<int> input = LongError();
  {
    FailAllocations fail;
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
    talon_test::CheckThrows<std::bad_alloc>([&] { (void)Borrow(input); });
    CHECK_EQ(input.status(), long_error);
    talon_test::CheckThrows<std::bad_alloc>([&] { (void)input.value(); });
    CHECK_EQ(input.status(), long_error);
#endif
    CHECK_EQ(*Borrow(success), 17);
    CHECK_EQ(*Consume(success), 17);
    const auto output = Consume(std::move(input));
    CHECK_EQ(output.status(), long_error);
    CHECK_EQ(input.status().code(), long_error.code());
    CHECK(input.status().message().empty());
  }

  const talon::Status original = talon::InternalError("old status");
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
  talon::Status destination = original;
  {
    FailAllocations fail;
    talon_test::CheckThrows<std::bad_alloc>([&] { destination = long_error; });
    CHECK_EQ(destination, original);
    talon_test::CheckThrows<std::bad_alloc>(
        [&] { talon::Status copy(long_error); });
  }
#endif
  {
    talon::StatusOr<Counted> value(talon::in_place, 17);
    talon::StatusOr<Counted> error(original);
    talon::StatusOr<Counted> long_result(LongError());
    CHECK_EQ(Counted::live, 1);
    {
      FailAllocations fail;
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
      talon_test::CheckThrows<std::bad_alloc>([&] { value = long_error; });
      CHECK(value.ok());
      CHECK_EQ(value->number, 17);
      CHECK_EQ(Counted::live, 1);
      talon_test::CheckThrows<std::bad_alloc>([&] { value = long_result; });
      CHECK(value.ok());
      CHECK_EQ(Counted::live, 1);
      talon_test::CheckThrows<std::bad_alloc>([&] { error = long_error; });
      CHECK_EQ(error.status(), original);
      talon_test::CheckThrows<std::bad_alloc>([&] { error = long_result; });
      CHECK_EQ(error.status(), original);
      talon_test::CheckThrows<std::bad_alloc>(
          [&] { talon::StatusOr<Counted> copy(long_result); });
      CHECK_EQ(Counted::live, 1);
#endif
      // Success construction, move-error commits and error-to-value transitions
      // need no library-side allocation when T itself does not allocate.
      error = value;
      CHECK(error.ok());
      CHECK_EQ(Counted::live, 2);
      value = std::move(long_result);
      CHECK(!value.ok());
      CHECK_EQ(value.status().message().size(), 8192U);
      CHECK_EQ(Counted::live, 1);
    }
  }
  CHECK_EQ(Counted::live, 0);
  return 0;
}
