// Copyright (c) FIRST and other WPILib contributors.
// Open Source Software; you can modify and/or share it under the terms of
// the WPILib BSD license file in the root directory of this project.

#include "wpi/system/Notifier.hpp"

#include <atomic>
#include <chrono>
#include <memory>
#include <semaphore>
#include <utility>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "wpi/simulation/SimHooks.hpp"

using namespace wpi;

namespace {

class NotifierTest {
 public:
  NotifierTest() {
    sim::PauseTiming();
    sim::RestartTiming();
  }

  ~NotifierTest() { sim::ResumeTiming(); }
};

}  // namespace

TEST_CASE_METHOD(NotifierTest, "NotifierTest StartPeriodicAndStop",
                 "[wpilibc]") {
  std::atomic<uint32_t> counter{0};

  Notifier notifier{[&] { ++counter; }};
  notifier.StartPeriodic(1_s);

  sim::StepTiming(10.5_s);

  notifier.Stop();
  CHECK(10u == counter);

  sim::StepTiming(3_s);

  CHECK(10u == counter);
}

TEST_CASE_METHOD(NotifierTest, "NotifierTest StartSingle", "[wpilibc]") {
  std::atomic<uint32_t> counter{0};

  Notifier notifier{[&] { ++counter; }};
  notifier.StartSingle(1_s);

  sim::StepTiming(10.5_s);

  CHECK(1u == counter);
}

TEST_CASE_METHOD(NotifierTest, "NotifierTest MutableCallbackState",
                 "[wpilibc]") {
  std::atomic<int> observed{0};
  Notifier notifier{[count = 0, &observed]() mutable { observed = ++count; }};
  notifier.StartPeriodic(1_s);
  sim::StepTiming(3_s);
  CHECK(observed == 3);

  notifier.SetCallback(nullptr);
  sim::StepTiming(1_s);
  CHECK(observed == 3);
}

TEST_CASE_METHOD(NotifierTest, "NotifierTest SetCallbackDuringCallback",
                 "[wpilibc]") {
  std::binary_semaphore started{0};
  std::binary_semaphore resume{0};
  std::atomic<int> calls{0};
  auto state = std::make_shared<int>(0);
  std::weak_ptr<int> lifetime = state;
  Notifier notifier{[state = std::move(state), &started, &resume] {
    auto* gate = &resume;
    started.release();
    gate->acquire();
  }};
  notifier.StartPeriodic(1_s);
  sim::StepTimingAsync(1_s);
  started.acquire();

  // The running callback should share the registered callable and its captures.
  auto owners = lifetime.use_count();
  notifier.SetCallback([&] { ++calls; });
  bool aliveDuringCallback = !lifetime.expired();
  resume.release();

  sim::StepTiming(1_s);
  CHECK(owners == 1);
  CHECK(aliveDuringCallback);
  CHECK(lifetime.expired());
  CHECK(calls == 1);
}

TEST_CASE_METHOD(NotifierTest, "NotifierTest SetCallbackAllowsReentry",
                 "[wpilibc]") {
  std::atomic<bool> called{false};
  Notifier notifier{[] {}};
  struct CallbackState {
    Notifier& notifier;
    std::atomic<bool>& called;
    ~CallbackState() {
      notifier.SetCallback([&called = called] { called = true; });
    }
  };
  notifier.SetCallback(
      [state = std::make_shared<CallbackState>(notifier, called)] {});
  notifier.SetCallback([] {});
  notifier.StartSingle(1_s);
  sim::StepTiming(1_s);
  CHECK(called);
}

TEST_CASE_METHOD(NotifierTest, "NotifierTest StepTimingDoesNotWaitOnIdle",
                 "[wpilibc]") {
  std::atomic<uint32_t> counter{0};

  Notifier notifier{[&] { ++counter; }};
  notifier.StartPeriodic(1_ms);

  auto start = std::chrono::steady_clock::now();
  for (int i = 0; i < 1000; ++i) {
    sim::StepTiming(1_ms);
  }
  auto elapsed = std::chrono::steady_clock::now() - start;

  notifier.Stop();
  CHECK(1000u == counter);

  // Each step ends with every notifier idle, so none should wait on the wall
  // clock; waiting out a 1 ms timeout in each made these steps take over 1 s.
  CHECK(elapsed < std::chrono::milliseconds{250});
}
