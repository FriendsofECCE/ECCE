#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>
#include <utility>

#include "util/BackgroundWork.H"

static std::atomic<int> gRunning(0);

void BackgroundWork::start(std::function<void()> work)
{
  //  Test hook: work that is slow enough to close its panel meanwhile.
  static const char *slow = getenv("ECCE_TEST_BACKGROUND_MS");
  const int ms = slow ? atoi(slow) : 0;
  ++gRunning;
  try {
    std::thread([w = std::move(work), ms]() mutable {
      if (ms > 0) std::this_thread::sleep_for(std::chrono::milliseconds(ms));
      try { w(); } catch (...) {}
      //  What it owns goes first: it may be the last holder of the result.
      w = nullptr;
      --gRunning;
    }).detach();
  } catch (...) {
    --gRunning;
    throw;
  }
}

int BackgroundWork::running() { return gRunning; }

bool BackgroundWork::finish(int milliseconds)
{
  const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
  while (gRunning > 0) {
    if (std::chrono::steady_clock::now() >= end) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return true;
}
