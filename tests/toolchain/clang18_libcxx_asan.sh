#!/usr/bin/env bash
# Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
# Optional Linux/ELF test launcher for libc++abi 18 builds that bind delete
# locally. Relink the matching PIC objects in a private directory. Never
# install the result or change how a consumer links Talon.
set -euo pipefail

if (( $# == 0 )); then
  echo "Usage: CXX=clang++-18 $0 <test command> [arguments...]" >&2
  exit 2
fi

cxx=${CXX:-clang++-18}
if ! "$cxx" --version | grep -E 'clang version 18\.' >/dev/null; then
  echo "This diagnostic launcher requires Clang 18." >&2
  exit 2
fi

archive=$("$cxx" -stdlib=libc++ -print-file-name=libc++abi.a)
libdir=$(dirname "$archive")
if [[ ! -f "$archive" || ! -f "$libdir/libc++abi.so.1" ||
      ! -f "$libdir/libc++.so.1" || ! -f "$libdir/libunwind.so" ]]; then
  echo "Missing matching LLVM 18 libc++, libc++abi or libunwind development files." >&2
  exit 2
fi

runtime=$(mktemp -d)
trap 'rm -rf -- "$runtime"' EXIT

# Keep the normal local bindings except for replaceable allocation functions.
# ASan must intercept both sides of an exception message's lifetime.
"$cxx" -fuse-ld=bfd -shared -nostdlib++ -Wl,-z,defs,-soname,libc++abi.so.1 \
  -Wl,--as-needed,-Bsymbolic-functions,--dynamic-list-cpp-new \
  -Wl,--whole-archive "$archive" -Wl,--no-whole-archive \
  -L"$libdir" -lunwind -ldl -pthread -o "$runtime/libc++abi.so.1"

nm -D --defined-only "$libdir/libc++abi.so.1" | awk '{print $3}' | sort > "$runtime/old"
nm -D --defined-only "$runtime/libc++abi.so.1" | awk '{print $3}' | sort > "$runtime/new"
diff -u "$runtime/old" "$runtime/new"
LD_LIBRARY_PATH="$runtime:$libdir${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" "$@"
