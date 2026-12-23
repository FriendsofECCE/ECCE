#include "output.hpp"
#include "util/VibFrequency.H"
#include "localise.hpp"
#include "polar.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <map>
#include <ostream>
#ifdef _OPENMP
#include <omp.h>
#endif

namespace qm {

std::vector<std::string> ao_labels(const Basis& b, const Molecule* full) {
  const std::vector<int> idx = full ? full->real_atoms() : std::vector<int>();
  static const char* sph[][9] = {
      {"s"}, {"px", "py", "pz"},
      {"dxy", "dyz", "dz2", "dxz", "dx2y2"},
      {"fy3x2", "fxyz", "fyz2", "fz3", "fxz2", "fzx2y2", "fx3"},
      {"g-4", "g-3", "g-2", "g-1", "g0", "g+1", "g+2", "g+3", "g+4"}};
  std::vector<std::string> out(b.nbf());
  std::map<std::pair<int, int>, int> count;  // (atom, l) -> shells so far
  for (const Shell& s : b.shells()) {
    int n = ++count[{s.atom, s.l}];
    for (int k = 0; k < s.nao; ++k) {
      std::string t;
      if (b.spherical() && s.l <= 4) t = sph[s.l][k];
      else if (!b.spherical() && s.l <= 1) t = s.l == 0 ? "s" : std::string("p") + "xyz"[k];
      else if (!b.spherical()) {
        int idx = 0;
        for (int lx = s.l; lx >= 0 && t.empty(); --lx)
          for (int ly = s.l - lx; ly >= 0; --ly, ++idx)
            if (idx == k) {
              t = std::string(1, "spdfghik"[s.l]) + std::string(lx, 'x') + std::string(ly, 'y') + std::string(s.l - lx - ly, 'z');
              break;
            }
      } else t = std::string(1, "spdfghik"[s.l]) + std::to_string(k - s.l);
      out[s.ao0 + k] = std::to_string(full ? idx[s.atom] : s.atom) + element_symbol(b.molecule().atoms[s.atom].Z) + " " + std::to_string(n) + t;
    }
  }
  return out;
}

static const char* ref_name(Reference r, bool dft) {
  switch (r) {
    case Reference::Restricted: return dft ? "rks" : "rhf";
    case Reference::Unrestricted: return dft ? "uks" : "uhf";
    default: return dft ? "roks" : "rohf";
  }
}

void write_opt_step(std::ostream& os, const OptStep& st) {
  os << std::setprecision(12) << std::fixed;
  os << "opt_step " << st.index << "\n";
  os << "energy_step " << st.energy << "\n";
  if (st.scf_iterations > 0)
    os << "scf_iterations " << st.scf_iterations << "\nscf_converged " << (st.scf_converged ? 1 : 0) << "\n";
  os << std::scientific << std::setprecision(4);
  os << "opt_criteria max_gradient " << st.max_grad << " rms_gradient " << st.rms_grad << " max_step " << st.max_step
     << " rms_step " << st.rms_step << " energy_change " << st.d_energy << "\n";
  os << std::fixed << std::setprecision(10);
  os << "begin geometry  # index symbol x y z (angstrom)\n";
  for (size_t a = 0; a < st.mol.atoms.size(); ++a)
    os << a + 1 << " " << element_symbol(st.mol.atoms[a].Z) << " " << st.mol.atoms[a].x[0] * kBohrToAngstrom << " "
       << st.mol.atoms[a].x[1] * kBohrToAngstrom << " " << st.mol.atoms[a].x[2] * kBohrToAngstrom << "\n";
  os << "end geometry\n";
  os << "begin gradient  # index symbol dE/dx dE/dy dE/dz (hartree/bohr)\n";
  for (size_t a = 0; a < st.mol.atoms.size(); ++a)
    os << a + 1 << " " << element_symbol(st.mol.atoms[a].Z) << " " << st.grad[3 * a] << " " << st.grad[3 * a + 1] << " "
       << st.grad[3 * a + 2] << "\n";
  os << "end gradient\n";
  os.flush();
}

void write_scan_table(std::ostream& os, const std::vector<ScanPointOut>& pts, bool bond) {
  char b[160];
  os << "begin scan_table  # point value energy(hartree) converged; unit " << (bond ? "angstrom" : "degree") << "\n";
  for (size_t i = 0; i < pts.size(); ++i) {
    std::snprintf(b, sizeof b, "%zu %.6f %.12f %s\n", i + 1, pts[i].value, pts[i].energy, pts[i].converged ? "yes" : "no");
    os << b;
  }
  os << "end scan_table\n";
  os.flush();
}

// begin NAME has been written with the block's comment.
static void write_block_geometry(std::ostream& os, const char* name, const Molecule& mol) {
  char b[160];
  for (size_t a = 0; a < mol.atoms.size(); ++a) {
    std::snprintf(b, sizeof b, "%zu %s %.10f %.10f %.10f\n", a + 1, element_symbol(mol.atoms[a].Z),
                  mol.atoms[a].x[0] * kBohrToAngstrom, mol.atoms[a].x[1] * kBohrToAngstrom, mol.atoms[a].x[2] * kBohrToAngstrom);
    os << b;
  }
  os << "end " << name << "\n";
  os.flush();
}

void write_scan_geometry(std::ostream& os, int point, double value, const Molecule& mol) {
  char b[160];
  std::snprintf(b, sizeof b, "begin scan_geometry  # point %d value %.6f; index symbol x y z (angstrom)\n", point, value);
  os << b;
  write_block_geometry(os, "scan_geometry", mol);
}

void write_ts_path(std::ostream& os, const std::vector<Molecule>& images, const std::vector<double>& s,
                   const std::vector<double>& energy) {
  char b[160];
  os << "begin ts_path  # point s(bohr) energy(hartree) relative(kcal/mol); from reactant to product\n";
  for (size_t i = 0; i < energy.size(); ++i) {
    std::snprintf(b, sizeof b, "%zu %.6f %.12f %.3f\n", i + 1, s[i], energy[i], (energy[i] - energy[0]) * 627.509474);
    os << b;
  }
  os << "end ts_path\n";
  for (size_t i = 0; i < images.size(); ++i) {
    os << "begin ts_path_geometry  # point " << i + 1 << "; index symbol x y z (angstrom)\n";
    write_block_geometry(os, "ts_path_geometry", images[i]);
  }
}

void write_irc_table(std::ostream& os, const std::vector<IrcPoint>& path) {
  char b[160];
  os << "begin irc_table  # point s(bohr*sqrt(amu)) energy(hartree); the TS is s = 0\n";
  for (size_t i = 0; i < path.size(); ++i) {
    std::snprintf(b, sizeof b, "%zu %.6f %.12f\n", i + 1, path[i].s, path[i].energy);
    os << b;
  }
  os << "end irc_table\n";
  os.flush();
}

void write_irc_geometries(std::ostream& os, const std::vector<IrcPoint>& path) {
  char b[160];
  for (size_t i = 0; i < path.size(); ++i) {
    std::snprintf(b, sizeof b, "begin irc_geometry  # point %zu s %.6f; index symbol x y z (angstrom)\n", i + 1, path[i].s);
    os << b;
    const Molecule& mol = path[i].mol;
    for (size_t a = 0; a < mol.atoms.size(); ++a) {
      std::snprintf(b, sizeof b, "%zu %s %.10f %.10f %.10f\n", a + 1, element_symbol(mol.atoms[a].Z),
                    mol.atoms[a].x[0] * kBohrToAngstrom, mol.atoms[a].x[1] * kBohrToAngstrom, mol.atoms[a].x[2] * kBohrToAngstrom);
      os << b;
    }
    os << "end irc_geometry\n";
  }
  os.flush();
}

// A MOM result keeps its doubly occupied orbitals ahead of the singly occupied
// ones, so its energies can descend; readers (MO table, diagram) expect them
// ascending.  Sort by energy, each orbital keeping its occupations.
struct EnergyOrder {
  Vec eps, occ_a, occ_b;
  Mat C;
};

EnergyOrder energy_order(const ScfResult& r) {
  const int n = static_cast<int>(r.eps_a.size());
  std::vector<int> idx(n);
  for (int i = 0; i < n; ++i) idx[i] = i;
  if (r.reference == Reference::RestrictedOpen)
    std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) { return r.eps_a(a) < r.eps_a(b); });
  EnergyOrder o;
  o.eps.resize(n); o.occ_a.resize(n); o.occ_b.resize(n);
  o.C.resize(r.C_a.rows(), n);
  for (int i = 0; i < n; ++i) {
    o.eps(i) = r.eps_a(idx[i]);
    o.occ_a(i) = r.occ_a(idx[i]);
    o.occ_b(i) = r.occ_b(idx[i]);
    o.C.col(i) = r.C_a.col(idx[i]);
  }
  return o;
}

