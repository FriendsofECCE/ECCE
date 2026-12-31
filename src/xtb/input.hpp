// SPDX-License-Identifier: ECL-2.0
// The input file of ecce-se, one keyword and value per line, # starts a comment:
//     method GFN2-xTB
//     runtype energy | optimize | frequency | optfreq | conformers | protonate | tautomerize | solvate
//     charge 0
//     multiplicity 1
//     opt_conv normal | tight
//     maxsteps 200
//     conf_window 25                  (kJ/mol, conformers)
//     conf_starts 200                 (most start structures)
//     conf_seed 1                     (of the random selection)
//     guest_atoms 7-9                 (atom numbers, ranges as 1-5,9; conformers: host and guest analysis)
//     guest_charge 0                  (of the guest; the host has the rest)
//     prot_window 120                 (kJ/mol, protonate)
//     taut_window 120                 (kJ/mol, tautomerize)
//     shell_solvent water             (or methanol, acetonitrile; solvate)
//     nsolv 10                        (solvent molecules, solvate)
//     electronic_temperature 300      (K)
//     solvent water                   (none, or a name that ecce-qm knows)
//     epsilon 78.4                    (instead of solvent: a dielectric constant)
//     cavity_scale 1.2                (of the van der Waals radii)
//     cavity_points 50                (of the surface on a carbon atom)
//     geometry                        (angstrom)
//       O  0.0 0.0 0.0
//     end
#pragma once
#include "run.hpp"

#include <string>

namespace eccextb {
// False for an xyz file, whose first line is a number.
bool isInputFile(const std::string& path);
Molecule readInput(const std::string& path, Options& opt, RunOptions& run);
}  // namespace eccextb
