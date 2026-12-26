// The kernels in use (AVX2 where the processor has it) against the baseline.
//   pw_kernels_test kernels
//   pw_kernels_test write|compare FILE PSEUDODOJO_DIR
// `write` stores H psi, energy, forces and stress; run with ECCE_PW_BASELINE=1
// it gives what `compare` in another process must find again.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "forces.hpp"
#include "hamiltonian.hpp"
#include "kernels.hpp"
#include "stress.hpp"

using namespace pw;

static int failures = 0;
static void check(const std::string& what, double error, double limit) {
  const bool ok = error <= limit;           // false for NaN
  std::printf("%-4s %-66s %.2e (limit %.0e)\n", ok ? "ok" : "FAIL", what.c_str(), error, limit);
  if (!ok) ++failures;
}

template <class R> using Numbers = std::vector<std::complex<R>>;
template <class R> Numbers<R> random(std::size_t n) {
  static std::mt19937 engine(7);
  std::uniform_real_distribution<double> d(-1, 1);
  Numbers<R> x(n);
  for (auto& v : x) v = std::complex<R>(R(d(engine)), R(d(engine)));
  return x;
}
template <class R> double largest(const Numbers<R>& a, const Numbers<R>& b) {
  double e = 0;
  for (std::size_t i = 0; i < a.size(); ++i) { const double d = std::abs(std::complex<double>(a[i]) - std::complex<double>(b[i])); e = d <= e ? e : d; }
  return e;
}

template <class R> static void compareKernels(const std::string& real) {
  const Kernels<R>&fast = kernels<R>(), &base = baselineKernels<R>();
  const double eps = sizeof(R) == 8 ? 2.3e-16 : 1.2e-7;
  std::printf("%s: %s against %s\n", real.c_str(), fast.name, base.name);
  // Every remainder of the blocks, one more element after the end to see writes beyond it.
  double products = 0;
  for (std::ptrdiff_t n : {1, 2, 3, 5, 7, 8, 9, 15, 16, 17, 31, 63, 64, 65, 127, 129, 255, 257, 513, 1030})
    for (std::ptrdiff_t m : {1, 2, 3, 4, 5, 7, 23, 24, 25, 95, 97, 200})
      for (std::ptrdiff_t k : {1, 2, 3, 4, 5, 11, 12, 13, 26}) {
        const auto a = random<R>(n * m), x = random<R>(n * k), b = random<R>(m * k), start = random<R>(n * k + 1), t = random<R>(m * k + 1);
        auto o = t, p = t;
        fast.adjointTimes(n, m, k, a.data(), x.data(), o.data());
        base.adjointTimes(n, m, k, a.data(), x.data(), p.data());
        products = std::max(products, largest(o, p) / std::sqrt(double(n)));
        o = p = start;
        fast.times(n, m, k, a.data(), b.data(), o.data());
        base.times(n, m, k, a.data(), b.data(), p.data());
        products = std::max(products, largest(o, p) / std::sqrt(double(m)));
        o = p = start;
        fast.addTimes(n, m, k, R(-0.7), a.data(), b.data(), o.data());
        base.addTimes(n, m, k, R(-0.7), a.data(), b.data(), p.data());
        products = std::max(products, largest(o, p) / std::sqrt(double(m)));
      }
  check("matrix products, " + real, products, 20 * eps);

  double transforms = 0;
  for (std::size_t length = 1; length <= 640; ++length) {
    if (length > 130 && length % 60 && length != 512 && length != 243 && length != 125 && length != 375) continue;
    for (int axis = 0; axis < 3; ++axis) {
      const std::size_t across = length > 130 ? 3 : 11;           // fewer and more than a vector
      std::size_t part[3] = {2, 3, across};
      part[axis] = length;
      if (axis == 2) part[1] = across;
      // A part of a larger box, as Fft uses it.
      const std::size_t box[3] = {part[0] + 1, part[1] + 2, part[2]};
      const std::ptrdiff_t s = sizeof(std::complex<R>);
      const std::ptrdiff_t stride[3] = {std::ptrdiff_t(box[1] * box[2]) * s, std::ptrdiff_t(box[2]) * s, s};
      for (const bool forward : {false, true}) {
        const auto start = random<R>(box[0] * box[1] * box[2]);
        auto o = start, p = start;
        fast.fftAxis(part, stride, axis, forward, o.data(), R(0.3));
        base.fftAxis(part, stride, axis, forward, p.data(), R(0.3));
        transforms = std::max(transforms, largest(o, p) / std::sqrt(double(length)));
      }
    }
  }
  check("Fourier transforms, " + real, transforms, 10 * eps);
}

