// SPDX-License-Identifier: ECL-2.0
#include "input.hpp"
#include "../qm/cavity.hpp"

#include "../qm/molecule.hpp"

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
  std::vector<Eigen::Vector3d> places;
  std::set<std::string> seen;
  bool inGeometry = false;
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
    if (inGeometry) {
      if (key == "end") { inGeometry = false; continue; }
      if (w.size() != 4) stop("an atom is an element and three coordinates");
      try { mol.z.push_back(qm::atomic_number(w[0])); }
      catch (const std::exception&) { stop("\"" + w[0] + "\" is not an element"); }
      places.emplace_back(real(w[1]), real(w[2]), real(w[3]));
      continue;
    }
    if (!seen.insert(key).second) stop(key + " is given twice");
    if (key == "geometry") { inGeometry = true; continue; }
    if (w.size() != 2) stop(key + " takes one value");
    const std::string value = lower(w[1]);
    if (key == "method") {
      if (value != "gfn2-xtb") stop("the only method is GFN2-xTB");
    } else if (key == "runtype") {
      if (value != "energy" && value != "optimize" && value != "frequency" && value != "optfreq" &&
          value != "conformers")
        stop("runtype is energy, optimize, frequency, optfreq or conformers");
      run.conformers = value == "conformers";
      run.optimize = value == "optimize" || value == "optfreq";
      run.frequencies = value == "frequency" || value == "optfreq";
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
    } else if (key == "conf_starts") {
      if ((run.search.starts = whole(value)) < 1) stop("conf_starts is 1 or more");
    } else if (key == "conf_seed") {
      if ((run.search.seed = whole(value)) < 0) stop("conf_seed is 0 or more");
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
  if (inGeometry) throw std::runtime_error("the geometry has no end line");
  if (places.empty()) throw std::runtime_error("the input has no atoms");
  mol.xyz.resize(3, places.size());
  for (std::size_t i = 0; i < places.size(); ++i) mol.xyz.col(i) = places[i] / kBohrInAngstrom;
  mol.unpaired = multiplicity ? multiplicity - 1 : -1;
  return mol;
}
}  // namespace eccextb
