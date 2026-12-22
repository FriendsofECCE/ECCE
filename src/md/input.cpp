#include "input.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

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

}  // namespace

Input parse_input(std::istream& is) {
  Input in;
  System& s = in.system;
  bool cutoff_given = false, seed_given = false, velocities_given = false;
  std::string text, block;
  int no = 0;
  while (std::getline(is, text)) {
    ++no;
    const size_t hash = text.find('#');
    if (hash != std::string::npos) text.erase(hash);
    const Line l(text, no);
    if (l.size() == 0) continue;
    const std::string key = lower(l.word(0));

    if (!block.empty()) {
      if (key == "end") { block.clear(); continue; }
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
      } else {
        const int t = find_type(s, l, 0);
        const Vec3 x{l.real(1), l.real(2), l.real(3)};
        Vec3 v;
        if (l.size() > 4) v = {l.real(4), l.real(5), l.real(6)};
        s.add_atom(t, x, v);
      }
      continue;
    }

    if (key == "title") {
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
      else l.fail("lj_cutoff must be shift, tail or cut");
    } else if (key == "mixing") {
      const std::string v = lower(l.word(1));
      if (v == "lorentz-berthelot") in.force.mixing = Mixing::LorentzBerthelot;
      else if (v == "geometric") in.force.mixing = Mixing::Geometric;
      else l.fail("mixing must be lorentz-berthelot or geometric");
    } else if (key == "ewald_accuracy") in.force.ewald_accuracy = l.positive(1);
    else if (key == "timestep") in.timestep = l.positive(1);
    else if (key == "steps") in.steps = l.integer(1, 0);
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
    else if (key == "types" || key == "pairs" || key == "atoms") block = key;
    else l.fail("unknown keyword '" + l.word(0) + "'");
  }
  if (!block.empty()) throw Error("the " + block + " block has no end line");
  if (!in.read_restart.empty()) {
    std::ifstream f(in.read_restart);
    if (!f) throw Error("cannot read the restart file " + in.read_restart);
    const uint64_t seed = in.seed;
    read_restart(f, in);
    if (seed_given) in.seed = seed;
  }
  if (s.size() == 0) throw Error("the input has no atoms");
  if (!cutoff_given && !s.periodic) in.force.cutoff = 0;
  if (!velocities_given) in.draw_velocities = in.temperature >= 0 && in.read_restart.empty();
  if (in.draw_velocities && in.temperature < 0) throw Error("velocities draw needs a temperature");
  if (in.restart_every > 0 && in.write_restart.empty()) throw Error("restart_every needs write_restart <file>");
  in.ensemble.temperature = in.temperature;
  if (in.ensemble.kind != Ensemble::NVE) {
    if (!(in.temperature > 0)) throw Error("ensemble nvt and npt need a temperature above 0 K");
    // A drift of the whole system would take part in the temperature.
    if (!in.remove_momentum) throw Error("ensemble nvt and npt need remove_momentum yes");
  }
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
  std::snprintf(b, sizeof b, "ecce-md-restart 2\nstep %ld time %.17g\nseed %llu exchanged %.17g removed_dof %d\n"
                "box %.17g %.17g %.17g\natoms %zu\n", step, time, static_cast<unsigned long long>(seed), exchanged, s.removed_dof,
                s.periodic ? s.box.x : 0.0, s.periodic ? s.box.y : 0.0, s.periodic ? s.box.z : 0.0, s.size());
  os << b;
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
  if (!(is >> w1 >> version) || w1 != "ecce-md-restart" || version != 2) throw bad;
  if (!(is >> w1 >> in.first_step >> w2 >> in.start_time) || w1 != "step" || w2 != "time") throw bad;
  std::string w3;
  if (!(is >> w1 >> in.seed >> w2 >> in.exchanged >> w3 >> s.removed_dof) || w1 != "seed" || w2 != "exchanged" ||
      w3 != "removed_dof") throw bad;
  if (!(is >> w1 >> s.box.x >> s.box.y >> s.box.z) || w1 != "box") throw bad;
  s.periodic = s.box.x > 0;
  if (s.periodic && !(s.box.y > 0 && s.box.z > 0)) throw bad;
  if (!(is >> w1 >> n) || w1 != "atoms") throw bad;
  s.type.clear(); s.mass.clear(); s.charge.clear(); s.x.clear(); s.v.clear(); s.image.clear();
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
}

}  // namespace md
