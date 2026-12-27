// Result writers: the ecce-qm text format (see docs/qm/output-format.md) and
// Molden files.
#pragma once
#include <iosfwd>
#include <string>
#include "basis.hpp"
#include "charges.hpp"
#include "excited.hpp"
#include "geomout.hpp"
#include <vector>
#include "input.hpp"
#include "mp2.hpp"
#include "optimizer.hpp"
#include "scf.hpp"
#include "vibration.hpp"

namespace qm {

// Static polarisability tensor of the final geometry (bohr^3).
struct PolarOutput {
  Mat alpha;
  double step = 0;  // field step, a.u.
};

// opt: set for runtype optimize, adds the convergence summary.  full: the
// molecule with its dummy atoms (null: none); the per-atom blocks then keep
// every atom of it, a dummy with charge 0, so atom numbers match ECCE's.
void write_text_output(std::ostream& os, const Input& in, const Basis& b, const ScfResult& r, double seconds,
                       const OptResult* opt = nullptr, const FrequencyOutput* freq = nullptr,
                       const ChargeSets* charges = nullptr, const Molecule* full = nullptr,
                       const PolarOutput* polar = nullptr, bool more_follows = false,
                       const ExcitedOutput* excited = nullptr, const Mp2Result* mp2 = nullptr);

// The rest of a run's output once the frequencies are known: after a
// write_text_output with more_follows (#602).
void write_frequency_tail(std::ostream& os, const FrequencyOutput& f, const Basis& b, const ScfResult& r, double seconds);

// Final orbitals as a plain-text file, and back: the starting guess of a later
// run in the same basis.  read_orbitals returns false (reason in why) when the
// file does not belong to this basis and these atoms.
void write_orbitals(std::ostream& os, const Input& in, const Molecule& mol, const ScfResult& r);
bool read_orbitals(std::istream& is, const Input& in, const Molecule& mol, int nbf, ScfResult& r, std::string& why);

void write_molden(std::ostream& os, const Input& in, const Basis& b, const ScfResult& r,
                  const FrequencyOutput* freq = nullptr);

// The converged orbitals of one scan or IRC point, so the orbital views can
// show any point and not only the last.  point is 1-based, numbered as the
// scan_geometry / irc_geometry blocks.
struct PointOrbitals {
  bool restricted = true;
  Vec eps_a, eps_b, occ_a, occ_b;
  Mat C_a, C_b;
};
PointOrbitals point_orbitals(const ScfResult& r);
void write_point_orbitals(std::ostream& os, int point, const PointOrbitals& o);

// "progress ..." lines for ECCE's job monitor (ecceqm.desc [PROGRESS]):
// one line per SCF cycle, optimisation step and frequency point, flushed at
// once.  Values with a target are written value/target.
// What the second start of the SCF found (scf.hpp), for the output and the run log.
std::string second_start_note(const ScfResult& r);
// The solution a guess_mix run took; elsewhere: found at another geometry than the last.
std::string broken_symmetry_note(const ScfResult& r, bool elsewhere);
void write_progress_scf(std::ostream& os, const ScfCycle& c, const ScfOptions& opt);
void write_progress_scf_failed(std::ostream& os, int cycles);

// ORCA-style AO label for each basis function: "0O 1s", "1H 2pz", "0C 1dxy".
std::vector<std::string> ao_labels(const Basis& b, const Molecule* full = nullptr);

}  // namespace qm