static std::vector<double> physics(const std::string& pseudo) {
  Crystal c;
  const double a = 10.3;
  Eigen::Matrix3d rows;
  rows << 0, a / 2, a / 2, a / 2, 0, a / 2, a / 2, a / 2, 0;
  c.cell = Cell(rows);
  Species si;
  si.name = "Si";
  si.pseudo = readUpf(pseudo + "/pbe/Si.upf");
  si.form = std::make_shared<FormFactors>(si.pseudo);
  c.species.push_back(si);
  c.atoms.push_back({0, Vector3d(0.1, -0.05, 0.2)});
  c.atoms.push_back({0, c.cell.cartesian(Vector3d(0.25, 0.25, 0.25))});
  ScfOptions o;
  o.cutoff = 10;
  o.kpoints = monkhorstPack({2, 2, 2}, Vector3d(0.5, 0.5, 0.5));
  o.tolerance = 1e-12;
  const PlaneWaveSystem system(c, o);
  const ScfResult r = system.run({});
  std::vector<double> out{r.energy.total()};
  const Forces f = forces(system, r);
  for (const Vector3d& v : f.total) out.insert(out.end(), v.data(), v.data() + 3);
  const Eigen::Matrix3d s = stress(system, r).total;
  out.insert(out.end(), s.data(), s.data() + 9);

  Hamiltonian h = system.hamiltonian(Vector3d(0.1, 0.2, 0.3));
  const Eigen::VectorXd v = system.potential(r.rho).v;
  h.setPotential(v);
  Eigen::MatrixXcd psi(static_cast<Eigen::Index>(h.waves().size()), 5);
  for (Eigen::Index i = 0; i < psi.size(); ++i) psi.data()[i] = cplx(std::cos(1.1 * double(i)), std::sin(0.7 * double(i)));
  const Eigen::MatrixXcd hpsi = h.apply(psi);
  const double* p = reinterpret_cast<const double*>(hpsi.data());
  out.insert(out.end(), p, p + 2 * hpsi.size());
  return out;
}

// A matrix between two guard zones. Those of an input hold NaN, which a kernel that reads
// outside carries into its result; those of an output must come back as they were.
template <class R> struct Guarded {
  static constexpr std::size_t kZone = 16;   // twice the widest vector of the kernels
  Numbers<R> all;
  std::size_t size;
  Guarded(const Numbers<R>& x, bool input)
      : all(x.size() + 2 * kZone, input ? std::complex<R>(std::numeric_limits<R>::quiet_NaN(), std::numeric_limits<R>::quiet_NaN()) : mark()), size(x.size()) {
    std::copy(x.begin(), x.end(), all.begin() + kZone);
  }
  static std::complex<R> mark() { return {R(12345), R(-54321)}; }
  std::complex<R>* data() { return all.data() + kZone; }
  Numbers<R> inside() const { return Numbers<R>(all.begin() + kZone, all.end() - kZone); }
  bool kept() const {
    for (std::size_t i = 0; i < kZone; ++i)
      if (all[i] != mark() || all[all.size() - 1 - i] != mark()) return false;
    return true;
  }
};

