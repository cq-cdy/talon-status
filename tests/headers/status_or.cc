// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#include "talon/status_or.h"

// Constructing a value from a forward-declared input needs no definition.
struct Handle;
struct HandleView {
  HandleView(Handle&);
  HandleView& operator=(Handle&);
};
talon::StatusOr<HandleView> Wrap(Handle& handle) {
  talon::StatusOr<HandleView> result = handle;
  result = handle;
  return result;
}
