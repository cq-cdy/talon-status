// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#include <string>
#include <utility>

#include "talon/status_macros.h"
#include "stress.h"
#include "test.h"

namespace {

struct MoveFailure {};
struct Trace {
  int moves = 0;
  int throw_on = 0;
  int releases = 0;
  int completed = 0;
};

// Each token owns exactly one release until a move commits. A bytewise
// relocation would also invalidate the self pointer.
class Token {
 public:
  explicit Token(Trace& trace) : trace_(&trace) {}
  Token(const Token&) = delete;
  Token& operator=(const Token&) = delete;
  Token(Token&& other) : trace_(other.Transfer()) {}
  Token& operator=(Token&& other) {
    CHECK(trace_ == nullptr);
    trace_ = other.Transfer();
    return *this;
  }
  ~Token() {
    CHECK(self_ == this);
    if (trace_) ++trace_->releases;
  }

  void Complete(int index) {
    CHECK(self_ == this && trace_ != nullptr);
    CHECK_EQ(trace_->completed, index);
    ++trace_->completed;
  }

 private:
  Trace* Transfer() {
    CHECK(self_ == this && trace_ != nullptr);
    ++trace_->moves;
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
    if (trace_->moves == trace_->throw_on) throw MoveFailure();
#endif
    Trace* owner = trace_;
    trace_ = nullptr;
    return owner;
  }

  Token* const self_ = this;
  Trace* trace_;
};

using Result = talon::StatusOr<Token>;

Result Step(Result input, int index, const talon::Status& gate) {
  TALON_ASSIGN_OR_RETURN(Token token, std::move(input));
  TALON_RETURN_IF_ERROR(gate);
  token.Complete(index);
  return token;
}

// Feed each result into the next step, even after the first failure. A later
// error must never replace it or cause another value operation.
void Run(Trace& trace, int steps, int fail_at, const std::string& message) {
  const auto ok = talon::OkStatus();
  const auto fault = talon::DataLossError(message);
  const auto later = talon::AbortedError("unreachable");
  Result state(talon::in_place, trace);
  for (int i = 0; i < steps; ++i) {
    const auto& gate = i < fail_at ? ok : (i == fail_at ? fault : later);
    state = Step(std::move(state), i, gate);
    CHECK_EQ(state.ok(), i < fail_at);
    CHECK_EQ(trace.releases, i < fail_at ? 0 : 1);
    TALON_CONTINUE_IF_ERROR(state);
    CHECK_EQ(trace.completed, i + 1);
  }
  CHECK_EQ(trace.completed, fail_at);
  CHECK_EQ(state.status(), fail_at == steps ? ok : fault);
}

void CheckMoveFailures() {
  Trace baseline;
  Run(baseline, 31, 31, "");
  CHECK_EQ(baseline.releases, 1);
  CHECK(baseline.moves >= 31);
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
  // Calibrate for the actual language mode and copy elision policy.
  for (int move = 1; move <= baseline.moves; ++move) {
    Trace trace;
    trace.throw_on = move;
    talon_test::CheckThrows<MoveFailure>([&] { Run(trace, 31, 31, ""); });
    CHECK_EQ(trace.moves, move);
    CHECK_EQ(trace.releases, 1);
  }
#endif
}

void CheckPath(int steps, int fail_at, int bytes) {
  Trace trace;
  std::string message(bytes, 'x');
  if (bytes > 0) message[bytes / 2] = '\0';
  Run(trace, steps, fail_at, message);
  CHECK_EQ(trace.releases, 1);
}

}  // namespace

int main(int argc, char** argv) {
  const bool stress = talon_test::StressRequested(argc, argv);
  CheckMoveFailures();
  for (int length : {0, 1, 14, 15, 16, 22, 23, 24, 255, 256, 4096}) {
    for (int failure = 0; failure <= 31; ++failure) {
      CheckPath(31, failure, length);
    }
  }
  if (stress) {
    const int steps = 1 << 20;
    for (int failure : {0, 1, steps / 2, steps - 1, steps}) {
      CheckPath(steps, failure, 1 << 20);
    }
  }
}