PointOrbitals point_orbitals(const ScfResult& r) {
  PointOrbitals o;
  o.restricted = r.reference != Reference::Unrestricted;
  o.eps_a = r.eps_a; o.eps_b = r.eps_b;
  o.occ_a = r.occ_a; o.occ_b = r.occ_b;
  o.C_a = r.C_a; o.C_b = r.C_b;
  if (r.reference == Reference::RestrictedOpen) {
    const EnergyOrder s = energy_order(r);
    o.eps_a = o.eps_b = s.eps;
    o.occ_a = s.occ_a; o.occ_b = s.occ_b;
    o.C_a = o.C_b = s.C;
  }
  return o;
}

void write_point_orbitals(std::ostream& os, int point, const PointOrbitals& o) {
  char b[64];
  auto block = [&](const char* spin, const Vec& eps, const Vec& occ, const Vec* occ2, const Mat& C) {
    const int n = static_cast<int>(eps.size());
    os << "begin point_orbitals " << spin << "  # point " << point << "; index energy(hartree) occupation\n";
    for (int i = 0; i < n; ++i) {
      std::snprintf(b, sizeof b, "%d %.12g %.6g\n", i + 1, eps(i), occ2 ? occ(i) + (*occ2)(i) : occ(i));
      os << b;
    }
    os << "end point_orbitals\n";
    os << "begin point_mo_coefficients " << spin << "  # point " << point << "; one line per MO: index then nbf coefficients\n";
    for (int i = 0; i < C.cols(); ++i) {
      os << i + 1;
      for (int k = 0; k < C.rows(); ++k) {
        std::snprintf(b, sizeof b, " %.10g", C(k, i));
        os << b;
      }
      os << "\n";
    }
    os << "end point_mo_coefficients\n";
  };
  if (o.restricted) block("restricted", o.eps_a, o.occ_a, &o.occ_b, o.C_a);
  else {
    block("alpha", o.eps_a, o.occ_a, nullptr, o.C_a);
    block("beta", o.eps_b, o.occ_b, nullptr, o.C_b);
  }
  os.flush();
}

void write_progress_irc(std::ostream& os, int point, int points) {
  os << "progress irc point=" << point << "/" << points << "\n";
  os.flush();
}

void write_progress_path(std::ostream& os, int point, int points) {
  os << "progress path point=" << point << "/" << points << "\n";
  os.flush();
}

void write_progress_scan(std::ostream& os, int point, int points) {
  os << "progress scan point=" << point << "/" << points << "\n";
  os.flush();
}

// Fixed formats, so the monitor's lines do not depend on the stream's state.
static std::string sci(double v, int digits = 2) {
  char b[32];
  std::snprintf(b, sizeof b, "%.*e", digits, v);
  return b;
}

static std::string fix(double v) {
  char b[32];
  std::snprintf(b, sizeof b, "%.10f", v);
  return b;
}

