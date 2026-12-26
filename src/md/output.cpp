#include "output.hpp"

#include <cstdarg>
#include <cstdio>

#include "ewald.hpp"
#include "units.hpp"

namespace md {

// Reduced numbers never carry a physical unit: in a run of beads each of
// these words of a format is replaced on the way out.
static bool g_reduced = false;

static std::string in_units(std::string t) {
  if (!g_reduced) return t;
  static const char* words[][2] = {{"kJ/mol/nm", "epsilon/sigma"}, {"kJ/mol/ps", "epsilon/tau"}, {"kJ/mol", "epsilon"},
                                   {"g/cm^3", "m/sigma^3"}, {"u nm/ps", "m sigma/tau"}, {"1/bar", "sigma^3/epsilon"},
                                   {" bar", " epsilon/sigma^3"}, {" ps", " tau"}, {" K", " epsilon/k"}, {" nm", " sigma"}};
  for (auto& w : words)
    for (size_t p = 0; (p = t.find(w[0], p)) != std::string::npos; p += std::string(w[1]).size())
      t.replace(p, std::string(w[0]).size(), w[1]);
  return t;
}

static void put(std::ostream& os, const char* fmt, ...) {
  char b[512];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(b, sizeof b, in_units(fmt).c_str(), ap);
  va_end(ap);
  os << b;
}

static bool flexible(const System& s) {
  for (auto& m : s.molecules)
    if (m.kind >= 0 && !(s.kinds[m.kind].bonds.empty() && s.kinds[m.kind].angles.empty() &&
                         s.kinds[m.kind].fene.empty() && s.kinds[m.kind].springs.empty())) return true;
  return false;
}

Thermo measure(const System& s, const ForceResult& r, long step, double time, double exchanged) {
  Thermo t;
  t.step = step;
  t.time = time;
  t.kinetic = s.kinetic();
  t.temperature = s.temperature();
  t.lj = r.e.lj;
  t.coulomb = r.e.coulomb;
  t.potential = r.e.total();
  t.total = t.potential + t.kinetic;
  t.pressure = pressure(s, r);
  t.conserved = t.total - exchanged;
  t.volume = s.volume();
  if (s.periodic) {
    double m = 0;
    for (double mi : s.mass) m += mi;
    t.density = m / t.volume * s.density_unit;
  }
  if (s.molecular()) {
    const Vec3 c = s.centre_kinetic_diagonal();
    const double k2 = c.x + c.y + c.z;
    const int nc = 3 * static_cast<int>(s.molecules.size()) - s.removed_dof, ni = s.dof() - nc;
    if (nc > 0) t.t_centres = k2 / (nc * s.kb);
    if (ni > 0) t.t_inside = (2 * t.kinetic - k2) / (ni * s.kb);
    if (flexible(s)) {
      t.atomic_pressure = atomic_pressure(s, r);
      t.bonded = r.e.bond + r.e.angle;
    }
  }
  return t;
}

void Averages::add(const Thermo& t) {
  const double v[kN] = {t.temperature, t.potential, t.kinetic, t.total, t.pressure, t.conserved, t.volume, t.density,
                        t.t_centres, t.t_inside, t.atomic_pressure};
  ++n_;
  const double de = v[5] - mean_[5];
  for (int k = 0; k < kN; ++k) {
    const double d = v[k] - mean_[k];
    mean_[k] += d / static_cast<double>(n_);
    m2_[k] += d * (v[k] - mean_[k]);
  }
  const double dt = t.time - tmean_;
  tmean_ += dt / static_cast<double>(n_);
  tt_ += dt * (t.time - tmean_);
  te_ += (t.time - tmean_) * de;
}

void Averages::write(std::ostream& os, const System& s, const Input& in) const {
  static const char* name[kN] = {"temperature", "potential", "kinetic", "total", "pressure", "conserved", "volume", "density",
                                "T centres", "T inside", "P atomic"};
  static const char* unit[kN] = {"K", "kJ/mol", "kJ/mol", "kJ/mol", "bar", "kJ/mol", "nm^3", "g/cm^3", "K", "K", "bar"};
  static const char* lj[kN] = {"eps/k", "epsilon", "epsilon", "epsilon", "eps/sig3", "epsilon", "sigma^3", "m/sig3", "eps/k", "eps/k", "eps/sig3"};
  put(os, "\nAverages over %ld steps            mean      fluctuation (rms)\n", n_);
  for (int k = 0; k < kN; ++k) {
    if (k == 4 && !s.periodic) continue;
    if (k == 5 && ensemble_ == Ensemble::NVE) continue;
    if ((k == 6 || k == 7) && ensemble_ != Ensemble::NPT) continue;
    if (k > 7 && !s.molecular()) continue;
    if (k == 10 && !(s.periodic && flexible(s))) continue;
    put(os, "  %-12s %-8s %16.6f %16.6f\n", name[k], s.reduced ? lj[k] : unit[k], mean_[k], std::sqrt(m2_[k] / static_cast<double>(n_)));
  }
  put(os, "  %s drift %.6e kJ/mol/ps per atom\n", ensemble_ == Ensemble::NVE ? "energy" : "conserved",
      tt_ > 0 ? te_ / tt_ / static_cast<double>(s.size()) : 0.0);
  if (ensemble_ == Ensemble::NPT)
    put(os, "  compressibility from the volume fluctuation %.4e 1/bar\n",
        m2_[6] / static_cast<double>(n_) / (mean_[6] * s.kb * in.temperature * s.bar));
}

static void write_barostat(std::ostream& os, const EnsembleOptions& e) {
  put(os, "barostat: stochastic cell rescaling to %.4f bar, tau %.4f ps, compressibility %.3e 1/bar, every %d steps\n",
      e.pressure, e.barostat_tau, e.compressibility, e.barostat_every);
}

static void write_dynamics(std::ostream& os, const Input& in) {
  static const char* name[] = {"nve", "nvt", "npt"};
  const EnsembleOptions& e = in.ensemble;
  put(os, "timestep %.6f, steps %ld, velocity verlet, %s\n", in.timestep, in.steps, name[static_cast<int>(e.kind)]);
  // A continued run does not start at 0; ECCE's Progress box needs the end.
  put(os, "first step %ld, last step %ld\n", in.first_step, in.production_start() + in.steps);
  if (in.equilibration_steps > 0) {
    const EnsembleOptions& q = in.equilibration;
    put(os, "equilibration %ld steps, %s, thermostat tau %.4f ps\n", in.equilibration_steps, name[static_cast<int>(q.kind)],
        q.thermostat_tau);
    if (q.kind == Ensemble::NPT && e.kind != Ensemble::NPT) write_barostat(os, q);
    // In the header too: a run stopped before it has no line in the table.
    put(os, "averages from step %ld, %.6f ps\n", in.production_start(), in.time_at(in.production_start()));
  }
  if (in.draw_velocities) put(os, "velocities drawn for %.4f K, seed %llu\n", in.temperature, static_cast<unsigned long long>(in.seed));
  else os << "velocities " << (in.read_restart.empty() ? "from the input\n" : "from the restart file\n");
  if (e.kind == Ensemble::NVE) return;
  if (e.langevin)
    put(os, "thermostat: langevin at %.4f K, tau %.4f ps, seed %llu\n", e.temperature, e.thermostat_tau,
        static_cast<unsigned long long>(in.seed));
  else put(os, "thermostat: stochastic velocity rescaling to %.4f K, tau %.4f ps, seed %llu\n", e.temperature, e.thermostat_tau,
      static_cast<unsigned long long>(in.seed));
  if (e.kind == Ensemble::NVT) return;
  write_barostat(os, e);
}

void write_header(std::ostream& os, const Input& in, int threads) {
  const System& s = in.system;
  const ForceOptions& f = in.force;
  static const char* run[] = {"energy", "minimize", "md"};
  g_reduced = s.reduced;
  os << "ecce-md: classical molecular dynamics for teaching\n";
  os << (s.reduced ? "units lj (reduced): sigma, epsilon, m, tau = sigma sqrt(m/epsilon), epsilon/k\n\n"
                   : "units nm, ps, u, e, kJ/mol, K, bar\n\n");
  os << "title " << in.title << "\n";
  put(os, "runtype %s\natoms %zu\nthreads %d\n", run[static_cast<int>(in.runtype)], s.size(), threads);
  if (s.periodic) {
    double m = 0;
    for (double mi : s.mass) m += mi;
    put(os, "box %.6f %.6f %.6f\ndensity %.6f g/cm^3\n", s.box.x, s.box.y, s.box.z, m / s.volume() * s.density_unit);
  } else {
    os << "box none\n";
  }
  for (auto& m : in.models) os << "model " << m << "\n";
  if (s.molecular()) {
    for (size_t k = 0; k < s.kinds.size(); ++k) {
      long n = 0;
      for (auto& m : s.molecules) n += m.kind == static_cast<int>(k);
      if (n > 0) put(os, "molecules %ld %s, %zu atoms, %zu rigid distances each\n", n, s.kinds[k].name.c_str(),
                     s.kinds[k].type.size(), s.kinds[k].constraints.size());
    }
    // Before the centre of mass is stopped.
    put(os, "degrees of freedom %zu less those of the centre of mass\n", 3 * s.size() - s.constraints);
    if (in.snapped > 1e-6) put(os, "rigid molecules made exact: atoms moved by up to %.2e nm\n", in.snapped);
  }
  if (f.cutoff > 0) put(os, "cutoff %.4f, skin %.4f\n", f.cutoff, f.skin);
  else os << "cutoff none\n";
  if (f.lj == LJCutoff::Wca) {
    os << "beads: Lennard-Jones cut and shifted to zero at its minimum\n";
    for (auto& a : f.attractions)
      put(os, "attraction %s %s %.4f kJ/mol, width %.4f nm\n", s.types[a.a].name.c_str(), s.types[a.b].name.c_str(), a.epsilon,
          a.width);
    if (in.pushes()) put(os, "random start, pushed apart over %ld steps\n", in.push_steps);
  } else put(os, "lennard-jones %s, mixing %s\n",
      f.cutoff <= 0 ? "all pairs" : f.lj == LJCutoff::Shift ? "shifted to zero at the cutoff"
                                  : f.lj == LJCutoff::Tail  ? "cut, with tail correction" : "cut",
      f.mixing == Mixing::Geometric ? "geometric" : "lorentz-berthelot");
  if (s.charged() && s.periodic) {
    put(os, "coulomb ewald, accuracy %.1e, alpha %.5f nm^-1, kmax %.4f nm^-1\n", f.ewald_accuracy,
        ewald_alpha(f.cutoff, f.ewald_accuracy), ewald_kmax(f.cutoff, f.ewald_accuracy));
    if (std::fabs(s.total_charge()) > 1e-6)
      put(os, "warning: the box has a net charge of %.6f e; a uniform background neutralises it\n", s.total_charge());
  } else {
    os << (s.charged() ? "coulomb direct sum over all pairs\n" : "coulomb none (no charges)\n");
  }
  if (in.runtype == RunType::Dynamics)
    write_dynamics(os, in);
  if (in.runtype == RunType::Minimize)
    put(os, "minimiser %s, until the largest force is below %g kJ/mol/nm, at most %d steps\n",
        in.min.method == Minimizer::Fire ? "fire" : "steepest descent", in.min.fmax, in.min.max_steps);
  os << "\n";
}

void write_thermo_head(std::ostream& os, const System& s, Ensemble e) {
  put(os, "%10s %12s %12s %16s %16s %16s %16s %16s", "step", "time", "temperature", "potential", "kinetic", "total",
      "lj", "coulomb");
  if (s.periodic) put(os, " %14s", "pressure");
  if (e != Ensemble::NVE) put(os, " %16s", "conserved");
  if (e == Ensemble::NPT) put(os, " %14s", "volume");
  if (e == Ensemble::NPT && !s.reduced) put(os, " %12s", "density");
  if (flexible(s)) put(os, " %16s", "bonded");
  // The number is last, and whole: a reader knows by it that the row is in reduced units.
  if (s.reduced) put(os, " %12s %8s", "density", "beads");
  os << "\n";
}

void write_thermo(std::ostream& os, const Thermo& t, const System& s, Ensemble e) {
  put(os, "%10ld %12.4f %12.4f %16.6f %16.6f %16.6f %16.6f %16.6f", t.step, t.time, t.temperature, t.potential,
      t.kinetic, t.total, t.lj, t.coulomb);
  if (s.periodic) put(os, " %14.4f", t.pressure);
  if (e != Ensemble::NVE) put(os, " %16.6f", t.conserved);
  if (e == Ensemble::NPT) put(os, " %14.6f", t.volume);
  if (e == Ensemble::NPT && !s.reduced) put(os, " %12.6f", t.density);
  if (flexible(s)) put(os, " %16.6f", t.bonded);
  if (s.reduced) put(os, " %12.6f %8d", t.density, static_cast<int>(s.size()));
  os << "\n";
  os.flush();                      // a running job is watched
}

void write_chains(std::ostream& os, const ChainSize& c) {
  if (c.chains == 0) return;
  const double n = static_cast<double>(c.chains);
  put(os, "\nChains, over %ld configurations\n  bond length          %.6f nm\n  mean square end to end distance  %.6f sigma^2\n"
          "  mean square radius of gyration   %.6f sigma^2\n", c.samples, c.bond / static_cast<double>(c.bonds), c.end2 / n,
      c.gyration2 / n);
}

void write_production(std::ostream& os, const Input& in) {
  put(os, "production starts at step %ld, %.6f ps\n", in.production_start(), in.time_at(in.production_start()));
}

void write_final(std::ostream& os, const Input& in, const System& s, const ForceResult& r) {
  os << "\nFinal energies\n";
  put(os, "  lj        %.10f kJ/mol\n  coulomb   %.10f kJ/mol\n  potential %.10f kJ/mol\n", r.e.lj, r.e.coulomb,
      r.e.total());
  if (r.e.attraction != 0) put(os, "  attraction %.10f kJ/mol\n", r.e.attraction);
  if (flexible(s)) put(os, "  bonds     %.10f kJ/mol\n  angles    %.10f kJ/mol\n", r.e.bond, r.e.angle);
  put(os, "  kinetic   %.10f kJ/mol\n", s.kinetic());
  if (s.periodic) {
    const Vec3 p = pressure_diagonal(s, r);
    put(os, "  pressure  %.8f bar\n  pressure xx yy zz  %.8f %.8f %.8f bar\n", pressure(s, r), p.x, p.y, p.z);
    if (s.molecular()) put(os, "  over atoms %.8f bar\n", atomic_pressure(s, r));
  }
  const Vec3 m = s.momentum();
  put(os, "  momentum  %.3e %.3e %.3e u nm/ps\n", m.x, m.y, m.z);
  if (!in.print_forces) return;
  put(os, "\nForces (kJ/mol/nm)\n");
  for (size_t i = 0; i < s.size(); ++i)
    put(os, "%7zu %-6s %20.10e %20.10e %20.10e\n", i + 1, s.types[s.type[i]].name.c_str(), r.f[i].x, r.f[i].y, r.f[i].z);
  os << "end\n";
}

void write_frame(std::ostream& os, const System& s, const std::string& title, double time, int d) {
  put(os, "%.200s, t= %.6f\n%5zu\n", title.c_str(), time, s.size());
  for (size_t m = 0; m < s.molecules.size(); ++m) {
    const Molecule& mol = s.molecules[m];
    const Vec3 c = s.x[mol.first] + (mol.count > 1 ? s.centre(mol) : Vec3());
    const int res = static_cast<int>((m + 1) % 100000);
    for (int i = mol.first; i < mol.first + mol.count; ++i) {
      const std::string& n = s.types[s.type[i]].name;
      // Between two list rebuilds an atom may be a little outside; fold it here.
      Vec3 x = mol.count > 1 ? s.x[mol.first] + s.inside(i, mol.first) : s.x[i];
      long long n_box[3] = {0, 0, 0};
      if (s.periodic) for (int k = 0; k < 3; ++k) {
        const double n = std::floor(c[k] / s.box[k]);
        x[k] -= n * s.box[k];
        n_box[k] = static_cast<long long>(s.image[mol.first].k[k]) + static_cast<long long>(n);
      }
      put(os, "%5d%-5.5s%5.5s%5d%*.*f%*.*f%*.*f%*.*f%*.*f%*.*f", res, (mol.kind < 0 ? n : s.kinds[mol.kind].name).c_str(),
          n.c_str(), (i + 1) % 100000, d + 5, d, x.x, d + 5, d, x.y, d + 5, d, x.z, d + 5, d + 1, s.v[i].x, d + 5, d + 1,
          s.v[i].y, d + 5, d + 1, s.v[i].z);
      if (s.periodic) put(os, " %lld %lld %lld", n_box[0], n_box[1], n_box[2]);
      os << "\n";
    }
  }
  put(os, "%10.5f %10.5f %10.5f\n", s.box.x, s.box.y, s.box.z);
}

}  // namespace md
