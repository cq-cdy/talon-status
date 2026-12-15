// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#include "talon/status_macros.h"

#if defined(ASSIGN_OR_RETURN) || defined(RETURN_IF_ERROR) || \
    defined(CONTINUE_IF_ERROR)
#error "Short macros must be opt-in"
#endif