template <class R> static void guardZones(const std::string& real) {
  const Kernels<R>&fast = kernels<R>(), &base = baselineKernels<R>();
  double worst = 0;
  int written = 0;
  for (std::ptrdiff_t n = 1; n <= 34; ++n)
    for (std::ptrdiff_t m = 1; m <= 26; ++m)
      for (std::ptrdiff_t k = 1; k <= 14; ++k) {
        const auto a = random<R>(n * m), x = random<R>(n * k), b = random<R>(m * k), start = random<R>(n * k), t = random<R>(m * k);
        Guarded<R> ga(a, true), gx(x, true), gb(b, true);
        const auto one = [&](const Numbers<R>& from, const auto& run) {
          Guarded<R> o(from, false);
          auto p = from;
          run(fast, ga.data(), gx.data(), gb.data(), o.data());
          run(base, a.data(), x.data(), b.data(), p.data());
          const double e = largest(o.inside(), p);
          worst = e <= worst ? worst : e;
          written += !o.kept();
        };
        one(t, [&](const Kernels<R>& f, const auto* A, const auto* X, const auto*, auto* o) { f.adjointTimes(n, m, k, A, X, o); });
        one(start, [&](const Kernels<R>& f, const auto* A, const auto*, const auto* B, auto* o) { f.times(n, m, k, A, B, o); });
        one(start, [&](const Kernels<R>& f, const auto* A, const auto*, const auto* B, auto* o) { f.addTimes(n, m, k, R(-0.7), A, B, o); });
      }
  // Transforms of small boxes: the zones around the whole and the gaps of the larger box between its lines.
  for (std::size_t length = 1; length <= 32; ++length)
    for (std::size_t across = 1; across <= 18; ++across)
      for (int axis = 0; axis < 3; ++axis) {
        std::size_t part[3] = {2, 2, across};
        part[axis] = length;
        if (axis == 2) part[1] = across;
        const std::size_t box[3] = {part[0], part[1] + 1, part[2]};
        const std::ptrdiff_t s = sizeof(std::complex<R>);
        const std::ptrdiff_t stride[3] = {std::ptrdiff_t(box[1] * box[2]) * s, std::ptrdiff_t(box[2]) * s, s};
        for (const bool forward : {false, true}) {
          auto start = random<R>(box[0] * box[1] * box[2]);
          for (std::size_t i = 0; i < box[0]; ++i)
            for (std::size_t l = 0; l < box[2]; ++l) start[(i * box[1] + part[1]) * box[2] + l] = Guarded<R>::mark();
          Guarded<R> o(start, false);
          auto p = start;
          fast.fftAxis(part, stride, axis, forward, o.data(), R(0.3));
          base.fftAxis(part, stride, axis, forward, p.data(), R(0.3));
          const auto got = o.inside();
          bool gaps = true;
          for (std::size_t i = 0; i < box[0]; ++i)
            for (std::size_t l = 0; l < box[2]; ++l) gaps = gaps && got[(i * box[1] + part[1]) * box[2] + l] == Guarded<R>::mark();
          const double e = largest(got, p);
          worst = e <= worst ? worst : e;
          written += !o.kept() || !gaps;
        }
      }
  check("guard zones, " + real + ": results with NaN around the inputs", worst, sizeof(R) == 8 ? 2e-14 : 1e-5);
  check("guard zones, " + real + ": outputs written beyond their ends", written, 0);
}

int main(int argc, char** argv) {
  if (argc == 2 && !std::strcmp(argv[1], "kernels")) {
    compareKernels<double>("double");
    compareKernels<float>("single");
    guardZones<double>("double");
    guardZones<float>("single");
    return failures ? 1 : 0;
  }
  if (argc != 4) { std::fprintf(stderr, "usage: pw_kernels_test kernels | write|compare|single FILE PSEUDODOJO_DIR\n"); return 2; }
  const std::vector<double> now = physics(argv[3]);
  std::printf("%s kernels\n", kernels<double>().name);
  if (!std::strcmp(argv[1], "write")) {
    std::ofstream f(argv[2], std::ios::binary);
    f.write(reinterpret_cast<const char*>(now.data()), static_cast<std::streamsize>(now.size() * sizeof(double)));
    return f && !std::strcmp(kernels<double>().name, "baseline") ? 0 : 1;
  }
  std::vector<double> then(now.size() + 1);
  std::ifstream f(argv[2], std::ios::binary);
  f.read(reinterpret_cast<char*>(then.data()), static_cast<std::streamsize>(then.size() * sizeof(double)));
  if (f.gcount() != static_cast<std::streamsize>(now.size() * sizeof(double))) { std::printf("FAIL %s does not fit\n", argv[2]); return 1; }
  auto worst = [&](std::size_t from, std::size_t to) {
    double e = 0;
    for (std::size_t i = from; i < to; ++i) { const double d = std::fabs(now[i] - then[i]); e = d <= e ? e : d; }
    return e;
  };
  std::printf("energy %.12f Hartree\n", now[0]);
  check("total energy (Hartree)", worst(0, 1), 5e-10);          // 1e-9 Ry
  check("forces (Hartree/bohr)", worst(1, 7), 1e-7);
  check("stress (Hartree/bohr^3)", worst(7, 16), 1e-9);
  // Early iterations in single precision end in another density within the same limit.
  if (std::strcmp(argv[1], "single")) check("H psi (Hartree)", worst(16, now.size()), 1e-11);
  return failures ? 1 : 0;
}
