// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#include "api.h"
#include "talon/status_or.h"

#if defined(TALON_RETURN_IF_ERROR) || defined(RETURN_IF_ERROR)
#error "The result type must not opt into propagation macros"
#endif

talon::StatusOr<int> ConsumerValue() { return 42; }
