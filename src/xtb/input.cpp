// SPDX-License-Identifier: ECL-2.0
#include "input.hpp"
#include "cluster.hpp"
#include "../qm/cavity.hpp"

#include "../qm/molecule.hpp"
#include "../qm/tspath.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace eccextb {
namespace {
std::vector<std::string> words(std::string line) {
  line = line.substr(0, line.find('#'));
  std::istringstream in(line);
  std::vector<std::string> out;
  for (std::string w; in >> w;) out.push_back(w);
  return out;
}

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  return s;
}

struct Atoms {
  std::vector<int> z;
  std::vector<Eigen::Vector3d> places;  // angstrom
};

struct Entry {  // a line of the constraints or scan block, read once the atoms are known
  int line = 0;
  std::vector<std::string> words;
};

Molecule toMolecule(const Atoms& atoms) {
  Molecule mol;
  mol.z = atoms.z;
  mol.xyz.resize(3, atoms.places.size());
  for (std::size_t i = 0; i < atoms.places.size(); ++i) mol.xyz.col(i) = atoms.places[i] / kBohrInAngstrom;
  return mol;
}

// The coordinate kinds and atom numbers of ecce-qm's constraints, scan and ts_follow.
int coordinateKind(const std::string& word, qm::GeoConstraint& c, bool fix) {
  if (word == "bond") { c.kind = qm::GeoConstraint::Bond; return 2; }
  if (word == "angle") { c.kind = qm::GeoConstraint::Angle; return 3; }
  if (word == "torsion" || word == "dihedral") { c.kind = qm::GeoConstraint::Torsion; return 4; }
  if (fix && word == "fix") { c.kind = qm::GeoConstraint::Fix; return 1; }
  return 0;
}
}  // namespace

bool isInputFile(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot read " + path);
  for (std::string line; std::getline(in, line);) {
    const auto w = words(line);
    if (!w.empty()) return w[0].find_first_not_of("0123456789") != std::string::npos;
    if (line.find('#') == std::string::npos) return false;
  }
  return false;
}

