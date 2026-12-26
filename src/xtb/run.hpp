// SPDX-License-Identifier: ECL-2.0
// Optimisation and frequencies with the machinery of ecce-qm (eccegeom), and
// the results in its text format (docs/qm/output-format.md).
#pragma once
#include "conformers.hpp"
#include "gfn2.hpp"

#include <iosfwd>
#include <string>

namespace eccextb {

struct RunOptions {
  bool optimize = false, frequencies = false;
  std::string convergence = "normal";  // or "tight": the limits of ecce-qm
  int maxSteps = 0;                    // of the optimiser; 0: 200 or 3 per atom
  bool conformers = false;
  SearchOptions search;
  std::string xyzFile;                 // the final geometry (all conformers), if not empty
};

// Returns the exit status: 0, or 2 when something did not converge.
int runAndReport(const Molecule& mol, const Options& opt, const RunOptions& run, std::ostream& os);
}  // namespace eccextb
