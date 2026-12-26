// A graphics card of NVIDIA for computing, or the processor playing one.
// Nothing of NVIDIA's is needed to build or to ship: the library of the
// graphics driver is opened at run time.  docs/ml/gpu.md.
#pragma once
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace eccegpu {

// what() is a sentence for the user.
struct Error : std::runtime_error { using std::runtime_error::runtime_error; };

struct Kernel {
  const char* name;
  void (*host)(const void* args, int block, int threads);
};
struct Module {
  const char* ptx;
  std::vector<Kernel> kernels;
};

class Device {
 public:
  virtual ~Device() = default;
  // The first card.  Throws Error with the reason when there is none to use.
  static std::unique_ptr<Device> card(const Module& m);
  // The same kernels on the processor: for tests of the numbers.
  static std::unique_ptr<Device> host(const Module& m);

  virtual std::string name() const = 0;       // "NVIDIA GeForce RTX 3050 (6.0 GB)"
  virtual bool isCard() const = 0;
  virtual size_t freeMemory() const = 0;      // bytes
  virtual void* allocate(size_t bytes) = 0;
  virtual void release(void* p) noexcept = 0;
  virtual void upload(void* to, const void* from, size_t bytes) = 0;
  virtual void download(void* to, const void* from, size_t bytes) = 0;  // waits for the kernels
  virtual void zero(void* p, size_t bytes) = 0;
  virtual void wait() = 0;
  // Runs "blocks" blocks of kernel k of the module.  Long rows are cut into
  // pieces of maxBlocks, as the desktop waits while a piece runs.
  template <class Args> void launch(int k, int blocks, int threads, const Args& a) { run(k, blocks, threads, &a); }
  int maxBlocks = 1 << 16;

 protected:
  virtual void run(int k, int blocks, int threads, const void* args) = 0;
};

// Memory on the device that grows when needed and never shrinks.
template <class T>
class Buffer {
 public:
  Buffer() = default;
  Buffer(const Buffer&) = delete;
  Buffer& operator=(const Buffer&) = delete;
  Buffer(Buffer&& o) noexcept : d_(o.d_), p_(o.p_), room_(o.room_) { o.p_ = nullptr; o.room_ = 0; }
  Buffer& operator=(Buffer&& o) noexcept { std::swap(d_, o.d_); std::swap(p_, o.p_); std::swap(room_, o.room_); return *this; }
  ~Buffer() { if (p_) d_->release(p_); }
  T* need(Device& d, size_t n) {
    if (n > room_) {
      if (p_) d_->release(p_);
      p_ = nullptr; room_ = 0; d_ = &d;
      p_ = static_cast<T*>(d.allocate(n * sizeof(T)));
      room_ = n;
    }
    return p_;
  }
  T* put(Device& d, const T* from, size_t n) { need(d, n ? n : 1); if (n) d.upload(p_, from, n * sizeof(T)); return p_; }
  T* put(Device& d, const std::vector<T>& v) { return put(d, v.data(), v.size()); }
  T* get() const { return p_; }
 private:
  Device* d_ = nullptr;
  T* p_ = nullptr;
  size_t room_ = 0;
};

}  // namespace eccegpu