Molecule readInput(const std::string& path, Options& opt, RunOptions& run) {
  std::ifstream in(path);
  Molecule mol;
  mol.charge = 0;
  int multiplicity = 0, number = 0;
  Atoms geometry, reactant, product;
  Atoms* inAtoms = nullptr;
  std::vector<Entry> constraints, scan;
  std::vector<Entry>* inEntries = nullptr;
  std::set<std::string> seen;
  for (std::string line; std::getline(in, line);) {
    ++number;
    const auto w = words(line);
    if (w.empty()) continue;
    const auto stop = [&](const std::string& why) {
      throw std::runtime_error("line " + std::to_string(number) + " of the input: " + why);
    };
    const auto real = [&](const std::string& text) {
      std::size_t used = 0;
      double x = 0;
      try { x = std::stod(text, &used); } catch (const std::exception&) { used = 0; }
      if (!used || used != text.size() || !std::isfinite(x)) stop("\"" + text + "\" is not a number");
      return x;
    };
    const auto whole = [&](const std::string& text) {
      const double x = real(text);
      if (x != std::floor(x) || std::fabs(x) > 1e6) stop("\"" + text + "\" is not a whole number");
      return int(x);
    };
    const std::string key = lower(w[0]);
    if (inAtoms) {
      if (key == "end") { inAtoms = nullptr; continue; }
      if (w.size() != 4) stop("an atom is an element and three coordinates");
      try { inAtoms->z.push_back(qm::atomic_number(w[0])); }
      catch (const std::exception&) { stop("\"" + w[0] + "\" is not an element"); }
      inAtoms->places.emplace_back(real(w[1]), real(w[2]), real(w[3]));
      continue;
    }
    if (inEntries) {
      if (key == "end") { inEntries = nullptr; continue; }
      Entry e{number, w};
      e.words[0] = key;
      inEntries->push_back(e);
      continue;
    }
    if (!seen.insert(key).second) stop(key + " is given twice");
    if (key == "geometry") { inAtoms = &geometry; continue; }
    if (key == "reactant") { inAtoms = &reactant; continue; }
    if (key == "product") { inAtoms = &product; continue; }
    if (key == "constraints") { inEntries = &constraints; continue; }
    if (key == "scan") { inEntries = &scan; continue; }
    if (key == "ts_follow") {
      const int n = coordinateKind(w.size() > 1 ? lower(w[1]) : "", run.tsFollow, false);
      if (!n) stop("ts_follow is bond, angle or torsion and its atom numbers");
      if (int(w.size()) != n + 2) stop("ts_follow: " + lower(w[1]) + " needs " + std::to_string(n) + " atom numbers");
      for (int i = 0; i < n; ++i) run.tsFollow.atoms[i] = whole(w[i + 2]) - 1;  // checked against the geometry below
      run.hasTsFollow = true;
      continue;
    }
    if (w.size() != 2) stop(key + " takes one value");
    const std::string value = lower(w[1]);
    if (key == "method") {
      if (value != "gfn2-xtb") stop("the only method is GFN2-xTB");
    } else if (key == "runtype") {
      if (value != "energy" && value != "optimize" && value != "frequency" && value != "optfreq" &&
          value != "conformers" && value != "protonate" && value != "tautomerize" && value != "solvate" && value != "ts" && value != "irc")
        stop("runtype is energy, optimize, frequency, optfreq, conformers, protonate, tautomerize, solvate, ts or irc");
      run.conformers = value == "conformers";
      run.protonate = value == "protonate";
      run.tautomerize = value == "tautomerize";
      run.solvate = value == "solvate";
      run.ts = value == "ts";
      run.irc = value == "irc";
      run.optimize = value == "optimize" || value == "optfreq";
      run.frequencies = value == "frequency" || value == "optfreq" || value == "ts";
    } else if (key == "charge") {
      mol.charge = whole(value);
    } else if (key == "multiplicity") {
      if ((multiplicity = whole(value)) < 1) stop("the multiplicity is 1 or more");
    } else if (key == "opt_conv") {
      if (value != "normal" && value != "tight") stop("opt_conv is normal or tight");
      run.convergence = value;
    } else if (key == "maxsteps") {
      if ((run.maxSteps = whole(value)) < 1) stop("maxsteps is 1 or more");
    } else if (key == "conf_window") {
      if (!((run.search.window = real(value)) > 0)) stop("conf_window is above 0 kJ/mol");
    } else if (key == "shell_solvent") {
      Molecule unused;
      if (!shellSolvent(value, unused)) stop("shell_solvent is water, methanol or acetonitrile");
      run.shellSolvent = value;
    } else if (key == "nsolv") {
      if ((run.shellCount = whole(value)) < 1) stop("nsolv is 1 or more");
    } else if (key == "prot_window") {
      if (!((run.protonationWindow = real(value)) > 0)) stop("prot_window is above 0 kJ/mol");
    } else if (key == "taut_window") {
      if (!((run.tautomerWindow = real(value)) > 0)) stop("taut_window is above 0 kJ/mol");
    } else if (key == "conf_starts") {
      if ((run.search.starts = whole(value)) < 1) stop("conf_starts is 1 or more");
    } else if (key == "conf_seed") {
      if ((run.search.seed = whole(value)) < 0) stop("conf_seed is 0 or more");
    } else if (key == "guest_atoms") {
      // "7-9" or "1-5,9": atom numbers from 1, kept as a sorted list from 0.
      std::set<int> atoms;
      std::istringstream parts(value);
      for (std::string part; std::getline(parts, part, ',');) {
        const std::size_t dash = part.find('-');
        const std::string from = part.substr(0, dash), to = dash == std::string::npos ? from : part.substr(dash + 1);
        if (from.empty() || to.empty() || from.find_first_not_of("0123456789") != std::string::npos ||
            to.find_first_not_of("0123456789") != std::string::npos || from.size() > 6 || to.size() > 6)
          stop("guest_atoms is atom numbers and ranges such as 7-9 or 1-5,9");
        const int a = std::stoi(from), b = std::stoi(to);
        if (a < 1 || b < a) stop("guest_atoms: \"" + part + "\" is not a range from a lower to a higher atom number");
        for (int i = a; i <= b; ++i) atoms.insert(i - 1);
      }
      if (atoms.empty()) stop("guest_atoms names no atom");
      run.search.guest.assign(atoms.begin(), atoms.end());
    } else if (key == "guest_charge") {
      run.search.guestCharge = whole(value);
    } else if (key == "ts_images") {
      if ((run.tsImages = whole(value)) < 3 || run.tsImages > 51) stop("ts_images is from 3 to 51");
    } else if (key == "ts_hessian_every") {
      if ((run.tsHessianEvery = whole(value)) < 0) stop("ts_hessian_every is 0 or more");
    } else if (key == "ts_mode") {
      if ((run.tsMode = whole(value)) < 0) stop("ts_mode is 1 or more");
    } else if (key == "irc_step") {
      if (!((run.ircOptions.step = real(value)) > 0)) stop("irc_step is above 0");
    } else if (key == "irc_max_points") {
      if ((run.ircOptions.max_points = whole(value)) < 0) stop("irc_max_points is 0 (automatic) or more");
    } else if (key == "irc_hessian_every") {
      if ((run.ircOptions.hessian_every = whole(value)) < 0) stop("irc_hessian_every is 0 or more");
    } else if (key == "irc_direction") {
      if (value == "both") run.ircDirection = 0;
      else if (value == "forward") run.ircDirection = 1;
      else if (value == "backward") run.ircDirection = -1;
      else stop("irc_direction is both, forward or backward");
    } else if (key == "scf_maxcycles") {
      if ((opt.maxIterations = whole(value)) < 1) stop("scf_maxcycles is 1 or more");
    } else if (key == "solvent" || key == "epsilon") {
      if (seen.count("solvent") && seen.count("epsilon")) stop("give solvent or epsilon, not both");
      if (key == "epsilon") {
        if (!((opt.epsilon = real(value)) >= 1)) stop("epsilon is 1 or more");
        opt.solvent = key;
      } else if (value != "none") {
        if (!qm::solvent_epsilon(value, opt.epsilon))
          stop("the solvent is none, " + qm::solvent_names() + "; for another one give epsilon and its dielectric constant");
        opt.solvent = value;
      }
    } else if (key == "cavity_points") {
      if ((opt.cavityPoints = whole(value)) < 26 || opt.cavityPoints > 590) stop("cavity_points is from 26 to 590");
    } else if (key == "cavity_scale") {
      if (!((opt.cavityScale = real(value)) >= 0.5 && opt.cavityScale <= 3)) stop("cavity_scale is from 0.5 to 3");
    } else if (key == "electronic_temperature") {
      if (!((opt.temperature = real(value)) > 0)) stop("the temperature is above 0 K");
    } else {
      stop("\"" + w[0] + "\" is not a keyword");
    }
  }
  if (inAtoms || inEntries) throw std::runtime_error("a block has no end line");
  const auto fail = [](const std::string& why) { throw std::runtime_error(why); };
  const int charge = mol.charge;
  if (!reactant.z.empty() || !product.z.empty()) {
    if (!run.ts) fail("reactant and product blocks need runtype ts");
    if (reactant.z.empty() || product.z.empty())
      fail(std::string("runtype ts: the ") + (reactant.z.empty() ? "reactant" : "product") + " block is missing");
    run.twoEnds = true;
    run.hasGuess = !geometry.z.empty();
    run.reactant = toMolecule(reactant);
    run.product = toMolecule(product);
    qm::require_same_atoms(toQm(run.reactant), toQm(run.product), "reactant", "product");
    if (!run.hasGuess) geometry = reactant;
  }
  if (geometry.z.empty()) fail("the input has no atoms");
  mol = toMolecule(geometry);
  mol.charge = charge;
  mol.unpaired = multiplicity ? multiplicity - 1 : -1;
  for (Molecule* m : {&run.reactant, &run.product}) { m->charge = mol.charge; m->unpaired = mol.unpaired; }
  if (run.twoEnds) {
    if (run.hasGuess) qm::require_same_atoms(toQm(run.reactant), toQm(mol), "reactant", "geometry");
    if (qm::straight_length(toQm(run.reactant), qm::superpose(toQm(run.reactant), toQm(run.product))) < 0.05)
      fail("the reactant and the product are the same structure, atom by atom");
  }

  // Atom numbers count from 1; bonds are in angstrom, angles and torsions in degrees.
  const auto atomsOf = [&](const Entry& e, qm::GeoConstraint& c, int n, const char* what) {
    for (int i = 0; i < n; ++i) {
      const std::string& t = e.words[i + 1];
      if (t.find_first_not_of("0123456789") != std::string::npos || t.empty() || t.size() > 6)
        fail("line " + std::to_string(e.line) + ": " + what + ": \"" + t + "\" is not an atom number");
      c.atoms[i] = std::stoi(t) - 1;
      if (c.atoms[i] < 0 || c.atoms[i] >= mol.size())
        fail("line " + std::to_string(e.line) + ": " + what + ": atom " + t + " is not in the geometry");
      for (int j = 0; j < i; ++j)
        if (c.atoms[j] == c.atoms[i]) fail("line " + std::to_string(e.line) + ": " + what + ": an atom is named twice");
    }
  };
  const auto numberIn = [&](const Entry& e, const std::string& t, const char* what) {
    std::size_t used = 0;
    double x = 0;
    try { x = std::stod(t, &used); } catch (const std::exception&) { used = 0; }
    if (!used || used != t.size() || !std::isfinite(x))
      fail("line " + std::to_string(e.line) + ": " + what + ": \"" + t + "\" is not a number");
    return x;
  };
  const auto internal = [](const qm::GeoConstraint& c, double v) {
    return c.kind == qm::GeoConstraint::Bond ? v / kBohrInAngstrom : v * qm::kPi / 180.0;
  };
  for (const Entry& e : constraints) {
    qm::GeoConstraint c;
    const int n = coordinateKind(e.words[0], c, true);
    if (!n) fail("line " + std::to_string(e.line) + ": constraints: \"" + e.words[0] + "\" is not bond, angle, torsion or fix");
    const int extra = int(e.words.size()) - 1 - n;
    if (extra < 0 || extra > (c.kind == qm::GeoConstraint::Fix ? 0 : 1))
      fail("line " + std::to_string(e.line) + ": constraints: " + e.words[0] + " needs " + std::to_string(n) + " atom numbers" +
           (c.kind == qm::GeoConstraint::Fix ? "" : " and an optional value"));
    atomsOf(e, c, n, "constraints");
    if (extra) {
      c.has_value = true;
      c.value = internal(c, numberIn(e, e.words[n + 1], "constraints"));
    }
    run.constraints.push_back(c);
  }
  if (scan.size() > 1) fail("line " + std::to_string(scan[1].line) + ": scan: one coordinate only");
  if (!scan.empty()) {
    const Entry& e = scan[0];
    qm::GeoConstraint& c = run.scan.coordinate;
    const int n = coordinateKind(e.words[0], c, false);
    if (!n) fail("line " + std::to_string(e.line) + ": scan: \"" + e.words[0] + "\" is not bond, angle or torsion");
    if (int(e.words.size()) != n + 4)
      fail("line " + std::to_string(e.line) + ": scan: " + e.words[0] + " needs " + std::to_string(n) +
           " atom numbers, from, to and the number of points");
    atomsOf(e, c, n, "scan");
    run.scan.start = internal(c, numberIn(e, e.words[n + 1], "scan"));
    run.scan.end = internal(c, numberIn(e, e.words[n + 2], "scan"));
    const double points = numberIn(e, e.words[n + 3], "scan");
    if (points != std::floor(points) || points < 1 || points > 1000)
      fail("line " + std::to_string(e.line) + ": scan: the number of points is a whole number from 1 to 1000");
    run.scan.points = int(points);
    c.has_value = true;
    c.value = run.scan.start;
    run.scan.on = true;
    if (run.frequencies || run.conformers || run.protonate || run.tautomerize || run.solvate || run.ts || run.irc)
      fail("a scan needs runtype optimize (relaxed) or energy (rigid)");
  }
  if ((run.ts || run.irc) && !run.constraints.empty()) fail(std::string("runtype ") + (run.ts ? "ts" : "irc") + " takes no constraints");
  if (run.conformers && !run.constraints.empty()) fail("runtype conformers takes no constraints");
  if (run.protonate && !run.constraints.empty()) fail("runtype protonate takes no constraints");
  if (run.tautomerize && !run.constraints.empty()) fail("runtype tautomerize takes no constraints");
  if (run.solvate && !run.constraints.empty()) fail("runtype solvate takes no constraints");
  if (run.frequencies && run.optimize && !run.constraints.empty())
    fail("optfreq with constraints: frequencies at a held geometry are not those of a minimum; run optimize with the "
         "constraints and a separate frequency run without them");
  if (!run.search.guest.empty() || seen.count("guest_charge")) {
    if (!run.conformers) fail("guest_atoms and guest_charge need runtype conformers");
    if (run.search.guest.empty()) fail("guest_charge needs guest_atoms");
    if (run.search.guest.back() >= mol.size())
      fail("guest_atoms: atom " + std::to_string(run.search.guest.back() + 1) + " is not in the geometry");
    if (int(run.search.guest.size()) == mol.size()) fail("guest_atoms names every atom: the host would be empty");
  }
  if (run.hasTsFollow) {
    const int n = run.tsFollow.kind == qm::GeoConstraint::Bond ? 2 : run.tsFollow.kind == qm::GeoConstraint::Angle ? 3 : 4;
    for (int i = 0; i < n; ++i) {
      if (run.tsFollow.atoms[i] < 0 || run.tsFollow.atoms[i] >= mol.size())
        fail("ts_follow: atom " + std::to_string(run.tsFollow.atoms[i] + 1) + " is not in the geometry");
      for (int j = 0; j < i; ++j)
        if (run.tsFollow.atoms[j] == run.tsFollow.atoms[i]) fail("ts_follow: an atom is named twice");
    }
  }
  return mol;
}
}  // namespace eccextb
