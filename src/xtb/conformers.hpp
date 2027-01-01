// SPDX-License-Identifier: ECL-2.0
// Conformer search: rotations about single bonds, local optimisation of every
// start, removal of duplicates. Bond graph, rotors and the comparison of two
// structures need no energies; the caller provides the optimiser.
#pragma once
#include "molecule.hpp"

#include <array>
#include <functional>
#include <ostream>
#include <string>
#include <vector>

namespace eccextb {

struct Graph {
  std::vector<std::vector<int>> bonds;  // neighbours of each atom, ascending
  std::vector<int> kind;  // atoms the graph cannot tell apart have the same number
  bool operator==(const Graph& o) const { return bonds == o.bonds; }
};
Graph bondGraph(const Molecule& mol);

struct Rotor {
  std::array<int, 4> atoms;    // the torsion; a triple bond may lie between the middle two
  std::vector<double> angles;  // degrees, the start values
  std::vector<int> side;       // the atoms that turn
};
// Rotations that lead to the same structure (methyl) are not among them.
std::vector<Rotor> findRotors(const Molecule& mol, const Graph& g);
double torsion(const Molecule& mol, const std::array<int, 4>& atoms);  // degrees
void setTorsion(Molecule& mol, const Rotor& r, double degrees);

int fragments(const Graph& g);
bool flexibleRing(const Graph& g);
// The mirror image is another molecule; false for a meso compound. Knows
// centres with four different neighbours only.
bool chiral(const Molecule& mol, const Graph& g);
// "H4 moved from N1 to O3, the bond C1-C2 broke"
std::string bondChanges(const Molecule& mol, const Graph& before, const Graph& after);

// Smallest RMSD (angstrom, all atoms) over the exchanges of like atoms that
// put every atom within 0.5 angstrom; negative if none does. mirror: b is reflected.
double matchRmsd(const Molecule& a, const Molecule& b, const Graph& g, bool mirror);
// The same with a and b numbered differently (ga, gb: their graphs, of one shape).
double matchRmsd(const Molecule& a, const Molecule& b, const Graph& ga, const Graph& gb, bool mirror);
Eigen::Vector3d rotationalConstants(const Molecule& mol);  // cm-1, descending, for comparisons; 0: linear

struct SearchOptions {
  double window = 25;  // kJ/mol
  int starts = 200;    // most start structures
  int seed = 1;
  std::vector<int> guest;  // atoms (from 0) of the guest of a host and guest analysis; empty: none
  int guestCharge = 0;
};
struct Optimised {
  Molecule mol;
  double energy = 0;  // hartree
  bool converged = false;
};
struct Conformer {
  Molecule mol;
  double energy = 0;    // hartree
  int mirrorImages = 1;  // 2: its mirror image is another shape of the same molecule
  double population = 0;
  int site = -1;        // protonation: the atom that took the proton; tautomers: that took a hydrogen atom
  int source = -1;      // tautomers: the atom that gave it up
  double eint = 0;      // host and guest: kcal/mol against the relaxed parts
  double depth = 0;     // host and guest: angstrom, the guest's centre inside the hull of the host (negative: outside)
};
// Called from several threads at once; coarse asks for a rough structure.
using Optimiser = std::function<Optimised(const Molecule&, bool coarse)>;
// Writes the search to os; the conformers come lowest first. The result does
// not depend on the number of threads.
std::vector<Conformer> searchConformers(const Molecule& start, const SearchOptions& opt,
                                        const Optimiser& optimise, std::ostream& os);

// Protonation sites: a proton at each N, O, S, P with a lone pair and each C of
// a pi system, every structure optimised with charge + 1; those whose bonds
// changed beyond the new X-H, duplicates and those above window (kJ/mol) are
// dropped. The proton is the last atom. Writes like searchConformers.
std::vector<Conformer> protonationSites(const Molecule& start, double window, const Optimiser& optimise,
                                        std::ostream& os);

// Tautomers: a proton goes on each site as in protonationSites, then a hydrogen
// atom comes off an N, O or S; what keeps the heavy-atom bonds of the molecule
// and its charge, with a hydrogen atom on another atom (or is the molecule
// itself), is kept; duplicates and those above window (kJ/mol) are dropped.
// The atoms keep their order. Writes like searchConformers.
std::vector<Conformer> tautomers(const Molecule& start, double window, const Optimiser& optimise, std::ostream& os);
}  // namespace eccextb