std::string second_start_note(const ScfResult& r) {
  char b[200];
  if (r.lower_by > 0)
    std::snprintf(b, sizeof b, "gap %.3f Eh; a solution %.6f Eh (%.1f kJ/mol) lower was found and kept", r.first_gap, r.lower_by, r.lower_by * 2625.4996);
  else std::snprintf(b, sizeof b, "gap %.3f Eh; no lower solution found", r.first_gap);
  return b;
}

std::string broken_symmetry_note(const ScfResult& r, bool elsewhere) {
  using Broken = ScfResult::Broken;
  const std::string where = elsewhere ? ", at the geometry where it was looked for" : "";
  char b[200];
  switch (r.broken) {
    case Broken::Kept:
      if (std::isnan(r.energy_closed)) return "kept; the closed-shell solution did not converge" + where;
      std::snprintf(b, sizeof b, "kept; %.6f Eh (%.1f kJ/mol) below the closed-shell solution (%.8f Eh)", r.broken_by, r.broken_by * 2625.4996, r.energy_closed);
      return b + where;
    case Broken::None: return "none found lower; the closed-shell solution was kept" + where;
    case Broken::NotConverged: return "its SCF did not converge; the closed-shell solution was kept" + where;
    case Broken::Given: return "kept from the starting orbitals; not compared with the closed-shell solution";
    case Broken::Lost: return "found at first, but gone at the last geometry; the run ended closed-shell";
    case Broken::NotSinglet: return "not looked for: it needs multiplicity 1 and unrestricted orbitals";
    case Broken::NotAsked: break;
  }
  return "";
}

void write_progress_scf(std::ostream& os, const ScfCycle& c, const ScfOptions& opt) {
  os << "progress scf cycle=" << c.cycle << " energy=" << fix(c.energy);
  if (!std::isnan(c.dE)) os << " dE=" << sci(c.dE) << "/" << sci(opt.conv_energy, 0);
  os << " grad=" << sci(c.grad) << "/" << sci(opt.conv_grad, 0);
  if (c.converged) os << " converged=yes";
  if (c.by_plateau) os << " criterion=energy_plateau";
  os << "\n";
  os.flush();
}

void write_progress_scf_failed(std::ostream& os, int cycles) {
  os << "progress scf cycle=" << cycles << " converged=no\n";
  os.flush();
}

void write_progress_opt(std::ostream& os, const OptStep& st, const OptOptions& opt) {
  os << "progress opt step=" << st.index << " energy=" << fix(st.energy) << " maxgrad=" << sci(st.max_grad) << "/"
     << sci(opt.max_grad, 0) << " rmsgrad=" << sci(st.rms_grad) << "/" << sci(opt.rms_grad, 0)
     << " maxstep=" << sci(st.max_step) << "/" << sci(opt.max_step, 0) << " rmsstep=" << sci(st.rms_step) << "/"
     << sci(opt.rms_step, 0);
  if (st.index > 1) os << " dE=" << sci(st.d_energy) << "/" << sci(opt.d_energy, 0);
  os << "\n";
  os.flush();
}

void write_progress_opt_end(std::ostream& os, int step, bool converged) {
  os << "progress opt step=" << step << " converged=" << (converged ? "yes" : "no") << "\n";
  os.flush();
}

// An analytic Hessian is one step with no count to show, so it names its kind
// and has no point; the finite-difference run counts displaced geometries.
void write_progress_freq(std::ostream& os, int point, int points, bool analytic) {
  if (analytic)
    os << "progress freq kind=analytic point=" << point << "/" << points << "\n";
  else
    os << "progress freq kind=numerical point=" << point << "/" << points << "\n";
  os.flush();
}

// Every line repeats kind: a changed point clears the stage's other fields.
void write_progress_hessian(std::ostream& os, int done, int total, int pass, bool assembling) {
  os << "progress freq kind=analytic point=" << done << "/" << total << " pass=" << pass;
  if (assembling) os << " phase=assemble";
  os << "\n";
  os.flush();
}

void write_progress_freq_end(std::ostream& os, int points, const FrequencyOutput& f) {
  const int imag = f.vib.n_imaginary;
  int real = 0;
  for (double nu : f.vib.freq)
    if (VibFrequency::isReal(nu)) ++real;
  if (f.step == 0)
    os << "progress freq kind=analytic done=yes real=";
  else
    os << "progress freq kind=numerical point=" << points << "/" << points << " done=yes real=";
  os << real << " imaginary=" << imag << " zpe=" << fix(f.thermo.zpe) << "\n";
  os.flush();
}

