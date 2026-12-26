#include "input.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <random>
#include <sstream>

#include "beads.hpp"
#include "constraints.hpp"
#include "models.hpp"
#include "units.hpp"

namespace md {
namespace {

std::string lower(std::string s) {
  for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// One input line as words, with errors that name the line.
class Line {
 public:
  Line(const std::string& text, int number) : no_(number) {
    std::istringstream is(text);
    std::string w;
    while (is >> w) w_.push_back(w);
  }
  size_t size() const { return w_.size(); }
  [[noreturn]] void fail(const std::string& why) const { throw Error("input line " + std::to_string(no_) + ": " + why); }
  const std::string& word(size_t i) const {
    if (i >= w_.size()) fail("a value is missing after '" + w_.back() + "'");
    return w_[i];
  }
  double real(size_t i) const {
    const std::string& t = word(i);
    size_t used = 0;
    double v = 0;
    try { v = std::stod(t, &used); } catch (const std::exception&) { used = 0; }
    if (used != t.size() || !std::isfinite(v)) fail("'" + t + "' is not a number");
    return v;
  }
  double positive(size_t i) const {
    const double v = real(i);
    if (!(v > 0)) fail("'" + word(i) + "' must be larger than zero");
    return v;
  }
  long integer(size_t i, long least) const {
    const double v = real(i);
    if (v != std::floor(v) || std::fabs(v) > 1e15) fail("'" + word(i) + "' is not a whole number");
    if (v < static_cast<double>(least)) fail("'" + word(i) + "' must be at least " + std::to_string(least));
    return static_cast<long>(v);
  }
  bool yes(size_t i) const {
    const std::string t = lower(word(i));
    if (t == "yes" || t == "true" || t == "on") return true;
    if (t == "no" || t == "false" || t == "off") return false;
    fail("'" + word(i) + "' is neither yes nor no");
  }
 private:
  int no_;
  std::vector<std::string> w_;
};

int find_type(const System& s, const Line& l, size_t i) {
  const std::string& name = l.word(i);
  for (size_t t = 0; t < s.types.size(); ++t) if (s.types[t].name == name) return static_cast<int>(t);
  l.fail("atom type '" + name + "' is not in the types block (which comes first)");
}

int find_kind(const System& s, const std::string& name) {
  for (size_t k = 0; k < s.kinds.size(); ++k) if (s.kinds[k].name == name) return static_cast<int>(k);
  return -1;
}

struct Fill { int kind, type; long n; };   // kind -1: single atoms of type
struct RigidAngle { int a, b, c; double theta; };

struct Parser {
  Input in;
  bool cutoff_given = false, seed_given = false, velocities_given = false;
  std::string equilibration_ensemble;
  double equilibration_tau = 0;    // 0: not given
  std::vector<Fill> fills, scatters;
  double density = 0;              // of the box; 0: edges given
  bool started = false;            // something with a unit has been read
  void read(std::istream& is);
  void molecule_line(MoleculeKind& k, std::vector<RigidAngle>& rigid, const Line& l, const std::string& key);
};

void Parser::molecule_line(MoleculeKind& k, std::vector<RigidAngle>& rigid, const Line& l, const std::string& key) {
  auto atom = [&](size_t i) {
    const long a = l.integer(i, 1);
    if (a > static_cast<long>(k.type.size())) l.fail("molecule " + k.name + " has no atom " + l.word(i) + " (atoms come first)");
    return static_cast<int>(a - 1);
  };
  if (key == "atom") {
    k.type.push_back(find_type(in.system, l, 1));
    k.x.push_back({l.real(2), l.real(3), l.real(4)});
  } else if (key == "bond") {
    const int a = atom(1), b = atom(2);
    if (a == b) l.fail("a bond of an atom with itself");
    const double r0 = l.positive(3);
    if (lower(l.word(4)) == "rigid") k.constraints.push_back({a, b, r0});
    else k.bonds.push_back({a, b, r0, l.positive(4)});
  } else if (key == "angle") {
    const int a = atom(1), b = atom(2), c = atom(3);
    if (a == b || b == c || a == c) l.fail("an angle needs three different atoms");
    const double theta = l.positive(4) * kPi / 180;
    if (theta > kPi + 1e-12) l.fail("an angle above 180 degrees");
    if (lower(l.word(5)) == "rigid") {
      if (theta > 0.98 * kPi) l.fail("a straight rigid angle is not possible: use a force constant");
      rigid.push_back({a, b, c, theta});
    } else {
      k.angles.push_back({a, b, c, theta, l.positive(5)});
    }
  } else if (key == "fene" || key == "spring") {
    const int a = atom(1), b = atom(2);
    if (a == b) l.fail("a bond of a bead with itself");
    if (key == "fene") k.fene.push_back({a, b, l.positive(4), l.positive(3)});
    else k.springs.push_back({a, b, l.positive(3), l.positive(4)});
  } else if (key == "exclude") {
    k.exclude = static_cast<int>(std::min(l.integer(1, 0), 1000L));
  } else {
    l.fail("a molecule has atom, bond, angle and exclude lines, not '" + l.word(0) + "'");
  }
}

// A rigid angle is a third fixed distance.
void close_molecule(MoleculeKind& k, const std::vector<RigidAngle>& rigid, const System& s, const Line& l) {
  if (k.type.empty()) l.fail("molecule " + k.name + " has no atoms");
  auto length = [&](int a, int b) {
    for (auto& c : k.constraints) if ((c.a == a && c.b == b) || (c.a == b && c.b == a)) return c.d;
    l.fail("molecule " + k.name + ": a rigid angle needs two rigid bonds");
  };
  std::vector<Constraint> more;
  for (auto& r : rigid) {
    const double p = length(r.a, r.b), q = length(r.b, r.c);
    more.push_back({r.a, r.c, std::sqrt(p * p + q * q - 2 * p * q * std::cos(r.theta))});
  }
  k.constraints.insert(k.constraints.end(), more.begin(), more.end());
  const size_t n = k.type.size();
  if (k.constraints.size() > (n < 3 ? n - 1 : 3 * n - 6))
    l.fail("molecule " + k.name + " has more rigid bonds and angles than ways to change its shape");
  // An excluded partner through a rigid angle is two bonds away, which
  // finish() would count as one.
  if (!k.fene.empty()) k.exclude = 1;   // see BeadTerm
  k.finish(s.types);
  if (more.empty() || k.exclude == 0) return;
  MoleculeKind plain = k;
  plain.constraints.resize(k.constraints.size() - more.size());
  plain.finish(s.types);
  k.excluded = plain.excluded;
}

// Copies at random orientations in the middle of the cells of a lattice, away
// from the atoms given by coordinates.  Which cells stay empty is random too.
void place(System& s, const std::vector<Fill>& fills, uint64_t seed) {
  long total = 0;
  for (auto& f : fills) total += f.n;
  if (total == 0) return;
  if (!s.periodic) throw Error("fill needs a box");
  std::seed_seq q{static_cast<uint32_t>(seed), static_cast<uint32_t>(seed >> 32), 1180u};
  std::mt19937_64 rng(q);
  auto uniform = [&] { return (static_cast<double>(rng() >> 11) + 0.5) * 0x1.0p-53; };
  const std::vector<Vec3> given = s.x;
  const double clear = 0.28;       // nm, about a contact of light atoms
  std::vector<Vec3> sites;
  for (double a = std::cbrt(s.volume() / static_cast<double>(total)); ; a *= 0.99) {
    if (a < 0.15) throw Error("fill: no room for " + std::to_string(total) + " more in this box");
    int n[3];
    for (int k = 0; k < 3; ++k) n[k] = static_cast<int>(s.box[k] / a + 1e-9);
    if (static_cast<double>(n[0]) * n[1] * n[2] < static_cast<double>(total)) continue;
    sites.clear();
    for (int i = 0; i < n[0]; ++i) for (int j = 0; j < n[1]; ++j) for (int k = 0; k < n[2]; ++k) {
      const Vec3 r{(i + 0.5) * s.box.x / n[0], (j + 0.5) * s.box.y / n[1], (k + 0.5) * s.box.z / n[2]};
      bool ok = true;
      for (auto& g : given) {
        Vec3 d = r - g;
        for (int c = 0; c < 3; ++c) d[c] -= std::round(d[c] / s.box[c]) * s.box[c];
        if (dot(d, d) < clear * clear) { ok = false; break; }
      }
      if (ok) sites.push_back(r);
    }
    if (static_cast<long>(sites.size()) >= total) break;
  }
  for (size_t i = sites.size(); i > 1; --i)      // std::shuffle differs between libraries
    std::swap(sites[i - 1], sites[static_cast<size_t>(uniform() * static_cast<double>(i))]);
  size_t at = 0;
  for (auto& f : fills)
    for (long c = 0; c < f.n; ++c) {
      const Vec3 r = sites[at++];
      if (f.kind < 0) { s.add_atom(f.type, r); continue; }
      const std::vector<Vec3>& g = s.kinds[f.kind].x;
      Vec3 mid;
      for (auto& p : g) mid += p;
      mid = (1.0 / static_cast<double>(g.size())) * mid;
      // A uniformly distributed rotation as a unit quaternion (Shoemake).
      const double u = uniform(), v = 2 * kPi * uniform(), w = 2 * kPi * uniform();
      const double x = std::sqrt(1 - u) * std::sin(v), y = std::sqrt(1 - u) * std::cos(v), z = std::sqrt(u) * std::sin(w),
                   e = std::sqrt(u) * std::cos(w);
      std::vector<Vec3> pos;
      for (auto& p : g) {
        const Vec3 o = p - mid;
        pos.push_back(r + Vec3{(1 - 2 * (y * y + z * z)) * o.x + 2 * (x * y - z * e) * o.y + 2 * (x * z + y * e) * o.z,
                               2 * (x * y + z * e) * o.x + (1 - 2 * (x * x + z * z)) * o.y + 2 * (y * z - x * e) * o.z,
                               2 * (x * z - y * e) * o.x + 2 * (y * z + x * e) * o.y + (1 - 2 * (x * x + y * y)) * o.z});
      }
      s.add_molecule(f.kind, pos, std::vector<Vec3>(g.size()));
    }
}

// Anywhere in the box, through each other: push_apart() follows.
void scatter(System& s, const std::vector<Fill>& what, uint64_t seed) {
  if (what.empty()) return;
  if (!s.periodic) throw Error("scatter needs a box");
  std::seed_seq q{static_cast<uint32_t>(seed), static_cast<uint32_t>(seed >> 32), 1519u};
  std::mt19937_64 rng(q);
  auto uniform = [&] { return (static_cast<double>(rng() >> 11) + 0.5) * 0x1.0p-53; };
  auto direction = [&] {
    const double z = 2 * uniform() - 1, phi = 2 * kPi * uniform(), r = std::sqrt(1 - z * z);
    return Vec3{r * std::cos(phi), r * std::sin(phi), z};
  };
  const double bond = 0.97, next = 1.02;   // the second neighbour must not start on top
  for (auto& f : what)
    for (long c = 0; c < f.n; ++c) {
      std::vector<Vec3> p(1);
      for (int k = 0; k < 3; ++k) p[0][k] = uniform() * s.box[k];
      if (f.kind < 0) { s.add_atom(f.type, p[0]); continue; }
      const MoleculeKind& m = s.kinds[f.kind];
      if (m.walk) {
        while (p.size() < m.type.size()) {
          const Vec3 r = p.back() + bond * direction();
          const Vec3 d = r - p[p.size() - std::min<size_t>(p.size(), 2)];
          if (p.size() < 2 || dot(d, d) > next * next) p.push_back(r);
        }
      } else {
        // Two random directions made square: a uniform rotation.
        const Vec3 a = direction();
        Vec3 b = direction();
        b -= dot(a, b) * a;
        b = (1 / std::sqrt(dot(b, b))) * b;
        const Vec3 n{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}, first = p[0];
        p.clear();
        for (auto& g : m.x) {
          const Vec3 o = g - m.x[0];
          p.push_back(first + o.x * a + o.y * b + o.z * n);
        }
      }
      s.add_molecule(f.kind, p, std::vector<Vec3>(p.size()));
    }
}

// Coordinates come with few digits: rigid molecules are made exact.  A large
// move means that the geometry is not that of this molecule.
double snap(System& s) {
  if (s.constraints == 0) return 0;
  for (size_t m = 0; m < s.molecules.size(); ++m) {
    const Molecule& mol = s.molecules[m];
    if (mol.kind < 0) continue;
    for (auto& c : s.kinds[mol.kind].constraints) {
      const Vec3 r = s.inside(mol.first + c.a, mol.first + c.b);
      const double d = std::sqrt(dot(r, r));
      if (std::fabs(d - c.d) > 0.1 * c.d)
        throw Error("molecule " + std::to_string(m + 1) + " (" + s.kinds[mol.kind].name + "): atoms " + std::to_string(c.a + 1) +
                    " and " + std::to_string(c.b + 1) + " are " + std::to_string(d) + " nm apart, and should be " +
                    std::to_string(c.d));
    }
  }
  const auto x0 = s.x;
  constrain_positions(s, x0);
  constrain_velocities(s);
  double most = 0;
  for (size_t i = 0; i < x0.size(); ++i) { const Vec3 d = s.x[i] - x0[i]; most = std::max(most, std::sqrt(dot(d, d))); }
  return most;
}

void Parser::read(std::istream& is) {
  System& s = in.system;
  std::string text, block;
  MoleculeKind kind;
  std::vector<RigidAngle> rigid;
  int of = -1;                     // molecule of an atoms block
  std::vector<Vec3> px, pv;        // the one being read
  int no = 0;
  while (std::getline(is, text)) {
    ++no;
    const size_t hash = text.find('#');
    if (hash != std::string::npos) text.erase(hash);
    const Line l(text, no);
    if (l.size() == 0) continue;
    const std::string key = lower(l.word(0));

    if (!block.empty()) {
      if (key == "end") {
        if (block == "molecule") {
          close_molecule(kind, rigid, s, l);
          s.kinds.push_back(kind);
        }
        if (!px.empty()) l.fail("the last molecule " + s.kinds[of].name + " is not complete");
        block.clear();
        continue;
      }
      if (block == "types") {
        AtomType t;
        t.name = l.word(0);
        t.mass = l.positive(1);
        t.charge = l.real(2);
        t.sigma = l.real(3);
        t.epsilon = l.real(4);
        if (t.sigma < 0 || t.epsilon < 0) l.fail("sigma and epsilon must not be negative");
        for (auto& o : s.types) if (o.name == t.name) l.fail("atom type '" + t.name + "' is given twice");
        s.types.push_back(t);
      } else if (block == "pairs") {
        PairOverride p;
        p.a = find_type(s, l, 0);
        p.b = find_type(s, l, 1);
        p.sigma = l.real(2);
        p.epsilon = l.real(3);
        if (p.sigma < 0 || p.epsilon < 0) l.fail("sigma and epsilon must not be negative");
        in.force.pairs.push_back(p);
      } else if (block == "molecule") {
        molecule_line(kind, rigid, l, key);
      } else {
        const int t = find_type(s, l, 0);
        const Vec3 x{l.real(1), l.real(2), l.real(3)};
        Vec3 v;
        if (l.size() > 4) v = {l.real(4), l.real(5), l.real(6)};
        if (of < 0) { s.add_atom(t, x, v); continue; }
        const MoleculeKind& k = s.kinds[of];
        if (t != k.type[px.size()])
          l.fail("atom " + std::to_string(px.size() + 1) + " of molecule " + k.name + " is of type " +
                 s.types[k.type[px.size()]].name);
        px.push_back(x);
        pv.push_back(v);
        if (px.size() < k.type.size()) continue;
        s.add_molecule(of, px, pv);
        px.clear();
        pv.clear();
      }
      continue;
    }

    if (key != "title" && key != "units" && key != "model") started = true;
    if (key == "units") {
      const std::string v = lower(l.word(1));
      if (v != "lj" && v != "real") l.fail("units must be real or lj");
      if (v == "lj" && !s.reduced) {
        if (started || !in.models.empty()) l.fail("units lj must come first");
        s.use_reduced_units();
        in.timestep = 0.005;
        in.force.skin = 0.4;
        in.min.max_move = 0.05;
        in.ensemble.thermostat_tau = 2;
        in.ensemble.langevin = true;
        in.average_every = 10;
      } else if (v == "real" && s.reduced) l.fail("the units are lj already");
    } else if (key == "chain") {
      MoleculeKind c;
      c.name = l.word(1);
      if (find_kind(s, c.name) >= 0) l.fail("molecule '" + c.name + "' is given twice");
      const int t = find_type(s, l, 2);
      const long n = l.integer(3, 2);
      if (n > 100000) l.fail("a chain of more than 100000 beads");
      const double k = l.size() > 4 ? l.positive(4) : 30.0, r0 = l.size() > 5 ? l.positive(5) : 1.5;
      for (int i = 0; i < n; ++i) {
        c.type.push_back(t);
        c.x.push_back({0.97 * i, 0, 0});
        if (i > 0) c.fene.push_back({i - 1, i, r0, k});
      }
      c.walk = true;
      c.exclude = 1;
      c.finish(s.types);
      s.kinds.push_back(c);
    } else if (key == "attraction") {
      const Attraction a{find_type(s, l, 1), find_type(s, l, 2), l.real(3), l.positive(4)};
      if (a.epsilon < 0) l.fail("epsilon must not be negative");
      auto& all = in.force.attractions;      // a later one replaces that of a model
      all.erase(std::remove_if(all.begin(), all.end(), [&](const Attraction& o) {
                  return (o.a == a.a && o.b == a.b) || (o.a == a.b && o.b == a.a);
                }), all.end());
      all.push_back(a);
    } else if (key == "push_steps") {
      in.push_steps = l.integer(1, 0);
    } else if (key == "thermostat") {
      const std::string v = lower(l.word(1));
      if (v != "rescaling" && v != "langevin") l.fail("thermostat must be rescaling or langevin");
      in.ensemble.langevin = v == "langevin";
    } else if (key == "box" && lower(l.word(1)) == "density") {
      if (!s.reduced) l.fail("box density needs units lj");
      if (s.size() > 0) l.fail("the box must come before the atoms");
      density = l.positive(2);
      s.periodic = true;
    } else if (key == "title") {
      const size_t at = text.find_first_not_of(" \t", text.find_first_not_of(" \t") + 5);
      in.title = at == std::string::npos ? "" : text.substr(at);
      while (!in.title.empty() && std::isspace(static_cast<unsigned char>(in.title.back()))) in.title.pop_back();
    } else if (key == "runtype") {
      const std::string v = lower(l.word(1));
      if (v == "energy") in.runtype = RunType::Energy;
      else if (v == "minimize" || v == "minimise") in.runtype = RunType::Minimize;
      else if (v == "md") in.runtype = RunType::Dynamics;
      else l.fail("runtype must be energy, minimize or md");
    } else if (key == "box") {
      s.periodic = lower(l.word(1)) != "none";
      if (s.periodic) {
        if (s.molecular()) l.fail("the box must come before the atoms");
        s.box.x = s.box.y = s.box.z = l.positive(1);
        if (l.size() > 2) { s.box.y = l.positive(2); s.box.z = l.positive(3); }
      }
    } else if (key == "cutoff") {
      cutoff_given = true;
      in.force.cutoff = lower(l.word(1)) == "none" ? 0.0 : l.positive(1);
    } else if (key == "skin") {
      in.force.skin = l.real(1);
    } else if (key == "lj_cutoff") {
      const std::string v = lower(l.word(1));
      if (v == "shift") in.force.lj = LJCutoff::Shift;
      else if (v == "tail") in.force.lj = LJCutoff::Tail;
      else if (v == "cut") in.force.lj = LJCutoff::Cut;
      else if (v == "wca") in.force.lj = LJCutoff::Wca;
      else l.fail("lj_cutoff must be shift, tail, cut or wca");
    } else if (key == "mixing") {
      const std::string v = lower(l.word(1));
      if (v == "lorentz-berthelot") in.force.mixing = Mixing::LorentzBerthelot;
      else if (v == "geometric") in.force.mixing = Mixing::Geometric;
      else l.fail("mixing must be lorentz-berthelot or geometric");
    } else if (key == "ewald_accuracy") in.force.ewald_accuracy = l.positive(1);
    else if (key == "timestep") in.timestep = l.positive(1);
    else if (key == "steps") in.steps = l.integer(1, 0);
    else if (key == "equilibration_steps") in.equilibration_steps = l.integer(1, 0);
    else if (key == "equilibration_ensemble") {
      const std::string v = lower(l.word(1));
      if (v != "nvt" && v != "npt") l.fail("equilibration_ensemble must be nvt or npt");
      equilibration_ensemble = v;
    } else if (key == "equilibration_tau") equilibration_tau = l.positive(1);
    else if (key == "temperature") { in.temperature = l.real(1); if (in.temperature < 0) l.fail("a temperature below 0 K"); }
    else if (key == "velocities") {
      const std::string v = lower(l.word(1));
      if (v != "draw" && v != "keep") l.fail("velocities must be draw or keep");
      in.draw_velocities = v == "draw";
      velocities_given = true;
    } else if (key == "ensemble") {
      const std::string v = lower(l.word(1));
      if (v == "nve") in.ensemble.kind = Ensemble::NVE;
      else if (v == "nvt") in.ensemble.kind = Ensemble::NVT;
      else if (v == "npt") in.ensemble.kind = Ensemble::NPT;
      else l.fail("ensemble must be nve, nvt or npt");
    } else if (key == "thermostat_tau") in.ensemble.thermostat_tau = l.positive(1);
    else if (key == "pressure") in.ensemble.pressure = l.real(1);
    else if (key == "barostat_tau") in.ensemble.barostat_tau = l.positive(1);
    else if (key == "barostat_every") in.ensemble.barostat_every = static_cast<int>(std::min(l.integer(1, 1), 1000000L));
    else if (key == "compressibility") in.ensemble.compressibility = l.positive(1);
    else if (key == "seed") { in.seed = static_cast<uint64_t>(l.integer(1, 0)); seed_given = true; }
    else if (key == "remove_momentum") in.remove_momentum = l.yes(1);
    else if (key == "minimizer") {
      const std::string v = lower(l.word(1));
      if (v == "fire") in.min.method = Minimizer::Fire;
      else if (v == "sd") in.min.method = Minimizer::SteepestDescent;
      else l.fail("minimizer must be fire or sd");
    } else if (key == "min_fmax") in.min.fmax = l.positive(1);
    else if (key == "min_steps") in.min.max_steps = static_cast<int>(std::min(l.integer(1, 0), 1000000000L));
    else if (key == "min_move") in.min.max_move = l.positive(1);
    else if (key == "thermo_every") in.thermo_every = l.integer(1, 1);
    else if (key == "trajectory") in.trajectory = l.word(1);
    else if (key == "trajectory_every") in.trajectory_every = l.integer(1, 1);
    else if (key == "trajectory_decimals") {
      in.trajectory_decimals = static_cast<int>(l.integer(1, 3));
      if (in.trajectory_decimals > 12) l.fail("at most 12 decimals");
    }
    else if (key == "write_restart") in.write_restart = l.word(1);
    else if (key == "restart_every") in.restart_every = l.integer(1, 0);
    else if (key == "read_restart") in.read_restart = l.word(1);
    else if (key == "print_forces") in.print_forces = l.yes(1);
    else if (key == "minimize_first" || key == "minimise_first") in.minimize_first = l.yes(1);
    else if (key == "model") {
      const std::string name = lower(l.word(1));
      const Model* found = nullptr;
      std::string all;
      for (auto& m : models()) { if (m.name == name) found = &m; all += " " + m.name; }
      if (!found) l.fail("no model '" + l.word(1) + "'; there are" + all);
      std::istringstream t(found->text);
      try { read(t); } catch (const Error& e) { l.fail("model " + name + ", " + e.what()); }
      in.models.push_back(found->name + ": " + found->source);
    } else if (key == "molecule") {
      kind = MoleculeKind();
      rigid.clear();
      kind.name = l.word(1);
      for (auto& t : s.types) if (t.name == kind.name) l.fail("'" + kind.name + "' is an atom type already");
      if (find_kind(s, kind.name) >= 0) l.fail("molecule '" + kind.name + "' is given twice");
      block = key;
    } else if (key == "fill" || key == "scatter") {
      Fill f{find_kind(s, l.word(1)), 0, l.integer(2, 0)};
      if (f.n > 10000000) l.fail("too many molecules");
      if (f.kind < 0) f.type = find_type(s, l, 1);
      (key == "fill" ? fills : scatters).push_back(f);
    } else if (key == "atoms") {
      of = -1;
      if (l.size() > 1 && (of = find_kind(s, l.word(1))) < 0) l.fail("there is no molecule '" + l.word(1) + "'");
      block = key;
    } else if (key == "types" || key == "pairs") block = key;
    else l.fail("unknown keyword '" + l.word(0) + "'");
  }
  if (!block.empty()) throw Error("the " + block + " block has no end line");
}

}  // namespace

Input parse_input(std::istream& is) {
  Parser p;
  p.read(is);
  Input& in = p.in;
  System& s = in.system;
  const bool cutoff_given = p.cutoff_given, seed_given = p.seed_given, velocities_given = p.velocities_given;
  if (!in.read_restart.empty()) {
    std::ifstream f(in.read_restart);
    if (!f) throw Error("cannot read the restart file " + in.read_restart);
    const uint64_t seed = in.seed;
    read_restart(f, in);
    if (seed_given) in.seed = seed;
  } else {
    if (p.density > 0) {
      if (s.size() > 0) throw Error("box density is for scatter and fill; give the edges with an atoms block");
      double m = 0;
      for (auto* list : {&p.fills, &p.scatters})
        for (auto& f : *list) {
          if (f.kind < 0) m += static_cast<double>(f.n) * s.types[f.type].mass;
          else for (int t : s.kinds[f.kind].type) m += static_cast<double>(f.n) * s.types[t].mass;
        }
      s.box.x = s.box.y = s.box.z = std::cbrt(m / p.density);
    }
    place(s, p.fills, in.seed);
    if (!p.scatters.empty() && in.force.lj != LJCutoff::Wca) throw Error("scatter needs lj_cutoff wca");
    scatter(s, p.scatters, in.seed);
    in.scattered = !p.scatters.empty();
    in.snapped = snap(s);
  }
  if (s.size() == 0) throw Error("the input has no atoms");
  if (in.force.lj == LJCutoff::Wca) {
    if (cutoff_given) throw Error("no cutoff with lj_cutoff wca: it follows from the beads");
    in.force.cutoff = bead_range(s, in.force);
    if (!(in.force.cutoff > 0)) throw Error("the beads have no size");
  } else if (!cutoff_given && !s.periodic) in.force.cutoff = 0;
  if (!velocities_given) in.draw_velocities = in.temperature >= 0 && in.read_restart.empty();
  if (in.draw_velocities && in.temperature < 0) throw Error("velocities draw needs a temperature");
  if (in.restart_every > 0 && in.write_restart.empty()) throw Error("restart_every needs write_restart <file>");
  in.ensemble.temperature = in.temperature;
  in.ensemble.kb = s.kb;
  if (in.ensemble.langevin && s.constraints > 0) throw Error("thermostat langevin does not know rigid bonds");
  if (in.pushes() && !(in.temperature > 0)) throw Error("pushing beads apart needs a temperature above 0");
  in.equilibration = in.ensemble;
  if (in.equilibration_steps > 0) {
    if (p.equilibration_tau > 0) in.equilibration.thermostat_tau = p.equilibration_tau;
    const bool npt = p.equilibration_ensemble.empty() ? in.ensemble.kind == Ensemble::NPT : p.equilibration_ensemble == "npt";
    in.equilibration.kind = npt ? Ensemble::NPT : Ensemble::NVT;
    if (!(in.temperature > 0)) throw Error("an equilibration needs a temperature above 0 K");
    if (!in.remove_momentum) throw Error("an equilibration needs remove_momentum yes");
    if (npt && !s.periodic) throw Error("an equilibration with npt needs a box");
  }
  if (in.ensemble.kind != Ensemble::NVE) {
    if (!(in.temperature > 0)) throw Error("ensemble nvt and npt need a temperature above 0 K");
    // A drift of the whole system would take part in the temperature.
    if (!in.remove_momentum) throw Error("ensemble nvt and npt need remove_momentum yes");
  }
  if (in.ensemble.langevin && std::max(in.ensemble.kind, in.equilibration.kind) == Ensemble::NPT)
    throw Error("npt needs thermostat rescaling");
  if (in.ensemble.kind == Ensemble::NPT && !s.periodic) throw Error("ensemble npt needs a box");
  return in;
}

Input parse_input_file(const std::string& path) {
  std::ifstream f(path);
  if (!f) throw Error("cannot read " + path);
  return parse_input(f);
}

void write_restart(std::ostream& os, const System& s, long step, double time, uint64_t seed, double exchanged) {
  char b[400];
  std::snprintf(b, sizeof b, "ecce-md-restart 3\nstep %ld time %.17g\nseed %llu exchanged %.17g removed_dof %d\n"
                "box %.17g %.17g %.17g\n", step, time, static_cast<unsigned long long>(seed), exchanged, s.removed_dof,
                s.periodic ? s.box.x : 0.0, s.periodic ? s.box.y : 0.0, s.periodic ? s.box.z : 0.0);
  os << b;
  if (s.molecular()) {
    // Runs of equal molecules, '-' for single atoms.
    std::vector<std::pair<int, size_t>> runs;
    for (auto& m : s.molecules) {
      if (runs.empty() || runs.back().first != m.kind) runs.push_back({m.kind, 0});
      ++runs.back().second;
    }
    os << "molecules " << runs.size() << "\n";
    for (auto& r : runs) os << (r.first < 0 ? "-" : s.kinds[r.first].name) << " " << r.second << "\n";
  }
  os << "atoms " << s.size() << "\n";
  for (size_t i = 0; i < s.size(); ++i) {
    const auto& k = s.image[i].k;
    std::snprintf(b, sizeof b, " %.17g %.17g %.17g %.17g %.17g %.17g %lld %lld %lld\n", s.x[i].x, s.x[i].y, s.x[i].z,
                  s.v[i].x, s.v[i].y, s.v[i].z, static_cast<long long>(k[0]), static_cast<long long>(k[1]),
                  static_cast<long long>(k[2]));
    os << s.types[s.type[i]].name << b;
  }
}

void read_restart(std::istream& is, Input& in) {
  const Error bad("the restart file is damaged or not one of ecce-md");
  System& s = in.system;
  std::string w1, w2;
  int version = 0;
  size_t n = 0;
  if (!(is >> w1 >> version) || w1 != "ecce-md-restart" || (version != 2 && version != 3)) throw bad;
  if (!(is >> w1 >> in.first_step >> w2 >> in.start_time) || w1 != "step" || w2 != "time") throw bad;
  std::string w3;
  if (!(is >> w1 >> in.seed >> w2 >> in.exchanged >> w3 >> s.removed_dof) || w1 != "seed" || w2 != "exchanged" ||
      w3 != "removed_dof") throw bad;
  if (!(is >> w1 >> s.box.x >> s.box.y >> s.box.z) || w1 != "box") throw bad;
  s.periodic = s.box.x > 0;
  if (s.periodic && !(s.box.y > 0 && s.box.z > 0)) throw bad;
  s.clear_atoms();
  if (!(is >> w1 >> n)) throw bad;
  std::vector<std::pair<int, size_t>> runs;
  if (w1 == "molecules") {
    for (size_t r = n; r > 0; --r) {
      size_t count = 0;
      if (!(is >> w1 >> count)) throw bad;
      const int k = w1 == "-" ? -1 : find_kind(s, w1);
      if (k < 0 && w1 != "-") throw Error("the restart file has molecule '" + w1 + "', which the input does not define");
      runs.push_back({k, count});
    }
    if (!(is >> w1 >> n)) throw bad;
  }
  if (w1 != "atoms") throw bad;
  for (size_t i = 0; i < n; ++i) {
    Vec3 x, v;
    System::Image m;
    if (!(is >> w1 >> x.x >> x.y >> x.z >> v.x >> v.y >> v.z >> m.k[0] >> m.k[1] >> m.k[2])) throw bad;
    size_t t = 0;
    while (t < s.types.size() && s.types[t].name != w1) ++t;
    if (t == s.types.size()) throw Error("the restart file has atom type '" + w1 + "', which the input does not define");
    s.add_atom(static_cast<int>(t), x, v);
    s.image.back() = m;
  }
  if (runs.empty()) return;
  s.molecules.clear();
  int first = 0;
  for (auto& r : runs)
    for (size_t c = 0; c < r.second; ++c) {
      const int count = r.first < 0 ? 1 : static_cast<int>(s.kinds[r.first].type.size());
      if (first + count > static_cast<int>(n)) throw bad;
      for (int i = 0; r.first >= 0 && i < count; ++i)
        if (s.type[first + i] != s.kinds[r.first].type[i])
          throw Error("molecule " + s.kinds[r.first].name + " of the restart file is not the one of the input");
      s.molecules.push_back({first, count, r.first});
      if (r.first >= 0) s.constraints += s.kinds[r.first].constraints.size();
      first += count;
    }
  if (first != static_cast<int>(n)) throw bad;
}

}  // namespace md
