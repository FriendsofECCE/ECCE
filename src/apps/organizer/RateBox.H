/**
 * @file
 *
 * The Rate box of a workflow (#872): the rate constant of the step from the
 * reactant to the TS (and product), for workflows whose steps carry the keys
 * reactant, ts and product.  The numbers are `ecce-rate --json`'s (RateRun.H);
 * this file chooses the steps and words the result.  No wx.
 */

#ifndef RATEBOX_HH
#define RATEBOX_HH

#include <string>
#include <utility>
#include <vector>

#include "KeyData.H"
#include "util/RateRun.H"

struct RateBoxResult {
  bool applicable = false;   ///< the workflow has a reactant and a TS step
  bool ready = false;        ///< ecce-rate answered
  std::string level;         ///< "Grimme qRRHO, ... = 100 cm-1, 1 M standard state"
  std::string note;          ///< what is awaited, ecce-rate's refusal, or its notes
  std::vector<std::pair<std::string, std::string> > rows;   ///< label, value
  RateResult data;
  std::string text() const;  ///< the box as plain lines
};

/// The reactant, TS and product calculations of the steps; false when the
/// workflow has no reactant or no TS step.
bool rateRequest(const std::vector<KeyStep>& steps, RateRequest& req, std::string& waiting);

RateBoxResult rateBox(const std::vector<KeyStep>& steps, const std::string& temperature,
                      const std::string& treatment = THERMO_DEFAULT_TREATMENT,
                      const std::string& standardState = "1M");

/// A number as 1.234e-05.
std::string rateNum(double v);

/// Reads LOW:HIGH:STEP; false, and nothing changed, for anything else.
bool rateRange(const std::string& spec, double& low, double& high, double& step);

/// "no tunnelling", "Wigner", "Eckart".
std::string rateMethodName(const std::string& method);

/// The Temperature range window's table and its text: the fits, their range, notes.
std::vector<std::string> rateTableHeads(const RateResult& r);
std::vector<std::vector<std::string> > rateTableRows(const RateResult& r);
std::string rateFitsText(const RateResult& r);

#endif
