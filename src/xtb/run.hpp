// SPDX-License-Identifier: ECL-2.0
// Optimisation and frequencies with the machinery of ecce-qm (eccegeom), and
// the results in its text format (docs/qm/output-format.md).
#pragma once
#include "conformers.hpp"
#include "gfn2.hpp"
#include "../qm/irc.hpp"

#include <iosfwd>
#include <string>

namespace eccextb {

struct RunOptions {
  bool optimize = false, frequencies = false;
  std::string convergence = "normal";  // or "tight": the limits of ecce-qm
  int maxSteps = 0;                    // of the optimiser; 0: 200 or 3 per atom
  bool conformers = false;
  bool protonate = false;               // protonation sites; its window is in kJ/mol
  double protonationWindow = 120;
  bool tautomerize = false;             // tautomers; its window is in kJ/mol
  double tautomerWindow = 120;
  bool solvate = false;                 // solvation shell: shellCount molecules of shellSolvent
  std::string shellSolvent = "water";
  int shellCount = 10;
  // The run types of ecce-qm, with its keywords: ts (from a guess, or between
  // a reactant and a product), irc, held coordinates and a scan.
  bool ts = false, irc = false;
  std::vector<qm::GeoConstraint> constraints;
  struct Scan {
    bool on = false;
    qm::GeoConstraint coordinate;
    double start = 0, end = 0;  // bohr or radian
    int points = 0;
    double value(int k) const { return points < 2 ? start : start + (end - start) * k / (points - 1); }
  } scan;
  bool twoEnds = false, hasGuess = false;
  Molecule reactant, product;
  int tsImages = 9;
  int tsHessianEvery = -1;              // -1: every step up to 40 atoms, else at the start only
  int tsMode = 0;
  bool hasTsFollow = false;
  qm::GeoConstraint tsFollow;
  qm::IrcOptions ircOptions;
  int ircDirection = 0;                 // 0 both, 1 forward, -1 backward
  SearchOptions search;
  std::string xyzFile;                 // the final geometry (all conformers), if not empty
};

// Returns the exit status: 0, or 2 when something did not converge.
int runAndReport(const Molecule& mol, const Options& opt, const RunOptions& run, std::ostream& os);
}  // namespace eccextb
