#include "output.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <ostream>

namespace pw {
namespace {

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
void print(std::ostream& os, const char* format, ...) {
  char b[512];
  va_list args;
  va_start(args, format);
  std::vsnprintf(b, sizeof b, format, args);
  va_end(args);
  os << b;
}

}  // namespace

void writeHead(std::ostream& os, const Input& in, const PlaneWaveSystem& system, int threads) {
  const Crystal& c = system.crystal();
  const ScfOptions& o = system.options();
  os << "ecce-pw: plane-wave density functional theory with norm-conserving pseudopotentials\n";
  if (!in.title.empty()) os << in.title << "\n";
  os << "\nLattice vectors (bohr)\n";
  for (int d = 0; d < 3; ++d) print(os, "  %14.8f %14.8f %14.8f\n", c.cell.a(d, 0), c.cell.a(d, 1), c.cell.a(d, 2));
  print(os, "Cell volume %.6f bohr^3 = %.6f Angstrom^3\n", c.cell.volume,
        c.cell.volume * kBohrAngstrom * kBohrAngstrom * kBohrAngstrom);
  os << "\nAtoms (fractional; cartesian, bohr)\n";
  for (const Atom& a : c.atoms) {
    const Vector3d f = c.cell.fractional(a.r);
    print(os, "  %-4s %12.8f %12.8f %12.8f   %12.6f %12.6f %12.6f\n", c.species[a.species].name.c_str(), f[0], f[1], f[2],
          a.r[0], a.r[1], a.r[2]);
  }
  os << "\nPseudopotentials\n";
  for (const Species& s : c.species)
    os << "  " << s.name << "  " << s.pseudo.zValence << " electrons" << (s.pseudo.coreCorrection ? ", core correction" : "")
       << "  " << s.file << "\n";
  const char* xc = o.functional == Functional::PBE ? "PBE" : o.functional == Functional::LDA_PW ? "LDA (Perdew-Wang)" : "LDA (Perdew-Zunger)";
  print(os, "\nFunctional           %s\n", xc);
  print(os, "Cutoff, waves        %.4f Ry (%.4f Hartree)\n", 2 * o.cutoff, o.cutoff);
  print(os, "Cutoff, density      %.4f Ry (%.4f Hartree)\n", 2 * o.densityCutoff, o.densityCutoff);
  print(os, "FFT grid             %d x %d x %d, %zu plane waves for the density\n", o.grid[0], o.grid[1], o.grid[2], system.density().size());
  print(os, "k-points             %s: %zu points (k and -k count as one)\n", in.kpointText.c_str(), o.kpoints.size());
  print(os, "Electrons            %d in %d filled bands, %d bands calculated\n", 2 * system.occupied(), system.occupied(), o.bands);
  print(os, "Threads              %d\n", threads);
}

void writeIterationHead(std::ostream& os) {
  os << "\nSelf-consistent field; error: electrostatic energy of the change of the density\n"
        " iter      energy (Hartree)      error (Hartree)   H psi per band   time (s)\n";
}

void writeIteration(std::ostream& os, const Iteration& i) {
  print(os, "%5d %21.10f %20.3e %14.1f %10.2f\n", i.number, i.total, i.error, i.applications, i.seconds);
  os.flush();
}

void writeResult(std::ostream& os, const PlaneWaveSystem& system, const ScfResult& r) {
  const std::vector<KPoint>& k = system.options().kpoints;
  if (r.converged) print(os, "converged in %d iterations\n", r.iterations);
  else print(os, "NOT CONVERGED after %d iterations: the numbers below are not a result\n", r.iterations);

  os << "\nBand energies (eV); k in units of the reciprocal lattice vectors\n";
  double top = -1e300, bottom = 1e300;
  for (std::size_t i = 0; i < k.size(); ++i) {
    print(os, "k %5zu  %10.6f %10.6f %10.6f   weight %.8f\n", i + 1, k[i].f[0], k[i].f[1], k[i].f[2], k[i].weight);
    const Eigen::VectorXd& e = r.bands[i];
    for (Eigen::Index b = 0; b < e.size(); ++b)
      print(os, "%11.5f%s", e[b] * kHartreeEv, (b % 8 == 7 || b + 1 == e.size()) ? "\n" : "");
    top = std::max(top, e[r.occupied - 1]);
    if (e.size() > r.occupied) bottom = std::min(bottom, e[r.occupied]);
  }
  print(os, "Highest filled band  %.5f eV\n", top * kHartreeEv);
  if (bottom < 1e299) {
    print(os, "Lowest empty band    %.5f eV\n", bottom * kHartreeEv);
    print(os, "Gap at these k       %.5f eV\n", (bottom - top) * kHartreeEv);
    if (bottom <= top)
      os << "WARNING: an empty band lies below a filled one. This is a metal, or nearly one,\n"
            "and filling the same number of bands at every k-point is wrong for it.\n";
  }

  const Energies& e = r.energy;
  os << "\nEnergy per cell                 Hartree              Ry\n";
  auto term = [&](const char* name, double v) { print(os, "  %-20s %18.10f %18.10f\n", name, v, 2 * v); };
  term("kinetic", e.kinetic);
  term("local potential", e.local);
  term("nonlocal potential", e.nonlocal);
  term("Hartree", e.hartree);
  term("exchange-correlation", e.xc);
  term("Ewald", e.ewald);
  term("TOTAL ENERGY", e.total());
  print(os, "  per atom             %18.10f %18.10f\n", e.total() / static_cast<double>(system.crystal().atoms.size()),
        2 * e.total() / static_cast<double>(system.crystal().atoms.size()));
  print(os, "Same from the band energies (Harris-Foulkes): %.10f Hartree\n", r.harris);
  print(os, "\nTime (s): setup %.2f, bands %.2f, density %.2f, potential %.2f\n", r.times.setup, r.times.bands, r.times.density,
        r.times.potential);
}

}  // namespace pw
