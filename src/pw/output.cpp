#include "output.hpp"

#include "dispersion.hpp"
#include "ewald.hpp"

#include <algorithm>
#include <cmath>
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
  os << "ecce-pw: plane-wave density functional theory with norm-conserving pseudopotentials\n"
     << "Program version      " << ECCE_PW_VERSION << "\n";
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
  if (o.dispersion) {
    const DispersionSetup d = dispersionSetup(o.functional);
    print(os, "Dispersion           D3(BJ), two-body term: s6 %.4f, s8 %.4f, a1 %.4f, a2 %.4f bohr\n", d.s6, d.s8, d.a1, d.a2);
    print(os, "                     pairs of atoms up to %.2f bohr, coordination numbers up to %.2f bohr\n", d.pairCutoff, d.coordinationCutoff);
  }
  print(os, "Cutoff, waves        %.4f Ry (%.4f Hartree)\n", 2 * o.cutoff, o.cutoff);
  print(os, "Cutoff, density      %.4f Ry (%.4f Hartree)\n", 2 * o.densityCutoff, o.densityCutoff);
  print(os, "FFT grid             %d x %d x %d, %zu plane waves for the density\n", o.grid[0], o.grid[1], o.grid[2], system.density().size());
  print(os, "k-points             %s: %zu points (k and -k count as one), %zu calculated\n", in.kpointText.c_str(),
        o.kpoints.size(), system.kpoints().size() / system.spins());
  if (o.operations.empty()) os << "Symmetry             not used\n";
  else {
    print(os, "Symmetry             %zu operations", o.operations.size());
    if (system.operations().size() < o.operations.size())
      print(os, ", %zu used: the others do not fit the FFT grid or the k-points", system.operations().size());
    os << "\n";
  }
  if (c.charge != 0) {
    print(os, "Charge               %g, made neutral by a uniform background\n", c.charge);
    // A point charge in the lattice: the slowest part of the error, and all of it that needs no calculation.
    const double lattice = -ewaldEnergy(c.cell, {Vector3d::Zero()}, {c.charge});
    print(os, "WARNING: the energy of a charged cell depends on its size and is not that of an isolated ion or defect.\n"
              "  For a molecule in vacuum add about %.6f Hartree = %.4f eV (Makov and Payne, first term);\n"
              "  in a crystal the same divided by its dielectric constant. Compare cells of several sizes.\n", lattice, lattice * kHartreeEv);
  }
  if (system.metal()) {
    print(os, "Electrons            %g, %d bands calculated\n", c.electrons(), o.bands);
    print(os, "Smearing             %s, width %.5f Ry (%.4f eV)\n", smearingName(o.smearing), 2 * o.width, o.width * kHartreeEv);
  } else if (o.spin) {
    print(os, "Electrons            %g, %d bands of spin up filled and %d of spin down, %d calculated\n", c.electrons(), system.occupied(0), system.occupied(1), o.bands);
  } else print(os, "Electrons            %d in %d filled bands, %d bands calculated\n", 2 * system.occupied(), system.occupied(), o.bands);
  if (o.spin) {
    os << "Spin                 collinear, start moments";
    for (std::size_t s = 0; s < c.species.size(); ++s) print(os, "%s %s %g", s ? "," : "", c.species[s].name.c_str(), o.startMoments[s]);
    os << " Bohr magnetons per atom\n";
    if (o.totalMoment) print(os, "Total moment         fixed at %g Bohr magnetons\n", *o.totalMoment);
  }
  print(os, "Mixing               %g, kerker %g 1/bohr\n", o.mixing, o.kerker);
  print(os, "SCF limit            %.1e Hartree for the error\n", o.tolerance);
  if (in.relax.atoms)
    print(os, "Relaxation           %s, until the energy changes by %.1e Hartree and forces are %.1e Hartree/bohr\n", in.relax.cell ? "cell and atoms" : "atoms", in.relax.energy, in.relax.force);
  if (in.relax.cell)
    print(os, "Target pressure      %.3f kbar, each component of the stress within %.3f kbar\n", in.relax.target * kHartreeBohr3Kbar,
          in.relax.pressure * kHartreeBohr3Kbar);
  const auto held = std::count(in.relax.fixed.begin(), in.relax.fixed.end(), true);
  if (in.relax.atoms && held)
    print(os, "Atoms held fixed     %d; the net force stays in the forces, which are the exact slope of the energy\n", static_cast<int>(held));
  print(os, "Threads              %d\n", threads);
}

