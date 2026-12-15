// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "talon/status_macros.h"
#include "stress.h"
#include "test.h"

namespace {

talon::StatusOr<int> Read(const talon::StatusOr<int>& shared, int offset) {
  TALON_RETURN_IF_ERROR(shared);
  return *shared + offset;
}

}  // namespace

int main(int argc, char** argv) {
  const bool stress = talon_test::StressRequested(argc, argv);
  const int count = stress ? 32 : 8;
  const int iterations = stress ? 32768 : 1024;
  const talon::StatusOr<int> success(42);
  const talon::Status error =
      talon::DataLossError(std::string(2048, 'x'), '\0', "tail");
  const talon::StatusOr<int> failure(error);
  std::vector<const talon::Status*> observed(count);
  std::mutex mutex;
  std::condition_variable start;
  int ready = 0;
  std::vector<std::thread> workers(count);
  for (int i = 0; i < count; ++i) {
    workers[i] = std::thread([&, i] {
      {
        std::unique_lock<std::mutex> lock(mutex);
        if (++ready == count) start.notify_all();
        start.wait(lock, [&] { return ready == count; });
      }
      // No successful status() call before the barrier in this process.
      observed[i] = &success.status();
      CHECK(observed[i]->ok());
      CHECK(observed[i]->message().empty());
      talon::StatusOr<int> local;
      for (int n = 0; n < iterations; ++n) {
        local = Read(success, i + n);
        CHECK_EQ(*local, 42 + i + n);
        CHECK_EQ(&local.status(), observed[i]);
        local = Read(failure, i);
        CHECK_EQ(local.status(), error);
        CHECK_EQ(local.status().message().data()[2048], '\0');
      }
    });
  }
  for (auto& worker : workers) worker.join();
  for (const auto* status : observed) CHECK_EQ(status, &success.status());
  CHECK_EQ(*success, 42);
  CHECK_EQ(failure.status(), error);
}
