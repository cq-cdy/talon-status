// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#include "talon/status.h"

#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#if TALON_STATUS_INTERNAL_LANGUAGE >= 201703L
#include <string_view>
#endif

#include "stress.h"
#include "test.h"

namespace talon_test {
std::locale MakeGroupedLocale(const std::locale& base);
}  // namespace talon_test

namespace {
struct Item {
  int id;
};
std::ostream& operator<<(std::ostream& stream, const Item& item) {
  return stream << "item=" << item.id;
}
struct BrokenFormat {};
std::ostream& operator<<(std::ostream& stream, const BrokenFormat&) {
  stream.setstate(std::ios::failbit);
  return stream;
}

struct HexFormat {};
std::ostream& operator<<(std::ostream& stream, const HexFormat&) {
  return stream << std::hex << std::boolalpha;
}
struct StreamMode {};
std::ostream& operator<<(std::ostream& stream, const StreamMode&) {
  return stream;
}

struct Masked {
  operator const char*() const { return "raw-value"; }
};
struct NullText {
  operator const char*() const { return nullptr; }
};
std::ostream& operator<<(std::ostream& stream, const Masked&) {
  return stream << "[redacted]";
}

// Internal helper names in the caller's namespace must not override insertion.
struct ItemWithHelper {};
void AppendMessage(std::ostream&, const ItemWithHelper&) = delete;
std::ostream& operator<<(std::ostream& stream, const ItemWithHelper&) {
  return stream << "item";
}

extern const char kExternalText[];
void TestBoundedMessages() {
  const char full[] = {'a', 'b', 'c'};
  char padded[] = {'d', '\0', 'e'};
  CHECK_EQ(talon::InternalError(full, '/', padded).message(), "abc/d");
  CHECK_EQ(talon::InternalError(std::setw(5), full, '/', padded).message(),
           "  abc/d");
  CHECK_EQ(talon::Status(talon::StatusCode::kInternal, full).message(), "abc");
  CHECK_EQ(talon::Status(talon::StatusCode::kInternal, padded).message(), "d");
  CHECK_EQ(talon::InternalError(Masked(), '/', ItemWithHelper()).message(),
           "[redacted]/item");
  CHECK_EQ(talon::Status(talon::StatusCode::kInternal, Masked()).message(),
           "[redacted]");
  CHECK_EQ(talon::InternalError(NullText()).message(), "(null)");
  CHECK_EQ(talon::InternalError(kExternalText).message(), "external");
  CHECK_EQ(talon::Status(talon::StatusCode::kInternal, 0).message(), "(null)");
  CHECK_EQ(talon::Status(talon::StatusCode::kInternal, nullptr).message(),
           "(null)");
}
const char kExternalText[] = "external";

template <typename T>
struct Secret {
  T value;
  int* conversions;
  int* insertions;
  operator const char*() const {
    ++*conversions;
    return value;
  }
};

template <typename T>
std::ostream& operator<<(std::ostream& stream, const Secret<T>& secret) {
  ++*secret.insertions;
  return stream << "[hidden]" << std::hex;
}

template <std::size_t N>
void CheckFieldBoundaries(int repetitions) {
  for (int round = 0; round < repetitions; ++round) {
    char field[N];
    for (std::size_t i = 0; i < N; ++i) {
      field[i] = static_cast<char>('A' + (i + round) % 26);
    }
    const std::string original(field, N);
    int conversions = 0;
    int insertions = 0;
    const Secret<const char*> secret = {"private", &conversions, &insertions};
    // Visit every possible first NUL and the unterminated case. Bytes after
    // the first NUL must be ignored only for the text field.
    for (std::size_t length = 0; length <= N; ++length) {
      if (length > 0) field[length - 1] = original[length - 1];
      if (length < N) field[length] = '\0';
      const std::string prefix = original.substr(0, length);
      const std::string binary(field, N);
      const auto& direct =
          talon::DataLossError(field, '/', binary, '/', -17).message();
      CHECK_EQ(direct, prefix + "/" + binary + "/-17");
      const auto& mixed =
          talon::DataLossError(std::setfill('.'), std::setw(4), field, '/',
                               secret, '/', 255, '/', field, '/', binary)
              .message();
      CHECK_EQ(mixed, std::string(length < 4 ? 4 - length : 0, '.') + prefix +
                          "/[hidden]/ff/" + prefix + "/" + binary);
      const talon::Status immutable(talon::StatusCode::kDataLoss, field);
      const auto& copy = std::move(immutable).message();
      CHECK_EQ(copy, prefix);
      CHECK_EQ(immutable.message(), prefix);
      CHECK_EQ(conversions, 0);
      CHECK_EQ(insertions, static_cast<int>(length + 1));
    }
  }
}

template <typename T>
void CheckIntegral(T value) {
  std::ostringstream reference;
  reference.imbue(std::locale::classic());
  // signed/unsigned char are documented as numbers, not ostream characters.
  if (std::is_signed<T>::value) {
    reference << "number=" << static_cast<long long>(value) << "/";
  } else {
    reference << "number=" << static_cast<unsigned long long>(value) << "/";
  }
  CHECK_EQ(talon::InternalError("number=", value, "/").message(),
           reference.str());
  CHECK_EQ(talon::InternalError(StreamMode(), "number=", value, "/").message(),
           reference.str());
}

template <typename T>
void CheckIntegralBoundaries() {
  CheckIntegral(std::numeric_limits<T>::min());
  CheckIntegral(std::numeric_limits<T>::max());
  CheckIntegral(static_cast<T>(0));
  CheckIntegral(static_cast<T>(1));
}

void TestDirectMessageEquivalence() {
  CheckIntegralBoundaries<signed char>();
  CheckIntegralBoundaries<unsigned char>();
  CheckIntegralBoundaries<short>();
  CheckIntegralBoundaries<unsigned short>();
  CheckIntegralBoundaries<int>();
  CheckIntegralBoundaries<unsigned int>();
  CheckIntegralBoundaries<long>();
  CheckIntegralBoundaries<unsigned long>();
  CheckIntegralBoundaries<long long>();
  CheckIntegralBoundaries<unsigned long long>();
  for (int value = -10000; value <= 10000; ++value) CheckIntegral(value);
  CHECK_EQ(talon::InternalError(HexFormat(), 255, '/', true).message(),
           "ff/true");
  char* mutable_null = nullptr;
  const char* const_null = nullptr;
  CHECK_EQ(talon::InternalError(StreamMode(), mutable_null, const_null, nullptr,
                                false, '\0', std::string("a\0b", 3))
               .message(),
           std::string("(null)(null)(null)0\0a\0b", 23));
  CHECK_EQ(talon::InternalError(std::string("a\0b", 3), '\0', -42).message(),
           std::string("a\0b\0-42", 7));
  const std::locale original = std::locale();
  std::locale::global(talon_test::MakeGroupedLocale(original));
  const std::string direct = talon::InternalError("n=", 1234567).message();
  const std::string fallback = talon::InternalError(Item{1234567}).message();
  std::locale::global(original);
  CHECK_EQ(direct, "n=1234567");
  CHECK_EQ(fallback, "item=1234567");
}

void TestCodes() {
  using talon::StatusCode;
  const char* names[] = {"OK",
                         "CANCELLED",
                         "UNKNOWN",
                         "INVALID_ARGUMENT",
                         "DEADLINE_EXCEEDED",
                         "NOT_FOUND",
                         "ALREADY_EXISTS",
                         "PERMISSION_DENIED",
                         "RESOURCE_EXHAUSTED",
                         "FAILED_PRECONDITION",
                         "ABORTED",
                         "OUT_OF_RANGE",
                         "UNIMPLEMENTED",
                         "INTERNAL",
                         "UNAVAILABLE",
                         "DATA_LOSS",
                         "UNAUTHENTICATED"};
  for (int i = 0; i != 17; ++i) {
    const talon::Status status(static_cast<StatusCode>(i), "detail");
    CHECK_EQ(static_cast<int>(status.code()), i);
    CHECK_EQ(status.ok(), i == 0);
    CHECK_EQ(status.message(), i == 0 ? "" : "detail");
    CHECK_EQ(std::string(talon::StatusCodeToString(status.code())), names[i]);
    CHECK_EQ(status.ToString(),
             i == 0 ? "OK" : std::string(names[i]) + ": detail");
  }
  const talon::Status factories[] = {talon::OkStatus(),
                                     talon::CancelledError(),
                                     talon::UnknownError(),
                                     talon::InvalidArgumentError(),
                                     talon::DeadlineExceededError(),
                                     talon::NotFoundError(),
                                     talon::AlreadyExistsError(),
                                     talon::PermissionDeniedError(),
                                     talon::ResourceExhaustedError(),
                                     talon::FailedPreconditionError(),
                                     talon::AbortedError(),
                                     talon::OutOfRangeError(),
                                     talon::UnimplementedError(),
                                     talon::InternalError(),
                                     talon::UnavailableError(),
                                     talon::DataLossError(),
                                     talon::UnauthenticatedError()};
  for (int i = 0; i != 17; ++i) {
    CHECK_EQ(static_cast<int>(factories[i].code()), i);
    CHECK_EQ(factories[i].message(), "");
    CHECK_EQ(factories[i].ToString(), names[i]);
  }
  for (int bad : {-1, 17, 999}) {
    const talon::Status status(static_cast<StatusCode>(bad), "unknown code");
    CHECK_EQ(status.code(), StatusCode::kUnknown);
    CHECK_EQ(status.message(), "unknown code");
    CHECK_EQ(
        std::string(talon::StatusCodeToString(static_cast<StatusCode>(bad))),
        "UNKNOWN");
  }
}

void TestOwnership() {
  static_assert(
      std::is_same<decltype(std::declval<const talon::Status&>().message()),
                   const std::string&>::value &&
          std::is_same<decltype(std::declval<talon::Status&&>().message()),
                       std::string>::value &&
          std::is_same<
              decltype(std::declval<const talon::Status&&>().message()),
              std::string>::value,
      "temporary statuses must return owned messages");
  const talon::Status immutable = talon::InternalError("copy");
  const auto& copy = std::move(immutable).message();
  CHECK_EQ(copy, "copy");
  CHECK_EQ(immutable.message(), "copy");
  talon::Status movable = talon::InternalError("take");
  const auto& taken = std::move(movable).message();
  CHECK_EQ(taken, "take");
  CHECK(movable.message().empty());
  CHECK_EQ(movable.code(), talon::StatusCode::kInternal);
  talon::Status success;
  CHECK(success.ok());
  CHECK_EQ(success, talon::OkStatus());
  std::string text(256, 'x');
  talon::Status original = talon::NotFoundError(text);
  text[0] = 'y';
  CHECK_EQ(original.message()[0], 'x');
  talon::Status copied(original);
  CHECK_EQ(copied, original);
  talon::Status moved(std::move(original));
  CHECK_EQ(moved, copied);
  CHECK_EQ(original.code(), talon::StatusCode::kNotFound);
  CHECK(original.message().empty());
  success = moved;
  CHECK_EQ(success, copied);
  success = std::move(moved);
  CHECK_EQ(success, copied);
  CHECK_EQ(moved.code(), talon::StatusCode::kNotFound);
  CHECK(moved.message().empty());
  talon::Status* alias = &success;
  success = *alias;
  success = std::move(*alias);
  CHECK_EQ(success, copied);
  talon::Status empty;
  swap(empty, success);
  CHECK(success.ok());
  CHECK(success.message().empty());
  CHECK_EQ(empty, copied);
  CHECK(empty != success);
  talon::Status moved_ok(std::move(success));
  CHECK(moved_ok.ok() && success.ok());
  CHECK(moved_ok.message().empty() && success.message().empty());
  std::ostringstream stream;
  stream << copied;
  CHECK_EQ(stream.str(), copied.ToString());
}

void TestMessages() {
  CHECK_EQ(talon::InvalidArgumentError("invalid size: ", 2, ", expected: ", 7)
               .message(),
           "invalid size: 2, expected: 7");
  const char* const_null = nullptr;
  char* mutable_null = nullptr;
  CHECK_EQ(talon::InternalError(const_null, '/', mutable_null, '/', nullptr)
               .message(),
           "(null)/(null)/(null)");
  CHECK_EQ(talon::Status(talon::StatusCode::kInternal, const_null).message(),
           "(null)");
  CHECK(talon::Status(talon::StatusCode::kOk, const_null).message().empty());
  CHECK_EQ(talon::InternalError("", std::string(), std::string("temporary"))
               .message(),
           "temporary");
  char buffer[] = "owned";
  const talon::Status owned = talon::InternalError(buffer);
  buffer[0] = 'X';
  CHECK_EQ(owned.message(), "owned");
  CHECK_EQ(talon::InternalError(std::string("a\0b", 3)).message(),
           std::string("a\0b", 3));
  CHECK_EQ(talon::InternalError(true, '/', false, '/', 'x', '/',
                                static_cast<signed char>(-8), '/',
                                static_cast<unsigned char>(250))
               .message(),
           "1/0/x/-8/250");
  CHECK_EQ(talon::InternalError(1.25, '/', 1.25F, '/', 1.25L).message(),
           "1.25/1.25/1.25");
  CHECK_EQ(talon::InternalError(std::numeric_limits<unsigned long long>::max())
               .message(),
           "18446744073709551615");
  CHECK_EQ(talon::InternalError(Item{42}).message(), "item=42");
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
  talon_test::CheckThrows<std::ios_base::failure>(
      [] { (void)talon::InternalError(BrokenFormat()); });
#else
  CHECK_EQ(talon::InternalError("discard", BrokenFormat()).message(),
           "(format error)");
#endif
#if TALON_STATUS_INTERNAL_LANGUAGE >= 201703L
  std::string source("view\0data", 9);
  const talon::Status view_status =
      talon::InternalError(std::string_view(source));
  source.clear();
  CHECK_EQ(view_status.message(), std::string("view\0data", 9));
  CHECK(talon::InternalError(std::string_view()).message().empty());
#endif
}
}  // namespace

int main(int argc, char** argv) {
  const bool stress = talon_test::StressRequested(argc, argv);
  TestCodes();
  TestOwnership();
  TestBoundedMessages();
  TestMessages();
  TestDirectMessageEquivalence();
  const int repetitions = stress ? 128 : 1;
  CheckFieldBoundaries<1>(repetitions);
  CheckFieldBoundaries<15>(repetitions);
  CheckFieldBoundaries<16>(repetitions);
  CheckFieldBoundaries<23>(repetitions);
  CheckFieldBoundaries<24>(repetitions);
  CheckFieldBoundaries<256>(repetitions);
  CheckFieldBoundaries<4096>(stress ? 16 : 1);
  return 0;
}