void writeIterationHead(std::ostream& os, bool spin) {
  if (spin) {
    os << "\nSelf-consistent field; error: electrostatic energy of the change of the density, and the like for the magnetisation;\n"
          "moment: Bohr magnetons per cell\n"
          " iter      energy (Hartree)      error (Hartree)   H psi per band   time (s)     moment\n";
    return;
  }
  os << "\nSelf-consistent field; error: electrostatic energy of the change of the density\n"
        " iter      energy (Hartree)      error (Hartree)   H psi per band   time (s)\n";
}

void writeIteration(std::ostream& os, const Iteration& i) {
  print(os, "%5d %21.10f %20.3e %14.1f %10.2f", i.number, i.total, i.error, i.applications, i.seconds);
  if (i.moment) print(os, " %10.4f", *i.moment);
  os << "\n";
  os.flush();
}

void writeResult(std::ostream& os, const PlaneWaveSystem& system, const ScfResult& r) {
  const std::vector<KPoint>& k = system.kpoints();
  if (r.converged) print(os, "converged in %d iterations\n", r.iterations);
  else print(os, "NOT CONVERGED after %d iterations: the numbers below are not a result\n", r.iterations);

  os << "\nBand energies (eV); k in units of the reciprocal lattice vectors\n";
  double top = -1e300, bottom = 1e300;
  for (std::size_t i = 0; i < k.size(); ++i) {
    if (system.spins() == 2 && i % (k.size() / 2) == 0) os << (i ? "Spin down\n" : "Spin up\n");
    print(os, "k %5zu  %10.6f %10.6f %10.6f   weight %.8f\n", i + 1, k[i].f[0], k[i].f[1], k[i].f[2], k[i].weight * system.spins());
    const Eigen::VectorXd& e = r.bands[i];
    for (Eigen::Index b = 0; b < e.size(); ++b)
      print(os, "%11.5f%s", e[b] * kHartreeEv, (b % 8 == 7 || b + 1 == e.size()) ? "\n" : "");
    if (system.metal()) continue;
    const int filled = system.occupied(system.spinOf(i));
    if (filled) top = std::max(top, e[filled - 1]);
    if (e.size() > filled) bottom = std::min(bottom, e[filled]);
  }
  if (system.metal()) {
    if (r.fermi != r.fermiDown) print(os, "Fermi levels         %.5f eV spin up, %.5f eV spin down\n", r.fermi * kHartreeEv, r.fermiDown * kHartreeEv);
    else print(os, "Fermi level          %.5f eV\n", r.fermi * kHartreeEv);
    double last = 0;
    for (const Eigen::VectorXd& f : r.occupations) last = std::max(last, std::fabs(f[f.size() - 1]));
    if (last > 1e-4)
      print(os, "WARNING: the highest band calculated is still filled to %.4f; raise 'bands'\n", last);
  } else print(os, "Highest filled band  %.5f eV\n", top * kHartreeEv);
  if (bottom < 1e299) {
    print(os, "Lowest empty band    %.5f eV\n", bottom * kHartreeEv);
    print(os, "Gap at these k       %.5f eV\n", (bottom - top) * kHartreeEv);
    if (bottom <= top && system.spins() == 2) os << "WARNING: an empty band lies below a filled one: another total_moment or a smearing would lower the energy\n";
    else if (bottom <= top)
      os << "WARNING: an empty band lies below a filled one. This is a metal, or nearly one,\n"
            "and filling the same number of bands at every k-point is wrong for it: the\n"
            "energy above is not that of the ground state. Add 'smearing cold' to the input.\n";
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
  if (system.options().dispersion) term("dispersion D3(BJ)", e.dispersion);
  if (system.metal()) term("smearing", e.smearing);
  term("TOTAL ENERGY", e.total());
  if (system.metal()) term("without smearing", r.zeroWidth);
  print(os, "  per atom             %18.10f %18.10f\n", e.total() / static_cast<double>(system.crystal().atoms.size()),
        2 * e.total() / static_cast<double>(system.crystal().atoms.size()));
  if (system.spins() == 2) {
    print(os, "Total magnetisation    %.6f Bohr magnetons per cell\n", r.moment);
    print(os, "Absolute magnetisation %.6f Bohr magnetons per cell\n", r.absoluteMoment);
  }
  print(os, "Same from the band energies (Harris-Foulkes): %.10f Hartree\n", r.harris);
  print(os, "\nTime (s): setup %.2f, bands %.2f, density %.2f, potential %.2f\n", r.times.setup, r.times.bands, r.times.density,
        r.times.potential);
  if (r.cardIterations) print(os, "Early iterations     %d of %d on %s, in single precision\n", r.cardIterations, r.iterations, r.card.c_str());
}

void writeForces(std::ostream& os, const PlaneWaveSystem& system, const Forces& f) {
  const Crystal& c = system.crystal();
  os << "\nForces (Hartree/bohr)\n";
  double largest = 0, missing = 0;
  for (std::size_t a = 0; a < f.total.size(); ++a) {
    print(os, "  %5zu %-4s %15.10f %15.10f %15.10f\n", a + 1, c.species[c.atoms[a].species].name.c_str(), f.total[a][0], f.total[a][1], f.total[a][2]);
    largest = std::max(largest, f.total[a].norm());
    missing = std::max(missing, f.scf[a].norm());
  }
  os << "End of forces\n";
  print(os, "Largest force        %.6f Hartree/bohr = %.6f eV/Angstrom\n", largest, largest * kHartreeEv / kBohrAngstrom);
  print(os, "%s %.10f %.10f %.10f Hartree/bohr\n", f.netRemoved ? "Net force removed   " : "Net force kept (atoms are held fixed)", f.net[0], f.net[1], f.net[2]);
  print(os, "Largest correction for the density not fully converged: %.2e Hartree/bohr\n", missing);
  print(os, "Time for the forces %.2f s\n", f.seconds);
}

void writeVibrationHead(std::ostream& os, const Input& in, const Forces& atRest) {
  print(os, "\nDisplaced structures: finite differences of the forces, step %.6f bohr\n", in.vibrations.step);
  double largest = 0;
  for (const Vector3d& f : atRest.total) largest = std::max(largest, f.norm());
  print(os, "Largest force before the displacements %.6f Hartree/bohr\n", largest);
  if (largest > 1e-3)
    os << "WARNING: the atoms are not at a minimum of the energy. Relax them first: frequencies away from a minimum\n"
          "  are not those of the material, and some may be imaginary.\n";
  if (std::count(in.relax.fixed.begin(), in.relax.fixed.end(), true)) os << "Atoms marked as fixed are displaced like the others.\n";
  os.flush();
}

void writeDisplacement(std::ostream& os, const PlaneWaveSystem& system, const Displacement& d) {
  const Crystal& c = system.crystal();
  print(os, "Displacement %d of %d: atom %d %s by %.4f %.4f %.4f bohr, %d iterations, %d k-points, %.1f s in all\n", d.number, d.of,
        d.atom + 1, c.species[c.atoms[d.atom].species].name.c_str(), d.by[0], d.by[1], d.by[2], d.iterations, d.kpoints, d.seconds);
  os.flush();
}

void writeVibrations(std::ostream& os, const PlaneWaveSystem& system, const Vibrations& v) {
  const Crystal& c = system.crystal();
  const int n = static_cast<int>(c.atoms.size());
  const int still = 3 + static_cast<int>(v.rotations.size());
  print(os, "\nVibrations (cm-1), %d modes of %d atoms, with the period of the cell\n", 3 * n, n);
  for (int i = 0; i < 3 * n; ++i) {
    print(os, "Mode %5d %12.3f%s\n", i + 1, v.frequencies[i], i < 3 ? "  translation" : i < still ? "  rotation" : v.frequencies[i] < 0 ? "  imaginary" : "");
    for (int a = 0; a < n; ++a)
      print(os, "  %5d %-4s %11.7f %11.7f %11.7f\n", a + 1, c.species[c.atoms[a].species].name.c_str(), v.modes(3 * a, i), v.modes(3 * a + 1, i),
            v.modes(3 * a + 2, i));
  }
  os << "End of vibrations\n";
  print(os, "Acoustic sum rule: before it the three translations had %.2f, %.2f, %.2f cm-1 (exact: 0)\n", v.acoustic[0], v.acoustic[1], v.acoustic[2]);
  os << "  It comes from the grid of the exchange-correlation energy; the sum rule takes it from the force of an atom on itself.\n";
  if (v.rotations.size()) {
    os << "A single molecule in vacuum: its rotations are not vibrations and are given as 0. In this cell they had";
    for (Eigen::Index i = 0; i < v.rotations.size(); ++i) print(os, "%s %.2f", i ? "," : "", v.rotations[i]);
    os << " cm-1,\n  from the grid and from the images of the molecule; a larger cell and a finer grid bring them closer to 0.\n";
  }
  os << "No infrared intensities, and no splitting of longitudinal and transverse modes in polar crystals: the frequencies\n"
        "  are the transverse ones.\n";
  print(os, "Time for the vibrations %.2f s, %d displaced structures\n", v.seconds, v.displacements);
}

void writeRelaxStep(std::ostream& os, const Input& in, const RelaxStep& s) {
  const Crystal& c = *s.crystal;
  print(os, "\nRelaxation step %5d  %s\n", s.number, s.accepted ? "accepted" : "rejected");
  print(os, "  energy             %18.10f Hartree\n", s.energy);
  if (s.stress) print(os, "  enthalpy           %18.10f Hartree\n", s.enthalpy);
  print(os, "  change             %18.10f Hartree\n", s.change);
  print(os, "  largest force      %18.10f Hartree/bohr\n", s.largestForce);
  if (s.stress) {
    print(os, "  pressure           %18.6f kbar\n", s.stress->pressure() * kHartreeBohr3Kbar);
    print(os, "  largest stress     %18.6f kbar from the target\n", s.largestStress * kHartreeBohr3Kbar);
    print(os, "  volume             %18.8f bohr^3\n", c.cell.volume);
  }
  os << "  lattice (bohr)\n";
  for (int d = 0; d < 3; ++d) print(os, "    %16.10f %16.10f %16.10f\n", c.cell.a(d, 0), c.cell.a(d, 1), c.cell.a(d, 2));
  os << "  atoms (fractional; force, Hartree/bohr)\n";
  for (std::size_t a = 0; a < c.atoms.size(); ++a) {
    const Vector3d f = c.cell.fractional(c.atoms[a].r), &force = s.forces->total[a];
    print(os, "    %-4s %14.10f %14.10f %14.10f  %13.8f %13.8f %13.8f%s\n", c.species[c.atoms[a].species].name.c_str(), f[0], f[1], f[2],
          force[0], force[1], force[2], in.relax.fixed[a] ? "  fixed" : "");
  }
  os << "End of step\n";
  os.flush();
}

void writeRelaxEnd(std::ostream& os, const Input& in, const Relaxation& r) {
  if (r.fresh) {
    const double difference = r.scf.energy.total() - r.constantSet;
    print(os, "\nRelaxed in %d steps with the plane waves of the starting cell; what follows is the relaxed cell with its own\n", r.steps);
    print(os, "Fresh plane waves: %zu for the density instead of %zu; energy %+.8f Hartree (%+.8f per atom), pressure %.3f kbar\n",
          r.system->density().size(), r.constantWaves, difference, difference / static_cast<double>(r.system->crystal().atoms.size()),
          r.stress->pressure() * kHartreeBohr3Kbar);
  } else if (r.converged) print(os, "\nRelaxed in %d steps; what follows belongs to the last one\n", r.steps);
  else print(os, "\nNOT RELAXED: %s\nWhat follows belongs to the best step so far\n", r.trouble.c_str());
  if (r.system)
    for (const std::string& w : collapseWarnings(in.crystal, r.system->crystal())) print(os, "WARNING: %s\n", w.c_str());
}

void writeStress(std::ostream& os, const Stress& s) {
  os << "\nStress (Hartree/bohr^3, then kbar; positive where the cell pushes outwards)\n";
  for (int a = 0; a < 3; ++a)
    print(os, "  %c %16.12f %16.12f %16.12f  %11.3f %11.3f %11.3f\n", "xyz"[a], s.total(a, 0), s.total(a, 1), s.total(a, 2),
          s.total(a, 0) * kHartreeBohr3Kbar, s.total(a, 1) * kHartreeBohr3Kbar, s.total(a, 2) * kHartreeBohr3Kbar);
  os << "End of stress\n";
  print(os, "Pressure             %.3f kbar = %.4f GPa\n", s.pressure() * kHartreeBohr3Kbar, s.pressure() * kHartreeBohr3Kbar / 10);
  print(os, "Largest correction for the density not fully converged: %.2e kbar\n", s.scf.cwiseAbs().maxCoeff() * kHartreeBohr3Kbar);
  print(os, "Time for the stress %.2f s\n", s.seconds);
}

namespace {

// "L", or "between Gamma and X" with the coordinates.
std::string place(const Input& in, const BandPath& path, std::size_t at) {
  const PathPoint& p = path.points[at];
  char b[80];
  std::snprintf(b, sizeof b, " (%.6f %.6f %.6f)", p.f[0], p.f[1], p.f[2]);
  if (p.corner >= 0) return in.path[p.corner].label + b;
  std::size_t before = at;
  while (path.points[before].corner < 0) --before;
  const int c = path.points[before].corner;
  return "between " + in.path[c].label + " and " + in.path[c + 1].label + b;
}

void writeEdges(std::ostream& os, const Input& in, const BandPath& path, int occupied) {
  const BandEdges g = bandEdges(path.bands, occupied);
  print(os, "  highest filled level  %11.5f eV  at ", g.top * kHartreeEv);
  os << place(in, path, g.topAt) << "\n";
  print(os, "  lowest empty level    %11.5f eV  at ", g.bottom * kHartreeEv);
  os << place(in, path, g.bottomAt) << "\n";
  print(os, "  smallest direct gap   %11.5f eV  at ", g.direct * kHartreeEv);
  os << place(in, path, g.directAt) << "\n";
  // The two edges may lie at different points of equal energy, hence energies
  // are compared and not points.
  if (g.gap() > 0)
    print(os, "  band gap              %11.5f eV, %s\n", g.gap() * kHartreeEv,
          g.direct - g.gap() < 1e-5 ? "direct" : "indirect");
  else os << "  no band gap: an empty band reaches below a filled one, so this is a metal or nearly one\n";
}

}  // namespace

void writePath(std::ostream& os, const Input& in, const PlaneWaveSystem& system, const ScfResult& scf, const BandPath& path, int spin) {
  const int occupied = system.occupied(spin);
  const double fermi = spin ? scf.fermiDown : scf.fermi;
  const char* which = system.spins() == 1 ? "" : spin ? ", spin down" : ", spin up";
  print(os, "\nBand structure%s: %zu points, %d bands, ", which, path.points.size(), static_cast<int>(path.bands[0].size()));
  if (system.metal()) print(os, "Fermi level %.5f eV\n", fermi * kHartreeEv);
  else print(os, "%d filled\n", occupied);
  os << "Per point: number, distance (1/bohr), k in units of the reciprocal lattice vectors, label; then energies (eV)\n";
  for (std::size_t k = 0; k < path.points.size(); ++k) {
    const PathPoint& p = path.points[k];
    print(os, "path %5zu %11.6f  %10.6f %10.6f %10.6f  ", k + 1, p.distance, p.f[0], p.f[1], p.f[2]);
    os << (p.corner >= 0 ? in.path[p.corner].label : "-") << "\n";
    const Eigen::VectorXd& e = path.bands[k];
    for (Eigen::Index b = 0; b < e.size(); ++b)
      print(os, "%11.5f%s", e[b] * kHartreeEv, (b % 8 == 7 || b + 1 == e.size()) ? "\n" : "");
  }
  os << "End of band structure\n";

  os << "\nOn this path" << which << "\n";
  int below = 0;          // bands that lie below the Fermi level everywhere
  if (system.metal()) {
    std::vector<int> crossing;
    for (Eigen::Index b = 0; b < path.bands[0].size(); ++b) {
      double low = 1e300, high = -1e300;
      for (const Eigen::VectorXd& e : path.bands) { low = std::min(low, e[b]); high = std::max(high, e[b]); }
      if (high <= fermi) ++below;
      else if (low < fermi) crossing.push_back(static_cast<int>(b) + 1);
    }
    os << "  bands that cross the Fermi level:";
    for (const int b : crossing) os << " " << b;
    os << (crossing.empty() ? " none\n" : "\n");
  }
  // Without a crossing the smeared crystal has a gap like any other.
  if ((!system.metal() && occupied) || (system.spins() == 1 && std::fabs(2 * below - system.crystal().electrons()) < 1e-6 && below < path.bands[0].size()))
    writeEdges(os, in, path, system.metal() ? below : occupied);
  const auto bad = std::count(path.converged.begin(), path.converged.end(), false);
  if (bad) print(os, "WARNING: the bands of %ld points did not converge\n", static_cast<long>(bad));
  print(os, "Time for the band structure %.2f s\n", path.seconds);
}

void writeDos(std::ostream& os, const Input& in, const PlaneWaveSystem& system, const ScfResult& scf, const Dos& d) {
  const auto& n = in.dos.grid;
  print(os, "\nDensity of states: %zu energies, %d x %d x %d k-points (%d calculated), %d bands, ", d.energy.size(), n[0], n[1], n[2],
        d.calculated, d.bands);
  if (in.dos.width > 0) print(os, "Gaussian width %.4f eV\n", in.dos.width * kHartreeEv);
  else os << "linear tetrahedra\n";
  os << "Energy (eV), states per eV and cell (both spins), states below the energy\n";
  for (std::size_t i = 0; i < d.energy.size(); ++i)
    print(os, "%12.5f %14.6f %14.6f\n", d.energy[i] * kHartreeEv, d.dos[i] / kHartreeEv, d.integral[i]);
  const int spins = system.spins();
  for (int s = 0; spins == 2 && s < 2; ++s) {
    print(os, "Spin %s: energy (eV), states per eV and cell, states below the energy\n", s ? "down" : "up");
    for (std::size_t i = 0; i < d.energy.size(); ++i)
      print(os, "%12.5f %14.6f %14.6f\n", d.energy[i] * kHartreeEv, d.spin[s].dos[i] / kHartreeEv, d.spin[s].integral[i]);
  }
  for (int s = 0; in.dos.projected && s < spins; ++s) {
    print(os, "Parts%s: energy (eV), then states per eV and cell in the orbitals of a site, and what no orbital holds\n",
          spins == 1 ? "" : s ? ", spin down" : ", spin up");
    os << " Energy";
    for (const std::string& label : d.labels) os << " " << label;
    os << " none\n";
    for (std::size_t i = 0; i < d.energy.size(); ++i) {
      print(os, "%12.5f", d.energy[i] * kHartreeEv);
      for (Eigen::Index c = 0; c < d.spin[s].parts.cols(); ++c)
        print(os, " %.6f", std::max(d.spin[s].parts(static_cast<Eigen::Index>(i), c) / kHartreeEv, 0.0));
      os << "\n";
    }
  }
  os << "End of density of states\n\n";
  if (system.metal() && spins == 2 && system.options().totalMoment) {
    print(os, "  states below the Fermi levels of the SCF, %.5f and %.5f eV: %.6f for %g electrons\n", scf.fermi * kHartreeEv,
          scf.fermiDown * kHartreeEv, d.atZero, system.crystal().electrons());
    print(os, "  Fermi levels on this grid  %.5f eV (up), %.5f eV (down), density of states there %.6f per eV\n", d.fermi * kHartreeEv,
          d.fermiDown * kHartreeEv, d.atFermi / kHartreeEv);
  } else if (system.metal()) {
    print(os, "  states below the Fermi level of the SCF, %.5f eV: %.6f for %g electrons\n", scf.fermi * kHartreeEv, d.atZero,
          system.crystal().electrons());
    print(os, "  Fermi level on this grid  %.5f eV, density of states there %.6f per eV\n", d.fermi * kHartreeEv, d.atFermi / kHartreeEv);
  } else if (d.bottom > d.top) {
    // One regular line: the zero of a density of states without a path or a Fermi level.
    print(os, "  highest filled level on this grid %.5f eV, lowest empty level %.5f eV, gap %.5f eV; %.6f states below it for %g electrons\n",
          d.top * kHartreeEv, d.bottom * kHartreeEv, (d.bottom - d.top) * kHartreeEv, d.atZero, system.crystal().electrons());
  } else os << "  no gap on this grid: a metal or nearly one, which needs a smearing\n";
  if (d.energy.back() > d.complete + in.dos.step)
    print(os, "WARNING: above %.3f eV bands are missing that were not calculated; raise 'dos_bands'\n", d.complete * kHartreeEv);
  if (d.unconverged) print(os, "WARNING: the bands of %d points did not converge\n", d.unconverged);
  if (in.dos.projected) {
    print(os, "\nFilled states in the orbitals of the atoms (electrons%s)\n", spins == 2 ? "; spin up, spin down" : "");
    const Crystal& c = system.crystal();
    for (std::size_t p = 0; p < d.shells.size(); ++p) {
      const Shell& at = d.shells[p];
      const Eigen::Index row = static_cast<Eigen::Index>(p);
      if (!p || at.atom != d.shells[p - 1].atom) print(os, "%s%5d %-4s", p ? "\n" : "", at.atom + 1, c.species[c.atoms[at.atom].species].name.c_str());
      print(os, "  %c %9.5f", "spdf"[at.l], d.spin[0].held[row]);
      if (spins == 2) print(os, " %9.5f", d.spin[1].held[row]);
    }
    print(os, "\n  spilling (filled states that no orbital holds) %.3f %%\n", 100 * d.spilled);
    print(os, "Time for the parts of the density of states %.2f s\n", d.projectionSeconds);
  }
  print(os, "Time for the density of states %.2f s\n", d.seconds);
}

}  // namespace pw
