// Wall time per part of a run, printed to stderr at exit when ECCE_QM_TIMING
// is set: which part dominates decides what is worth making faster.
#pragma once
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>

namespace qm {

class Timing {
 public:
  static Timing& get() { static Timing t; return t; }
  bool on() const { return on_; }
  void add(const char* name, double s) {
    std::lock_guard<std::mutex> lk(mu_);
    auto& e = t_[name];
    e.first += s;
    ++e.second;
  }

 private:
  Timing() : on_(std::getenv("ECCE_QM_TIMING") != nullptr) {}
  ~Timing() {
    if (!on_) return;
    for (const auto& kv : t_)
      std::fprintf(stderr, "timing %-28s %10.3f s %8ld calls\n", kv.first.c_str(), kv.second.first, kv.second.second);
  }
  bool on_;
  std::mutex mu_;
  std::map<std::string, std::pair<double, long>> t_;
};

// Times from here to the end of the scope.  Scopes may nest; each name
// carries its full time.
class Timed {
 public:
  explicit Timed(const char* name) : name_(name) { if (Timing::get().on()) t0_ = std::chrono::steady_clock::now(); }
  ~Timed() {
    if (Timing::get().on())
      Timing::get().add(name_, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0_).count());
  }
  Timed(const Timed&) = delete;

 private:
  const char* name_;
  std::chrono::steady_clock::time_point t0_;
};

}  // namespace qm
