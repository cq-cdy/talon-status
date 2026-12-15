// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#include <cstdint>
#include <cstdio>
#include <memory>

struct alignas(128) NativeAligned {
  explicit NativeAligned(int number) : value(number) {}
  int value;
};

int main() {
  NativeAligned object(13);
  const NativeAligned* address = std::addressof(object);
  const std::uintptr_t remainder =
      reinterpret_cast<std::uintptr_t>(address) % alignof(NativeAligned);
  std::fprintf(stderr, "address=%p alignment=%zu remainder=%zu value=%d\n",
               static_cast<const void*>(address), alignof(NativeAligned),
               static_cast<std::size_t>(remainder), address->value);
  return remainder == 0 && address->value == 13 ? 0 : 1;
}