// Every mode of the 3N is listed, the translations and rotations first with
// frequency and intensity 0 (as ORCA does), so the lists line up row by row.
static void write_frequency_blocks(std::ostream& os, const FrequencyOutput& f, const Molecule& mol, double e_el) {
  const VibResult& v = f.vib;
  const int n = 3 * static_cast<int>(mol.atoms.size()), ntr = v.ntransrot;
  os << std::fixed << std::setprecision(12);
  os << "hessian_step " << f.step << "\n";
  os << "max_gradient " << std::scientific << std::setprecision(4) << f.max_gradient << std::fixed << std::setprecision(12) << "\n";
  os << "vib_transrot " << ntr << "\n";
  os << "vib_imaginary " << v.n_imaginary << "\n";
  os << "begin transrot_residual  # smallest frequencies (cm-1) before projection\n";
  os << std::setprecision(4);
  for (double x : v.residual) os << x << "\n";
  os << "end transrot_residual\n";
  os << "begin vibrations  # index frequency(cm-1) ir_intensity(km/mol); imaginary frequencies are negative\n";
  for (int i = 0; i < n; ++i) {
    const bool real = i >= ntr;
    os << i + 1 << " " << (real ? v.freq[i - ntr] : 0.0) << " " << (real ? v.ir[i - ntr] : 0.0) << "\n";
  }
  os << "end vibrations\n";
  os << "begin normal_modes  # index then x y z of every atom, Cartesian displacements of unit length\n";
  os << std::setprecision(8);
  for (int i = 0; i < n; ++i) {
    os << i + 1;
    for (int k = 0; k < n; ++k) os << " " << (i >= ntr ? v.modes(k, i - ntr) : 0.0);
    os << "\n";
  }
  os << "end normal_modes\n";
  // For the stored HESSIAN result; a larger system would make every output heavy.
  if (n <= 3 * 200 && static_cast<int>(f.hessian.rows()) == n && static_cast<int>(f.hessian.cols()) == n) {
    os << "begin hessian  # upper triangle row by row, hartree/bohr^2, atoms and orientation as the geometry of the run\n";
    os << std::scientific << std::setprecision(10);
    for (int i = 0; i < n; ++i) {
      for (int j = i; j < n; ++j) os << (j > i ? " " : "") << f.hessian(i, j);
      os << "\n";
    }
    os << "end hessian\n" << std::fixed << std::setprecision(8);
  }
  if (!v.raman.empty()) {
    os << "begin raman  # index activity(A^4/amu) depolarization_ratio, rows as in vibrations\n";
    os << std::setprecision(6);
    for (int i = 0; i < n; ++i) {
      const bool real = i >= ntr;
      os << i + 1 << " " << (real ? v.raman[i - ntr] : 0.0) << " " << (real ? v.depol[i - ntr] : 0.0) << "\n";
    }
    os << "end raman\n";
    os << std::setprecision(12);
  }
  const Thermo& t = f.thermo;
  os << std::setprecision(12);
  os << "thermo_temperature " << t.temperature << "\nthermo_pressure_atm " << t.pressure << "\n";
  os << "symmetry_number " << t.symmetry_number << "\n";
  os << "zero_point_energy " << t.zpe << "\n";
  os << "thermal_energy " << e_el + t.e_thermal << "\n";
  os << "enthalpy " << e_el + t.enthalpy_corr << "\n";
  os << "entropy_ts " << t.ts << "\n";
  os << "gibbs_energy " << e_el + t.gibbs_corr << "\n";
  os << std::setprecision(10);
  os << "entropy_translation " << t.s_trans << "\nentropy_rotation " << t.s_rot << "\nentropy_vibration " << t.s_vib
     << "\nentropy_electronic " << t.s_elec << "\n";
}

// Wavelength of an excitation; 0 when the state is not above the ground state.
static double wavelength_nm(double hartree) {
  return hartree > 0 ? 1239.841984 / (hartree * kHartreeToEv) : 0.0;
}

static void write_excited(std::ostream& os, const ExcitedOutput& x) {
  os << "excited_states_method " << x.method << "\n";
  os << "excited_states_converged " << (x.converged ? "yes" : "no") << "\n";
  bool below = false;
  for (const ExcitedState& s : x.states) below = below || s.energy <= 0;
  if (below)
    os << "excited_states_note a state lies below the " << (x.unrestricted ? "ground state found: that is" : "closed-shell ground state: the closed shell is")
       << " not the lowest solution, so these energies are not to be trusted\n";
  for (const bool triplet : {false, true})
    if (triplet ? x.unstable_triplet : x.unstable) {
      if (x.unrestricted) {
        os << "excited_states_note no states: the lowest has an imaginary energy, because the ground state found is not stable "
              "and another solution lies lower; excited_method tda still gives states\n";
        continue;
      }
      os << "excited_states_note no " << (triplet ? "triplet" : "singlet")
         << " states: the lowest has an imaginary energy, because the closed-shell ground state is not stable and "
         << (triplet ? "an unrestricted one lies lower" : "another solution lies lower")
         << "; excited_method tda still gives states\n";
    }
  const bool s2 = x.unrestricted && !x.states.empty() && !std::isnan(x.states[0].s2);
  if (x.unrestricted && !s2 && !x.states.empty())
    os << "excited_states_note <S^2> of the states is not given with excited_method full\n";
  os << "begin excited_states  # index spin energy(hartree) energy(eV) wavelength(nm) oscillator_strength "
        "transition_dipole x y z (a.u.)" << (s2 ? " <S^2>" : "") << "\n";
  int n = 0;
  auto zero = [](double d) { return std::fabs(d) < 5e-9 ? 0.0 : d; };  // no "-0.00000000"
  for (const ExcitedState& s : x.states) {
    os << ++n << (x.unrestricted ? " unrestricted " : s.triplet ? " triplet " : " singlet ") << std::setprecision(8) << s.energy << " "
       << std::setprecision(5) << s.energy * kHartreeToEv << " " << std::setprecision(2) << wavelength_nm(s.energy) << " "
       << std::setprecision(8) << s.strength << " " << zero(s.dipole[0]) << " " << zero(s.dipole[1]) << " " << zero(s.dipole[2]);
    if (s2) os << " " << std::setprecision(4) << s.s2;
    os << "\n";
  }
  os << "end excited_states\n";
  const char* const spin[] = {x.unrestricted ? "a" : "", "b"};  // after an orbital number
  os << "begin excited_transitions  # state from_orbital to_orbital coefficient weight, weights of 0.01 and above\n";
  n = 0;
  for (const ExcitedState& s : x.states) {
    ++n;
    for (const ExcitedPair& p : s.pairs)
      os << n << " " << p.from + 1 << spin[p.spin] << " " << p.to + 1 << spin[p.spin] << " " << std::setprecision(6) << p.coefficient << " "
         << p.coefficient * p.coefficient << "\n";
  }
  os << "end excited_transitions\n" << std::setprecision(12);
}

