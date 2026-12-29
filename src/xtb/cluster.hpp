// SPDX-License-Identifier: ECL-2.0
// Solvation shell: solvent molecules added to a solute one at a time, each at
// the best of several random placements, as CREST's quantum cluster growth.
#pragma once
#include "conformers.hpp"

#include <ostream>
#include <string>
#include <vector>

namespace eccextb {

// A built-in solvent (water, methanol, acetonitrile); false for another name.
bool shellSolvent(const std::string& name, Molecule& out);

struct ShellStep {
  double energy = 0;   // hartree, of the cluster after the step
  double binding = 0;  // kJ/mol against the previous cluster and a free solvent molecule
};
struct ShellResult {
  Molecule cluster;
  std::vector<ShellStep> steps;
};
// The solute is optimised first; the optimiser carries any implicit solvent.
// Writes the progress, one shell_step line per molecule and the table to os.
ShellResult growShell(const Molecule& solute, const std::string& solvent, int count, int seed,
                      const Optimiser& optimise, std::ostream& os);
}  // namespace eccextb
