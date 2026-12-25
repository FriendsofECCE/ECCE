// The parts of the output (docs/qm/output-format.md) that need only a geometry,
// its gradient and its vibrations: the same writers for ecce-qm and ecce-xtb.
#pragma once
#include <iosfwd>
#include <string>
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

}  // namespace qm
