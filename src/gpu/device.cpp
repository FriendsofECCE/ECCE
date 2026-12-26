#include "device.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "driver.hpp"
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace eccegpu {
namespace {

const Driver& driver() {
  static const Driver d = [] {
    Driver f;
#ifdef _WIN32
    // From the system folder only: nobody's nvcuda.dll beside a structure file.
    HMODULE lib = LoadLibraryExA("nvcuda.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto find = [&](const char* s) { return reinterpret_cast<void*>(GetProcAddress(lib, s)); };
#else
    void* lib = dlopen("libcuda.so.1", RTLD_NOW | RTLD_LOCAL);
    const auto find = [&](const char* s) { return dlsym(lib, s); };
#endif
    if (!lib) {
      Error e("This computer has no driver for an NVIDIA graphics card.");
      e.absent = true;
      throw e;
    }
    void* p;
#define X(name, symbol, args) \
    if (!(p = find(symbol))) throw Error("The driver of the graphics card is too old: it has no " symbol ". Install a newer driver."); \
    std::memcpy(&f.name, &p, sizeof p);
    ECCE_CUDA_FUNCTIONS(X)
#undef X
    return f;
  }();
  return d;
}

class Card : public Device {
 public:
  explicit Card(const Module& m) : d_(driver()) {
    int count = 0;
    CUdevice dev = 0;
    if (d_.Init(0) || d_.DeviceGetCount(&count) || count < 1) {
      Error e("No NVIDIA graphics card is ready for computing.");
      e.absent = true;
      throw e;
    }
    char name[128] = "";
    size_t bytes = 0;
    check(d_.DeviceGet(&dev, 0), "be opened");
    check(d_.DeviceGetName(name, sizeof name - 1, dev), "tell its name");
    check(d_.DeviceTotalMem(&bytes, dev), "tell its memory");
    char size[32];
    std::snprintf(size, sizeof size, " (%.1f GB)", double(bytes) / (1 << 30));
    name_ = std::string(name) + size;
    check(d_.CtxCreate(&ctx_, kBlockingSync, dev), "be opened");
    try {
      char log[2048] = "";
      int option[2] = {kJitErrorLog, kJitErrorLogSize};
      void* value[2] = {log, reinterpret_cast<void*>(uintptr_t(sizeof log - 1))};
      CUmodule mod = nullptr;
      if (const CUresult r = d_.ModuleLoadDataEx(&mod, m.ptx, 2, option, value))
        throw Error("The driver does not accept the program for the graphics card: " + text(r) + (log[0] ? std::string("\n") + log : ""));
      for (const Kernel& k : m.kernels) {
        CUfunction f = nullptr;
        check(d_.ModuleGetFunction(&f, mod, k.name), "find a part of its program");
        kernels_.push_back(f);
        times_.push_back({k.name, 0.0});
      }
    } catch (...) { d_.CtxDestroy(ctx_); throw; }
  }
  ~Card() override {
    if (timed_) for (const auto& t : times_) std::fprintf(stderr, "%-16s %8.4f s\n", t.first.c_str(), t.second);
    d_.CtxDestroy(ctx_);
  }
  std::string name() const override { return name_; }
  bool isCard() const override { return true; }
  size_t freeMemory() const override {
    size_t f = 0, t = 0;
    here();
    check(d_.MemGetInfo(&f, &t), "tell its free memory");
    return f;
  }
  void* allocate(size_t bytes) override {
    CUdeviceptr p = 0;
    here();
    if (d_.MemAlloc(&p, std::max<size_t>(bytes, 4)))
      throw Error("The graphics card has not enough free memory: " + std::to_string(bytes >> 20) + " MB more are needed, " + std::to_string(freeMemory() >> 20) + " MB are free.");
    return reinterpret_cast<void*>(uintptr_t(p));
  }
  void release(void* p) noexcept override { d_.CtxSetCurrent(ctx_); d_.MemFree(at(p)); }
  void upload(void* to, const void* from, size_t n) override { if (n) { here(); check(d_.MemcpyHtoD(at(to), from, n), "take the data"); } }
  void* allocateHost(size_t n) override {
    void* p = nullptr;
    here();
    check(d_.MemAllocHost(&p, std::max<size_t>(n, 4)), "get memory for the transfer");
    return p;
  }
  void releaseHost(void* p) noexcept override { d_.CtxSetCurrent(ctx_); d_.MemFreeHost(p); }
  void send(void* to, const void* from, size_t n) override { if (n) { here(); check(d_.MemcpyHtoDAsync(at(to), from, n, nullptr), "take the data"); } }
  void download(void* to, const void* from, size_t n) override { if (n) { here(); check(d_.MemcpyDtoH(to, at(from), n), "give the results"); } }
  void zero(void* p, size_t n) override { if (n) { here(); check(d_.MemsetD32(at(p), 0, n / 4), "clear its memory"); } }
  void wait() override { here(); check(d_.CtxSynchronize(), "finish the calculation"); }

 protected:
  void run(int k, int blocks, int threads, const void* args) override {
    here();
    if (timed_) d_.CtxSynchronize();
    const auto t0 = std::chrono::steady_clock::now();
    for (int first = 0; first < blocks; first += maxBlocks) {
      void* parameters[2] = {const_cast<void*>(args), &first};
      check(d_.LaunchKernel(kernels_[size_t(k)], unsigned(std::min(maxBlocks, blocks - first)), 1, 1, unsigned(threads), 1, 1, 0, nullptr, parameters, nullptr), "start the calculation");
    }
    if (timed_) { d_.CtxSynchronize(); times_[size_t(k)].second += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
  }

 private:
  static CUdeviceptr at(const void* p) { return CUdeviceptr(reinterpret_cast<uintptr_t>(p)); }
  // A context belongs to a thread; the caller's may have changed.
  void here() const { check(d_.CtxSetCurrent(ctx_), "be used"); }
  std::string text(CUresult r) const {
    const char* s = nullptr;
    d_.GetErrorString(r, &s);
    return (s ? s : "unknown error") + std::string(" (") + std::to_string(r) + ")";
  }
  void check(CUresult r, const char* what) const { if (r) throw Error(std::string("The graphics card could not ") + what + ": " + text(r) + "."); }
  const Driver& d_;
  CUcontext ctx_ = nullptr;
  std::vector<CUfunction> kernels_;
  std::string name_;
  // ECCE_GPU_TIMES=1: the time of every kernel at the end, for developers.
  const bool timed_ = std::getenv("ECCE_GPU_TIMES") != nullptr;
  std::vector<std::pair<std::string, double>> times_;
};

class Host : public Device {
 public:
  explicit Host(const Module& m) : kernels_(m.kernels) {}
  std::string name() const override { return "the processor in place of a graphics card"; }
  bool isCard() const override { return false; }
  size_t freeMemory() const override { return size_t(2) << 30; }
  void* allocate(size_t n) override {
    if (memory_ && (used_ += n) > memory_) throw Error("The graphics card has not enough free memory.");
    return allocateHost(n);
  }
  void release(void* p) noexcept override { std::free(p); }
  void upload(void* to, const void* from, size_t n) override { if (n) std::memcpy(to, from, n); }
  void* allocateHost(size_t n) override { void* p = std::malloc(std::max<size_t>(n, 4)); if (!p) throw Error("Not enough memory."); return p; }
  void releaseHost(void* p) noexcept override { std::free(p); }
  void send(void* to, const void* from, size_t n) override { upload(to, from, n); }
  void download(void* to, const void* from, size_t n) override { if (n) std::memcpy(to, from, n); }
  void zero(void* p, size_t n) override { if (n) std::memset(p, 0, n); }
  void wait() override {}

 protected:
  void run(int k, int blocks, int threads, const void* args) override {
    if (fails_ && ++launches_ >= fails_) throw Error("The graphics card could not start the calculation: simulated failure.");
    const auto f = kernels_[size_t(k)].host;
#pragma omp parallel for schedule(static)
    for (int b = 0; b < blocks; ++b) f(args, b, threads);
  }
  std::vector<Kernel> kernels_;
  // For tests of what follows a failure of the card: the launch that fails,
  // and the bytes that can be asked for in all.
  static size_t number(const char* name) { const char* v = std::getenv(name); return v ? size_t(std::strtoull(v, nullptr, 10)) : 0; }
  const size_t fails_ = number("ECCE_GPU_HOST_FAILS"), memory_ = number("ECCE_GPU_HOST_MEMORY");
  size_t launches_ = 0, used_ = 0;
};

}  // namespace

std::unique_ptr<Device> Device::card(const Module& m) { return std::make_unique<Card>(m); }
std::unique_ptr<Device> Device::host(const Module& m) { return std::make_unique<Host>(m); }

}  // namespace eccegpu
