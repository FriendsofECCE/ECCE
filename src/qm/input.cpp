#include "input.hpp"
#include "d3.hpp"
#include "tspath.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace qm {

static std::string lower(std::string s) {
  for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// "X", optionally with a label ("X1", "X_a"); "Xe" is xenon.
static bool is_dummy_symbol(const std::string& s) {
  if (s.empty() || (s[0] != 'X' && s[0] != 'x')) return false;
  return s.size() == 1 || !std::isalpha(static_cast<unsigned char>(s[1]));
}

// What MP2 is not done with, said before any SCF runs.
static void mp2_refusals(Input& r) {
  if (r.runtype != RunType::Energy)
    throw Error("MP2 gives single-point energies only: ECCE-QM has no MP2 gradient, so there is no optimisation, "
                "frequency, transition-state or IRC run with it. Optimise with HF or DFT and use runtype energy for MP2 "
                "at that geometry");
  if (r.scan.on) throw Error("MP2: a scan is not available; run each point as its own energy calculation");
  if (r.scf.solvent_eps > 0) throw Error("MP2: not available with a solvent");
  if (!r.scf.dispersion.empty()) throw Error("MP2: dispersion d3bj is not added to MP2, which describes dispersion itself");
  if (r.scf.ivo) throw Error("MP2 needs the canonical virtual orbitals; set virtuals canonical");
  if (r.excited_states > 0) throw Error("MP2: excited_states is not available with it");
  if (r.polarizability || r.raman) throw Error("MP2: polarizability and raman are not available with it");
  // The correlation energy is linear in the orbital error.
  r.scf.conv_grad = std::min(r.scf.conv_grad, 1e-8);
}

Input parse_input(std::istream& in) {
  Input r;
  std::string line;
  bool explicit_ref = false;
  bool grid_given = false;
  double unit = kAngstromToBohr;
  std::string method = "hf";
  int lineno = 0;
  std::vector<std::string> geom_lines, reactant_lines, product_lines;
  std::vector<std::string>* in_geom = nullptr;   // the block being read
  struct RawMember { int rank; double source; bool has_source; std::vector<std::string> lines; int line; };
  std::vector<RawMember> raw_members;
  bool in_ensemble = false;
  bool in_basis = false, in_ecp = false, in_cons = false, in_scan = false;
  struct RawCon { std::string kind; std::vector<std::string> args; int line; };
  std::vector<RawCon> raw_cons, raw_scan;
  ShellDef* cur_shell = nullptr;
  EcpDef* cur_ecp = nullptr;
  std::vector<EcpTerm>* cur_terms = nullptr;
  while (std::getline(in, line)) {
    ++lineno;
    auto h = line.find('#');
    if (h != std::string::npos) line.erase(h);
    std::stringstream ss(line);
    std::string key;
    if (!(ss >> key)) continue;
    std::string k = lower(key);
    auto bad = [&](const std::string& m) { return Error("input line " + std::to_string(lineno) + ": " + m); };
    if (in_geom) {
      if (k == "end") { in_geom = nullptr; continue; }
      in_geom->push_back(line);
      continue;
    }
    if (in_ensemble) {
      if (k == "end") { in_ensemble = false; continue; }
      if (k == "member") {
        RawMember m{0, 0, false, {}, lineno};
        std::string w;
        if (!(ss >> m.rank) || m.rank < 1) throw bad("member needs its number (1, 2, ...)");
        if (ss >> w) {
          if (lower(w) != "source_energy_kcal" || !(ss >> m.source)) throw bad("member K may be followed by 'source_energy_kcal X' only");
          m.has_source = true;
        }
        raw_members.push_back(m);
        continue;
      }
      if (raw_members.empty()) throw bad("ensemble: an atom line before the first 'member K'");
      raw_members.back().lines.push_back(line);
      continue;
    }
    if (in_cons || in_scan) {
      if (k == "end") { in_cons = in_scan = false; continue; }
      RawCon c;
      c.kind = k;
      c.line = lineno;
      std::string w;
      while (ss >> w) c.args.push_back(w);
      (in_scan ? raw_scan : raw_cons).push_back(c);
      continue;
    }
    if (in_basis) {
      if (k == "end") { in_basis = false; cur_shell = nullptr; continue; }
      if (k == "shell") {
        std::string el, letter;
        if (!(ss >> el >> letter) || letter.size() != 1) throw bad("shell needs an element and one angular momentum letter");
        const std::string ls = "spdfghi";
        auto l = ls.find(static_cast<char>(std::tolower(static_cast<unsigned char>(letter[0]))));
        if (l == std::string::npos) throw bad("unknown shell type '" + letter + "'");
        auto& v = r.explicit_basis[atomic_number(el)];
        v.emplace_back();
        cur_shell = &v.back();
        cur_shell->l = static_cast<int>(l);
        continue;
      }
      double e, c;
      std::stringstream row(line);
      if (!cur_shell || !(row >> e >> c)) throw bad("expected 'shell <El> <L>' or an 'exponent coefficient' row");
      cur_shell->exps.push_back(e);
      cur_shell->coefs.push_back(c);
      continue;
    }
    if (in_ecp) {
      if (k == "end") { in_ecp = false; cur_ecp = nullptr; cur_terms = nullptr; continue; }
      if (k == "core") {
        std::string el;
        int n;
        if (!(ss >> el >> n) || n < 0 || n % 2) throw bad("core needs an element and the even number of electrons replaced");
        cur_ecp = &r.explicit_ecp[atomic_number(el)];
        *cur_ecp = EcpDef();
        cur_ecp->ncore = n;
        cur_terms = nullptr;
        continue;
      }
      if (k == "potential") {
        std::string w;
        if (!cur_ecp || !(ss >> w)) throw bad("potential needs a core line before it, and local or a letter s, p, d, f, g, h, i");
        w = lower(w);
        const auto l = w.size() == 1 ? std::string("spdfghi").find(w[0]) : std::string::npos;
        if (w == "local") cur_terms = &cur_ecp->local;
        else if (l != std::string::npos) cur_terms = &cur_ecp->semilocal[static_cast<int>(l)];
        else throw bad("unknown potential '" + w + "' (local, s, p, d, f, g, h, i)");
        continue;
      }
      EcpTerm t;
      std::stringstream row(line);
      if (!cur_terms || !(row >> t.n >> t.exp >> t.coef) || t.n < 0 || t.n > 4 || t.exp <= 0)
        throw bad("expected 'core <El> <electrons>', 'potential <local|s|p|...>' or a 'power exponent coefficient' row");
      cur_terms->push_back(t);
      continue;
    }
    if (k == "ecp") { in_ecp = true; continue; }
    if (k == "basis_data") { in_basis = true; continue; }
    if (k == "geometry") { in_geom = &geom_lines; continue; }
    if (k == "reactant") { in_geom = &reactant_lines; continue; }
    if (k == "product") { in_geom = &product_lines; continue; }
    if (k == "ensemble") { in_ensemble = true; continue; }
    if (k == "constraints") { in_cons = true; continue; }
    if (k == "scan") { in_scan = true; continue; }
    std::string rest;
    std::getline(ss, rest);
    rest.erase(0, rest.find_first_not_of(" \t"));
    rest.erase(rest.find_last_not_of(" \t\r\n") + 1);
    if (k == "title") r.title = rest;
    else if (k == "charge") r.mol.charge = std::stoi(rest);
    else if (k == "multiplicity") r.mol.multiplicity = std::stoi(rest);
    else if (k == "method") method = lower(rest);
    else if (k == "basis") r.basis = rest;
    else if (k == "spherical") { std::string v = lower(rest); r.spherical = (v == "true" || v == "yes" || v == "1"); }
    else if (k == "grid") { grid_given = true; std::stringstream g(rest); if (!(g >> r.scf.grid_radial >> r.scf.grid_angular)) throw bad("grid needs two integers"); }
    else if (k == "grid_prune") { std::string v = lower(rest); r.scf.grid_prune = (v == "true" || v == "yes" || v == "on" || v == "1"); }
    else if (k == "guess_mix") { std::string v = lower(rest); r.scf.guess_mix = (v == "true" || v == "yes" || v == "on" || v == "1"); }
    else if (k == "read_orbitals") r.read_orbitals = rest;
    else if (k == "write_orbitals") r.write_orbitals = rest;
    else if (k == "units") { std::string v = lower(rest); unit = (v == "bohr" || v == "au") ? 1.0 : kAngstromToBohr; }
    else if (k == "trace") {
      const std::string v = lower(rest);
      if (v == "true" || v == "yes" || v == "on" || v == "1") r.scf.keep_steps = true;
      else if (v == "false" || v == "no" || v == "off" || v == "0") r.scf.keep_steps = false;
      else throw bad("trace takes true or false");
    }
    else if (k == "maxiter") r.scf.max_iter = std::stoi(rest);
    else if (k == "conv_energy") r.scf.conv_energy = std::stod(rest);
    else if (k == "conv_grad") r.scf.conv_grad = std::stod(rest);
    else if (k == "runtype") {
      std::string v = lower(rest);
      if (v == "energy") r.runtype = RunType::Energy;
      else if (v == "gradient") r.runtype = RunType::Gradient;
      else if (v == "optimize" || v == "opt") r.runtype = RunType::Optimize;
      else if (v == "frequency" || v == "freq") r.runtype = RunType::Frequency;
      else if (v == "optfreq") r.runtype = RunType::OptFreq;
      else if (v == "ts") r.runtype = RunType::TS;
      else if (v == "irc") r.runtype = RunType::IRC;
      else if (v == "refine_energy") { r.runtype = RunType::Energy; r.refine = true; }
      else if (v == "refine_opt") { r.runtype = RunType::Optimize; r.refine = true; }
      else throw bad("runtype must be energy, gradient, optimize, frequency, optfreq, ts, irc, refine_energy or refine_opt");
    }
    else if (k == "refine_window") {
      try { r.refine_window_kj = std::stod(rest); } catch (...) { throw bad("refine_window needs a number (kJ/mol)"); }
      if (!(r.refine_window_kj >= 0)) throw bad("refine_window must not be negative");
    }
    else if (k == "hessian_step") r.hessian_step = std::stod(rest);
    else if (k == "temperature") r.temperature = std::stod(rest);
    else if (k == "pressure") r.pressure = std::stod(rest);
    else if (k == "symmetry_number") r.symmetry_number = std::stoi(rest);
    else if (k == "polarizability" || k == "polarisability" || k == "raman") {
      std::string v = lower(rest);
      const bool on = (v == "true" || v == "yes" || v == "on" || v == "1");
      (k == "raman" ? r.raman : r.polarizability) = on;
    }
    else if (k == "excited_states") {
      size_t used = 0;
      try { r.excited_states = std::stoi(rest, &used); } catch (...) { used = 0; }
      if (used == 0 || rest.find_first_not_of(" \t\r", used) != std::string::npos || r.excited_states < 0)
        throw bad("excited_states takes a number of states");
    }
    else if (k == "excited_method") {
      const std::string v = lower(rest);
      if (v != "tda" && v != "full") throw bad("excited_method must be tda or full");
      r.excited_full = v == "full";
    }
    else if (k == "excited_spin") {
      const std::string v = lower(rest);
      if (v == "singlet") r.excited_spin = ExcitedSpin::Singlet;
      else if (v == "triplet") r.excited_spin = ExcitedSpin::Triplet;
      else if (v == "both") r.excited_spin = ExcitedSpin::Both;
      else throw bad("excited_spin must be singlet, triplet or both");
    }
    else if (k == "parallel_points") {
      const std::string v = lower(rest);
      r.parallel_points = (v == "true" || v == "yes" || v == "on" || v == "1");
    }
    else if (k == "numeric_hessian") {
      const std::string v = lower(rest);
      r.numeric_hessian = (v == "true" || v == "yes" || v == "on" || v == "1");
    }
    else if (k == "field_step") r.field_step = std::stod(rest);
    else if (k == "maxsteps") r.opt.max_steps = std::stoi(rest);
    else if (k == "point_orbitals") {
      const std::string v = lower(rest);
      r.point_orbitals = !(v == "no" || v == "false" || v == "off" || v == "0");
    }
    else if (k == "irc_step") r.irc.step = std::stod(rest);
    else if (k == "irc_max_points") r.irc.max_points = std::stoi(rest);
    else if (k == "irc_hessian_every") r.irc.hessian_every = std::stoi(rest);
    else if (k == "irc_direction") {
      const std::string v = lower(rest);
      if (v == "both") r.irc_direction = 0;
      else if (v == "forward") r.irc_direction = 1;
      else if (v == "backward") r.irc_direction = -1;
      else throw bad("irc_direction must be both, forward or backward");
    }
    else if (k == "ts_hessian_every") {
      r.opt.ts_hessian_every = std::stoi(rest);
      if (r.opt.ts_hessian_every < 0) throw bad("ts_hessian_every must not be negative");
    }
    else if (k == "ts_images") {
      r.ts_images = std::stoi(rest);
      if (r.ts_images < 3 || r.ts_images > 51) throw bad("ts_images must be 3 to 51");
    }
    else if (k == "ts_mode") r.opt.ts_mode = std::stoi(rest);
    else if (k == "ts_follow") {
      std::stringstream cs(lower(rest));
      std::string w;
      cs >> w;
      GeoConstraint& g = r.opt.ts_follow;
      int nidx;
      if (w == "bond") { g.kind = GeoConstraint::Bond; nidx = 2; }
      else if (w == "angle") { g.kind = GeoConstraint::Angle; nidx = 3; }
      else if (w == "torsion" || w == "dihedral") { g.kind = GeoConstraint::Torsion; nidx = 4; }
      else throw bad("ts_follow: '" + w + "' is not bond, angle or torsion");
      for (int i = 0; i < nidx; ++i) {
        int a;
        if (!(cs >> a)) throw bad("ts_follow: " + w + " needs " + std::to_string(nidx) + " atom numbers");
        g.atoms[i] = a - 1;   // checked against the geometry below
      }
      r.opt.has_ts_follow = true;
    }
    else if (k == "opt_conv") r.opt.set_convergence(lower(rest));
    else if (k == "charges") {
      std::stringstream cs(lower(rest));
      std::string w;
      while (cs >> w) {
        if (w == "loewdin" || w == "lowdin") r.charges.loewdin = true;
        else if (w == "chelpg") r.charges.chelpg = true;
        else if (w == "mk" || w == "merz-kollman") r.charges.mk = true;
        else if (w == "none") r.charges = ChargeOptions();
        else throw bad("charges: unknown scheme '" + w + "' (loewdin, chelpg, mk)");
      }
    }
    else if (k == "localise" || k == "localize") {
      const std::string v = lower(rest);
      r.localise = (v == "true" || v == "yes" || v == "on" || v == "1");
    }
    else if (k == "virtuals") {
      const std::string v = lower(rest);
      if (v == "ivo") r.scf.ivo = true;
      else if (v == "canonical") r.scf.ivo = false;
      else throw bad("virtuals must be canonical or ivo");
    }
    else if (k == "solvent") {
      const std::string v = lower(rest);
      if (v == "none" || v == "vacuum" || v.empty()) { r.solvent.clear(); r.scf.solvent_eps = 0; }
      else {
        double eps;
        if (!solvent_epsilon(v, eps)) throw bad("solvent '" + rest + "' is not known (" + solvent_names() + "); use epsilon <value>");
        r.solvent = v;
        r.scf.solvent_eps = eps;
      }
    }
    else if (k == "epsilon") {
      double eps;
      try { eps = std::stod(rest); } catch (...) { throw bad("epsilon needs a number"); }
      if (!(eps >= 1.0)) throw bad("epsilon must be at least 1");
      r.solvent = "epsilon";
      r.scf.solvent_eps = eps;
    }
    else if (k == "cavity_scale") {
      try { r.scf.cavity_scale = std::stod(rest); } catch (...) { throw bad("cavity_scale needs a number"); }
      if (!(r.scf.cavity_scale > 0)) throw bad("cavity_scale must be positive");
    }
    else if (k == "density_fitting") {
      const std::string v = lower(rest);
      if (v == "true" || v == "yes" || v == "on" || v == "1") r.scf.fit = true;
      else if (v == "false" || v == "no" || v == "off" || v == "0") r.scf.fit = false;
      else throw bad("density_fitting must be true or false");
    }
    else if (k == "frozen_core") {
      const std::string v = lower(rest);
      if (v == "true" || v == "yes" || v == "on" || v == "1") r.mp2.frozen_core = true;
      else if (v == "false" || v == "no" || v == "off" || v == "0") r.mp2.frozen_core = false;
      else throw bad("frozen_core must be true or false");
    }
    else if (k == "mp2_density_fitting") {
      const std::string v = lower(rest);
      if (v == "auto") r.mp2.fitting = Mp2Fitting::Auto;
      else if (v == "true" || v == "yes" || v == "on" || v == "1") r.mp2.fitting = Mp2Fitting::Yes;
      else if (v == "false" || v == "no" || v == "off" || v == "0") r.mp2.fitting = Mp2Fitting::No;
      else throw bad("mp2_density_fitting must be auto, true or false");
    }
    else if (k == "dispersion") {
      const std::string v = lower(rest);
      if (v == "none" || v.empty()) r.scf.dispersion.clear();
      else if (v == "d3bj" || v == "d3(bj)") r.scf.dispersion = "d3bj";
      else throw bad("dispersion must be none or d3bj");
    }
    else if (k == "molden") r.molden = true;
    else throw bad("unknown keyword '" + key + "'");
  }
  auto read_atoms = [&](const std::vector<std::string>& lines, Molecule& into) {
    for (const auto& gl : lines) {
      std::stringstream ss(gl);
      std::string sym;
      Atom a;
      if (!(ss >> sym >> a.x[0] >> a.x[1] >> a.x[2])) throw Error("bad geometry line: " + gl);
      a.Z = is_dummy_symbol(sym) ? 0 : atomic_number(sym);
      std::string flag;   // optional fifth column: "ghost"
      if (ss >> flag) {
        if (lower(flag) != "ghost") throw Error("bad geometry line (only 'ghost' may follow the coordinates): " + gl);
        if (a.Z == 0) throw Error("a dummy atom cannot be a ghost: " + gl);
        a.ghost_Z = a.Z;
        a.Z = 0;
      }
      for (double& v : a.x) v *= unit;
      into.atoms.push_back(a);
    }
  };
  if (r.refine) {
    if (!geom_lines.empty()) throw Error("refine_energy and refine_opt take their structures from the ensemble block, not a geometry block");
    if (raw_members.empty()) throw Error("refine_energy and refine_opt need an ensemble block with at least one 'member K'");
    if (r.scan.on || !raw_scan.empty()) throw Error("a scan cannot be combined with refine_energy or refine_opt");
    for (const auto& rm : raw_members) {
      EnsembleMember m;
      m.rank = rm.rank;
      m.source_kcal = rm.source;
      m.has_source = rm.has_source;
      m.mol.charge = r.mol.charge;
      m.mol.multiplicity = r.mol.multiplicity;
      read_atoms(rm.lines, m.mol);
      if (m.mol.atoms.empty()) throw Error("input line " + std::to_string(rm.line) + ": member " + std::to_string(rm.rank) + " has no atoms");
      if (r.refine_window_kj >= 0 && !rm.has_source)
        throw Error("input line " + std::to_string(rm.line) + ": refine_window needs 'source_energy_kcal X' on every member");
      r.ensemble.push_back(m);
    }
    for (const auto& m : r.ensemble) {
      bool same = m.mol.atoms.size() == r.ensemble[0].mol.atoms.size();
      for (size_t i = 0; same && i < m.mol.atoms.size(); ++i) same = m.mol.atoms[i].Z == r.ensemble[0].mol.atoms[i].Z;
      if (!same) throw Error("member " + std::to_string(m.rank) + " has other atoms than member " + std::to_string(r.ensemble[0].rank) +
                             ": an ensemble is one molecule in several geometries, atoms in the same order");
    }
    r.mol = r.ensemble[0].mol;
  } else {
    if (!raw_members.empty()) throw Error("an ensemble block needs runtype refine_energy or refine_opt");
  }
  read_atoms(geom_lines, r.mol);
  if (!reactant_lines.empty() || !product_lines.empty()) {
    if (r.runtype != RunType::TS) throw Error("reactant and product blocks need runtype ts");
    if (reactant_lines.empty() || product_lines.empty())
      throw Error(std::string("runtype ts: the ") + (reactant_lines.empty() ? "reactant" : "product") +
                  " is missing; give both ends, or only a geometry near the transition state");
    r.two_ends = true;
    r.has_guess = !r.mol.atoms.empty();
    r.reactant.charge = r.product.charge = r.mol.charge;
    r.reactant.multiplicity = r.product.multiplicity = r.mol.multiplicity;
    read_atoms(reactant_lines, r.reactant);
    read_atoms(product_lines, r.product);
    for (const Molecule* m : {&r.reactant, &r.product})
      if (m->without_dummies().atoms.size() != m->atoms.size() || m->has_ghost())
        throw Error("reactant and product take no dummy or ghost atoms");
    require_same_atoms(r.reactant, r.product, "reactant", "product");
    if (r.has_guess) require_same_atoms(r.reactant, r.mol, "reactant", "geometry");
    else r.mol = r.reactant;
    if (straight_length(r.reactant, superpose(r.reactant, r.product)) < 0.05)
      throw Error("the reactant and the product are the same structure, atom by atom. If each was optimised, one of them "
                  "may not be a minimum at this level; if the reaction exchanges equal atoms, number them differently in the product");
  }
  if (r.mol.atoms.empty()) throw Error("no geometry given");
  for (const auto& e : r.explicit_ecp)
    if (e.second.local.empty())
      throw Error("ecp: " + std::string(element_symbol(e.first)) + " has no rows under 'potential local'. In a calculation from an older ECCE, "
                  "choose the basis set again; in your own input, give one row '2 1.0 0.0' if that part is zero");
  if (r.mol.without_dummies().atoms.empty()) throw Error("the geometry holds only dummy atoms");
  {
    bool real = false;
    for (const auto& at : r.mol.atoms) real = real || at.Z != 0;
    if (!real) throw Error("the geometry holds no real atom (only dummy or ghost centres): nothing to compute");
  }
  if (r.mol.has_ghost()) {
    // Only a single-point energy is defined: gradients, Hessians, charges
    // and solvent cavities have no ghost-aware code path.
    if (r.runtype != RunType::Energy) throw Error("ghost atoms: only runtype energy is supported (no geometry optimisation with ghost centres)");
    if (r.scf.solvent_eps > 0) throw Error("ghost atoms: not supported with a solvent");
    if (r.charges.any()) throw Error("ghost atoms: the charges keyword is not supported");
    if (r.polarizability || r.raman) throw Error("ghost atoms: polarizability/raman are not supported");
    r.localise = false;
  }

  // constraints: atom numbers are 1-based and count the dummy atoms; bond
  // values are in the geometry units, angles and torsions in degrees.
  const int nat = static_cast<int>(r.mol.atoms.size());
  for (const auto& c : raw_cons) {
    auto bad = [&](const std::string& m) { return Error("input line " + std::to_string(c.line) + ": " + m); };
    GeoConstraint g;
    int nidx;
    if (c.kind == "bond") { g.kind = GeoConstraint::Bond; nidx = 2; }
    else if (c.kind == "angle") { g.kind = GeoConstraint::Angle; nidx = 3; }
    else if (c.kind == "torsion" || c.kind == "dihedral") { g.kind = GeoConstraint::Torsion; nidx = 4; }
    else if (c.kind == "fix") { g.kind = GeoConstraint::Fix; nidx = 1; }
    else throw bad("constraints: unknown entry '" + c.kind + "' (bond, angle, torsion, fix)");
    if (static_cast<int>(c.args.size()) < nidx || static_cast<int>(c.args.size()) > nidx + (g.kind == GeoConstraint::Fix ? 0 : 1))
      throw bad("constraints: '" + c.kind + "' needs " + std::to_string(nidx) + " atom numbers" +
                (g.kind == GeoConstraint::Fix ? "" : " and an optional value"));
    for (int i = 0; i < nidx; ++i) {
      int a;
      try { a = std::stoi(c.args[i]); } catch (...) { throw bad("constraints: '" + c.args[i] + "' is not an atom number"); }
      if (a < 1 || a > nat) throw bad("constraints: atom " + std::to_string(a) + " is not in the geometry");
      g.atoms[i] = a - 1;
      for (int j = 0; j < i; ++j)
        if (g.atoms[j] == g.atoms[i]) throw bad("constraints: an atom is named twice");
    }
    if (static_cast<int>(c.args.size()) > nidx) {
      double v;
      try { v = std::stod(c.args[nidx]); } catch (...) { throw bad("constraints: '" + c.args[nidx] + "' is not a number"); }
      g.has_value = true;
      g.value = g.kind == GeoConstraint::Bond ? v * unit : v * kPi / 180.0;
    }
    r.opt.constraints.push_back(g);
  }
  if (!raw_scan.empty()) {
    const RawCon& c = raw_scan[0];
    auto bad = [&](const std::string& m) { return Error("input line " + std::to_string(c.line) + ": " + m); };
    if (raw_scan.size() > 1) throw bad("scan: one coordinate only");
    GeoConstraint& g = r.scan.constraint;
    int nidx;
    if (c.kind == "bond") { g.kind = GeoConstraint::Bond; nidx = 2; }
    else if (c.kind == "angle") { g.kind = GeoConstraint::Angle; nidx = 3; }
    else if (c.kind == "torsion" || c.kind == "dihedral") { g.kind = GeoConstraint::Torsion; nidx = 4; }
    else throw bad("scan: unknown coordinate '" + c.kind + "' (bond, angle, torsion)");
    if (static_cast<int>(c.args.size()) != nidx + 3)
      throw bad("scan: '" + c.kind + "' needs " + std::to_string(nidx) + " atom numbers, from, to and the number of points");
    for (int i = 0; i < nidx; ++i) {
      int a;
      try { a = std::stoi(c.args[i]); } catch (...) { throw bad("scan: '" + c.args[i] + "' is not an atom number"); }
      if (a < 1 || a > nat) throw bad("scan: atom " + std::to_string(a) + " is not in the geometry");
      g.atoms[i] = a - 1;
      for (int j = 0; j < i; ++j)
        if (g.atoms[j] == g.atoms[i]) throw bad("scan: an atom is named twice");
    }
    double v0, v1;
    try {
      v0 = std::stod(c.args[nidx]);
      v1 = std::stod(c.args[nidx + 1]);
      r.scan.points = std::stoi(c.args[nidx + 2]);
    } catch (...) { throw bad("scan: from, to and the number of points must be numbers"); }
    if (r.scan.points < 1) throw bad("scan: needs at least one point");
    const double f = g.kind == GeoConstraint::Bond ? unit : kPi / 180.0;
    r.scan.start = v0 * f;
    r.scan.end = v1 * f;
    g.has_value = true;
    g.value = r.scan.start;
    r.scan.on = true;
    // On an energy run the scan is rigid: the coordinate is set, nothing relaxes.
    if (r.runtype != RunType::Optimize && r.runtype != RunType::Energy)
      throw bad("scan needs runtype optimize (relaxed) or energy (rigid)");
  }
  if (r.scf.solvent_eps > 0 && (r.polarizability || r.raman))
    throw Error("a solvent (CPCM) is not available with polarizability or raman: the solvent response to a field is not implemented; "
                "remove the solvent for those properties");
  if (r.raman && !does_frequencies(r.runtype)) throw Error("raman needs runtype frequency or optfreq");
  if (r.field_step <= 0) throw Error("field_step must be positive");
  if (r.runtype == RunType::TS && (!r.opt.constraints.empty() || r.mol.without_dummies().atoms.size() != r.mol.atoms.size()))
    throw Error("runtype ts takes no constraints and no dummy atoms");
  if (r.runtype == RunType::IRC) {
    if (!r.opt.constraints.empty() || r.mol.without_dummies().atoms.size() != r.mol.atoms.size())
      throw Error("runtype irc takes no constraints and no dummy atoms");
    if (r.irc.step <= 0 || r.irc.max_points < 0 || r.irc.hessian_every < 0)
      throw Error("irc_step must be positive, irc_max_points 0 (automatic) or more and irc_hessian_every not negative");
  }
  if (r.opt.ts_mode < 0) throw Error("ts_mode must be 1 or more");
  if (r.opt.has_ts_follow) {
    const int nidx = r.opt.ts_follow.kind == GeoConstraint::Bond ? 2 : r.opt.ts_follow.kind == GeoConstraint::Angle ? 3 : 4;
    for (int i = 0; i < nidx; ++i) {
      const int a = r.opt.ts_follow.atoms[i];
      if (a < 0 || a >= static_cast<int>(r.mol.atoms.size())) throw Error("ts_follow: atom " + std::to_string(a + 1) + " is not in the geometry");
      for (int j = 0; j < i; ++j)
        if (r.opt.ts_follow.atoms[j] == a) throw Error("ts_follow: an atom is named twice");
    }
  }
  if (does_frequencies(r.runtype) && does_optimize(r.runtype) && !r.opt.constraints.empty())
    throw Error("optfreq with constraints: frequencies at a constrained geometry are not at a minimum; "
                "run runtype optimize with the constraints and a separate frequency run without them");

  // method prefix
  std::string m = method;
  Reference ref = r.mol.multiplicity == 1 ? Reference::Restricted : Reference::RestrictedOpen;
  // r2scan is a method, not r in front of one.
  bool bare = false;
  try { functional_by_name(m); bare = true; } catch (const Error&) {}
  if (bare) {}
  else if (m.compare(0, 2, "ro") == 0 && m != "ro") { ref = Reference::RestrictedOpen; m = m.substr(2); explicit_ref = true; }
  else if (m[0] == 'u') { ref = Reference::Unrestricted; m = m.substr(1); explicit_ref = true; }
  else if (m[0] == 'r' && m != "r") { ref = Reference::Restricted; m = m.substr(1); explicit_ref = true; }
  if (m == "mp2") {
    // MP2 sits on the HF orbitals.  An open shell without a prefix gets UHF:
    // restricted open-shell MP2 is not implemented, and a closed-shell "ro" is RHF.
    if (ref == Reference::RestrictedOpen && r.mol.multiplicity > 1) {
      if (explicit_ref)
        throw Error("method romp2: restricted open-shell MP2 is not available; use ump2 (MP2 on UHF orbitals) for an open shell");
      ref = Reference::Unrestricted;
    }
    if (ref == Reference::RestrictedOpen) ref = Reference::Restricted;
    m = "hf";
    r.mp2.on = true;
    mp2_refusals(r);
  }
  r.scf.method = m;
  // r2SCAN on 99 radial points is still 2e-6 Eh from the converged grid; 150 brings it within 1e-7.
  if (!grid_given && functional_by_name(m).mgga) r.scf.grid_radial = std::max(r.scf.grid_radial, 150);
  if (!r.scf.dispersion.empty()) {
    D3Params dp;
    if (!d3bj_params(r.scf.method, dp)) throw Error("dispersion d3bj has no parameters for method " + r.scf.method + " (hf, pbe, r2scan, tpss, b3lyp, pbe0, tpssh have them)");
  }
  r.scf.reference = ref;
  if (r.excited_states > 0) {
    if (r.runtype == RunType::IRC) throw Error("excited_states: not available on an IRC; run them at one of its points");
    const std::string why = excited_states_refusal(r.scf);
    if (!why.empty()) throw Error("excited_states: " + why);
  }
  if (functional_by_name(m).range_separated() && r.scf.fit)
    throw Error("density_fitting: not available with the range-separated functional " + m + "; set density_fitting false");
  return r;
}

Input parse_input_file(const std::string& path) {
  std::ifstream f(path);
  if (!f) throw Error("cannot open input file " + path);
  return parse_input(f);
}

}  // namespace qm