// The SCF step by step (keyword trace).  Hartree; the change of the first step
// is written as 0.
static void write_scf_trace(std::ostream& os, const ScfResult& r, const FunctionalSpec& f) {
  if (r.steps.empty()) return;
  char buf[320];
  os << "begin scf_trace  # hartree; step one_electron coulomb exact_exchange xc nuclear solvent dispersion total change max_gradient\n";
  // What the equations hold: the method, its exact exchange (short range, long
  // range, omega in 1/bohr) and the parts of the functional.
  os << "method " << (f.is_hf() ? "hf " : "dft ") << f.name << " "
     << (r.reference == Reference::Unrestricted ? "unrestricted" : r.reference == Reference::RestrictedOpen ? "restricted-open" : "restricted") << "\n";
  std::snprintf(buf, sizeof buf, "exact_exchange %.8g %.8g %.8g\n", f.exx, f.exx + f.lr, f.omega);
  os << buf;
  for (const XcPart& p : xc_composition(f)) {
    std::snprintf(buf, sizeof buf, "part %.8g %d ", p.weight, p.id);
    os << buf << p.kind << " " << p.name << "\n";
  }
  int it = 0;
  for (const ScfStep& s : r.steps) {
    ++it;
    std::snprintf(buf, sizeof buf, "step %d %.10f %.10f %.10f %.10f %.10f %.10f %.10f %.10f %.4e %.4e\n", it, s.e_one, s.e_coulomb,
                  s.e_exchange_hf, s.e_xc, s.e_nuc, s.e_solvent, s.e_disp, s.energy, it > 1 ? s.dE : 0.0, s.grad);
    os << buf;
  }
  const bool two = r.reference == Reference::Unrestricted;
  for (int spin = 0; spin < (two ? 2 : 1); ++spin) {
    const int n = static_cast<int>(r.steps[0].eps_a.size());
    const int homo = std::max(1, spin ? r.nbeta : r.nalpha);
    const int lo = std::max(1, homo - 4), hi = std::min(n, homo + 4);
    const char* name = !two ? "restricted" : spin ? "beta" : "alpha";
    os << "orbitals " << name;
    for (int i = lo; i <= hi; ++i) os << " " << i;
    os << "\noccupations " << name;
    for (int i = lo; i <= hi; ++i) os << " " << (two ? (i <= (spin ? r.nbeta : r.nalpha)) : (i <= r.nalpha) + (i <= r.nbeta));
    os << "\n";
    it = 0;
    for (const ScfStep& s : r.steps) {
      os << "levels " << name << " " << ++it;
      for (int i = lo; i <= hi; ++i) {
        std::snprintf(buf, sizeof buf, " %.6f", (spin ? s.eps_b : s.eps_a)(i - 1));
        os << buf;
      }
      os << "\n";
    }
  }
  os << "end scf_trace\n";
}

void write_text_output(std::ostream& os, const Input& in, const Basis& b, const ScfResult& r, double seconds,
                       const OptResult* opt, const FrequencyOutput* freq, const ChargeSets* charges,
                       const Molecule* full_mol, const PolarOutput* polar, bool more_follows,
                       const ExcitedOutput* excited) {
  const bool dft = in.scf.method != "hf";
  const bool restricted = r.reference != Reference::Unrestricted;
  const Molecule& mol = b.molecule();
  const Molecule& allat = full_mol ? *full_mol : mol;   // with dummy atoms
  const std::vector<int> real = allat.real_atoms();
  // per-real-atom values to one per atom of allat (dummy atoms: 0)
  auto spread = [&](const std::vector<double>& q) {
    std::vector<double> o(allat.atoms.size(), 0.0);
    for (size_t i = 0; i < real.size() && i < q.size(); ++i) o[real[i]] = q[i];
    return o;
  };
  os << std::setprecision(12) << std::fixed;
  os << "# ecce-qm output, format version 1\n";
  os << "format_version 1\n";
  os << "program ecce-qm 0.1\n";
  os << "title " << in.title << "\n";
  static const char* kRunNames[] = {"energy", "gradient", "optimize", "frequency", "optfreq", "ts", "irc"};
  os << "runtype " << kRunNames[static_cast<int>(in.runtype)] << "\n";
  os << "method " << in.scf.method << "\n";
  os << "reference " << ref_name(r.reference, dft) << "\n";
  os << "basis " << in.basis << "\n";
  if (!r.fitting_set.empty())  // Coulomb and exact exchange (RI-JK); energy_total is the fitted one
    os << "density_fitting " << r.fitting_set << "  # " << r.fitting_functions << " functions\n";
  // Another SCF solution within reach: exact exchange widens the gap, so the
  // limit grows with it (H2 at 2.5 A: 0.14 with Hartree-Fock, 0.09 with B3LYP;
  // ordinary molecules are above 0.4 and 0.17).
  if (!r.fitting_set.empty() && r.reference != Reference::RestrictedOpen) {
    const double gap = r.frontier_gap;
    if (gap < small_gap_limit(in.scf.method))
      os << "density_fitting_note small gap between occupied and empty orbitals (" << std::setprecision(3) << gap << std::setprecision(12)
         << " Eh): another SCF solution is possible; the same run without density fitting would check it\n";
  }
  os << "spherical " << (b.spherical() ? "true" : "false") << "\n";
  if (dft) os << "grid " << in.scf.grid_radial << " " << in.scf.grid_angular << "\n";
  os << "charge " << mol.charge << "\n";
  os << "multiplicity " << mol.multiplicity << "\n";
  os << "nbf " << b.nbf() << "\n";
  os << "nalpha " << r.nalpha << "\nnbeta " << r.nbeta << "\n";
  os << "converged " << (r.converged ? "yes" : "no") << "\n";
  if (r.converged && !r.convergence_note.empty()) os << "convergence_note " << r.convergence_note << "\n";
  if (!r.atom_configuration.empty()) os << "atom_configuration " << r.atom_configuration << "\n";
  if (r.atom_starts > 1) os << "atom_configurations_compared " << r.atom_starts << "\n";
  if (r.second_start) os << "second_start " << second_start_note(r) << "\n";
  else if (!in.read_orbitals.empty() && r.frontier_gap < small_gap_limit(in.scf.method))
    os << "second_start not made: the run began from given orbitals and keeps their state\n";
  if (r.broken != ScfResult::Broken::NotAsked)
    os << "broken_symmetry "
       << broken_symmetry_note(r, in.runtype != RunType::Energy && in.runtype != RunType::Gradient && in.runtype != RunType::Frequency) << "\n";
  os << "iterations " << r.iterations << "\n";
  if (opt) {
    os << "opt_converged " << (opt->converged ? "yes" : "no") << "\n";
    os << "opt_evaluations " << opt->evaluations << "\n";
  }
  os << "energy_total " << r.energy << "\n";
  os << "energy_nuclear " << r.e_nuc << "\n";
  os << "energy_one_electron " << r.e_one << "\n";
  os << "energy_coulomb " << r.e_coulomb << "\n";
  os << "energy_exchange_hf " << r.e_exchange_hf << "\n";
  os << "energy_xc " << r.e_xc << "\n";
  if (dft) os << "grid_electrons " << r.xc_electrons << "\n";
  if (!in.scf.dispersion.empty())  // already in energy_total
    os << "dispersion D3(BJ)\nenergy_dispersion " << r.e_disp << "\n";
  if (in.scf.solvent_eps > 0) {
    // Polarisation energy of the medium (q.V/2), already in energy_total.
    os << "solvent " << in.solvent << "\nsolvent_epsilon " << in.scf.solvent_eps << "\n";
    os << "solvation_energy " << r.e_solvent << "\nsolvation_energy_kjmol " << r.e_solvent * 2625.4996394799 << "\n";
    char eb[32];
    std::snprintf(eb, sizeof eb, "%.1f", in.scf.solvent_eps);
    std::string nm = in.solvent;
    if (nm == "epsilon") nm = std::string("\xCE\xB5 = ") + eb;
    else nm[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(nm[0])));
    os << "solvent_model CPCM, " << nm << "\n";
  }
  // A closed-shell restricted run has <S^2> = 0 by construction, so it is
  // not listed (#390); open-shell runs (ROHF/ROKS and UHF/UKS) keep it.
  if (r.reference != Reference::Restricted)
    os << "s_squared " << r.s2 << "\ns_squared_ideal " << 0.25 * (r.nalpha - r.nbeta) * (r.nalpha - r.nbeta + 2) << "\n";
  const double* dp = r.dipole_rep;
  os << "dipole_au " << dp[0] << " " << dp[1] << " " << dp[2] << "\n";
  double dn = std::sqrt(dp[0] * dp[0] + dp[1] * dp[1] + dp[2] * dp[2]);
  os << "dipole_debye " << dp[0] * kDebyePerAu << " " << dp[1] * kDebyePerAu << " "
     << dp[2] * kDebyePerAu << " " << dn * kDebyePerAu << "\n";
  os << "dipole_origin " << (r.dipole_origin_kind.empty() ? "independent" : r.dipole_origin_kind) << " "
     << r.dipole_origin[0] * kBohrToAngstrom << " " << r.dipole_origin[1] * kBohrToAngstrom << " "
     << r.dipole_origin[2] * kBohrToAngstrom << "  # angstrom\n";
  os << "wall_seconds " << std::setprecision(2) << seconds << std::setprecision(12) << "\n";
