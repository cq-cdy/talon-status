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
// Follow the consuming translation unit. Never turn exceptions on for it.
#if defined(_MSC_VER) && defined(_HAS_EXCEPTIONS) && !_HAS_EXCEPTIONS
#define TALON_STATUS_INTERNAL_HAS_EXCEPTIONS 0
#elif defined(__cpp_exceptions) || defined(__EXCEPTIONS) || defined(_CPPUNWIND)
#define TALON_STATUS_INTERNAL_HAS_EXCEPTIONS 1
#else
#define TALON_STATUS_INTERNAL_HAS_EXCEPTIONS 0
#endif

#endif  // TALON_CONFIG_H_
