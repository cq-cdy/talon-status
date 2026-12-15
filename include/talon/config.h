// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#ifndef TALON_CONFIG_H_
#define TALON_CONFIG_H_

#if defined(_MSVC_LANG)
#define TALON_STATUS_INTERNAL_LANGUAGE _MSVC_LANG
#else
#define TALON_STATUS_INTERNAL_LANGUAGE __cplusplus
#endif
#if TALON_STATUS_INTERNAL_LANGUAGE < 201103L
#error "talon-status requires C++11 or later"
#endif
#if !defined(__cpp_exceptions) && !defined(__EXCEPTIONS) && !defined(_CPPUNWIND)
#error "talon-status requires C++ exceptions enabled"
#endif

#endif  // TALON_CONFIG_H_