#ifdef _OPENMP
  os << "threads " << omp_get_max_threads() << "\n";
#else
  os << "threads 1\n";
#endif
  os << "begin atoms  # index symbol Z x y z (angstrom) mulliken_net_charge [ghost]\n";
  const std::vector<double> mull = spread(r.mulliken);
  for (size_t a = 0; a < allat.atoms.size(); ++a)
    os << a << " " << element_symbol(allat.atoms[a].basis_Z()) << " " << allat.atoms[a].Z << " "
       << allat.atoms[a].x[0] * kBohrToAngstrom << " " << allat.atoms[a].x[1] * kBohrToAngstrom << " "
       << allat.atoms[a].x[2] * kBohrToAngstrom << " " << mull[a] << (allat.atoms[a].ghost() ? " ghost" : "") << "\n";
  os << "end atoms\n";
  if (!b.ecps().empty()) {
    os << "begin core_potentials  # index symbol electrons_replaced nuclear_charge_seen\n";
    for (size_t a = 0; a < allat.atoms.size(); ++a)
      if (allat.atoms[a].core)
        os << a << " " << element_symbol(allat.atoms[a].Z) << " " << allat.atoms[a].core << " " << allat.atoms[a].nuclear_charge() << "\n";
    os << "end core_potentials\n";
  }
  if (charges) {
    auto block = [&](const char* name, const std::vector<double>& qreal, int npts) {
      if (qreal.empty()) return;
      const std::vector<double> q = spread(qreal);
      os << "begin charges " << name << "  # index symbol net_charge";
      if (npts) os << "  (" << npts << " fit points)";
      os << "\n";
      for (size_t a = 0; a < q.size(); ++a) os << a << " " << element_symbol(allat.atoms[a].Z) << " " << q[a] << "\n";
      os << "end charges\n";
    };
    block("loewdin", charges->loewdin, 0);
    block("chelpg", charges->chelpg, charges->chelpg_points);
    block("mk", charges->mk, charges->mk_points);
  }
  write_scf_trace(os, r, functional_by_name(in.scf.method));
  os << "begin bond_orders mayer  # index index symbol symbol distance(angstrom) order, orders above 0.1\n";
  for (const BondOrder& o : mayer_bond_orders(mol, b, r)) {
    const Atom &p = mol.atoms[o.a], &q = mol.atoms[o.b];
    const double d = std::hypot(p.x[0] - q.x[0], p.x[1] - q.x[1], p.x[2] - q.x[2]);
    os << real[o.a] << " " << real[o.b] << " " << element_symbol(p.basis_Z()) << " " << element_symbol(q.basis_Z())
       << " " << d * kBohrToAngstrom << " " << o.order << "\n";
  }
  os << "end bond_orders\n";
  auto labels = ao_labels(b, full_mol);
  os << "begin ao_labels  # index label, order of the MO coefficients\n";
  for (int i = 0; i < b.nbf(); ++i) os << i + 1 << " " << labels[i] << "\n";
  os << "end ao_labels\n";
  auto spin_block = [&](const char* spin, const Vec& eps, const Vec& occa, const Vec& occb, const Mat& C, bool total_occ) {
    os << "begin orbitals " << spin << "  # index energy(hartree) occupation\n";
    for (int i = 0; i < b.nbf(); ++i)
      os << i + 1 << " " << eps(i) << " " << (total_occ ? occa(i) + occb(i) : occa(i)) << "\n";
    os << "end orbitals\n";
    os << "begin mo_coefficients " << spin << "  # one line per MO: index then nbf coefficients\n";
    os << std::setprecision(10);
    for (int i = 0; i < b.nbf(); ++i) {
      os << i + 1;
      for (int k = 0; k < b.nbf(); ++k) os << " " << C(k, i);
      os << "\n";
    }
    os << std::setprecision(12);
    os << "end mo_coefficients\n";
  };
  if (r.ivo_applied) os << "virtual_orbitals ivo\n";
  else if (!r.ivo_note.empty()) os << "virtual_orbitals_note " << r.ivo_note << "\n";
  if (restricted) {
    const EnergyOrder s = energy_order(r);
    spin_block("restricted", s.eps, s.occ_a, s.occ_b, s.C, true);
  }
  else {
    spin_block("alpha", r.eps_a, r.occ_a, r.occ_a, r.C_a, false);
    spin_block("beta", r.eps_b, r.occ_b, r.occ_b, r.C_b, false);
  }
  if (in.localise) {
    // Same density as the canonical set, so the pictures are of one wavefunction.
    // Open shells get one set per spin, occupation 1 each.
    auto loc_block = [&](const char* spin, int which, int occ) {
      const Localised loc = localise_occupied(mol, b, r, &real, which);
      os << "begin localised_orbitals " << spin << "  # index energy(hartree) occupation label\n";
      for (size_t i = 0; i < loc.orb.size(); ++i)
        os << i + 1 << " " << loc.orb[i].energy << " " << occ << " " << loc.orb[i].label << "\n";
      os << "end localised_orbitals\n";
      os << "begin localised_mo_coefficients " << spin << "  # one line per localised MO: index then nbf coefficients\n";
      os << std::setprecision(10);
      for (size_t i = 0; i < loc.orb.size(); ++i) {
        os << i + 1;
        for (int k = 0; k < b.nbf(); ++k) os << " " << loc.C(k, i);
        os << "\n";
      }
      os << std::setprecision(12);
      os << "end localised_mo_coefficients\n";
    };
    if (!r.converged) os << "localisation_skipped the SCF did not converge\n";
    else if (r.nalpha + r.nbeta == 0) os << "localisation_skipped there are no occupied orbitals\n";
    else if (r.reference == Reference::Restricted) loc_block("restricted", 0, 2);
    else {
      if (r.nalpha > 0) loc_block("alpha", 0, 1);
      if (r.nbeta > 0) loc_block("beta", 1, 1);
    }
  }
  if (polar && polar->alpha.rows() == 3) {
    const PolarInvariants pi = polarizability_invariants(polar->alpha);
    os << "polarizability_field_step " << polar->step << "\n";
    os << "polarizability_isotropic " << pi.iso << "\n";
    os << "polarizability_anisotropy " << pi.aniso << "\n";
    os << "begin polarizability  # rows xx xy xz / yx yy yz / zx zy zz (a.u., bohr^3)\n";
    for (int i = 0; i < 3; ++i)
      os << polar->alpha(i, 0) << " " << polar->alpha(i, 1) << " " << polar->alpha(i, 2) << "\n";
    os << "end polarizability\n";
  }
  if (excited && (!excited->states.empty() || excited->unstable || excited->unstable_triplet)) write_excited(os, *excited);
  if (more_follows) {
    os.flush();   // a running job shows these before the frequencies start
    return;
  }
  if (freq) write_frequency_blocks(os, *freq, mol, r.energy);
  os << "end_of_output\n";
}

