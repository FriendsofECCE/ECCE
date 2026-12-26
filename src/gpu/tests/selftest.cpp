// gpu-selftest host|card : a sum and matrix products against plain loops.
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>

#include "../device.hpp"
extern "C" {
#include "../gemm.h"
#include "../selftest_args.h"
void gpu_gemm(const void*, int, int);
void gpu_sum(const void*, int, int);
}
using namespace eccegpu;

int main(int argc, char** argv) try {
  const Module m{
#include "../selftest_kernels_ptx.inc"
      , {{"gpu_sum", gpu_sum}, {"gpu_gemm", gpu_gemm}}};
  const auto d = argc > 1 && !std::strcmp(argv[1], "card") ? Device::card(m) : Device::host(m);
  std::printf("Computing on %s\n", d->name().c_str());
  std::mt19937 g(1);
  std::uniform_real_distribution<float> u(-1, 1);
  int bad = 0;
  {
    const int n = 1000003;
    std::vector<float> x(static_cast<size_t>(n));
    double want = 0, got = 0;
    for (float& v : x) want += v = u(g);
    Buffer<float> bx, bo;
    std::vector<float> part(size_t(n + 1023) / 1024);
    d->maxBlocks = 100;
    d->launch(0, int(part.size()), 64, SumArgs{bx.put(*d, x), bo.need(*d, part.size()), n});
    d->download(part.data(), bo.get(), part.size() * 4);
    for (float v : part) got += v;
    std::printf("sum of %d numbers: %.6f, should be %.6f\n", n, got, want);
    bad += !(std::abs(got - want) < 1e-2);
  }
  const std::vector<std::array<int, 4>> sizes{{{1, 1, 1, 1}}, {{37, 45, 3, 50}}, {{128, 64, 1, 300}}, {{1280, 64, 1, 4096}}};
  for (const auto& s : sizes) for (int trans : {0, 1}) {
    const int mm = s[0], k = s[1], w = s[2], n = s[3], sx = w + 1, sy = w + 2, lda = trans ? k : mm;
    std::vector<float> A(size_t(mm) * size_t(k)), X(size_t(k) * size_t(sx) * size_t(n) * 2), Y(size_t(mm) * size_t(sy) * size_t(n) * 2, 1.f), Z = Y;
    std::vector<int> list;
    for (float& v : A) v = u(g);
    for (float& v : X) v = u(g);
    for (int i = 0; i < n; ++i) list.push_back(2 * i + 1);
    Buffer<float> a, x, y;
    Buffer<int> l;
    const GemmArgs q{a.put(*d, A), x.put(*d, X), y.put(*d, Y), l.put(*d, list), mm, k, w, n, lda, k, mm, sx, sy, trans, 1};
    const int blocks = GEMM_BLOCKS(mm, n * w);
    d->maxBlocks = 100;
    d->launch(1, blocks, GEMM_THREADS, q);
    d->download(Y.data(), y.get(), Y.size() * 4);
    d->wait();
    d->maxBlocks = 1 << 16;  // whole for the timing, in pieces for the check
    // A resting card needs some tenths of a second to reach its clock rate.
    double t = 1;
    if (d->isCard()) for (int part = 0; part < 2; ++part) {
      const auto t0 = std::chrono::steady_clock::now();
      int runs = 0;
      do {
        for (int r = 0; r < 20; ++r, ++runs) d->launch(1, blocks, GEMM_THREADS, q);
        d->wait();
        t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      } while (t < 0.4);
      t /= runs;
    }
    double err = 0;
    for (int i = 0; i < n; ++i) for (int c = 0; c < w; ++c) for (int r = 0; r < mm; ++r) {
      double v = 1;
      for (int p = 0; p < k; ++p) v += double(trans ? A[size_t(r) * size_t(k) + size_t(p)] : A[size_t(p) * size_t(mm) + size_t(r)]) * X[(size_t(list[size_t(i)]) * size_t(sx) + size_t(c)) * size_t(k) + size_t(p)];
      const size_t at = (size_t(list[size_t(i)]) * size_t(sy) + size_t(c)) * size_t(mm) + size_t(r);
      err = std::max(err, std::abs(v - Y[at]));
      Z[at] = Y[at];
    }
    const bool elsewhere = Z != Y;  // a number outside the product was changed
    std::printf("product %d x %d x %d%s: largest error %.1e%s", mm, k, n * w, trans ? " (transposed)" : "", err, elsewhere ? ", and wrote outside" : "");
    if (d->isCard()) std::printf(", %.0f GFlop/s", 2e-9 * mm * k * n * w / t);
    std::printf("\n");
    bad += !(err < 2e-5) || elsewhere;
  }
  std::printf(bad ? "FAILED\n" : "OK\n");
  return bad != 0;
} catch (const std::exception& e) {
  std::fprintf(stderr, "%s\n", e.what());
  return 1;
}
