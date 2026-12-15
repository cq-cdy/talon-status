// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#include "talon/status_fwd.h"

struct Record;
talon::Status Validate(const Record&);
talon::StatusOr<Record> Lookup(talon::StatusCode);
