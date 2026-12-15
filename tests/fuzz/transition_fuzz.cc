// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ios>
#include <stdexcept>
#include <string>
#include <utility>

#include "../test.h"
#include "talon/status_macros.h"

namespace {
using Result = talon::StatusOr<std::string>;

// A zero code models a value. Keep the bytes separate from Talon's storage.
struct Model {
  int code = 2;
  std::string bytes;
};

Result Propagate(const Result& input) {
  TALON_RETURN_IF_ERROR(input);
  TALON_ASSIGN_OR_RETURN(std::string value, input);
  return value;
}

void CheckState(const Result& result, const Model& model) {
  CHECK_EQ(result.ok(), model.code == 0);
  CHECK_EQ(static_cast<int>(result.status().code()), model.code);
  if (model.code == 0) {
    CHECK_EQ(*result, model.bytes);
    CHECK(result.status().message().empty());
  } else {
    CHECK_EQ(result.status().message(), model.bytes);
  }
}
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size) {
  // Interpret the same input as a fixed-width text field. Check both message
  // paths against a bounded scan, including fields with no terminator.
  char field[32];
  if (size >= sizeof(field)) {
    std::memcpy(field, data, sizeof(field));
    std::size_t length = 0;
    while (length < sizeof(field) && field[length] != '\0') ++length;
    const std::string expected(field, length);
    const auto& text = Result(talon::DataLossError(field)).status().message();
    CHECK_EQ(text, expected);
    CHECK_EQ(talon::DataLossError(std::hex, field).message(), expected);
  }

  Result results[4];
  Model models[4];
  while (size != 0) {
    const unsigned op = *data++;
    --size;
    const unsigned dst = op & 3U;
    const unsigned src = (op >> 2) & 3U;
    Result& out = results[dst];
    Model& model = models[dst];
    switch (op >> 4) {
      case 0:
      case 1: {
        if (size == 0) return 0;
        const std::size_t n = *data++;
        if (--size < n) return 0;
        model.bytes.assign(reinterpret_cast<const char*>(data), n);
        data += n;
        size -= n;
        if (op < 16) {
          out = model.bytes;
          model.code = 0;
        } else {
          model.code = 1 + (op & 15);
          out = talon::Status(static_cast<talon::StatusCode>(model.code),
                              model.bytes);
        }
        break;
      }
      case 2:
        out = results[src];
        model = models[src];
        break;
      case 3:
        out = std::move(results[src]);
        if (src != dst) {
          model = models[src];
          // Moved-from value bytes are unspecified. Restore a known value.
          if (models[src].code == 0) results[src] = std::string();
          models[src].bytes.clear();
        }
        break;
      case 4:
        if (dst != src) {
          std::swap(out, results[src]);
          std::swap(model, models[src]);
        }
        break;
      case 5:
        out = out.status().message();
        if (model.code == 0) model.bytes.clear();
        model.code = 0;
        break;
      case 6:
        if (model.code == 0) {
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
          talon_test::CheckThrows<std::invalid_argument>(
              [&] { out = out.status(); });
#else
          CHECK(out.status().ok());
#endif
        } else {
          out = out.status();
        }
        break;
      case 7:
        if (model.code != 0) {
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
          talon_test::CheckThrows<talon::BadStatusOrAccess>(
              [&] { (void)out.value(); });
#else
          CHECK(!out.ok());
#endif
        }
        break;
      case 8:
        out = Result(results[src]);
        model = models[src];
        break;
      case 9:
        CHECK_EQ(std::move(out).status().message(),
                 model.code == 0 ? std::string() : model.bytes);
        if (model.code != 0) model.bytes.clear();
        break;
      default:
        out = Propagate(results[src]);
        model = models[src];
    }
    for (unsigned i = 0; i != 4; ++i) CheckState(results[i], models[i]);
  }
  return 0;
}
