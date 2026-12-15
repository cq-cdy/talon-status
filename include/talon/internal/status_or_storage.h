// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#ifndef TALON_INTERNAL_STATUS_OR_STORAGE_H_
#define TALON_INTERNAL_STATUS_OR_STORAGE_H_

#include <new>
#include <type_traits>
#include <utility>

#include "talon/status.h"

namespace talon {
namespace internal {

struct ValueTag {};
struct ErrorTag {};

// At rest, a non-null object_ points to the live T. Otherwise status_ lives.
// StatusOr gates special members before their bodies can be instantiated.
template <typename T>
class StatusOrStorage {
 public:
  template <typename... Args>
  explicit StatusOrStorage(ValueTag, Args&&... args) noexcept(
      std::is_nothrow_constructible<T, Args&&...>::value)
      : empty_{}, object_(nullptr) {
    object_ = Construct(std::forward<Args>(args)...);
  }
  template <typename S>
  explicit StatusOrStorage(ErrorTag, S&& status) noexcept(
      std::is_nothrow_constructible<Status, S&&>::value)
      : status_(std::forward<S>(status)), object_(nullptr) {}

  StatusOrStorage(const StatusOrStorage& other) : empty_{}, object_(nullptr) {
    if (other.has_value()) {
      object_ = Construct(*other);
    } else {
      ::new (static_cast<void*>(&status_)) Status(other.status_);
    }
  }
  StatusOrStorage(StatusOrStorage&& other) noexcept(
      std::is_nothrow_move_constructible<T>::value)
      : empty_{}, object_(nullptr) {
    if (other.has_value()) {
      object_ = Construct(*std::move(other));
    } else {
      ::new (static_cast<void*>(&status_)) Status(std::move(other.status_));
    }
  }
  StatusOrStorage& operator=(const StatusOrStorage& other) {
    if (&object_ != &other.object_) {
      if (other.has_value()) {
        AssignValue(*other);
      } else {
        AssignError(other.status_);
      }
    }
    return *this;
  }
  StatusOrStorage& operator=(StatusOrStorage&& other) noexcept(
      std::is_nothrow_move_constructible<T>::value&&
          std::is_nothrow_move_assignable<T>::value) {
    if (&object_ != &other.object_) {
      if (other.has_value()) {
        AssignValue(*std::move(other));
      } else {
        AssignError(std::move(other.status_));
      }
    }
    return *this;
  }
  ~StatusOrStorage() {
    if (has_value()) {
      object_->~T();
    } else {
      status_.~Status();
    }
  }

  bool has_value() const noexcept { return object_ != nullptr; }
  const Status& error() const& noexcept { return status_; }
  Status&& error() && noexcept { return std::move(status_); }
  const T* ptr() const noexcept { return object_; }
  T* ptr() noexcept { return object_; }
  const T& operator*() const& noexcept { return *object_; }
  T& operator*() & noexcept { return *object_; }
  const T&& operator*() const&& noexcept { return std::move(*object_); }
  T&& operator*() && noexcept { return std::move(*object_); }

  template <typename U>
  void AssignValue(U&& value) {
    if (has_value()) {
      *object_ = std::forward<U>(value);
    } else {
      // The input may alias the error. Keep it alive through construction,
      // then publish the new discriminator only after retiring the error.
      T* const next = Construct(std::forward<U>(value));
      status_.~Status();
      object_ = next;
    }
  }
  void AssignError(Status error) noexcept {
    // Preparing the by-value argument happens before any modification here.
    if (has_value()) {
      object_->~T();
      object_ = nullptr;
      ::new (static_cast<void*>(&status_)) Status(std::move(error));
    } else {
      status_ = std::move(error);
    }
  }

 private:
  template <typename... Args>
  T* Construct(Args&&... args) {
    return ::new (static_cast<void*>(value_)) T(std::forward<Args>(args)...);
  }

  // Keep the error alive until construction commits. The input may refer to
  // its message, and a throwing constructor must leave that message intact.
  union {
    // GCC 11 (-Og) and GCC 12 (ASan) can diagnose reads of the inactive
    // error member after inlining. Start with defined bytes without creating
    // a Status on success. Only object_ determines which object is live.
    unsigned char empty_[sizeof(Status)];
    Status status_;
  };
  // Use the fresh placement-new pointer even for const/reference subobjects.
  T* object_;
  alignas(T) unsigned char value_[sizeof(T)];
};

}  // namespace internal
}  // namespace talon

#endif  // TALON_INTERNAL_STATUS_OR_STORAGE_H_
