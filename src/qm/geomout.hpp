// The parts of the output (docs/qm/output-format.md) that need only a geometry,
// its gradient and its vibrations: the same writers for ecce-qm and ecce-se.
#pragma once
#include <iosfwd>
#include <string>
#include <vector>
#include "irc.hpp"
#include "optimizer.hpp"
#include "vibration.hpp"

namespace qm {

// What a frequency run adds to the output.
struct FrequencyOutput {
  VibResult vib;
  Thermo thermo;
  double step = 0;          // finite-difference step, bohr
  double max_gradient = 0;  // at the geometry the Hessian belongs to, hartree/bohr
  Mat hessian;              // 3N x 3N, hartree/bohr^2 (for results.h5)
};

// Fixed formats, so the monitor's lines do not depend on the stream's state.
std::string sci(double v, int digits = 2);
std::string fix(double v);

// One geometry with its energy and gradient, written as soon as it is known
// and before the final output, so a running job shows its trace.
void write_opt_step(std::ostream& os, const OptStep& st);
// e_el: the energy the thermal corrections are added to.
void write_frequency_blocks(std::ostream& os, const FrequencyOutput& f, const Molecule& mol, double e_el);

// Lines for the job monitor.
void write_progress_opt(std::ostream& os, const OptStep& st, const OptOptions& opt);
void write_progress_opt_end(std::ostream& os, int step, bool converged);
void write_progress_freq(std::ostream& os, int point, int points, bool analytic = false);
void write_progress_hessian(std::ostream& os, int done, int total, int pass, bool assembling);
void write_progress_freq_end(std::ostream& os, int points, const FrequencyOutput& f);

// Relaxed scan.  The table is rewritten whole after every point (the parser
// keeps the last), each point's geometry is its own block.
struct ScanPointOut {
  double value = 0;        // scanned coordinate: angstrom or degrees
  double energy = 0;       // hartree
  bool converged = false;
};
void write_scan_table(std::ostream& os, const std::vector<ScanPointOut>& pts, bool bond);
void write_scan_geometry(std::ostream& os, int point, double value, const Molecule& mol);
void write_progress_scan(std::ostream& os, int point, int points);
void write_progress_path(std::ostream& os, int point, int points);  // of a TS search from two ends

// Transition-state search from two ends: the energies along the interpolated
// path (s in bohr from the reactant), then the structures.
void write_ts_path(std::ostream& os, const std::vector<Molecule>& images, const std::vector<double>& s,
                   const std::vector<double>& energy);

// IRC: the whole path in path order (backward points, the TS, forward points),
// s in bohr*sqrt(amu); rewritten after every point.  The structures follow
// once, at the end, in the same order.
void write_irc_table(std::ostream& os, const std::vector<IrcPoint>& path);
void write_irc_geometries(std::ostream& os, const std::vector<IrcPoint>& path);
void write_progress_irc(std::ostream& os, int point, int points);

}  // namespace qm