void write_frequency_tail(std::ostream& os, const FrequencyOutput& f, const Basis& b, const ScfResult& r, double seconds) {
  // A later wall_seconds replaces the first: the time includes the frequencies.
  os << "wall_seconds " << std::setprecision(2) << seconds << std::setprecision(12) << "\n";
  write_frequency_blocks(os, f, b.molecule(), r.energy);
  os << "end_of_output\n";
}

void write_molden(std::ostream& os, const Input& in, const Basis& b, const ScfResult& r, const FrequencyOutput* freq) {
  if (!b.spherical()) throw Error("Molden export needs spherical d/f functions");
  const Molecule& mol = b.molecule();
  os << "[Molden Format]\n[Title]\n " << in.title << " (ecce-qm)\n[Atoms] Angs\n";
  os << std::setprecision(10) << std::fixed;
  for (size_t a = 0; a < mol.atoms.size(); ++a)
    os << element_symbol(mol.atoms[a].Z) << " " << a + 1 << " " << mol.atoms[a].Z << " "
       << mol.atoms[a].x[0] * kBohrToAngstrom << " " << mol.atoms[a].x[1] * kBohrToAngstrom << " "
       << mol.atoms[a].x[2] * kBohrToAngstrom << "\n";
  if (!b.ecps().empty()) {
    os << "[Core]\n";
    for (const auto& e : b.ecps()) os << e.first + 1 << " : " << e.second.ncore << "\n";
  }
  if (freq && !freq->vib.freq.empty()) {
    const VibResult& v = freq->vib;
    const int nat = static_cast<int>(mol.atoms.size());
    os << std::fixed << std::setprecision(4) << "[FREQ]\n";
    for (double x : v.freq) os << x << "\n";
    os << std::setprecision(10) << "[FR-COORD]\n";
    for (int a = 0; a < nat; ++a)
      os << element_symbol(mol.atoms[a].Z) << " " << mol.atoms[a].x[0] << " " << mol.atoms[a].x[1] << " " << mol.atoms[a].x[2] << "\n";
    os << "[FR-NORM-COORD]\n";
    for (size_t m = 0; m < v.freq.size(); ++m) {
      os << "vibration " << m + 1 << "\n";
      for (int a = 0; a < nat; ++a)
        os << v.modes(3 * a, m) << " " << v.modes(3 * a + 1, m) << " " << v.modes(3 * a + 2, m) << "\n";
    }
    os << std::setprecision(4) << "[INT]\n";
    for (double x : v.ir) os << x << "\n";
  }
  os << std::fixed << std::setprecision(10);
  os << "[5D]\n[7F]\n[9G]\n[GTO]\n";
  os << std::scientific << std::setprecision(10);
  const char* L = "spdfghik";
  for (size_t a = 0; a < mol.atoms.size(); ++a) {
    os << a + 1 << " 0\n";
    for (const Shell& s : b.shells()) {
      if (s.atom != static_cast<int>(a)) continue;
      os << L[s.l] << " " << s.exps.size() << " 1.00\n";
      for (size_t p = 0; p < s.exps.size(); ++p) os << s.exps[p] << " " << s.raw_coefs[p] << "\n";
    }
    os << "\n";
  }
  // Molden orders spherical functions m = 0,+1,-1,+2,-2,...; p as x,y,z.
  std::vector<int> perm(b.nbf());  // molden position -> our AO index
  for (const Shell& s : b.shells()) {
    if (s.l <= 1) { for (int k = 0; k < s.nao; ++k) perm[s.ao0 + k] = s.ao0 + k; continue; }
    int pos = 0;
    for (int m = 0; m <= s.l; ++m) {
      perm[s.ao0 + pos++] = s.ao0 + s.l + m;
      if (m > 0) perm[s.ao0 + pos++] = s.ao0 + s.l - m;
    }
  }
  os << "[MO]\n";
  os << std::fixed << std::setprecision(8);
  auto spin = [&](const char* name, const Vec& eps, const Vec& occ, const Mat& C, bool two) {
    for (int i = 0; i < b.nbf(); ++i) {
      os << "Sym= " << i + 1 << "a\nEne= " << eps(i) << "\nSpin= " << name << "\nOccup= "
         << (two ? 2.0 * occ(i) : occ(i)) << "\n";
      for (int k = 0; k < b.nbf(); ++k) os << " " << k + 1 << " " << C(perm[k], i) << "\n";
    }
  };
  if (r.reference == Reference::Unrestricted) {
    spin("Alpha", r.eps_a, r.occ_a, r.C_a, false);
    spin("Beta", r.eps_b, r.occ_b, r.C_b, false);
  } else {
    // one set of orbitals: occupation 2, 1 or 0 (ROHF open shell = 1)
    const EnergyOrder s = energy_order(r);
    const Vec occ = s.occ_a + s.occ_b;
    for (int i = 0; i < b.nbf(); ++i) {
      os << "Sym= " << i + 1 << "a\nEne= " << s.eps(i) << "\nSpin= Alpha\nOccup= " << occ(i) << "\n";
      for (int k = 0; k < b.nbf(); ++k) os << " " << k + 1 << " " << s.C(perm[k], i) << "\n";
    }
  }
}

