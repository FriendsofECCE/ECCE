#ifndef PARALLELFOR_H
#define PARALLELFOR_H

#include <algorithm>
#include <atomic>
#include <exception>
#include <functional>
#include <mutex>
#include <system_error>
#include <thread>
#include <vector>

//  f(0..n-1), shared among the processors.  Every index writes to places of
//  its own, so the answer does not depend on the number of threads.
inline void parallel(int n, const std::function<void(int)>& f)
{
  std::atomic<int> next(0);
  std::mutex lock;
  std::exception_ptr failed;
  auto work = [&]() {
    try {
      for (int i; (i = next++) < n;) f(i);
    } catch (...) {
      std::lock_guard<std::mutex> hold(lock);
      failed = std::current_exception();
      next = n;
    }
  };
  const int most = std::min<int>(n, std::max(1u, std::thread::hardware_concurrency()));
  std::vector<std::thread> threads;
  for (int i = 1; i < most; i++) {
    try {
      threads.push_back(std::thread(work));
    } catch (const std::system_error&) {
      break;                    // no more threads to be had: the others do it
    }
  }
  work();
  for (std::thread& t : threads) t.join();
  if (failed) std::rethrow_exception(failed);
}

#endif
