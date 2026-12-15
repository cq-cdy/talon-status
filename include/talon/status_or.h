// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#ifndef TALON_STATUS_OR_H_
#define TALON_STATUS_OR_H_

#include <cstdlib>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include "talon/config.h"
#include "talon/internal/special_members.h"
#include "talon/internal/status_or_storage.h"
#include "talon/status.h"

namespace talon {

struct in_place_t {
  explicit constexpr in_place_t() {}
};
constexpr in_place_t in_place{};

class BadStatusOrAccess : public std::logic_error {
 public:
  explicit BadStatusOrAccess(const Status& status)
      : std::logic_error(status.ToString()), status_(status) {}
  const Status& status() const noexcept { return status_; }

 private:
  Status status_;
};

namespace internal {

template <typename SourceStatus>
class ErrorReturn;

template <typename T>
struct IsReservedValue : std::false_type {};
template <>
struct IsReservedValue<Status> : std::true_type {};
template <>
struct IsReservedValue<in_place_t> : std::true_type {};
#if TALON_STATUS_INTERNAL_LANGUAGE >= 201703L
template <>
struct IsReservedValue<std::in_place_t> : std::true_type {};
#endif

// Nested results require in_place. Match the macro proxy directly so that
// checking a value source does not require a complete definition of U.
template <typename T>
struct IsReservedSource : IsReservedValue<T> {};
template <typename T>
struct IsReservedSource<StatusOr<T>> : std::true_type {};
template <typename S>
struct IsReservedSource<ErrorReturn<S>> : std::true_type {};

template <typename T>
struct IsSupportedValue
    : std::integral_constant<
          bool, std::is_object<T>::value && !std::is_array<T>::value &&
                    !std::is_const<T>::value && !std::is_volatile<T>::value &&
                    !IsReservedValue<T>::value &&
                    std::is_nothrow_destructible<T>::value> {};

// Keep traits lazy so a greedy converting constructor cannot recursively
// instantiate itself while overload resolution examines a reserved source.
template <typename T, typename U,
          bool = !IsReservedSource<typename std::decay<U>::type>::value>
struct IsValueSource : std::false_type {};
template <typename T, typename U>
struct IsValueSource<T, U, true> : std::is_constructible<T, U> {};

template <typename T, typename U, bool = IsValueSource<T, U>::value>
struct IsImplicitValueSource : std::false_type {};
template <typename T, typename U>
struct IsImplicitValueSource<T, U, true> : std::is_convertible<U, T> {};

template <typename T, typename U, bool = IsValueSource<T, U>::value>
struct IsExplicitValueSource : std::false_type {};
template <typename T, typename U>
struct IsExplicitValueSource<T, U, true>
    : std::integral_constant<bool, !std::is_convertible<U, T>::value> {};

template <typename T, typename U, bool = IsValueSource<T, U>::value>
struct IsNothrowValueSource : std::false_type {};
template <typename T, typename U>
struct IsNothrowValueSource<T, U, true> : std::is_nothrow_constructible<T, U> {
};

template <typename T, typename U, bool = IsValueSource<T, U>::value>
struct IsAssignableValueSource : std::false_type {};
template <typename T, typename U>
struct IsAssignableValueSource<T, U, true> : std::is_assignable<T&, U> {};

template <typename S>
S&& CheckError(S&& status) {
  if (status.ok()) {
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
    throw std::invalid_argument("StatusOr error must not be OK");
#else
    std::abort();
#endif
  }
  return std::forward<S>(status);
}

inline const Status& SharedOkStatus() noexcept {
  // Trivial static storage is never registered for destruction. Keeping the
  // placement-new pointer also avoids a dependency on std::launder in C++11.
  // This allocation-free OK object remains usable from global destructors.
  alignas(Status) static unsigned char storage[sizeof(Status)];
  static const Status* const status =
      ::new (static_cast<void*>(storage)) Status();
  return *status;
}

}  // namespace internal

template <typename T>
class StatusOr
    : private internal::CopyConstructible<std::is_copy_constructible<T>::value>,
      private internal::MoveConstructible<std::is_move_constructible<T>::value>,
      private internal::CopyAssignable<std::is_copy_constructible<T>::value &&
                                       std::is_copy_assignable<T>::value>,
      private internal::MoveAssignable<std::is_move_constructible<T>::value &&
                                       std::is_move_assignable<T>::value> {
  static_assert(
      internal::IsSupportedValue<T>::value,
      "StatusOr requires a complete non-cv object value with noexcept "
      "destructor; void, references, arrays, Status and tags are unsupported");

 public:
  typedef T value_type;
  typedef Status error_type;

  explicit StatusOr() : StatusOr(UnknownError()) {}
  StatusOr(const StatusOr&) = default;
  StatusOr(StatusOr&&) = default;
  StatusOr& operator=(const StatusOr&) = default;
  StatusOr& operator=(StatusOr&&) = default;

  template <typename S,
            typename std::enable_if<
                std::is_same<typename std::decay<S>::type, Status>::value &&
                    std::is_constructible<Status, S&&>::value,
                int>::type = 0>
  StatusOr(S&& status)  // Intentional implicit error conversion.
      : data_(internal::ErrorTag(),
              internal::CheckError(std::forward<S>(status))) {}

  template <typename... Args,
            typename std::enable_if<std::is_constructible<T, Args&&...>::value,
                                    int>::type = 0>
  explicit StatusOr(in_place_t, Args&&... args) noexcept(
      std::is_nothrow_constructible<T, Args&&...>::value)
      : data_(internal::ValueTag(), std::forward<Args>(args)...) {}

  template <typename U, typename std::enable_if<
                            internal::IsImplicitValueSource<T, U&&>::value,
                            int>::type = 0>
  StatusOr(U&& value)  // Follows the implicitness of U -> T.
      noexcept(internal::IsNothrowValueSource<T, U&&>::value)
      : StatusOr(in_place, std::forward<U>(value)) {}

  template <typename U,
            typename std::enable_if<
                internal::IsExplicitValueSource<T, U&&>::value, int>::type = 0>
  explicit StatusOr(U&& value) noexcept(
      internal::IsNothrowValueSource<T, U&&>::value)
      : StatusOr(in_place, std::forward<U>(value)) {}

  template <typename S>
  typename std::enable_if<
      std::is_same<typename std::decay<S>::type, Status>::value &&
          std::is_constructible<Status, S&&>::value,
      StatusOr&>::type
  operator=(S&& status) {
    data_.AssignError(internal::CheckError(std::forward<S>(status)));
    return *this;
  }

  template <typename U>
  typename std::enable_if<internal::IsAssignableValueSource<T, U&&>::value,
                          StatusOr&>::type
  operator=(U&& value) {
    data_.AssignValue(std::forward<U>(value));
    return *this;
  }

  bool ok() const noexcept { return data_.has_value(); }
  const Status& status() const& noexcept {
    return ok() ? internal::SharedOkStatus() : data_.error();
  }
  Status status() && noexcept {
    return ok() ? OkStatus() : std::move(data_).error();
  }
  Status status() const&& { return status(); }

  T& value() & {
    CheckValue();
    return *data_;
  }
  const T& value() const& {
    CheckValue();
    return *data_;
  }
  T&& value() && {
    CheckValue();
    return *std::move(data_);
  }
  const T&& value() const&& {
    CheckValue();
    return *std::move(data_);
  }
  T& operator*() & { return value(); }
  const T& operator*() const& { return value(); }
  T&& operator*() && { return std::move(*this).value(); }
  const T&& operator*() const&& { return std::move(*this).value(); }
  T* operator->() {
    CheckValue();
    return data_.ptr();
  }
  const T* operator->() const {
    CheckValue();
    return data_.ptr();
  }

 private:
  void CheckValue() const {
    if (ok()) return;
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
    throw BadStatusOrAccess(data_.error());
#else
    // There is no live T to return. This must also hold under NDEBUG.
    std::abort();
#endif
  }

  // Leave the primary diagnostic for an invalid T to the public assertion.
  typedef typename std::conditional<internal::IsSupportedValue<T>::value, T,
                                    int>::type StoredValue;
  internal::StatusOrStorage<StoredValue> data_;
};

}  // namespace talon

#endif  // TALON_STATUS_OR_H_