// Format: "ecce-qm-orbitals 1", basis name, natoms and their Z, nbf, nalpha,
// nbeta, restricted flag, then C_a (and C_b unless restricted) row by row.
void write_orbitals(std::ostream& os, const Input& in, const Molecule& mol, const ScfResult& r) {
  const bool same_spin = r.reference != Reference::Unrestricted;
  os << "ecce-qm-orbitals 1\nbasis " << in.basis << "\natoms " << mol.atoms.size();
  for (const Atom& a : mol.atoms) os << " " << a.Z;
  os << "\nnbf " << r.C_a.rows() << "\nelectrons " << r.nalpha << " " << r.nbeta
     << "\nrestricted " << (same_spin ? 1 : 0) << "\n" << std::setprecision(17);
  auto put = [&](const Mat& C) {
    for (int i = 0; i < C.rows(); ++i) {
      for (int j = 0; j < C.cols(); ++j) os << (j ? " " : "") << C(i, j);
      os << "\n";
    }
  };
  put(r.C_a);
  if (!same_spin) put(r.C_b);
}

bool read_orbitals(std::istream& is, const Input& in, const Molecule& mol, int nbf, ScfResult& r, std::string& why) {
  std::string tok, ver, basis;
  size_t nat = 0;
  int n = 0, na = 0, nb = 0, restricted = 1;
  if (!(is >> tok >> ver) || tok != "ecce-qm-orbitals") { why = "not an ecce-qm orbital file"; return false; }
  is >> tok >> basis >> tok >> nat;
  std::vector<int> z(nat);
  for (int& v : z) is >> v;
  is >> tok >> n >> tok >> na >> nb >> tok >> restricted;
  if (!is) { why = "the orbital file is damaged"; return false; }
  auto lower = [](std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(c)); return s; };
  if (lower(basis) != lower(in.basis) || n != nbf) { why = "it was made with the basis set " + basis; return false; }
  bool atoms = nat == mol.atoms.size();
  for (size_t i = 0; atoms && i < nat; ++i) atoms = z[i] == mol.atoms[i].Z;
  if (!atoms) { why = "its atoms differ"; return false; }
  auto get = [&](Mat& C) {
    C.resize(n, n);
    for (int i = 0; i < n; ++i)
      for (int j = 0; j < n; ++j) is >> C(i, j);
  };
  get(r.C_a);
  if (restricted) r.C_b = r.C_a; else get(r.C_b);
  if (!is) { why = "the orbital file is damaged"; return false; }
  r.nalpha = na;
  r.nbeta = nb;
  r.converged = true;
  return true;
}

}  // namespace qm
