// H on a block of bands by the graphics card's kernels against the processor.
//   pw_card_test host|card PSEUDODOJO_DIR      77: no card
//   pw_card_test time PSEUDODOJO_DIR           Si8 on the card and the processor
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>

#include "gpu_bands.hpp"
#include "scf.hpp"

using namespace pw;
using Clock = std::chrono::steady_clock;
static double since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  const bool host = !std::strcmp(argv[1], "host"), time = !std::strcmp(argv[1], "time");
  Crystal c;
  Eigen::Matrix3d a = 10.26 * Eigen::Matrix3d::Identity();
  c.cell = Cell(a);
  Species s;
  s.name = "Si";
  s.pseudo = readUpf(std::string(argv[2]) + "/pbe/Si.upf");
  s.form = std::make_shared<FormFactors>(s.pseudo);
  c.species.push_back(s);
  for (int i = 0; i < 4; ++i) for (double x : {0.0, 0.25}) {
    Atom at;
    at.r = 10.26 * Vector3d(x + (i == 1 || i == 2 ? 0.5 : 0), x + (i == 1 || i == 3 ? 0.5 : 0), x + (i > 1 ? 0.5 : 0));
    c.atoms.push_back(at);
  }
  ScfOptions o;
  o.cutoff = 20;
  KPoint k;
  k.f = Vector3d(0.25, 0.25, 0.25);
  k.weight = 1;
  o.kpoints = {k};
  const PlaneWaveSystem system(c, o);
  Hamiltonian h = system.hamiltonian(k.f);
  const auto n = system.fft().dims();
  Eigen::VectorXd v(static_cast<Eigen::Index>(system.fft().size()));
  for (Eigen::Index i = 0; i < v.size(); ++i) v[i] = std::sin(0.37 * double(i)) + 0.2;
  h.setPotential(v);
  std::unique_ptr<CardBands> card;
  try {
    card = CardBands::make(n, host);
    card->prepare({&h}, 20);
    const Eigen::Index waves = static_cast<Eigen::Index>(h.waves().size());
    std::mt19937 engine(3);
    std::normal_distribution<double> d;
    Eigen::MatrixXcd psi(waves, 20);
    for (Eigen::Index i = 0; i < psi.size(); ++i) psi.data()[i] = cplx(d(engine), d(engine));
    const Eigen::MatrixXcd right = h.apply(psi);
    const double error = (card->apply(0, psi.cast<std::complex<float>>()).cast<cplx>() - right).norm() / right.norm();
    std::printf("%s: grid %d %d %d, %d waves, %d projectors, relative error of H psi %.2e\n", card->name().c_str(), n[0], n[1], n[2], int(waves), int(h.projectors().cols()), error);
    if (!(error < 2e-6)) return 1;
    if (time) {
      std::printf("card: local part %.4f ms per band\n", 1e3 * card->timeLocal(0, 20, 50) / 1000);
      double products = 0;
      card->timeProducts(0, 20, 50, products);
      std::printf("card: projectors %.4f ms per band\n", 1e3 * products / 1000);
      const Eigen::MatrixXcf single = psi.cast<std::complex<float>>();
      h.applySingle(single);
      auto t = Clock::now();
      for (int r = 0; r < 20; ++r) h.applySingle(single);
      std::printf("processor, %d threads: whole H in single %.4f ms per band", threads(), 1e3 * since(t) / 400);
      t = Clock::now();
      for (int r = 0; r < 20; ++r) h.apply(psi);
      std::printf(", in double %.4f\n", 1e3 * since(t) / 400);
      std::vector<std::complex<float>> f(system.fft().size());
      t = Clock::now();
#pragma omp parallel for firstprivate(f)
      for (int r = 0; r < 400; ++r) { system.fft().toReal(f.data(), &h.waves().reach); system.fft().toReciprocal(f.data(), &h.waves().reach); }
      std::printf("processor: FFT there and back in single %.4f ms per band\n", 1e3 * since(t) / 400);
    }
  } catch (const eccegpu::Error& e) {
    std::printf("%s\n", e.what());
    return host || !e.absent ? 1 : 77;
  }
  return 0;
}
