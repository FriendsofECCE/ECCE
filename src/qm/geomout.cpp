#include "geomout.hpp"
#include "util/VibFrequency.H"
#include <cstdio>
#include <iomanip>
#include <ostream>

namespace qm {

// Fixed formats, so the monitor's lines do not depend on the stream's state.
std::string sci(double v, int digits) {
  char b[32];
  std::snprintf(b, sizeof b, "%.*e", digits, v);
  return b;
}

std::string fix(double v) {
  char b[32];
  std::snprintf(b, sizeof b, "%.10f", v);
  return b;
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
void write_frequency_blocks(std::ostream& os, const FrequencyOutput& f, const Molecule& mol, double e_el) {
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

}  // namespace qm
